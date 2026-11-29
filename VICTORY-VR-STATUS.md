# VIctory-NVIDIA VR companion — development status

This remains a separate companion application. The original VIctory renderer and executable are not modified by the VR app. The game source is captured once; there is no second game render or stereoscopic game pipeline.

## Implemented in this source branch

- Interactive Windows desktop theater-preview UI (`Open-VIctory-VR-Theater.cmd`) with adjustable screen width, viewing distance, aspect ratio, window-title listing, and preview-settings export. This is a real desktop window, not an OpenXR headset compositor.

- Standalone `victory-vr` workspace application and OpenXR loader dependency.
- OpenXR loader, extension, and HMD system probe (`probe`).
- Preflight report covering configuration, mono invariant, requested 6DoF, capture target, and OpenXR/HMD availability (`doctor`).
- Safe config creation (`init`; refuses overwrite unless `--force`).
- Config parsing and validation (`config`).
- Theater screen geometry calculator (physical width/height, distance, horizontal/vertical viewing angles) (`screen`).
- 6DoF relative-pose math with origin-frame translation, Euler delta wrapping, and unit tests (`pose-check`, `cargo test -p victory-vr`).
- Windows visible-window enumeration helper for choosing a future capture target.
- Windows build, doctor, screen-calculator, and window-list convenience scripts.

## Not implemented — important

- D3D11/D3D12 graphics-bound OpenXR session.
- OpenXR session event loop and live `xrLocateSpace` pose polling.
- OpenXR swapchain / quad-layer theater compositor.
- Windows Graphics Capture frame acquisition and GPU texture sharing.
- The desktop preview does not yet display live game pixels; its window list is informational only.
- Recenter controls, runtime input bindings, and a packaged installer.

The new doctor command is a preflight tool, not a claim that a headset session is running. Window enumeration only lists candidate windows; it does not capture them. The screen calculator plans geometry; it does not render the screen yet.

## Build and checks on Windows

1. Install stable Rust using https://rustup.rs/ and reopen the terminal.
2. Run `Build-VIctory-VR.cmd`.
3. Run `cargo test -p victory-vr`.
4. Enable SteamVR (or another OpenXR runtime), then run `Run-VIctory-VR-Doctor.cmd`.
5. Run `List-VR-Capture-Windows.cmd` to inspect candidate game windows.

Useful direct commands:

```powershell
cargo test -p victory-vr
cargo run --release -p victory-vr -- init --path victory-vr.toml
cargo run --release -p victory-vr -- config --path victory-vr.toml
cargo run --release -p victory-vr -- doctor --path victory-vr.toml
cargo run --release -p victory-vr -- screen --width 2.4 --distance 2.8 --aspect 1.7778
cargo run --release -p victory-vr -- pose-check
cargo run --release -p victory-vr -- probe
```

Cargo must resolve the new OpenXR dependency on first build, so the build script intentionally does not use `--locked`.
