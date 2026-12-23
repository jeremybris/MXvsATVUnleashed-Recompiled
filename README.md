# MX vs. ATV Unleashed - XBE Recomp

An unofficial native PC port of the original Xbox version of MX vs. ATV Unleashed, with extended graphics options and other enhancements.

This port was created using the [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) tool.

> [!NOTE]
> This project does not include any game assets. You must provide the files from your own legally acquired copy of the game to install or build.

## Status

In development. Made from the USA release; the port is built for its `default.xbe` (SHA-256 `7b1e79063d92a208864c2c421a749da1b20f8ce45aded11c253ba805e98fc5de`).

Checked with scripted input, on one PC:
- Boot, intro videos, title screen, menus and loading screens
- Supercross races on Savannah with an MX bike and with an ATV, up to about a minute each: AI riders, crashes and respawning, HUD, pause menu
- DirectX 12, DirectX 11 and Vulkan

Not checked yet:
- Finishing a race, saving and loading a profile, championships, and the other events, tracks and vehicles
- Sound by ear, real controllers, split screen and System Link
- Fullscreen, widescreen, MSAA and long sessions

Known limits:
- The game runs at 30 frames per second, as it asks the console for.
- Xbox Live is not available: the menus show "Sign-in failed".
- Some of the console's audio effects are not reproduced.

## Installation

- Put your game files in the `assets` folder. This can be an ISO, or the extracted data files.
- Run `MXvsATV.exe`. The first start compiles the game's code for your PC, this only happens once.
- Recomp settings can be adjusted through the Settings overlay, which is opened with F10 by default.

## Features

### Display
- **Monitor** - Picks the monitor the game shows on, for Fullscreen and Borderless (and where Windowed opens). Lists every connected monitor by its Windows number and desktop resolution.
- **Display Mode** - Switch between Fullscreen, Borderless and Windowed.
- **Resolution** - Defaults to your desktop resolution, replacing the original 640x480 resolution.
- **Render Resolution** - Renders the game at 20% to 200% of the output resolution, allowing supersampling or downscaling independent of the window size.
- **V-Sync** - Reduces screen tearing.
- **HDR Output** - Enables HDR10 output on displays with Windows HDR turned on, detected automatically. Highlights extend up to the display's peak brightness.
- **Max Frame Rate** - Caps the frame rate to your monitor's refresh rate or a custom value, or removes the cap entirely.
- **Colour Blind Mode** - Adjusts the colours for Protanopia, Deuteranopia or Tritanopia.

### Graphics
- **Renderer** - Choose between DirectX 12, DirectX 11 and Vulkan.
- **Multisample Antialiasing (MSAA)** - Enables 2x, 4x or 8x MSAA to smooth jagged edges while preserving a sharp image.
- **Anisotropic Filtering** - Forces the selected anisotropic filtering level on all textures.

### Textures
- **Texture Replacement** - Replaces the game's textures with the .dds or .png images in the textures\replacement folder beside the exe.
- **Texture Dumping** - Saves every texture the game uses into the textures\dumps folder beside the exe.
- **Dump Format** - Choose between PNG or DDS, which keeps the original compression and mipmaps.

### Controller
Supports Xbox, PlayStation and Switch controllers, with hot plugging and rumble.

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

### Miscellaneous
- **Boot Splash** - Place a `splash.png` (or `.bmp`) beside the exe to display a splash screen at launch.

## System Requirements

### Minimum
- **OS**
  - Windows 10 64-bit
- **GPU** with support for Direct3D 12, Direct3D 11 or Vulkan 1.3

## Building

### 1. Clone the Repository
Clone this repository using [Git](https://git-scm.com/).

### 2. Add the Required Game Files
Place your extracted game data files in the `assets` folder. `default.xbe` must be there, with the game's folders beside it.

### 3. Install Dependencies
Install Visual Studio 2022 with **Desktop development with C++**, **C++ Clang tools for Windows** and **C++ CMake tools for Windows** (`build.bat` offers to add the last two).

### 4. Build the Project
Run `build.bat`. The first build recompiles the game and takes a while. The exe is written to `out\build\release`.

## Credits

- [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp), the recompiler and runtime this is built on.
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) for the overridable function layout and instruction hooks.
- [Zydis](https://github.com/zyantific/zydis) for decoding x86 instructions, [toml++](https://github.com/marzer/tomlplusplus) for the configs, [Dear ImGui](https://github.com/ocornut/imgui) for the settings overlay and [SDL](https://github.com/libsdl-org/SDL) for the window, input and controllers.
