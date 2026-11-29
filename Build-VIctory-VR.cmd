@echo off
setlocal
cd /d "%~dp0"
where cargo >nul 2>nul
if errorlevel 1 (
  echo Rust Cargo was not found.
  echo Install the stable Rust toolchain from https://rustup.rs/ and reopen this window.
  exit /b 1
)
echo Building the VIctory VR companion in release mode...
cargo build --release -p victory-vr
if errorlevel 1 (
  echo.
  echo Build failed. Copy the complete error output when asking for help.
  exit /b 1
)
echo.
echo Build succeeded: target\release\victory-vr.exe
exit /b 0
