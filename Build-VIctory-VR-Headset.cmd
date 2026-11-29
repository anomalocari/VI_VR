@echo off
setlocal
cd /d "%~dp0"
set "VCPKG_ROOT=%LOCALAPPDATA%\vcpkg"
where git >nul 2>nul || (echo Git is required. Install Git for Windows first.& pause& exit /b 1)
where cmake >nul 2>nul || (echo CMake 3.24+ is required. Install CMake first.& pause& exit /b 1)
if not exist "%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" (
  echo Bootstrapping vcpkg...
  git clone https://github.com/microsoft/vcpkg "%VCPKG_ROOT%" || exit /b 1
  call "%VCPKG_ROOT%\bootstrap-vcpkg.bat" -disableMetrics || exit /b 1
)
set "SRC=%~dp0native\openxr_d3d11"
set "BUILD=%~dp0build-vr-headset"
echo Installing OpenXR loader dependency (first run may take several minutes)...
"%VCPKG_ROOT%\vcpkg.exe" install --triplet x64-windows --x-manifest-root="%SRC%" || exit /b 1
cmake -S "%SRC%" -B "%BUILD%" -A x64 -DCMAKE_TOOLCHAIN_FILE="%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" || exit /b 1
cmake --build "%BUILD%" --config Release || exit /b 1
echo.
echo Build complete: "%BUILD%\Release\victory-vr-headset.exe"
echo Run Launch-VIctory-VR-Headset.cmd next.
pause
