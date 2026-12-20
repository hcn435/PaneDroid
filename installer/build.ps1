# Run with PowerShell 7 from the source tree.
param([switch]$ReuseStream,[switch]$LocalSign)
$ErrorActionPreference='Stop'
Set-Location (Split-Path $PSScriptRoot)
New-Item -Force -ItemType Directory build,dist | Out-Null
function Check-ToolExit {if ($LASTEXITCODE) {throw "Build tool exited $LASTEXITCODE"}}
if (!$ReuseStream) { & .\scripts\build-stream.cmd; Check-ToolExit }
& .\scripts\build-tray.ps1
& .\installer\prepare-vdd.ps1
if (!(Test-Path build/wix/tools/bin/light.exe)){
 Invoke-WebRequest https://api.nuget.org/v3-flatcontainer/wixsharp.wix.bin/3.14.1/wixsharp.wix.bin.3.14.1.nupkg -OutFile build/wix.zip
 if((Get-FileHash build/wix.zip).Hash -ne 'E1864FCA96756322EAA1D8AC64BB9EC2CA83ADCD25B2DA08126CAB8AD9C681F2'){throw 'Unexpected WiX package'}
 Expand-Archive build/wix.zip build/wix -Force
}
$csc="$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$flags='/nologo','/target:winexe','/platform:x64','/win32icon:installer/PaneDroid.ico','/r:System.Drawing.dll','/r:System.Windows.Forms.dll','/optimize+'
& $csc @flags /out:build/PaneDroid.exe installer\Home.cs installer\VddPackage.cs tray\ConnectionPolicy.cs
Check-ToolExit
$version='0.1.4'
$payload=@('PaneDroid.exe','tray\ExtDisplayTray.exe','tray\ExtDisplayPhase0Device.exe','tray\extdisplay-server.exe','tray\capture_wgc.exe')
$bin='build'
$suffix=''
if($LocalSign){
    . .\installer\local-sign.ps1
    $suffix='-local-test'
    $bin='build\local-test'
    New-Item -ItemType Directory -Force "$bin\tray" | Out-Null
    foreach($item in $payload){
        Copy-Item -LiteralPath "build\$item" -Destination "$bin\$item" -Force
        Set-LocalTestSignature "$bin\$item"
    }
}
$out=(New-Item -ItemType Directory -Force "dist\$version$suffix").FullName
$name="PaneDroid-Setup-$version-x64$suffix.msi"
$msi="build\$name"
$oldTemp=$env:TEMP
$oldTmp=$env:TMP
try {
    $env:TEMP=$env:TMP=(Resolve-Path build).Path
    & .\build\wix\tools\bin\candle.exe -nologo -arch x64 "-dBinRoot=$bin" -out build\App.wixobj installer\App.wxs
    Check-ToolExit
    # Run the pinned WiX ICE cube in a dedicated x64 session after linking and signing.
    & .\build\wix\tools\bin\light.exe -sval -nologo -ext build\wix\tools\bin\WixUIExtension.dll -cultures:zh-cn -out $msi build\App.wixobj
    Check-ToolExit
    if($LocalSign){Set-LocalTestSignature $msi}
    $extract="build\audit"+$suffix
    & .\build\wix\tools\bin\dark.exe -nologo -x $extract -out "$extract.wxs" $msi
    Check-ToolExit
}finally{$env:TEMP=$oldTemp; $env:TMP=$oldTmp}
$files=@(Get-ChildItem "$extract\File" -File)
if($files.Count -ne 9){throw 'Unexpected embedded file count'}
foreach($inputFile in (@($payload | ForEach-Object {"$bin\$_"}) + @('installer\VDD-LICENSE.txt','build\vdd\pkg\MttVDD.cat','build\vdd\pkg\MttVDD.inf','build\vdd\pkg\MttVDD.dll'))){
    $hash=(Get-FileHash $inputFile).Hash
    $match=@($files | Where-Object {(Get-FileHash $_.FullName).Hash -eq $hash})
    if($match.Count -ne 1){throw "MSI content mismatch: $inputFile"}
}
if($LocalSign){
    $checks=foreach($file in $payload){Test-LocalTestSignature "$bin\$file"}
    $checks+=Test-LocalTestSignature $msi
    @('Local test only. This self-signed certificate is not publicly trusted. Do not import it.',
        'Verified each Authenticode signature with osslsigncode and the explicit local public certificate.',
        'All nine embedded files were extracted and compared by SHA256.',
        "Test certificate SHA256 $($cert.GetCertHashString('SHA256'))")+$checks | Set-Content "$out\Windows-verification.txt" -Encoding utf8
    Copy-Item $publicCert $out -Force
}
& .\installer\validate-ice.ps1 -Msi $msi -Report "$out\ICE-report.txt"
Copy-Item $msi "$out\$name" -Force
Write-Output "Verified $out\$name"
