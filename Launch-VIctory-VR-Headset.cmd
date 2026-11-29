@echo off
setlocal
cd /d "%~dp0"
set "EXE=%~dp0build-vr-headset\Release\victory-vr-headset.exe"
if not exist "%EXE%" (
  echo Headset app is not built yet. Starting build...
  call "%~dp0Build-VIctory-VR-Headset.cmd"
  if errorlevel 1 exit /b 1
)
if not exist "%EXE%" (echo Build did not produce the expected executable.& pause& exit /b 1)
if "%VICTORY_VR_CAPTURE_PROCESS%"=="" set "VICTORY_VR_CAPTURE_PROCESS=VIctory-NVIDIA"
echo Capturing process: %VICTORY_VR_CAPTURE_PROCESS%
start "VIctory VR Headset" "%EXE%" "%VICTORY_VR_CAPTURE_PROCESS%"

