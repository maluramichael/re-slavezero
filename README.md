# re-slavezero

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-slavezero) [![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-slavezero)
<!-- links:end -->
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)

An own engine for Slave Zero (Infogrames, 1999), written in C++ for Windows XP and later. Play the first eight missions of the 60-foot mech game on a current PC, with the data of your own copy. It contains no code from the original programs and no game data.

**[Download the latest release](https://github.com/maluramichael/re-slavezero/releases/latest)**

What it does today, best first:

- **The first eight missions from start to end**: the intro, Comm Tower, Lower City, Lab Attack, Sewer War, Escort Run, the escape through the sewers, Trainwreck and Embryos with their camera scenes, triggers, doors, lifts, spawn hatches, collapsing buildings, generators, the mini boss, the Nemesis, Argilus, the wolf spider, the defence of the rebel base, the escort of the boats, Sangonar in the shaft the acid fills and the trains, carriers and arbiters on the way to the Train Array, the freight of embryo tanks and the white giant, up to the screen for victory or death.
- **Fighting**: machine gun, energy weapon, shoulder rockets, fist and stomp, enemies that shoot back, pickups, buildings and cars that blow up, and the HUD, with the values from your copy of the game.
- **The mech moves like the original's**: walking, strafing, jumping and the follow camera, with speed and jump height measured against the original.
- **Modern screens and controls**: higher resolutions than the original (up to 1920x1440 in the menu, any size on the command line), an optional widescreen view that shows more to the sides, windowed or fullscreen, mouse and keyboard controls, or the original bindings from your `szOptions.ini`.
- **Saving**: named slots in the mission menu, quick save and quick load, and a save of its own at each new section.
- **Sound**: effects, ambience, music and speech from your copy of the game.
- **Setup and launcher**: installs per user without admin rights, straight from the CD if you like, or unpack the portable zip. The launcher is the box of the game, with a control for every setting, key and command line switch.

## Status

<!-- status:start -->
**Features: 82 of 99 (83 %).** Data 4/4, Graphics 18/19, Interface 9/10, Player 5/6, Combat 21/25, Missions 19/26, Sound 5/6, Multiplayer 0/1, Extras 1/2. As of 2026-12-26 05:34, details in [docs/progress.md](docs/progress.md).

![Progress](docs/progress.svg)
<!-- status:end -->

What does not work yet:

- Only the first eight missions are playable. The levels of the other missions load (`-level m09_a`), their missions cannot be finished yet.
- No multiplayer.
- Enemy behaviour is simplified, there is no missile lock-on and nothing can be picked up and thrown.
- The sound has had one comparison with the original: own shots, steps and landing match, the music is louder and the radio messages are quieter than there ([details](docs/exploration.md), German).

## Screenshots

<!-- gallery:start -->
| | |
|---|---|
| ![The mech under fire in Comm Tower](docs/images/combat.jpg)<br>The mech under fire in Comm Tower | ![The mini boss of the first mission](docs/images/miniboss.jpg)<br>The mini boss of the first mission |
| ![A generator to destroy, with its health bar](docs/images/generator.jpg)<br>A generator to destroy, with its health bar | ![A camera scene of the opening](docs/images/scene.jpg)<br>A camera scene of the opening |
| ![Main menu in front of its 3D scene](docs/images/menu.jpg)<br>Main menu in front of its 3D scene | ![Embryos, a later mission, not playable yet](docs/images/m08.jpg)<br>Embryos, a later mission, not playable yet |
<!-- gallery:end -->

The pictures are from the engine itself (`tools/shots.ps1`) and show data of the original game.

## Install

Get `re-slavezero-setup.exe` from the [latest release](https://github.com/maluramichael/re-slavezero/releases/latest) and run it. It looks for your game (the GOG or Steam release, the default folder of the CD's installer, or the CD itself) or asks for the folder with `Data` and `Missions`. With the CD in the drive, or its image mounted, you do not need the game's own installer: the setup copies the game data (about 250 MB) next to the engine, with texts, speech and prologue in English, German, French, Italian or Spanish. An installed game of the original plays in the language its `szOptions.ini` names (`[Localization] Version`). It installs the engine and the launcher to `%LOCALAPPDATA%\Programs\re-slavezero` for your user, without admin rights, with a Start menu entry and, if you like, a desktop shortcut. Windows SmartScreen may warn about the unsigned file: "More info", then "Run anyway".

Uninstall it under "Apps and features" (or with the button in the setup). Your saves and `slavezero.ini` stay.

Instead of the setup you can unpack `re-slavezero-<version>-portable.zip` anywhere you can write to, but not into the folder of the game (our `slavezero.exe` would overwrite the original), and start the launcher.

The GOG and Steam releases are not tested, the engine is developed against the CD version. The CD's own installer from 1999 is not needed: on Windows 11, run without admin rights, it stopped with "Error 101" (with them it was not tried). Details of the setup: [docs/installer.md](docs/installer.md).

## Requirements

To run: Windows XP or later. The XP target is checked at build time only, not yet on an XP machine. Direct3D 9, with a software renderer that draws the same pixels as a fallback.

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

`-autopilot` plays the first mission by itself, with the same key and mouse input a player has.

On macOS `tools/build-mac.sh` makes a native build for development (clang and SDL2, with the launcher): [docs/macos.md](docs/macos.md).

### Launcher

![The launcher: the box of the game with Play, its five pieces and the game folder](docs/images/launcher.png)

`re-slavezero-launcher.exe` is the box of the game: the front with Play, and one piece for each group of settings (Game, Picture, Sound, Controls, and Workshop with the switches for one start). It has a control for every setting, key and command line switch. It looks for an installed copy (GOG, Steam, the CD's default folder), and "Browse" names another folder with `Data` and `Missions`. With your game found, the front shows the face from a screen of the game, read from your files; without it a screenshot of the game. Keys and mouse buttons are bound by pressing them, Backspace clears one.

"Play" and "Save" write what was changed to `slavezero.ini` next to the program, where the game's own options menu keeps its settings too. Keys changed here win over those of `szOptions.ini`, which stays as it is. The launcher remembers the game folder; every Workshop switch is for one start.

It can be driven without a mouse: `-data <folder>`, `-ini <file>`, `-set <id>=<value>` (the key or switch a control stands for, such as `-set "Music On=0"` or `-set -res=1600x1200`), `-save`, `-play`, `-tab <game|picture|sound|controls|workshop>`, `-shot <png>` (a picture of the window), `-size <width>x<height>`, `-background`, `-quit`.

In the menu the mouse or the arrow keys select (left and right change a value on the options pages), Tab moves between the buttons of a list, Enter or a click activates, Esc goes back.

In the mission the keys are those of the `[Controls]` section of your `szOptions.ini`, by default: W and S walk, A and D strafe, E jumps, arrows turn and look, End looks ahead again. The mouse turns and looks. Left mouse fires (or punches what is right in front), right mouse fires rockets, F stomps, C changes to the energy weapon. Esc opens the menu of the mission, where the game can be saved into named slots and loaded again. Ctrl+6 quick saves and Ctrl+7 loads that, with modern controls also F5 and F9. The quick save is also written when a new section starts, and the load list shows it first. Saves lie next to the program: `slavezero.sav` and `savegame01.sav` to `savegame99.sav`.

The options menu sets the resolution under Video: "auto" draws the picture as large as it is shown and starts in a window of the largest whole multiple of 640x480 that fits the screen; a fixed size (640x480, the original's default, up to 1920x1440) gives the window that size. `-res` does the same for one start and takes any size, also off screen for `-shot`. "Widescreen" (off unless turned on) fills a wider window with more of the mission to the left and right, with the HUD at the edges; menus stay in the middle and the start screen keeps its black bars. A `-res` wider than 4:3 turns it on for that start.

Everything the launcher sets can also be changed while the game runs, from the main menu and from the menu of a mission, and counts at once: Video has Gamma and Renderer (Direct3D 9 or software) next to the settings above, and Controls > Configure Controls binds the keys (select an action, then press the new key; a key does one thing only, Esc keeps the old one). `-renderer` and `-controls` win over the menu's settings for one start.

`-controls modern` (the default) adds Space to jump and makes mouse up look up; `-controls classic` keeps the file as it is, including its `Invert Mouse` setting.

`-level m01_a` starts the mech in that level. With `-camera x,y,z,yaw,pitch`, or in a level without a player start, a free camera shows it instead: W A S D move, space and C go up and down, arrows and mouse turn, + and - change the speed, Enter writes the camera position to the log, Esc ends.

`tools/check.ps1` checks format, lint and the tests under AddressSanitizer, with `-Full` also for memory leaks.

## Layout

| Folder | What is in it |
|---|---|
| `engine/` | readers for the game files, renderers, scene, player and camera, fighting and HUD, menu, window |
| `app/` | the program and its command line |
| `launcher/` | what re-slavezero adds to the launcher of anvil: its controls, ini files, game folder, keys and box art |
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
