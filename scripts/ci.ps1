# PowerShell 7. The output directory must be new to avoid mixing different builds.
param([Parameter(Mandatory)][string]$Output, [switch]$OfflineAndroid)
$ErrorActionPreference = 'Stop'
$root=Split-Path $PSScriptRoot
$Output=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
if(Test-Path -LiteralPath $Output){throw 'Select a new output directory'}
Push-Location $root
try {
    $paths=@(Get-Content -LiteralPath scripts/source-files.txt)
    if(Test-Path .git){
        $tracked=@(git -c core.quotepath=false ls-files)
        if($LASTEXITCODE){throw 'Cannot read git index'}
        $diff=Compare-Object $paths $tracked -CaseSensitive
        if($diff){$diff | Format-Table | Out-Host; throw 'Git and scripts/source-files.txt differ'}
    }
    foreach($p in ($paths | Where-Object {$_ -match '\.md$'})){
        $file=Get-Item -LiteralPath $p
        foreach($m in [regex]::Matches([IO.File]::ReadAllText($file.FullName),'\]\((?!https?://|#)([^)#]+)')){
            $target=Join-Path $file.DirectoryName $m.Groups[1].Value
            if(!(Test-Path -LiteralPath $target)){throw "Broken link in $p to $target"}
        }
    }
    $version=([xml](Get-Content installer/App.wxs -Raw)).Wix.Product.Version
    $null=New-Item -ItemType Directory -Path $Output
    & ./scripts/pack-source.ps1 -Output "$Output/PaneDroid-$version-source.zip"
    & ./scripts/test-connection-policy.ps1
    & ./scripts/run-cpp-tests.ps1
    & ./installer/build.ps1
    $msi="PaneDroid-Setup-$version-x64.msi"
    $report="dist/$version/ICE-report.txt"
    $hash=(Get-FileHash "dist/$version/$msi").Hash
    if((Get-Content $report) -notcontains "SHA256 $hash"){throw 'Stale ICE report'}
    if((Get-AuthenticodeSignature "dist/$version/$msi").Status -ne 'NotSigned'){throw 'Unexpected signed MSI'}
    & ./android/build-app.ps1 -Offline:$OfflineAndroid
    & ./android/build-app.ps1 -Variant release -Offline:$OfflineAndroid
    $opts=@('-p','android','--no-daemon','--console=plain',':app:lintDebug')
    if($OfflineAndroid){$opts+='--offline'}
    & ./android/gradlew.bat @opts
    if($LASTEXITCODE){throw 'Android lint failed'}
    $apk="PaneDroid-$version-dev.apk"
    Copy-Item -LiteralPath android/app/build/outputs/apk/debug/app-debug.apk -Destination "$Output/$apk"
    Copy-Item -LiteralPath "dist/$version/$msi",$report,'LICENSE','THIRD_PARTY_NOTICES.md','installer/VDD-LICENSE.txt','android/app/src/main/assets/licenses/Apache-2.0.txt' -Destination $Output
    Copy-Item android/app/src/main/assets/licenses/NOTICE.txt "$Output/Android-NOTICE.txt"
    Copy-Item docs/ci-downloads.md "$Output/README.md"
    $lines=Get-ChildItem -LiteralPath $Output -File | Sort-Object Name | ForEach-Object {
        "$((Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant())  $($_.Name)"
    }
    $lines | Set-Content -LiteralPath "$Output/SHA256SUMS.txt" -Encoding ascii
    & ./scripts/verify-checksums.ps1 -Directory $Output
} finally { Pop-Location }
