# MX vs. ATV Unleashed - XBE Recomp

An unofficial native PC port of the original Xbox version of MX vs. ATV Unleashed, with extended graphics options and other enhancements.

This port was created using the [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) tool.

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

> [!NOTE]
> This project does not include any game assets. You must provide the files from your own legally acquired copy of the game to install or build.

## Status

In development. Made from the USA release; the port is built for its `default.xbe` (SHA-256 `7b1e79063d92a208864c2c421a749da1b20f8ce45aded11c253ba805e98fc5de`).

Checked with scripted input, on one PC:
- Boot, intro videos, title screen, menus and loading screens
- Supercross races on Savannah with an MX bike and with an ATV, up to about a minute each: AI riders, crashes and respawning, HUD, pause menu
- DirectX 12, DirectX 11 and Vulkan
- The Recomp entry in the Options and pause menus; changing widescreen, resolution, render resolution and display mode there while the game runs; races at 16:9 and 21:9
- Quit Game in the pause menu of a Supercross race and in the Recomp settings
- The Cheats page: each cheat switched on and off again, and a race with all of them on

Not checked yet:
- Finishing a race, saving and loading a profile, championships, and the other events, tracks and vehicles
- Sound by ear, real controllers (in the settings too), split screen and System Link
- Playing in Fullscreen, and long sessions

