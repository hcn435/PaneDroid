@echo off
setlocal
set "PROJECT=%~dp0.."
if not defined VCToolsInstallDir (
    for /f "usebackq delims=" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%V\VC\Auxiliary\Build\vcvars64.bat"
)
if not defined VCToolsInstallDir (
    echo Visual Studio x64 C++ toolchain was not found. 1>&2
    exit /b 1
)
pushd "%PROJECT%" || exit /b 1
if not exist build\live-encoder mkdir build\live-encoder
cl /nologo /O2 /W4 /WX /EHsc /std:c++17 /Fobuild\live-encoder\ /Febuild\live-encoder\avc_test.exe server\src\encoder\avc.cpp server\src\encoder\avc_test.cpp || goto :failed
build\live-encoder\avc_test.exe || goto :failed
cl /nologo /O2 /W4 /WX /EHsc /std:c++17 /Fobuild\live-encoder\ /Febuild\live-encoder\bgra_nv12_test.exe server\src\capture\bgra_nv12.cpp server\src\capture\bgra_nv12_test.cpp || goto :failed
build\live-encoder\bgra_nv12_test.exe || goto :failed
cl /nologo /O2 /W4 /WX /EHsc /std:c++17 /Fobuild\live-encoder\ /Febuild\live-encoder\hardware_encoder_test.exe server\src\encoder\avc.cpp server\src\encoder\hardware_encoder.cpp server\src\encoder\hardware_encoder_test.cpp /link mfplat.lib mfuuid.lib ole32.lib || goto :failed
build\live-encoder\hardware_encoder_test.exe || goto :failed
cl /nologo /O2 /W4 /WX /EHsc /std:c++17 /Fobuild\live-encoder\ /Febuild\live-encoder\probe_live_mft.exe server\src\encoder\avc.cpp server\src\encoder\hardware_encoder.cpp server\src\encoder\probe_live_mft.cpp server\src\capture\dxgi_source.cpp server\src\capture\bgra_nv12.cpp /link mfplat.lib mfuuid.lib ole32.lib d3d11.lib dxgi.lib user32.lib || goto :failed
build\live-encoder\probe_live_mft.exe build\live-encoder\phase1-live.h264 || goto :failed
popd
exit /b 0

:failed
popd
exit /b 1
