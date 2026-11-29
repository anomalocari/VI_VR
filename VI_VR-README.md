# VIctory VR — Complete Theater README

This guide covers the Windows OpenXR/D3D11 headset theater in this repository: what it does, how to install/build/run it, every VR-related command file, keyboard controls, audio routing, performance behavior, troubleshooting, and current limitations.

> **Current project state:** The previous Stage 13 build was reported working on the user's PC: SteamVR/OpenXR session active, 6DoF headset pose updating, VIctory game window detected, and the game image visible in the headset. Stage 14 adds theater controls and a more efficient capture copy path. Stage 14 still needs to be built and tested on the target Windows PC; a ZIP or source change is not proof of a successful Windows build.

## 1. What this project does

The VR theater is a companion application. It does not convert the game renderer into native VR and does not create stereoscopic game geometry.

- It starts an OpenXR session and uses a Direct3D 11 graphics binding.
- It finds a visible Windows game window by matching text in the window title.
- It captures the monitor containing that window using DXGI Desktop Duplication and crops to the window's client area.
- It displays the captured image on a rectangular virtual screen in front of the headset.
- The image is **monoscopic**: one source image is shown to both eyes. The headset itself still provides positional and rotational 6DoF tracking.
- The virtual screen is world-locked after it is placed. Moving your head does not make the screen follow your face; use the recenter hotkey when you want to place it again.
- Game audio is not captured or mixed by the theater. Windows routes the game's audio to the ALVR/SteamVR headset playback device.

### What it is not

- Not native stereoscopic rendering, not per-eye game rendering, and not full 6DoF game-world conversion.
- Not an audio streamer or virtual audio cable.
- Not true per-window capture through the Windows Graphics Capture API. The current implementation uses Desktop Duplication on the display and copies the selected window's client rectangle.
- Not guaranteed to capture a minimized, hidden, protected, or otherwise non-composited game window.

## 2. Requirements

- Windows 10/11, 64-bit.
- A working OpenXR runtime. In the tested setup this is SteamVR, with ALVR connecting the headset to SteamVR.
- ALVR server/client configured and the headset connected before launching the theater.
- SteamVR running and selected as the active OpenXR runtime.
- A Direct3D 11-capable GPU. The development/test PC uses an NVIDIA RTX 2080 Super (8 GB VRAM) and 32 GB RAM.
- Git for Windows.
- CMake 3.24 or newer.
- Visual Studio 2022 Build Tools (or Visual Studio) with the **Desktop development with C++** workload and Windows SDK.
- Internet access on the first build so vcpkg can be bootstrapped and the OpenXR loader dependency downloaded.

The build script bootstraps vcpkg under `%LOCALAPPDATA%\vcpkg` if it is not already installed.

## 3. Install or update Stage 14

1. Keep a backup of the working project folder. The installer also makes timestamped `.before-stage14-...bak` backups of files it replaces.
2. Extract the Stage 14 ZIP somewhere temporary. It should contain a folder named `vr_stage6`.
3. Open PowerShell and run:

```powershell
$package = "C:\path\to\extracted\vr_stage6"
$target  = "$env:USERPROFILE\Documents\vr_stage6"

powershell -ExecutionPolicy Bypass -File "$package\Install-VIctory-VR-Stage14.ps1" -TargetPath $target
```

Replace `C:\path\to\extracted\vr_stage6` with the actual extracted folder path. The target defaults to `Documents\vr_stage6` if `-TargetPath` is omitted.

The installer updates these files only:

- `native\openxr_d3d11\main.cpp`
- `Launch-VIctory-VR-Headset.cmd`
- `VR-THEATER-CONTROLS-AND-AUDIO.md`
- `Open-VIctory-VR-Audio-Settings.cmd`

It creates a backup beside each replaced file before copying the new one. It does not overwrite the rest of the project tree.

## 4. Build and launch

Start ALVR, connect the headset, and start SteamVR. Confirm SteamVR is the active OpenXR runtime. Start VIctory and leave its game window visible and unminimized.

Open PowerShell in the project directory:

```powershell
cd "$env:USERPROFILE\Documents\vr_stage6"
```

### Build

```powershell
.\Build-VIctory-VR-Headset.cmd
```

The build script:

1. Checks that Git and CMake are available.
2. Bootstraps vcpkg under `%LOCALAPPDATA%\vcpkg` if needed.
3. Installs the OpenXR loader dependency for the x64 Windows triplet.
4. Configures CMake from `native\openxr_d3d11` into `build-vr-headset`.
5. Builds the Release configuration.

Expected executable after a successful build:

```text
build-vr-headset\Release\victory-vr-headset.exe
```

### Launch (normal)

```powershell
.\Run-VIctory-VR-Headset.cmd
```

This wrapper calls `Launch-VIctory-VR-Headset.cmd`.

```powershell
.\Launch-VIctory-VR-Headset.cmd
```

The launcher checks for the executable, calls the build script if it is missing, then starts the headset app. The default window-title match is `VIctory-NVIDIA`.

