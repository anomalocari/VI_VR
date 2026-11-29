@echo off
setlocal
cd /d "%~dp0"
where cargo >nul 2>nul || (echo Rust Cargo was not found. Install from https://rustup.rs/ & exit /b 1)
cargo run --release -p victory-vr -- screen --width 2.4 --distance 2.8 --aspect 1.7778
pause
