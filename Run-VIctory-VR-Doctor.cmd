@echo off
setlocal
cd /d "%~dp0"
where cargo >nul 2>nul || (echo Rust Cargo was not found. Install from https://rustup.rs/ & exit /b 1)
cargo run --release -p victory-vr -- doctor --path victory-vr.toml
pause
