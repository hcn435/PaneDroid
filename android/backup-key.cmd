@echo off
pwsh.exe -NoProfile -File "%~dp0backup-key.ps1" -Mode Backup
pause
