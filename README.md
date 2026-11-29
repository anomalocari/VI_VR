# VIctory VR Theater
only has theater mode for now but i hope to impliment more vr features over time/

A Windows OpenXR + Direct3D 11 companion that captures the visible **VIctory-NVIDIA** game window and displays it on a virtual screen inside a VR headset.

The theater uses **one monoscopic game image for both eyes**. The headset supplies 6DoF position and orientation tracking, while the game continues to render normally on the desktop.

> **Experimental status:** The earlier Stage 13 version was tested on the developer's PC: an OpenXR session started, headset pose tracking updated, and the actual VIctory game window appeared in the headset. Stage 14 adds global screen controls and a more direct capture-copy path. Those Stage 14 changes still require a fresh Windows build and headset test before being described as fully verified.

## What it does

- Creates an OpenXR session and renders through Direct3D 11.
- Finds a visible game window by matching a substring in its title.
- Uses DXGI Desktop Duplication on the display containing that window.
- Copies the window's client-area image to a texture and displays it on a virtual 16:9 screen.
- Uses the headset's 6DoF pose to place the screen in the VR space.
- Provides global keyboard shortcuts for recentering and adjusting screen size, height, and distance.
- Leaves game audio to Windows/SteamVR/ALVR routing rather than capturing and replaying it through a second audio path.

## What it does not do

- It does **not** convert the game into native stereoscopic VR.
- It does **not** render separate game images for the left and right eyes; both eyes receive the same source image.
- It does **not** convert the game world into a fully 6DoF VR environment or add motion-controller interaction.
- It does **not** capture game audio itself.
- It does **not** use the Windows Graphics Capture per-window API. The current implementation uses monitor-level Desktop Duplication and copies the target window's client rectangle.

## Requirements

- Windows 10 or Windows 11, 64-bit.
- A compatible OpenXR runtime. The tested setup used SteamVR with an ALVR-connected headset.
- SteamVR installed and selected as the active OpenXR runtime.
- A VR headset connected and recognized by the runtime before launching the theater.
- Git for Windows.
- CMake 3.24 or newer.
- Visual Studio 2022 or Build Tools with **Desktop development with C++** and a Windows SDK.
- Internet access for the first build so the build script can bootstrap vcpkg and download the OpenXR loader dependency.

## Build

1. Install the requirements above.
2. Start ALVR (if used), connect the headset, and start SteamVR.
3. Confirm SteamVR is the active OpenXR runtime.
4. Open a terminal in the repository folder.
5. Run:

```powershell
.\Build-VIctory-VR-Headset.cmd
```

The script bootstraps vcpkg under `%LOCALAPPDATA%\vcpkg` if needed, installs the `openxr-loader` x64 dependency, configures CMake, and builds the Release executable.

Expected executable:

```text
build-vr-headset\Release\victory-vr-headset.exe
```

## Run

Start VIctory-NVIDIA and leave its game window visible and unminimized. Then run:

```powershell
.\Run-VIctory-VR-Headset.cmd
```

The launcher defaults to the window-title substring `VIctory-NVIDIA`. It starts the build first if the executable is missing.

### Choose a different capture window

The capture argument is a **substring of the visible window title**, not necessarily a process executable name. To override it for the current PowerShell session:

```powershell
$env:VICTORY_VR_CAPTURE_PROCESS = "part of your game window title"
.\Run-VIctory-VR-Headset.cmd
```

To see visible window titles and process names, run:

```powershell
.\List-VR-Capture-Windows.cmd
```

## Controls

Hold **Ctrl + Alt** while pressing the key:

| Shortcut | Action |
|---|---|
| `Ctrl + Alt + R` | Recenter/place the screen in front of the current headset direction |
| `Ctrl + Alt + Up` | Raise the screen by 10 cm |
| `Ctrl + Alt + Down` | Lower the screen by 10 cm |
| `Ctrl + Alt + Left` | Move the screen closer by 20 cm |
| `Ctrl + Alt + Right` | Move the screen farther away by 20 cm |
| `Ctrl + Alt + Page Up` | Increase screen width by 20 cm |
| `Ctrl + Alt + Page Down` | Decrease screen width by 20 cm |