The Linux version is newer and less tested, see [Linux](#linux).

Known limits:
- In widescreen the menus and the race display are stretched to the width; the 3D view is not.
- The game runs at 30 frames per second, as it asks the console for.
- Xbox Live is not available: the menus show "Sign-in failed".
- Some of the console's audio effects are not reproduced.

## Installation

- Put your game files in the `assets` folder. This can be an ISO, or the extracted data files.
- Run `MXvsATV.exe`. The first start compiles the game's code for your PC, this only happens once.
- Recomp settings are under **Recomp** in the game's Options menu and in the pause menu during a race. F10 opens them anywhere. B or Escape closes them; changes to the monitor, display mode and resolution wait for Apply (A or Enter).
- Cheats are under **Cheats** in the game's Options menu, in place of the screen for typing codes. See [Cheats](#cheats).
- To close the game, choose **Quit Game** in the pause menu, or at the bottom of the Recomp settings, which also open from the main menu's Options. It asks for a second press within four seconds. Pause menus with a single column (championships, System Link) only have the one in the Recomp settings.

### Options for launchers

- `MXvsATV.exe --game "D:\Games\MX vs. ATV Unleashed.iso"` plays a copy where it is, a disc image or a folder with `default.xbe`, instead of the one in `assets`.
- `--prepare`, with `--game`, only compiles the game's code: no window, progress on standard output, exit code 0 when it is ready.
- With `RECOMPLAUNCHER_DATA` set to a folder, settings, saves, logs, caches, textures and the compiled code go there instead of beside the exe. [RecompLauncher](https://recomplauncher.com) sets it, and reads `recomplauncher.json`.

## Linux

The Linux version is a native program for 64-bit x86. It draws with Vulkan 1.3 and uses SDL for the window, sound and controllers.

- Put your game files in the `assets` folder, as on Windows, and run `./MXvsATV`. `--game`, `--prepare` and `RECOMPLAUNCHER_DATA` work the same.
- The first start compiles the game's code with your system's compiler, so `clang` and a linker (`lld`, or `ld` from binutils) must be installed. No other development packages are needed. On Ubuntu: `sudo apt install clang lld`.
- It needs glibc 2.34 or newer (Ubuntu 22.04, Debian 12, Fedora 35).

What differs from Windows:
- The renderer is always Vulkan.
- HDR output is not available: the picture goes out as SDR.
- There is no boot splash, and a crash is written to the log instead of a dump file.
- Monitors are listed by name.

Checked on Ubuntu 26.04 under WSL2, in a virtual X11 display with Mesa's software Vulkan driver (llvmpipe), by scripted runs: the first-start build from a disc image and from a folder, the intro videos, the menus, the start of a Supercross race, sound as recorded to a file, the Recomp settings with keyboard and mouse, windowed and borderless, pausing while minimized, texture dumping and replacement, and Quit Game. The first-start build was also run on Ubuntu 22.04 with clang 15.

Not checked: real graphics cards, a real desktop session (X11 or Wayland), sound on real speakers, controllers and rumble, the Steam Deck, and starting it from RecompLauncher.

## Features

### Display
- **Monitor** - Picks the monitor the game shows on, for Fullscreen and Borderless (and where Windowed opens). Lists every connected monitor by its Windows number and desktop resolution.
- **Display Mode** - Switch between Fullscreen, Borderless and Windowed; Borderless is the default. Outside Windowed the mouse cursor is hidden, except while the Recomp settings are open.
- **Resolution** - Defaults to your desktop resolution, replacing the original 640x480 resolution.
- **Widescreen** - Fit To Screen follows the shape of the window or screen, On is 16:9 and Off the original 4:3. A wider picture shows more of the track to the sides.
- **Render Resolution** - Renders the game at 20% to 200% of the output resolution, allowing supersampling or downscaling independent of the window size.
- **V-Sync** - Reduces screen tearing.
- **HDR Output** - HDR10 output on a display with Windows HDR turned on, detected automatically. Dimmed while HDR is off in Windows.
- **Paper White** - How bright the game's ordinary picture and the settings panel are in HDR, 80 to 500 nits. Automatic, the leftmost position, uses Windows' SDR content brightness.
- **Peak Brightness** - How bright the highlights get in HDR, 400 to 4000 nits. Automatic uses the peak the display reports.
- **Max Frame Rate** - Caps the frame rate to your monitor's refresh rate or a custom value, or removes the cap entirely.
- **Colour Blind Mode** - Adjusts the colours for Protanopia, Deuteranopia or Tritanopia.

### Graphics
- **Renderer** - Choose between DirectX 12, DirectX 11 and Vulkan.
- **Multisample Antialiasing (MSAA)** - Enables 2x, 4x or 8x MSAA to smooth jagged edges while preserving a sharp image.
- **Anisotropic Filtering** - Off, 2x, 4x, 8x or 16x. Keeps the ground and other surfaces seen at a slant sharp into the distance.

### Textures
- **Texture Replacement** - Replaces the game's textures with the .dds or .png images in the textures\replacement folder beside the exe.
- **Texture Dumping** - Saves every texture the game uses into the textures\dumps folder beside the exe.
- **Dump Format** - Choose between PNG or DDS, which keeps the original compression and mipmaps.

### Cheats
The game's sixteen cheats as switches, all off by default: everything, machines, bike classes, tracks, riders, gear, challenges, Pro Physics and store points. They take effect at once and stay as set for the next start.

Switching a cheat off locks again what it opened; what you have won or bought stays. Saved games only hold your own progress, never what a cheat opened. Pro Physics becomes a choice under Physics Type before a race. Store points are added while the switch is on, and any left are taken back when it goes off.

### Controller
Supports Xbox, PlayStation and Switch controllers, with hot plugging and rumble.

In the Recomp settings, the D-pad or left stick moves and changes values, A picks the next value or applies a waiting display change, and B closes.

### Keyboard

| Key | Xbox | Key | Xbox |
|---|---|---|---|
| W A S D | Left stick (steer, lean) | I J K L | Right stick (pan camera) |
| Space | A (gas) | Q | X (brakes) |
| E | B (stunt 1) | R | Y (stunt 2) |
| Z / C | Left / right trigger (clutch / stunt modifier) | 1 / 2 | White / black |
| Arrow keys | D-pad | Enter / Backspace | START / BACK |
| F / V | Left / right stick click | | |

### General
- **Pause On Focus Loss** - Pauses the game and its sound while the window is in the background or minimized.
- **Audio Mode** - Plays in 5.1 surround, stereo or mono, picked automatically by default.
- **Skip Intro Videos** - Starts the game at the safety notice, without the two logo videos. On by default; a change counts from the next start.

### Miscellaneous
- **Boot Splash** - Place a `splash.png` (or `.bmp`) beside the exe to display a splash screen at launch.

## System Requirements

### Minimum
- **OS**
  - Windows 10 64-bit, or 64-bit x86 Linux with glibc 2.34
- **GPU** with support for Direct3D 12, Direct3D 11 or Vulkan 1.3 (Linux: Vulkan 1.3)

## Building

### 1. Clone the Repository
Clone this repository using [Git](https://git-scm.com/).

### 2. Add the Required Game Files
Place your extracted game data files in the `assets` folder. `default.xbe` must be there, with the game's folders beside it.

### 3. Install Dependencies
Install Visual Studio 2022 with **Desktop development with C++**, **C++ Clang tools for Windows** and **C++ CMake tools for Windows** (`build.bat` offers to add the last two).

### 4. Build the Project
Run `build.bat`. The first build recompiles the game and takes a while. The exe is written to `out\build\release`.

### 5. Pack a Release
`release.bat v1.0.0` makes `MXvsATVUnleashed-Recompiled-v1.0.0-Windows-x64.zip`, with `recomplauncher.json` and without any game code.

### Building on Linux
Install `clang`, `lld`, `cmake`, `ninja`, `git` and the development packages SDL needs (the top of `build.sh` lists Ubuntu's). Then `./build.sh` builds `out/build/linux-release/MXvsATV`, and `./release.sh v1.0.0` makes `MXvsATVUnleashed-Recompiled-v1.0.0-Linux-x64.tar.xz`.

## Credits

- [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp), the recompiler and runtime this is built on.
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) for the overridable function layout and instruction hooks.
- [Zydis](https://github.com/zyantific/zydis) for decoding x86 instructions, [toml++](https://github.com/marzer/tomlplusplus) for the configs, [Dear ImGui](https://github.com/ocornut/imgui) for the settings overlay and [SDL](https://github.com/libsdl-org/SDL) for the window, input and controllers.
