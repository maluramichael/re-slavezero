# Building

How to build re-slavezero, an unofficial fan-made engine for Slave Zero, from source.

## Requirements

To build for Windows: Windows 10 or later, Visual Studio 2022 with the `v141_xp` toolset, CMake 3.20 or newer, git,
[uv](https://docs.astral.sh/uv/). The tests with game data need the files of your own CD.

## Build

```
uv run --no-project python -I tools/setup.py <image of your CD>
uv run --no-project python -I tools/build.py
```

The first command needs 7-Zip and unpacks the game data to `.local/game`. The second builds
`.local/build/bin/Release/slavezero.exe` with the launcher `re-slavezero-launcher.exe`, `re-slavezero-setup.exe` and the portable zip next to it and runs the tests your change can reach (`--all` runs every one, [which tests a change needs](../AGENTS.md#which-tests-a-change-needs-windows)). Without arguments the program starts in the main menu and expects the game's `Data` and `Missions` folders next to it; `-data` names another folder:

```
slavezero.exe [-data <game folder>] [-renderer d3d9|gdi|auto] [-controls modern|classic]
              [-background] [-shot picture.bmp]
              [-level <mission> [-camera x,y,z,yaw,pitch[,roll]] [-autopilot <seconds>]
               [-difficulty easy|medium|hard]]
              [-skipintro] [-res <width>x<height>]
              [-level <mission> -scenario <file> -soundlog <file>]
              [-showcase-record <file.mp4> [-level <mission>] [-showcase-speed <n>] [-showcase-seconds <n>]
               [-showcase-nomusic]]
```

`-autopilot` plays the level of `-level` by itself for that many seconds, with the same key and mouse input a player has.
`-difficulty` is the one of the mission `-level` starts, without it Medium; a new game from the menu asks for it.
`-scenario` plays the inputs of a scenario file unseen ([oracle.md](oracle.md)) and writes what is heard into the file of
`-soundlog`.

`-showcase-record` records the autopilot as a video: unseen, 1920x1080 at 30 pictures a second, H.264 with stereo AAC, tagged BT.709, written by [anvil's `VideoRecorder`](https://github.com/maluramichael/anvil) through `ffmpeg` (it has to be in the `PATH`; no sound device is used, the mixer hands over the sound of each picture). It plays the sections the autopilot wins, in order, from `-level` (default `m01_a`) on, each with the start values of `engine/game/autopilot_runs.h`, the table the autopilot tests use too. The name of the section stands at the top right. `-showcase-speed 4` takes every fourth step into the video (lines of the radio and films stay at normal speed), `-showcase-seconds` ends the video early and `-showcase-nomusic` leaves out the music, effects, ambience and speech stay. Nothing is saved. Direct3D 9 needs an awake screen: with a screen saver or a sleeping monitor the run stops with a message; `-renderer gdi` works anywhere but takes seconds per picture.

On macOS `tools/build-mac.sh` makes a native build for development (clang and SDL2, with the launcher): [docs/macos.md](macos.md). On Linux it is `tools/build-linux.sh`: [docs/linux.md](linux.md).

## Levels and the free camera

`-level m01_a` starts the mech in that level. With `-camera x,y,z,yaw,pitch`, or in a level without a player start, a free camera shows it instead: W A S D move, space and C go up and down, arrows and mouse turn, + and - change the speed, Enter writes the camera position to the log, Esc ends.

## Checks

`tools/check.py` checks format, lint and the tests under AddressSanitizer, with `--full` also for memory leaks.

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
