param([string]$Project = (Split-Path -Parent $PSScriptRoot))
$ErrorActionPreference = 'Stop'
$build = Join-Path $Project 'build\phase0-driver'
$helper = Join-Path $build 'ExtDisplayPhase0Device.exe'
$probe = Join-Path $Project 'server\probes\capture_display.exe'
$wgc = Join-Path $Project 'server\probes\capture_wgc.exe'
$expectedThumbprint = '608CE5608FFBB670F95C89106E50D55FD3D036CA'
$catalog = Get-AuthenticodeSignature -LiteralPath (Join-Path $build 'package\extdisplayphase0.cat')
if (!$catalog.SignerCertificate -or $catalog.SignerCertificate.Thumbprint -ne $expectedThumbprint) {
    throw 'Unexpected driver catalog signer.'
}

$before = & $probe --list
& pnputil.exe /add-driver (Join-Path $build 'package\ExtDisplayPhase0.inf')
if ($LASTEXITCODE -ne 0) { throw "PnPUtil staging failed: $LASTEXITCODE" }

$settings = [System.Diagnostics.ProcessStartInfo]::new($helper)
$settings.UseShellExecute = $false
$settings.RedirectStandardInput = $true
$settings.RedirectStandardOutput = $true
$settings.RedirectStandardError = $true
$process = [System.Diagnostics.Process]::Start($settings)
try {
    Start-Sleep -Seconds 1
    & pnputil.exe /add-driver (Join-Path $build 'package\ExtDisplayPhase0.inf') /install
    if ($LASTEXITCODE -notin 0,259) { throw "PnPUtil device binding failed: $LASTEXITCODE" }
    Start-Sleep -Seconds 4
    & pnputil.exe /enum-devices /instanceid 'SWD\ExtDisplayPhase0\ExtDisplayPhase0' /services /drivers
    & (Join-Path $Project 'server\probes\display_paths.exe') --extend
    if ($LASTEXITCODE -ne 0) { throw "Windows extend failed: $LASTEXITCODE" }
    Start-Sleep -Milliseconds 750
    $after = & $probe --list
    $after
    $oldNames = @($before | ForEach-Object { if ($_ -match '^\s+(\S+) attached=1 ') { $Matches[1] } })
    $newNames = @($after | ForEach-Object { if ($_ -match '^\s+(\S+) attached=1 ' -and $Matches[1] -notin $oldNames) { $Matches[1] } })
    "New attached DXGI outputs: $($newNames.Count) $($newNames -join ', ')"
    $monitors = & $wgc --list
    $monitors
    $secondary = @($monitors | ForEach-Object { if ($_ -match '^(\S+) primary=0 ') { $Matches[1] } })
    if ($secondary.Count -ne 1 -or $secondary[0] -cnotin $newNames) {
        throw 'Expected exactly one new non-primary monitor for the probe.'
    }
    $topology = Join-Path $Project 'server\probes\display_paths.exe'
    foreach ($mode in @('1920x1080','1280x720','1920x1080')) {
        & $topology --mode $secondary[0] $mode
        if ($LASTEXITCODE -ne 0) { throw "Mode switch failed for $mode" }
        Start-Sleep -Milliseconds 500
        & $wgc $secondary[0] (Join-Path $build "phase0-wgc-$mode.bmp")
        if ($LASTEXITCODE -ne 0) { throw "WGC capture failed for $mode" }
    }
} finally {
    if (!$process.HasExited) { $process.StandardInput.WriteLine(); $process.StandardInput.Flush() }
    if (!$process.WaitForExit(5000)) { $process.Kill(); $process.WaitForExit() }
    $process.StandardOutput.ReadToEnd()
    $process.StandardError.ReadToEnd()
    $process.Dispose()
}
