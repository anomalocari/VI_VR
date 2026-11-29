@echo off
setlocal
cd /d "%~dp0"
if not exist "target\release\victory-vr.exe" (
  echo VR companion is not built yet. Run Build-VIctory-VR.cmd first.
  exit /b 1
)
target\release\victory-vr.exe probe
pause
