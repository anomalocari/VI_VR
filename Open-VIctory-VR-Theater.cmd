@echo off
setlocal
cd /d "%~dp0"
where powershell.exe >nul 2>nul || (echo Windows PowerShell was not found.& exit /b 1)
powershell.exe -NoProfile -ExecutionPolicy Bypass -STA -File "%~dp0scripts\vr\Theater-Preview.ps1"
