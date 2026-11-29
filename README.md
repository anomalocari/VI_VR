# VIctory VR — Stage 17 Performance Controls

A standalone OpenXR/D3D11 VR theater helper that displays a captured Windows game window in your headset. Stage 17 includes performance-oriented capture changes and theater/mouse-look controls. This is a **monoscopic theater**: the same game image is shown to both eyes; it is not native stereoscopic VR.

## Requirements
- Windows 10/11
- A working OpenXR runtime (for example, SteamVR configured as the active runtime)
- OpenXR-compatible headset connected
- Git for Windows
- CMake 3.24 or newer
- Visual Studio Build Tools with the C++ desktop workload / MSVC
- Internet connection for the first build (vcpkg downloads OpenXR dependencies)

## Build
1. Extract this folder somewhere convenient.
2. Run `Build-VIctory-VR-Headset.cmd`.
3. Wait for vcpkg/CMake to finish; first build may take a while.
4. Run `Launch-VIctory-VR-Headset.cmd`.

The build script bootstraps vcpkg under `%LOCALAPPDATA%\vcpkg` if it is not already installed and creates `build-vr-headset` locally.


## Capture target
The launch script defaults to a window title containing `VIctory-NVIDIA`. To capture a different window title substring, edit the `VICTORY_VR_CAPTURE_PROCESS` variable in the launch script, or launch the executable with a title substring argument from a command prompt.

The capture method uses Windows Desktop Duplication and crops to the target window's client area. Minimized windows, protected content, some exclusive-fullscreen modes, or unsupported monitor configurations may not capture correctly.


## Controls (Stage 17)
| Shortcut | Action |
|---|---|
| `Ctrl + Alt + R` | Recenter theater |
| `Ctrl + Alt + Up / Down` | Adjust screen height |
| `Ctrl + Alt + Left / Right` | Adjust screen distance |
| `Ctrl + Alt + Page Up / Page down` | Increase / decrease screen size |
| `F8` | Toggle headset mouse-look when the game window is focused |
| `Ctrl + Alt + H` | Recenter mouse-look |
| `Ctrl + Alt + [ / ]` | Decrease / increase mouse-look sensitivity |
| `Ctrl + Alt + I` | Toggle horizontal mouse-look inversion |

Some hotkeys may depend on the headset helper and game window focus. If a key does not respond, ensure the helper is running and the game window is focused where applicable.

## Notes
- Stage 17 is kept separate from later Stage 18/19/20 experiments.
- Performance changes are source-level changes and have not been independently benchmarked in this release bundle.
- The included source/build scripts have not been compiled or tested on every Windows setup. Please report build errors with the full console output.
- This project is a theater helper; it does not inject into or modify game files.

## Repository contents
- `native/openxr_d3d11/main.cpp` — helper source
- `native/openxr_d3d11/CMakeLists.txt` — native build config
- `native/openxr_d3d11/vcpkg.json` — OpenXR dependency manifest
- `Build-VIctory-VR-Headset.cmd` — build script
- `Launch-VIctory-VR-Headset.cmd` — launch script
- `.gitignore` — ignore build artifacts
- `LICENSE` — license included with the original project package
