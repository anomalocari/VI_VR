VIctory VR Theater

An experimental OpenXR and Direct3D 11 VR theater for VIctory-NVIDIA.

VIctory VR Theater captures the VIctory game window and displays it on a virtual screen inside a VR headset. It uses a single monoscopic image for both eyes while using the headset's 6DoF tracking to position and orient the virtual theater.

Project status: Experimental. The OpenXR headset bring-up, headset tracking, virtual screen, and actual VIctory window capture have been tested successfully. Stage 14 adds theater controls and capture optimizations, which still need additional build and headset testing.

Features

OpenXR headset integration

Direct3D 11 rendering

Monoscopic theater display: one game image shared by both eyes

6DoF headset position and orientation tracking

VIctory game-window capture

Virtual screen positioning and size adjustments

Recenter controls

Configurable capture-window title matching

Windows-based audio routing through SteamVR/ALVR

Capture optimizations intended to reduce unnecessary GPU copying

What this project is — and isn't

This project displays the existing game image on a virtual screen in VR.

It is not a native stereoscopic VR conversion. It does not create separate left- and right-eye game views, convert the game world into 3D, or provide motion-controlled interaction with the game world.

Head movement changes the viewer's position and orientation relative to the virtual theater screen. The game itself continues to render normally.

Requirements

Windows 10 or Windows 11, 64-bit

A compatible OpenXR runtime

SteamVR

ALVR when using an ALVR headset connection

A VR headset connected and recognized by the OpenXR runtime

Git

CMake 3.24 or newer

Visual Studio C++ Build Tools with Desktop development with C++

Windows SDK

Internet connection for the initial dependency setup

A working VIctory-NVIDIA installation

The original development system uses an NVIDIA RTX 2080 Super with 8 GB of VRAM and 32 GB of system RAM. Other hardware may work, but has not necessarily been tested.

Installation

1. Prepare your VR runtime

Install and configure SteamVR.

If using ALVR, connect your headset to ALVR.

Start SteamVR.

Set SteamVR as the active OpenXR runtime.

Confirm that SteamVR recognizes your headset.

The headset must be connected to the runtime when launching the theater application.
