# Quake for PlayStation 2

[![Build](https://github.com/alekszverr-jpg/quake1-ps2/actions/workflows/build.yml/badge.svg)](https://github.com/alekszverr-jpg/quake1-ps2/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/alekszverr-jpg/quake1-ps2?include_prereleases)](https://github.com/alekszverr-jpg/quake1-ps2/releases)

A modernization of Nicolas Plourde's original Quake port for the Sony PlayStation 2. The project aims to improve performance, rendering accuracy, controls, and compatibility with real hardware using the current PS2DEV toolchain.

## Project status

Active development is paused. The source, experimental renderer, benchmarks,
and regression tests are preserved for reference. For a more complete playable
Quake experience on PS2, see [Glampert's Quake port](https://github.com/glampert/quake-ps2),
which uses QuakeSpasm and includes audio, music, and a VU1 renderer.

## Download

**Final experimental release: v0.5.0-alpha.2 (A321R)**

[Download the gameplay ELF](https://github.com/alekszverr-jpg/quake1-ps2/releases/download/v0.5.0-alpha.2/quake-a321r-gameplay.elf) · [All releases](https://github.com/alekszverr-jpg/quake1-ps2/releases)

The experimental GS renderer targets NTSC 640×224. This release averages 47.24 FPS in the PCSX2 DEMO3 benchmark, with all 1,090 frames rendered through the native path. Automated checks cover lighting, underwater effects, and menus. Physical PS2 validation of this release is pending.

## Features

- Native GS rendering of BSP geometry, lightmaps, models, and water effects, with software fallback.
- DualShock 2 analog movement and camera controls.
- Configurable crosshair and diagnostics through the in-game options menu.
- USB mass storage support and a packed standalone ELF.
- Automated performance and framebuffer regression tests in PCSX2.

## Installation

1. Download the gameplay ELF and place it in a folder with your own legally obtained Quake game data.
2. Arrange the files as follows.

   ```text
   quake/
     quake-a321r-gameplay.elf
     id1/
       pak0.pak
       pak1.pak  (registered version only)
   ```

3. On PCSX2, enable **Settings → Emulation → Enable Host Filesystem** and launch the ELF. On a PS2, copy the folder to a FAT32 USB drive and launch the ELF with a homebrew launcher such as uLaunchELF.

Game data is supplied separately. The ELF embeds the required USB/FAT modules.

## Build from source

Python 3.9 or newer and the platform `tar` utility are required. The bootstrap script installs the pinned PS2DEV toolchain in `.cache/ps2dev`.

```sh
python tools/bootstrap_ps2dev.py
python tools/build_a321r_release.py --clean
```

The build produces `quake.elf` and `quake-packed.elf` under `build/`. Use the packed ELF for gameplay. Additional software renderer profiles can be built with `tools/build.py --video ntsc`, `--video pal`, or `--video vesa`.

## Development

- [Changelog](CHANGELOG.md) — release and optimization history.
- [Roadmap](ROADMAP.md) — planned renderer, input, and platform improvements.
- [Technical documentation](docs/) — detailed experiments and benchmarks.
- [A321R measurements](docs/A321R.md) — final performance and regression results.

Sound, PAL/480p gameplay, and long-session stability remain unfinished.

## Credits and license

The original PlayStation 2 port was created by **Nicolas Plourde (nic067)** in 2004. His original release notes are preserved in [readme.txt](readme.txt). Quake was created by id Software. PS2 libraries and modules retain their respective authorship and licenses.

The Quake source code is distributed under the [GNU General Public License, version 2](gnu.txt). Game assets are distributed separately under their own licenses.
