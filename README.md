# re-slavezero

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-slavezero) [![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-slavezero)
<!-- links:end -->
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)

An own engine for Slave Zero (Infogrames, 1999), written in C++ for Windows XP and later. It reads the data files of your own copy of the game. It contains no code from the original programs and no game data.

## Status

<!-- status:start -->
**Features: 49 of 71 (69 %).** Data 4/4, Graphics 12/14, Interface 7/8, Player 4/5, Combat 10/14, Missions 7/20, Sound 3/3, Multiplayer 0/1, Extras 2/2. As of 2026-12-22 20:21, details in [docs/progress.md](docs/progress.md).

![Progress](docs/progress.svg)
<!-- status:end -->

The main menu works, and the first mission runs from its start through the level change to victory or defeat. The camera scenes of that mission play, and so does the intro. What exists:

- the main menu with its submenus and the quit question, built from the game's own pictures, font and texts, in front of its 3D scene, compared with pictures of the original
- walking, turning, strafing and jumping with collision, the follow camera and the mech's animations; speed and jump height measured against the original
- sound effects, ambience, music and speech from your copy of the game. The decoder for the compressed files gives the same samples as the original's; volumes and distances have not been compared yet
- the original key bindings from `szOptions.ini`, with modern mouse and keyboard controls by default
- fighting in the first mission: machine gun, energy weapon, rockets, fist and stomp, enemies that shoot back, pickups, destructible objects and the HUD, with values from your copy of the game. Enemy behaviour is simplified
- the flow of the first mission: triggers, doors, collapsing buildings, generators with a health bar, the change to the second level, the screens for victory and death
- the mini boss of the first mission with its rail gun, sabre and shield, plus the walker and the cars in the second level
- the menu of a mission (resume, restart, new game, load, save, quit) with named save slots, asking before one is written over or deleted, compared with pictures of the original
- the options menu with its Audio, Video and Controls pages (volumes, music and ambience, fullscreen, resolution, skip movies, mouse speed and direction, first person view, modern controls), kept in `slavezero.ini` next to the program
- quick save and quick load, and a save of its own at each new section
- an autopilot that plays the whole first mission from the start to victory, with the same key and mouse input a player has
- the levels of all missions with textures, light maps and models, also seen through a free camera
- readers for the game's ZIP archives and chunk containers, tested on all 51 mission archives of the CD version
- a window with a Direct3D 9 renderer and a software fallback that draw the same pixels
- higher resolutions: by default the 3D view is drawn as large as the picture is shown, or at a size chosen on the video page; HUD and menus are stretched to match. The picture stays 4:3
- the brightness of the original: the `Gamma` value of `szOptions.ini` goes over the whole picture, as the original's display ramp did
- a launcher, `re-slavezero-launcher.exe`, with a control for every setting, key and command line switch
- a setup, `re-slavezero-setup.exe`, that installs per user and uninstalls, and a portable zip
- `-shot` to write a frame to a file without showing a window
- notes on the file formats, the missions and a plan up to the end of the first mission

## Screenshots

Taken from the engine with `tools/shots.ps1`. The pictures show data of the original game.

<!-- gallery:start -->
| | |
|---|---|
| ![Main menu in front of its 3D scene](docs/images/menu.jpg)<br>Main menu in front of its 3D scene | ![Comm Tower, where the mission starts](docs/images/m01-start.jpg)<br>Comm Tower, where the mission starts |
| ![Comm Tower, camera of the opening](docs/images/m01-scene.jpg)<br>Comm Tower, camera of the opening | ![Lab Attack, where the mission starts](docs/images/m03.jpg)<br>Lab Attack, where the mission starts |
| ![Embryos, where the mission starts](docs/images/m08.jpg)<br>Embryos, where the mission starts | ![Dropships, where the mission starts](docs/images/m11.jpg)<br>Dropships, where the mission starts |
<!-- gallery:end -->

## Install

