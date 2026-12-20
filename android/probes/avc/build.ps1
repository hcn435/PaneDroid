param([string]$Sdk = (Join-Path $env:LOCALAPPDATA 'Android\Sdk'))
$ErrorActionPreference = 'Stop'

function Invoke-BuildTool {
    param([string]$Executable, [string[]]$ToolArgs)
    & $Executable @ToolArgs
    if ($LASTEXITCODE -ne 0) {
        throw "$Executable exited with $LASTEXITCODE"
    }
}

$tools = Join-Path $Sdk 'build-tools\36.0.0'
$androidJar = Join-Path $Sdk 'platforms\android-35\android.jar'
$clip = Join-Path $PSScriptRoot '..\..\..\server\probes\phase0-avc.mp4'
$output = Join-Path $PSScriptRoot 'build'
$classes = Join-Path $output 'classes'
$assets = Join-Path $output 'assets'
New-Item -ItemType Directory -Force -Path $classes, $assets | Out-Null
Copy-Item -LiteralPath $clip -Destination (Join-Path $assets 'phase0-avc.mp4')
$manifest = Join-Path $PSScriptRoot 'AndroidManifest.xml'
$source = Join-Path $PSScriptRoot 'src\local\extdisplay\probe\DecodeActivity.java'
$unsigned = Join-Path $output 'unsigned.apk'
$aligned = Join-Path $output 'aligned.apk'
$apk = Join-Path $output 'avc-probe.apk'
$keystore = Join-Path $output 'test-only.p12'
Invoke-BuildTool 'javac' @('--release','8','-Xlint:-options','-classpath',$androidJar,'-d',$classes,$source)
$class = Join-Path $classes 'local\extdisplay\probe\DecodeActivity.class'
Invoke-BuildTool (Join-Path $tools 'd8.bat') @('--min-api','29','--lib',$androidJar,'--output',$output,$class)
Invoke-BuildTool (Join-Path $tools 'aapt2.exe') @('link','-I',$androidJar,'--manifest',$manifest,'-A',$assets,'-0','mp4','-o',$unsigned)
Push-Location $output
try {
    Invoke-BuildTool 'jar' @('uf','unsigned.apk','classes.dex')
} finally {
    Pop-Location
}
Invoke-BuildTool (Join-Path $tools 'zipalign.exe') @('-f','4',$unsigned,$aligned)
if (-not (Test-Path -LiteralPath $keystore)) {
    Invoke-BuildTool 'keytool' @('-genkeypair','-keystore',$keystore,'-storepass','android','-alias','probe', '-keyalg','RSA','-keysize','2048','-validity','3650','-dname','CN=Extended Display Test Probe')
}
Invoke-BuildTool (Join-Path $tools 'apksigner.bat') @('sign','--ks',$keystore,'--ks-pass','pass:android','--out',$apk,$aligned)
Invoke-BuildTool (Join-Path $tools 'apksigner.bat') @('verify',$apk)
Write-Output $apk
