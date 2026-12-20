param(
    [string]$Project = (Split-Path -Parent $PSScriptRoot),
    [string]$GradleModuleCache = $(if($env:GRADLE_USER_HOME){Join-Path $env:GRADLE_USER_HOME 'caches\modules-2\files-2.1'}else{Join-Path $env:USERPROFILE '.gradle\caches\modules-2\files-2.1'}),
    [string]$OpenSsl = (Join-Path $env:ProgramFiles 'Git\mingw64\bin\openssl.exe')
)
$ErrorActionPreference = 'Stop'
$sourceFixture = Join-Path $Project 'protocol\wire-fixtures.tsv'
$cppOutput = Join-Path $project 'build\wire-cpp'
$kotlinOutput = Join-Path $project 'build\wire-kotlin'
New-Item -ItemType Directory -Force -Path $cppOutput,$kotlinOutput | Out-Null

function Find-Jar([string]$Component, [string]$Version) {
    $name = ($Component -split '\\')[-1] + '-' + $Version + '.jar'
    $jar = Get-ChildItem -LiteralPath (Join-Path $GradleModuleCache "$Component\$Version") -Recurse -File -Filter $name | Select-Object -First 1
    if (!$jar) { throw "Missing Kotlin test dependency: $name" }
    return $jar.FullName
}

$deps = @(
    (Find-Jar 'org.jetbrains.kotlin\kotlin-compiler-embeddable' '2.2.10'),
    (Find-Jar 'org.jetbrains.kotlin\kotlin-stdlib' '2.2.10'),
    (Find-Jar 'org.jetbrains.kotlin\kotlin-script-runtime' '2.2.10'),
    (Find-Jar 'org.jetbrains.kotlin\kotlin-daemon-embeddable' '2.2.10'),
    (Find-Jar 'org.jetbrains.kotlinx\kotlinx-coroutines-core-jvm' '1.8.0'),
    (Find-Jar 'org.jetbrains\annotations' '13.0')
)
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if ($LASTEXITCODE -ne 0 -or !$vs) { throw 'Visual Studio x64 C++ compiler not found' }
$env:EXTDISPLAY_TEST_VCVARS = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'

Push-Location $project
try {
    & cmd.exe /d /c 'call "%EXTDISPLAY_TEST_VCVARS%" >nul && cl /nologo /W4 /WX /EHsc /std:c++17 /Fobuild\wire-cpp\ /Febuild\wire-cpp\wire_test.exe server\src\protocol\wire.cpp server\src\protocol\session.cpp server\src\transport\pairing.cpp server\src\transport\server_session.cpp server\src\protocol\wire_test.cpp && build\wire-cpp\wire_test.exe protocol\wire-fixtures.tsv'
    if ($LASTEXITCODE -ne 0) { throw "C++ protocol tests failed: $LASTEXITCODE" }
    & cmd.exe /d /c 'call "%EXTDISPLAY_TEST_VCVARS%" >nul && cl /nologo /W4 /WX /EHsc /std:c++17 /Fobuild\wire-cpp\ /Febuild\wire-cpp\pairing_test.exe server\src\transport\pairing.cpp server\src\transport\pairing_test.cpp && build\wire-cpp\pairing_test.exe'
    if ($LASTEXITCODE -ne 0) { throw "C++ pairing tests failed: $LASTEXITCODE" }
    & cmd.exe /d /c 'call "%EXTDISPLAY_TEST_VCVARS%" >nul && cl /nologo /W4 /WX /EHsc /std:c++17 /Fobuild\wire-cpp\ /Febuild\wire-cpp\session_timing_test.exe server\src\transport\session_timing_test.cpp && build\wire-cpp\session_timing_test.exe'
    if ($LASTEXITCODE -ne 0) { throw "C++ session timing tests failed: $LASTEXITCODE" }
    & java -cp ($deps -join ';') org.jetbrains.kotlin.cli.jvm.K2JVMCompiler -no-stdlib -no-reflect -Werror -classpath $deps[1] -d $kotlinOutput 'android\app\src\main\java\local\extdisplay\protocol\Wire.kt' 'android\app\src\main\java\local\extdisplay\protocol\Session.kt' 'android\app\src\main\java\local\extdisplay\transport\PinnedTls.kt' 'android\app\src\main\java\local\extdisplay\transport\ReceiverSession.kt' 'android\app\src\main\java\local\extdisplay\transport\ReconnectBackoff.kt' 'protocol\WireFixtureTest.kt' 'protocol\TlsFixtureTest.kt'
    if ($LASTEXITCODE -ne 0) { throw "Kotlin test compilation failed: $LASTEXITCODE" }
    & java -cp "$kotlinOutput;$($deps[1])" local.extdisplay.protocol.WireFixtureTestKt $sourceFixture
    if ($LASTEXITCODE -ne 0) { throw "Kotlin protocol tests failed: $LASTEXITCODE" }
    & py -3 'protocol\test_tls_fixture.py' (Get-Command java -CommandType Application).Source "$kotlinOutput;$($deps[1])" $OpenSsl
    if ($LASTEXITCODE -ne 0) { throw "TLS fixture failed: $LASTEXITCODE" }
} finally {
    Pop-Location
}