### Launch with a different window-title match

The argument is a **substring of the window title**, not necessarily an executable filename. For this setup the game window title looked like `Americas | VIctory-NVIDIA ...`, so `VIctory-NVIDIA` is the correct match.

Temporarily override the target in the same PowerShell session:

```powershell
$env:VICTORY_VR_CAPTURE_PROCESS = "part of your game window title"
.\Run-VIctory-VR-Headset.cmd
```

Or launch the executable directly and pass the title substring:

```powershell
.\build-vr-headset\Release\victory-vr-headset.exe "VIctory-NVIDIA"
```

The direct executable command keeps the console attached to PowerShell, which is useful when collecting logs. The normal `.cmd` launcher uses `start`, so it opens a separate console window.

## 5. Keyboard controls

The theater registers global Windows hotkeys. They work even while the game window has focus. Hold **Ctrl + Alt** while pressing the key:

| Shortcut | Action | Change |
|---|---|---|
| `Ctrl + Alt + R` | Recenter the screen in front of the current headset direction | Repositions the screen at the current view direction |
| `Ctrl + Alt + Up` | Raise the screen | +10 cm |
| `Ctrl + Alt + Down` | Lower the screen | −10 cm |
| `Ctrl + Alt + Left` | Move the screen closer | −20 cm |
| `Ctrl + Alt + Right` | Move the screen farther away | +20 cm |
| `Ctrl + Alt + Page Up` | Make the screen wider | +20 cm |
| `Ctrl + Alt + Page Down` | Make the screen narrower | −20 cm |

The screen keeps a 16:9 aspect ratio. Width is clamped from 0.6 m to 5.0 m. Distance is clamped from 0.75 m to 8.0 m. The default screen is 2.4 m wide, 1.35 m high, and 2.5 m ahead. Height offset is adjusted in 10 cm steps. The program prints the updated dimensions and distance in its console.

If a shortcut does not work, look for a startup message such as `Could not register hotkey ...`. Another application may already own the same global hotkey. Try closing that application and restarting the theater.

## 6. Audio setup (ALVR / SteamVR)

The theater app is video-only. It does not capture, process, or replay game audio. This is intentional: sending the audio through a second capture/playback loop would add buffering and could cause echo or extra latency.

1. Start ALVR and connect the headset.
2. Start SteamVR.
3. In Windows, open **Settings → System → Sound → Output**.
4. Select the ALVR/SteamVR headset audio playback device. Its exact display name depends on the installed ALVR/SteamVR version and drivers.
5. Open Windows **Volume mixer** and make sure VIctory is routed to that output, or set the game to **Default** so it follows the Windows default output.
6. Play the game and confirm that sound is audible in the headset.

Quick way to open the classic Windows playback panel:

```powershell
Start-Process mmsys.cpl
```

Or double-click `Open-VIctory-VR-Audio-Settings.cmd`. In the Playback tab, choose the ALVR/SteamVR headset device and set it as the default playback device if appropriate.

If sound is missing, check both the Windows default output and the game's per-app output in Volume mixer. If you hear duplicate audio, disable other mirroring/virtual-audio routes and keep one intended headset route active. Audio latency and quality are controlled by Windows, ALVR, SteamVR, and the headset connection—not by the theater renderer.

## 7. Capture and performance notes

The capture mechanism uses DXGI Desktop Duplication on the display that contains the selected game window. It identifies the window, calculates its client-area rectangle on that display, acquires monitor frames, and copies the client rectangle into a D3D11 texture used by the theater renderer.

Stage 14's capture optimization copies the window client rectangle into the sampled texture instead of copying the full monitor and cropping later in the shader. This can reduce copy bandwidth and sampled texture size when the game window is smaller than the monitor. It does not guarantee a particular FPS or latency improvement; measure on the actual PC.

For best results:

- Keep the game window visible and unminimized.
- Keep the game on a display driven by the GPU used by the OpenXR D3D11 device.
- Avoid changing display topology/resolution while the theater is running; restart it if capture is lost.
- Use a stable ALVR/SteamVR connection and avoid unnecessary supersampling while validating capture performance.
- Close unnecessary GPU-heavy overlays/capture tools if you see stutter.

## 8. VR-related command files

Run these from the project root (`Documents\vr_stage6`) unless noted.

