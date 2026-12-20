param([string]$Project = (Split-Path -Parent $PSScriptRoot))
$ErrorActionPreference = 'Stop'
$vswhere=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(!$vs -or $LASTEXITCODE){throw 'Visual Studio with x64 C++ tools is required'}
$env:EXTDISPLAY_VCVARS=Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$env:PANE_TEST_ROOT=$Project
$output = Join-Path $Project 'build\tests'
New-Item -ItemType Directory -Force -Path $output | Out-Null

# Each entry maps a test source to the extra translation units and libraries it needs.
$suites = @(
    @{ Name = 'wire';         Sources = @('server\src\protocol\wire.cpp','server\src\protocol\session.cpp','server\src\transport\pairing.cpp','server\src\transport\server_session.cpp','server\src\protocol\wire_test.cpp'); Libs = @(); Arguments = @('protocol\wire-fixtures.tsv') },
    @{ Name = 'pairing';      Sources = @('server\src\protocol\wire.cpp','server\src\transport\pairing.cpp','server\src\transport\pairing_test.cpp'); Libs = @() },
    @{ Name = 'sessiontiming';Sources = @('server\src\transport\session_timing_test.cpp');                                          Libs = @() },
    @{ Name = 'format';       Sources = @('server\src\protocol\wire.cpp','server\src\stream\format.cpp','server\src\stream\format_test.cpp'); Libs = @() },
    @{ Name = 'avc';          Sources = @('server\src\encoder\avc.cpp','server\src\encoder\avc_test.cpp');                            Libs = @() },
    @{ Name = 'bgra';         Sources = @('server\src\capture\bgra_nv12.cpp','server\src\capture\bgra_nv12_test.cpp');                Libs = @() }
)

$results = New-Object System.Collections.Generic.List[string]
foreach ($suite in $suites) {
    $exe = Join-Path $output ("{0}_test.exe" -f $suite.Name)
    $sources = $suite.Sources
    $arguments = @('/nologo', '/O2', '/W4', '/WX', '/EHsc', '/std:c++17',
        "/Fobuild\tests\", "/Febuild\tests\$($suite.Name)_test.exe") + $sources + $suite.Libs
    $log = Join-Path $output ("{0}_build.log" -f $suite.Name)
    $command = 'call "%EXTDISPLAY_VCVARS%" >nul && cd /d "%PANE_TEST_ROOT%" && cl ' + ($arguments -join ' ')
    if ($suite.Libs.Count -gt 0) { $command += ' /link ' + ($suite.Libs -join ' ') }
    & cmd.exe /d /c $command 2>&1 | Set-Content -LiteralPath $log -Encoding UTF8
    if ($LASTEXITCODE -ne 0) {
        $results.Add("FAIL build $($suite.Name) (see $log)")
        continue
    }
    $runLog = Join-Path $output ("{0}_run.log" -f $suite.Name)
    $runArguments = @()
    if ($suite.ContainsKey('Arguments')) {
        # Absolute fixture paths keep the run independent of the current directory.
        $runArguments = $suite.Arguments | ForEach-Object {
            if ([System.IO.Path]::IsPathRooted($_)) { $_ } else { Join-Path $Project $_ }
        }
    }
    $output_lines = @()
    $runExit = 1
    try {
        if ($suite.Name -eq 'wire') {
            $fixture = Join-Path $Project 'protocol\wire-fixtures.tsv'
            $output_lines = & $exe $fixture 2>&1
        } else {
            $output_lines = & $exe 2>&1
        }
        $runExit = $LASTEXITCODE
    } catch {
        $output_lines = @($_.Exception.Message)
        $runExit = 1
    }
    $output_lines | Set-Content -LiteralPath $runLog -Encoding UTF8
    if ($runExit -ne 0) {
        $results.Add("FAIL run $($suite.Name) exit=$runExit (see $runLog)")
    } else {
        $last = (Get-Content -LiteralPath $runLog | Where-Object { $_ -match '\S' } | Select-Object -Last 1)
        $results.Add("PASS $($suite.Name): $last")
    }
}
$results | ForEach-Object { Write-Output $_ }

if ($results -match "^FAIL"){throw "One or more C++ tests failed"}
