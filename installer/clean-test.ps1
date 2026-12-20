# Run only in a disposable Windows 11 x64 VM with no existing PaneDroid installation.
param([switch]$InstallAndRemove)
$ErrorActionPreference="Stop"
$msi=Join-Path $PSScriptRoot 'PaneDroid-Setup-0.1.4-x64.msi'
$dir=Join-Path $env:LOCALAPPDATA 'Programs\PaneDroid'
$paths=@($dir,(Join-Path ([Environment]::GetFolderPath('DesktopDirectory')) 'PaneDroid.lnk'),(Join-Path ([Environment]::GetFolderPath('Programs')) 'PaneDroid.lnk'))
$wi=New-Object -ComObject WindowsInstaller.Installer
$id='{FF835109-E1A7-4BE2-AA6B-CCEFFB66C443}'
$db=$wi.OpenDatabase($msi,0)
$v=$db.OpenView("SELECT Value FROM Property WHERE Property='ProductCode'")
$v.Execute()
if($v.Fetch().StringData(1) -ne $id){throw 'Unexpected MSI'}
if(!$InstallAndRemove){Write-Output 'MSI identified. Use -InstallAndRemove in a disposable VM to exercise the installer.';return}
if(($paths | Where-Object {Test-Path $_}) -or $wi.ProductState($id) -eq 5){throw 'Existing install - stopped'}
if(Get-ChildItem "$env:windir\System32\DriverStore\FileRepository\extdisplayphase0.inf_*","$env:windir\System32\DriverStore\FileRepository\mttvdd.inf_*"){throw 'Driver already installed - stopped'}
function Invoke-TestProcess($exe,$opts){
 $p=Start-Process -FilePath $exe -WindowStyle Hidden -ArgumentList $opts -Wait -PassThru
 if($p.ExitCode -ne 0){throw "$exe returned $($p.ExitCode)"}
}
$report=Join-Path $env:TEMP ("PaneDroid-"+[guid]::NewGuid()+".txt")
try{
 Invoke-TestProcess msiexec.exe "/i `"$msi`" /qn /norestart"
 foreach($path in $paths){if(!(Test-Path $path)){throw $path}}
 Invoke-TestProcess "$dir\PaneDroid.exe" "--check-package"
 Invoke-TestProcess "$dir\PaneDroid.exe" "--report `"$report`""
 $result=Get-Content $report -Raw -Encoding UTF8
 if($result -notmatch "OS=True  Files=True  DriverPackage=False" -or $result -notmatch '副屏暂不可用'){throw $result}
 Write-Output $result
}finally{
 if($wi.ProductState($id) -eq 5){Invoke-TestProcess msiexec.exe "/x $id /qn /norestart"}
}
foreach($path in $paths){if(Test-Path $path){throw "Uninstall residue: $path"}}
Write-Output 'PASS: clean install, missing-driver state, uninstall'
