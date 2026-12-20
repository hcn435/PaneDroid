# Headless. Does not install, start the tray, invoke ADB or open a listener.
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$test=(New-Item -ItemType Directory -Force "$root\build\tests").FullName
$csc="$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
& $csc /nologo /target:exe /r:System.Windows.Forms.dll "/out:$test\policy-test.exe" "$root\tray\ConnectionPolicy.cs" "$root\tray\TraySettings.cs" "$PSScriptRoot\PolicyTests.cs"
if ($LASTEXITCODE){throw 'Policy tests did not compile'}
& "$test\policy-test.exe" "$test\profile"
if ($LASTEXITCODE){throw 'Policy tests failed'}
