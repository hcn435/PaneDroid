param(
    [string]$Project = (Split-Path -Parent $PSScriptRoot)
)
$ErrorActionPreference = 'Stop'

$csc = 'C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if (-not (Test-Path $csc)) { throw 'The .NET Framework C# compiler was not found' }

$traySource = Join-Path $Project 'tray'
$output = Join-Path $Project 'build\tray'
New-Item -ItemType Directory -Force -Path $output | Out-Null

$trayExe = Join-Path $output 'ExtDisplayTray.exe'
# The manifest requests administrator so a plain double-click raises UAC instead of failing later.
& $csc /nologo /target:winexe "/out:$trayExe" `
    "/win32manifest:$(Join-Path $traySource 'app.manifest')" `
    /r:System.dll /r:System.Core.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll `
    (Join-Path $traySource 'Program.cs') (Join-Path $traySource 'StreamService.cs') `
    (Join-Path $traySource 'ServerCertificate.cs') (Join-Path $traySource 'SelfTest.cs') `
    (Join-Path $traySource 'LoginStart.cs') (Join-Path $traySource 'TraySettings.cs') `
    (Join-Path $traySource 'ConnectForm.cs') (Join-Path $traySource 'UsbProvisioning.cs') (Join-Path $traySource 'ConnectionPolicy.cs')
if ($LASTEXITCODE -ne 0) { throw "csc exited with $LASTEXITCODE" }

# The tray launches these next to its own executable.
$device = Join-Path $Project 'build\stream\ExtDisplayPhase0Device.exe'
if (-not (Test-Path $device)) { $device = Join-Path $Project 'build\phase0-driver\ExtDisplayPhase0Device.exe' }
$probe = Join-Path $Project 'build\stream\capture_wgc.exe'
if (-not (Test-Path $probe)) { $probe = Join-Path $Project 'server\probes\capture_wgc.exe' }
$required = @{
    (Join-Path $Project 'build\stream\extdisplay-server.exe') = 'extdisplay-server.exe'
    $device = 'ExtDisplayPhase0Device.exe'
    $probe = 'capture_wgc.exe'
}
foreach ($source in $required.Keys) {
    if (-not (Test-Path $source)) { throw "Missing required binary: $source" }
    Copy-Item -LiteralPath $source -Destination (Join-Path $output $required[$source]) -Force
}

# Ship the one-click launcher beside the tray so a user only has to double-click it.
$launcher = Join-Path $traySource '一键启动.cmd'
if (Test-Path $launcher) {
    Copy-Item -LiteralPath $launcher -Destination (Join-Path $output '一键启动.cmd') -Force
}

Write-Output "Tray built at $output"
Get-ChildItem -LiteralPath $output -File | Select-Object Name, Length
