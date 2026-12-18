# re-slavezero

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-slavezero) [![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-slavezero)
<!-- links:end -->

An own engine for Slave Zero (Infogrames, 1999), written in C++ for Windows XP and later. It reads the data files of your own copy of the game. It contains no code from the original programs and no game data.

## Status

The main menu works and levels can be looked at. There is no mission to play yet. What exists:

- the main menu with its submenus and the quit question, built from the game's own pictures, font and texts, in front of its 3D scene, compared with pictures of the original
- the levels of all missions with textures, light maps and models, seen through a free camera; no animation and no game logic yet
- readers for the game's ZIP archives and chunk containers, tested on all 51 mission archives of the CD version
- a window with a Direct3D 9 renderer and a software fallback that draw the same pixels
- `-shot` to write a frame to a file without showing a window
- notes on the file formats, the missions and a plan up to the end of the first mission

## Requirements

To run: Windows XP or later. The XP target is checked at build time only, not yet on an XP machine.

To build: Windows 10 or later, Visual Studio 2022 with the `v141_xp` toolset, CMake 3.20 or newer, git,
[uv](https://docs.astral.sh/uv/). The tests with game data need the files of your own CD.

## Build

```
uv run --no-project python -I tools/setup.py <image of your CD>
uv run --no-project python -I tools/build.py
```

The first command needs 7-Zip and unpacks the game data to `.local/game`. The second builds
`.local/build/bin/Release/slavezero.exe` and runs the tests. Without arguments the program starts in the main menu and expects the game's `Data` and `Missions` folders next to it; `-data` names another folder:

```
slavezero.exe [-data <game folder>] [-renderer d3d9|gdi|auto] [-background] [-shot picture.bmp]
              [-level <mission> [-camera x,y,z,yaw,pitch[,roll]]]
```

The mouse selects, Enter or a click activates, Esc goes back.

`-level m01_a` shows a level with a free camera: W A S D move, space and C go up and down, arrows and mouse turn, + and - change the speed, Enter writes the camera position to the log, Esc ends.

`tools/check.ps1` checks format, lint, the tests under AddressSanitizer and memory leaks.

## Documentation

The notes are in German.

- [docs/architecture.md](docs/architecture.md): how the engine is built (English)
- [docs/exploration.md](docs/exploration.md): game data, file formats, the original program
- [docs/plan.md](docs/plan.md): the way to a playable first mission
- [docs/spielwissen.md](docs/spielwissen.md): missions, weapons and enemies
- [docs/quellen.md](docs/quellen.md): existing projects and their licenses

## Legal

Slave Zero and its trademarks belong to their respective rights holders. This project is not affiliated with or endorsed by them. Licensed under Apache-2.0, see `LICENSE` and `NOTICE`; third party code in `THIRD_PARTY.md`.
