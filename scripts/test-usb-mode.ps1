# Starts the server in USB mode (loopback bind) so the phone can reach it through adb reverse.
param(
    [string]$Project = (Split-Path -Parent $PSScriptRoot),
    [string]$Certificate = '',
    [string]$Display = '\\.\DISPLAY1',
    [int]$Seconds = 25
)
$ErrorActionPreference = 'Stop'
$log = Join-Path $Project 'build\wire-cpp\usb-mode.log'
$err = Join-Path $Project 'build\wire-cpp\usb-mode.err.log'
foreach ($f in @($log, $err)) { if (Test-Path $f) { Remove-Item $f -Force } }
$exe = Join-Path $Project 'build\stream\extdisplay-server.exe'
$cred = Join-Path $Project 'build\wire-cpp\usb-cred.bin'
$arguments = @(
    '--certificate', $Certificate,
    '--password', 'test',
    '--display', $Display,
    '--address', '127.0.0.1',
    '--port', '27183',
    '--frames', '0',
    '--credential-file', $cred
)
$process = Start-Process -FilePath $exe -ArgumentList $arguments -RedirectStandardOutput $log -RedirectStandardError $err -PassThru -NoNewWindow
Start-Sleep -Seconds $Seconds
if (-not $process.HasExited) { $process.Kill(); $process.WaitForExit() }
Write-Output '--- stdout ---'
Get-Content $log -ErrorAction SilentlyContinue
Write-Output '--- stderr ---'
Get-Content $err -ErrorAction SilentlyContinue