Defaults: 2.4 m wide, 1.35 m high, 2.5 m ahead, 16:9 aspect ratio. Width is limited to 0.6–5.0 m and distance to 0.75–8.0 m. Height changes in 10 cm steps. The app prints hotkey registration errors and updated screen dimensions in its console.

## Audio

The theater is video-only. Route VIctory's audio through Windows to the playback device used by SteamVR/ALVR. Use Windows **Settings → System → Sound** or the Volume Mixer to select the headset output. `Open-VIctory-VR-Audio-Settings.cmd` opens the classic playback-device panel.

Keep one intended audio route active to avoid duplicate playback, echo, or extra latency.

## Repository files

```text
VIctory-VR-Theater/
├── native/
│   └── openxr_d3d11/
│       ├── main.cpp
│       ├── CMakeLists.txt
│       └── vcpkg.json
├── scripts/
│   └── vr/
│       └── List-GameWindows.ps1
├── docs/
│   └── VR-THEATER-CONTROLS-AND-AUDIO.md
├── Build-VIctory-VR-Headset.cmd
├── Launch-VIctory-VR-Headset.cmd
├── Run-VIctory-VR-Headset.cmd
├── List-VR-Capture-Windows.cmd
├── Open-VIctory-VR-Audio-Settings.cmd
├── .gitignore
├── LICENSE
└── README.md
```

This is a focused source repository for the native headset theater. The wider VIctory Rust workspace, game launcher scripts, frame-generation downloaders, unrelated research notes, generated build output, game data, and old stage ZIPs are intentionally not included because they are not required to build or run this native theater executable.

## Troubleshooting

### OpenXR instance/session fails

- Start SteamVR and confirm the headset is connected.
- Set SteamVR as the active OpenXR runtime.
- Restart SteamVR and launch the theater again.
- Read the console output for the exact OpenXR error.

### No game window is found

- Start the game before launching the theater.
- Keep the game window visible and unminimized.
- Run `List-VR-Capture-Windows.cmd` and identify the actual title.
- Set `VICTORY_VR_CAPTURE_PROCESS` to a distinctive part of that title.

### Theater appears but the game image is missing

- Confirm the target title matches.
- Keep the window on a display supported by the D3D11 device.
- Avoid minimizing the game or changing display topology while running.
- Check the console for capture status/errors.

### Hotkey does not work

Check the console for a `Could not register hotkey` message. Another application may already have reserved the global shortcut. Close that application and restart the theater.

### Build fails

Confirm Git, CMake 3.24+, Visual Studio C++ Build Tools, and the Windows SDK are installed. Review the first CMake/compiler error rather than only the final build failure line.

## Project status

| Component | Status |
|---|---|
| OpenXR session and D3D11 headset rendering | Tested in earlier stage |
| Headset pose tracking | Tested in earlier stage |
| Monoscopic virtual screen | Tested in earlier stage |
| Actual VIctory window capture | Tested in earlier stage |
| Stage 14 recenter/adjustment hotkeys | Added; requires Stage 14 retest |
| Stage 14 capture-copy optimization | Added; requires benchmarking |
| Stereoscopic game rendering | Not implemented |
| Full 6DoF game-world conversion | Not implemented |

## Credits and license

This project is derived from work in the [VIctory-NVIDIA project](https://github.com/trustno1-coder/VIctory-NVIDIA). The included `LICENSE` is GPL-3.0; retain the license and applicable copyright/attribution notices when redistributing. Review upstream notices and third-party dependency licenses before publishing a release.

This project is an independent community effort and is not affiliated with or endorsed by the game publisher, NVIDIA, Valve, or ALVR.

## Reporting issues

Include your Windows version, GPU/driver, headset, OpenXR runtime, the command you ran, and the complete relevant console output. Do not upload game files, game dumps, credentials, or proprietary runtime files.
