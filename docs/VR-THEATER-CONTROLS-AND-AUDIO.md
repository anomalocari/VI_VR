# VIctory VR Theater — controls, audio and performance

## Keyboard controls

These are global Windows hotkeys and work while the game has focus. Hold **Ctrl + Alt**:

| Shortcut | Action |
|---|---|
| `Ctrl + Alt + R` | Recenter the screen in front of the current headset direction |
| `Ctrl + Alt + Up` | Raise the screen by 10 cm |
| `Ctrl + Alt + Down` | Lower the screen by 10 cm |
| `Ctrl + Alt + Left` | Move the screen 20 cm closer |
| `Ctrl + Alt + Right` | Move the screen 20 cm farther away |
| `Ctrl + Alt + Page Up` | Increase screen width by 20 cm |
| `Ctrl + Alt + Page Down` | Decrease screen width by 20 cm |

The screen keeps a 16:9 aspect ratio. Distance is clamped between 0.75 m and 8 m; width is clamped between 0.6 m and 5 m. Height and distance/size adjustments re-anchor the screen using the current HMD pose. The screen remains world-locked between adjustments.

## Game audio through ALVR / SteamVR

The theater app handles video only. OpenXR composition layers do not provide a cross-runtime game-audio stream, so game audio should be sent through Windows' normal playback path to the headset:

1. Start ALVR and connect the headset, then start SteamVR.
2. In Windows **Settings → System → Sound → Output**, select the ALVR/SteamVR headset audio playback device (the exact label depends on the installed ALVR/SteamVR driver).
3. In **Volume mixer**, make sure the game is using that output device, or set it to **Default** so it follows the Windows output selection.
4. Start the game and confirm audio is audible in the headset before launching the theater.
5. If audio is duplicated, disable other mirroring/virtual audio routes and leave only the ALVR/SteamVR output active.

The theater does not capture and replay audio itself; this avoids adding another buffering stage and prevents an echo/delay path. Audio quality and latency are controlled by the Windows, ALVR and SteamVR audio route.

To open the Windows sound panel quickly, press `Win + R`, enter `mmsys.cpl`, and press Enter. Select the headset streaming playback device under **Playback**.

## Capture performance change

The capture path still uses Desktop Duplication on the monitor containing the selected game window, but now copies only the window's client rectangle into the sampled D3D11 texture. Previously it copied the full monitor and cropped in the shader. This reduces GPU copy bandwidth and the size of the sampled texture, especially when the monitor resolution is much larger than the game window.

The game image remains monoscopic: one captured texture is rendered once to a single OpenXR quad composition layer visible to both eyes. This is a theater screen, not stereoscopic game rendering or full 6DoF world geometry.
