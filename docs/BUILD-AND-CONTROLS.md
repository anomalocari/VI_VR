# Build, controls, and audio reference

The repository root `README.md` is the primary installation guide. This document is a shorter reference for day-to-day operation.

## Build and launch

From the repository root:

```powershell
.\Build-VIctory-VR-Headset.cmd
.\Run-VIctory-VR-Headset.cmd
```

Start SteamVR (and connect the ALVR headset, if used) before launching the theater. Start the game and leave its window visible.

## Capture title

The default title substring is `VIctory-NVIDIA`. Override it in PowerShell:

```powershell
$env:VICTORY_VR_CAPTURE_PROCESS = "your window title substring"
.\Run-VIctory-VR-Headset.cmd
```

## Global hotkeys

All shortcuts use Ctrl + Alt:

- `R`: recenter screen
- `Up` / `Down`: raise / lower by 10 cm
- `Left` / `Right`: closer / farther by 20 cm
- `Page Up` / `Page Down`: wider / narrower by 20 cm

## Audio

The application does not capture audio. Use Windows Sound settings or Volume Mixer to route the game's output to the SteamVR/ALVR headset playback device. `Open-VIctory-VR-Audio-Settings.cmd` opens the classic playback panel.
