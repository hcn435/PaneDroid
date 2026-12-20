@echo off
setlocal
if not defined VCToolsInstallDir (
    for /f "usebackq delims=" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%V\VC\Auxiliary\Build\vcvars64.bat"
)
if not defined VCToolsInstallDir (
    echo Visual Studio x64 C++ toolchain was not found. 1>&2
    exit /b 1
)
pushd "%~dp0.." || exit /b 1
if not exist build\stream mkdir build\stream

cl /nologo /O2 /W4 /WX /EHsc /std:c++17 /MT /Fobuild\stream\ /Febuild\stream\extdisplay-server.exe ^
    server\src\extdisplay_server.cpp server\src\stream\format.cpp ^
    server\src\capture\dxgi_source.cpp server\src\capture\bgra_nv12.cpp ^
    server\src\encoder\avc.cpp server\src\encoder\hardware_encoder.cpp ^
    server\src\protocol\wire.cpp server\src\protocol\session.cpp server\src\session\desktop_state.cpp ^
    server\src\transport\discovery.cpp server\src\transport\pairing.cpp ^
    server\src\transport\plain_connection.cpp server\src\transport\plain_message_reader.cpp ^
    server\src\transport\server_session.cpp ^
    /link ws2_32.lib advapi32.lib mfplat.lib mfuuid.lib ole32.lib d3d11.lib dxgi.lib user32.lib || goto :failed
cl /nologo /O2 /W4 /WX /EHsc /std:c++17 /MT /Fobuild\stream\ /Febuild\stream\ExtDisplayPhase0Device.exe ^
    driver\device.cpp /link swdevice.lib user32.lib || goto :failed
cl /nologo /O2 /W4 /WX /EHsc /std:c++20 /MT /Fobuild\stream\ /Febuild\stream\capture_wgc.exe ^
    server\probes\capture_wgc.cpp /link d3d11.lib dxgi.lib windowsapp.lib user32.lib gdi32.lib || goto :failed

popd
exit /b 0

:failed
popd
exit /b 1
