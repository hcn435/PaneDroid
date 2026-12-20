# Compatibility entry point for the original test script.
param(
    [string]$Project=$PSScriptRoot,
    [string]$Sdk=$(if($env:ANDROID_HOME){$env:ANDROID_HOME}else{Join-Path $env:LOCALAPPDATA 'Android\Sdk'}),
    [switch]$Offline
)
$ErrorActionPreference='Stop'
& "$PSScriptRoot\build-app.ps1" -Project $Project -Sdk $Sdk -Offline:$Offline
$null=New-Item -ItemType Directory -Force "$Project\build"
Copy-Item "$Project\app\build\outputs\apk\debug\app-debug.apk" "$Project\build\extdisplay.apk" -Force
Write-Output "$Project\build\extdisplay.apk"