| File | Purpose |
|---|---|
| `Build-VIctory-VR-Headset.cmd` | Configures and builds the native C++ OpenXR/D3D11 headset theater (Release x64). |
| `Run-VIctory-VR-Headset.cmd` | Convenience wrapper; calls the launcher. |
| `Launch-VIctory-VR-Headset.cmd` | Starts the native theater executable, building it first if it is absent; passes the configured window-title substring. |
| `Open-VIctory-VR-Audio-Settings.cmd` | Opens the Windows classic playback-device panel (`mmsys.cpl`). |
| `List-VR-Capture-Windows.cmd` | Lists visible windows/processes and their titles to help choose the capture-title substring. It does not start capture. |
| `Run-VIctory-VR-Doctor.cmd` | Runs the Rust companion's `doctor` command against `victory-vr.toml`; separate from the native headset theater. Requires Rust/Cargo. |
| `Run-VIctory-VR-Probe.cmd` | Runs the already-built Rust companion's `probe` command; separate from the native headset theater. |
| `Run-VIctory-VR-Screen-Calculator.cmd` | Runs the Rust companion's screen-size calculator with sample dimensions; informational helper, not the live headset controls. Requires Rust/Cargo. |
| `Open-VIctory-VR-Theater.cmd` | Opens the PowerShell theater preview helper. This is not the native OpenXR headset executable. |

Other project scripts such as `Play-VIctory.cmd`, `PLAY_FRAMEGEN.cmd`, `Get-NVIDIA-DLSS.cmd`, and the Rust build scripts belong to the wider VIctory project, not the native VR theater's normal launch path. They are not required to build or run `victory-vr-headset.exe`.

## 9. Reading the console

Typical useful messages:

- `Target window title contains: VIctory-NVIDIA` — the requested title substring passed to the app.
- `Runtime rejected OpenXR API 1.1.65; retrying with OpenXR 1.0.0 compatibility.` — the runtime rejected the newer requested API version; the app retries using OpenXR 1.0.0 compatibility. This line alone is not fatal if startup continues.
- `Headset/runtime system: ...` — identifies the OpenXR system/runtime reported by the loader.
- `Selected OpenXR swapchain format: ...` — the selected D3D11 swapchain pixel format.
- `Headset session ACTIVE.` — the OpenXR session has entered its running state.
- `Theater screen anchored ...` — the virtual screen has been positioned using the current headset pose.
- `6DoF HMD-center approx m: ... quat ...` — periodically printed headset position and orientation values. These are diagnostic values, not game-world coordinates.
- `Capturing window title match: VIctory-NVIDIA` — a matching game window was found and a capture frame has been obtained.
- `Waiting for window title containing: ...` — no suitable visible window was found yet, or a usable captured frame is not currently available. Check the title, visibility, and display.
- `Could not register hotkey ...` — Windows could not reserve that global shortcut.

## 10. Troubleshooting

### It keeps showing the calibration pattern

1. Confirm the game is open, visible, and not minimized.
2. Run `List-VR-Capture-Windows.cmd` and find the exact visible game window title.
3. Set `VICTORY_VR_CAPTURE_PROCESS` to a distinctive part of that title (see the override example above).
4. Restart the theater.
5. If the console says `Capturing window title match` but the image is still not updating, capture acquisition/copying may be failing after window detection. Save the full console output; do not assume the title matcher is still the problem.

### OpenXR instance creation fails

- Start ALVR and connect the headset first.
- Start SteamVR and make sure it is selected as the active OpenXR runtime.
- Confirm the SteamVR OpenXR runtime manifest is installed and its path is valid.
- Restart SteamVR and the theater after changing the active runtime.

### Session starts but headset view is blank

- Confirm SteamVR reports the headset connected and tracking.
- Check that the theater console reaches `Headset session ACTIVE.`
- Close duplicate instances of the theater and relaunch.
- Record the console output from startup through the first capture messages.

### Capture works until moving the game/display

Desktop Duplication is associated with the display output. If you move the game to another monitor, change GPU/display routing, or change display topology, close and restart the theater.

### Build fails

- Check that Git, CMake 3.24+, Visual Studio C++ Build Tools, and a Windows SDK are installed.
- Open a fresh terminal after installing tools so PATH changes are loaded.
- Run `Build-VIctory-VR-Headset.cmd` and retain the first actual compiler/CMake error; later errors may be consequences.

### Audio is missing or duplicated

Follow Section 6. The theater does not create an audio stream of its own.

## 11. Backups and safe updating

Before manual changes, close the theater. Keep a separate copy of the whole working folder. The Stage 14 installer makes per-file timestamped backups before replacing the four Stage 14 files. To restore a file, close the theater and copy the corresponding `.before-stage14-<timestamp>.bak` file over the changed file.

Do not delete the only working Stage 13 backup until Stage 14 has been built and tested successfully on the target PC.

## 12. Current limitations and next steps

- Monoscopic flat-screen presentation only; the game itself is not stereo or room-scale VR.
- Keyboard hotkeys only; no VR controller menu or pointer yet.
- Screen placement/size changes are runtime adjustments; persistence across application restarts is not currently documented as implemented.
- Audio routing is delegated to Windows/ALVR/SteamVR; no in-app audio mixer.
- Capture is monitor-based Desktop Duplication with a window crop, not a dedicated per-window capture API.
- Stage 14 must be compiled and tested on Windows before its controls and performance changes can be considered verified.

Recommended validation order: build → launch → confirm game capture → test recenter → test each screen adjustment → confirm headset audio → compare smoothness/latency with the previous working build.