Get `re-slavezero-setup.exe` from the [latest release](https://github.com/maluramichael/re-slavezero/releases/latest) and run it. It looks for your game (the GOG or Steam release, or the default folder of the CD's installer) or asks for the folder with `Data` and `Missions`. It installs the engine and the launcher to `%LOCALAPPDATA%\Programs\re-slavezero` for your user, without admin rights, with a Start menu entry and, if you like, a desktop shortcut. Windows SmartScreen may warn about the unsigned file: "More info", then "Run anyway".

Uninstall it under "Apps and features" (or with the button in the setup). Your saves and `slavezero.ini` stay.

Instead of the setup you can unpack `re-slavezero-<version>-portable.zip` anywhere you can write to, but not into the folder of the game (our `slavezero.exe` would overwrite the original), and start the launcher.

The GOG and Steam releases are not tested, the engine is developed against the CD version. Details of the setup: [docs/installer.md](docs/installer.md).

## Requirements

To run: Windows XP or later. The XP target is checked at build time only, not yet on an XP machine.

To build for Windows: Windows 10 or later, Visual Studio 2022 with the `v141_xp` toolset, CMake 3.20 or newer, git,
[uv](https://docs.astral.sh/uv/). The tests with game data need the files of your own CD.

## Build

```
uv run --no-project python -I tools/setup.py <image of your CD>
uv run --no-project python -I tools/build.py
```

The first command needs 7-Zip and unpacks the game data to `.local/game`. The second builds
`.local/build/bin/Release/slavezero.exe` with the launcher `re-slavezero-launcher.exe`, `re-slavezero-setup.exe` and the portable zip next to it and runs the tests. Without arguments the program starts in the main menu and expects the game's `Data` and `Missions` folders next to it; `-data` names another folder:

```
slavezero.exe [-data <game folder>] [-renderer d3d9|gdi|auto] [-controls modern|classic]
              [-background] [-shot picture.bmp]
              [-level <mission> [-camera x,y,z,yaw,pitch[,roll]] [-autopilot <seconds>]]
              [-skipintro] [-res <width>x<height>]
```

On macOS `tools/build-mac.sh` makes a native build for development (clang and SDL2, no launcher yet): [docs/macos.md](docs/macos.md).

### Launcher

`re-slavezero-launcher.exe` shows every setting, key and command line switch on four pages (Game, Video, Controls, Developer), shows its version and starts the game with what was chosen. The game folder is the one with `Data` and `Missions`; `-data` or "Browse..." names it. "Play" and "Save" write what was changed to `slavezero.ini` next to the program, where the game's own options menu keeps its settings too. The launcher remembers the game folder and the renderer; every other switch is for one start. Keys changed here win over those of `szOptions.ini`, which stays as it is.

It can be driven without a mouse: `-data <folder>`, `-set <id>=<value>` (the key or switch a control stands for, such as `-set "Music On=0"` or `-set -res=1600x1200`), `-save`, `-play`, `-tab <0..3>`, `-shot <bmp>` (a picture of the window), `-background`, `-quit`.

In the menu the mouse or the arrow keys select (left and right change a value on the options pages), Tab moves between the buttons of a list, Enter or a click activates, Esc goes back.

In the mission the keys are those of the `[Controls]` section of your `szOptions.ini`, by default: W and S walk, A and D strafe, E jumps, arrows turn and look, End looks ahead again. The mouse turns and looks. Left mouse fires (or punches what is right in front), right mouse fires rockets, F stomps, C changes to the energy weapon. Esc opens the menu of the mission, where the game can be saved into named slots and loaded again. Ctrl+6 quick saves and Ctrl+7 loads that, with modern controls also F5 and F9. The quick save is also written when a new section starts, and the load list shows it first. Saves lie next to the program: `slavezero.sav` and `savegame01.sav` to `savegame99.sav`.

The options menu sets the resolution under Video: "auto" draws the picture as large as it is shown and starts in a window of the largest whole multiple of 640x480 that fits the screen; a fixed size (640x480, the original's default, up to 1920x1440) gives the window that size. `-res` does the same for one start and takes any size, also off screen for `-shot`.

`-controls modern` (the default) adds Space to jump and makes mouse up look up; `-controls classic` keeps the file as it is, including its `Invert Mouse` setting.

`-level m01_a` starts the mech in that level. With `-camera x,y,z,yaw,pitch`, or in a level without a player start, a free camera shows it instead: W A S D move, space and C go up and down, arrows and mouse turn, + and - change the speed, Enter writes the camera position to the log, Esc ends.

`tools/check.ps1` checks format, lint and the tests under AddressSanitizer, with `-Full` also for memory leaks.

## Layout

| Folder | What is in it |
|---|---|
| `engine/` | readers for the game files, renderers, scene, player and camera, fighting and HUD, menu, window |
| `app/` | the program and its command line |
| `launcher/` | the launcher: its controls without a window (`model`) and the window |
| `setup/` | the setup and the portable zip |
| `tests/` | tests, some of them need the game data |
| `tools/` | setup, build, checks, gallery, and the oracle that takes comparison pictures from the original |
| `docs/` | notes on the game and the engine |

## Sources

Existing work on the game and its formats, with licenses, is listed in [docs/quellen.md](docs/quellen.md). The engine is built on [anvil](https://github.com/maluramichael/anvil) and zlib, see `THIRD_PARTY.md`.

## Documentation

The notes are in German.

- [docs/architecture.md](docs/architecture.md): how the engine is built (English)
- [docs/installer.md](docs/installer.md): the setup, the portable zip and the release (English)
- [docs/exploration.md](docs/exploration.md): game data, file formats, the original program
- [docs/plan.md](docs/plan.md): the way to a playable first mission
- [docs/spielwissen.md](docs/spielwissen.md): missions, weapons and enemies
- [docs/quellen.md](docs/quellen.md): existing projects and their licenses

## Legal

Slave Zero and its trademarks belong to their respective rights holders. This project is not affiliated with or endorsed by them. Licensed under Apache-2.0, see `LICENSE` and `NOTICE`; third party code in `THIRD_PARTY.md`.
