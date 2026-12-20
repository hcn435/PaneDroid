@echo off
setlocal

REM ExtDisplay one-click launcher.
REM Asks for the transport, then starts the tray elevated with that choice.

set "TRAY=%~dp0ExtDisplayTray.exe"

if exist "%TRAY%" goto choose

echo.
echo  [ERROR] ExtDisplayTray.exe was not found next to this script.
echo  Expected: %TRAY%
echo.
pause
exit /b 1

:choose
cls
echo ============================================
echo   PaneDroid - choose the connection
echo ============================================
echo.
echo   1. USB      lowest latency, needs a USB cable
echo   2. LAN      same Wi-Fi or hotspot

echo.
choice /c 12 /n /t 15 /d 1 /m "Select 1 or 2 (default 1, USB): "
if "%errorlevel%"=="2" goto lan

:usb
echo.
echo  Starting in USB mode.
echo  Authorize USB debugging on your own PC.
echo.
start "" "%TRAY%" --mode usb
exit /b 0

:lan
echo.
echo  Starting in LAN mode.
echo.
start "" "%TRAY%" --mode lan
exit /b 0
