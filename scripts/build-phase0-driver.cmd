@echo off
setlocal
set "PROJECT=%~dp0.."
set "OUT=%PROJECT%\build\phase0-driver"
set "TOOLS=%PROJECT%\build\toolchain"
set "SDK=%TOOLS%\microsoft.windows.sdk.cpp\c"
set "SDK_LIB=%TOOLS%\microsoft.windows.sdk.cpp.x64\c\Lib\10.0.28000.0\um\x64"
set "WDK=%TOOLS%\microsoft.windows.wdk.x64\c"
set "KIT_VERSION=10.0.28000.0"
set "UMDF_VERSION=2.25"
set "IDDCX_VERSION=1.4"

if not exist "%WDK%\Include\%KIT_VERSION%\um\iddcx\%IDDCX_VERSION%\IddCx.h" (
    echo Missing extracted x64 WDK under build\toolchain. 1>&2
    exit /b 1
)
if not defined VCToolsInstallDir (
    for /f "usebackq delims=" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%V\VC\Auxiliary\Build\vcvars64.bat"
)
if not defined VCToolsInstallDir (
    echo The Visual Studio x64 C++ toolchain was not found. 1>&2
    exit /b 1
)

py -3 "%PROJECT%\driver\prepare_driver.py" "%OUT%" || exit /b 1
pushd "%OUT%" || exit /b 1
"%SDK%\bin\%KIT_VERSION%\x64\tracewpp.exe" -cfgdir:"%SDK%\bin\%KIT_VERSION%\WppConfig\Rev1" -scan:Trace.h Driver.cpp || goto :failed
cl /nologo /EHsc /std:c++17 /O2 /MT /DAMD64 /D_AMD64_ /DUMDF_DRIVER /DUMDF_VERSION_MAJOR=2 /DUMDF_VERSION_MINOR=25 /DUMDF_USING_NTSTATUS /DUNICODE /D_UNICODE /DWIN32_NO_STATUS /DIDDCX_VERSION_MAJOR=1 /DIDDCX_VERSION_MINOR=4 /DIDDCX_MINIMUM_VERSION_REQUIRED=4 ^
    /I"%WDK%\Include\%KIT_VERSION%\um\iddcx\%IDDCX_VERSION%" /I"%WDK%\Include\wdf\umdf\%UMDF_VERSION%" ^
    /I"%WDK%\Include\%KIT_VERSION%\um" /I"%WDK%\Include\%KIT_VERSION%\shared" ^
    /I"%SDK%\Include\%KIT_VERSION%\um" /I"%SDK%\Include\%KIT_VERSION%\shared" /LD Driver.cpp /link ^
    /LIBPATH:"%SDK_LIB%" "%WDK%\Lib\wdf\umdf\x64\%UMDF_VERSION%\WdfDriverStubUm.lib" ^
    "%WDK%\Lib\%KIT_VERSION%\um\x64\iddcx\%IDDCX_VERSION%\iddcxstub.lib" OneCoreUAP.lib Avrt.lib ntdll.lib /OUT:ExtDisplayPhase0.dll || goto :failed
cl /nologo /EHsc /std:c++17 /O2 /MT "%PROJECT%\driver\device.cpp" /link swdevice.lib user32.lib /OUT:ExtDisplayPhase0Device.exe || goto :failed
if not exist package mkdir package
copy /y ExtDisplayPhase0.inf package\ExtDisplayPhase0.inf >nul || goto :failed
copy /y ExtDisplayPhase0.dll package\ExtDisplayPhase0.dll >nul || goto :failed
"%WDK%\bin\%KIT_VERSION%\x86\Inf2Cat.exe" /driver:package /os:10_NI_X64 || goto :failed
popd
exit /b 0

:failed
popd
exit /b 1
