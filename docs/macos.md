# macOS build

The engine builds natively on macOS with clang and SDL2 (checked on Apple Silicon, macOS 26), without Wine. It is meant for work on missions, gameplay, menu and sound without a Windows machine. Release, launcher and the comparison with the original program stay on Windows.

## Build, test, run

```
brew install cmake sdl2
tools/build-mac.sh               # into .local/build-mac, the programs into .local/bin-mac
tools/build-mac.sh -t            # and all tests, about two minutes
tools/build-mac.sh -t battle_    # only the tests with that in their name
tools/build-mac.sh -a -t         # the same with AddressSanitizer and UBSan
.local/bin-mac/slavezero -data ~/Games/slavezero
```

The first run downloads anvil and zlib. The tests take the game data from `SLAVEZERO_GAME_DIR`, else `.local/game` of the main work tree, else `~/Games/slavezero`: the folder `tools/setup.py` makes on Windows, copied over. Without data the cases that need it are skipped. Settings, saved games and `slavezero.log` lie next to the program, as on Windows; started from the game folder it needs no `-data`.

`-t` starts a process for each case, six at a time. What each printed is in `.local/build-mac/tests/<name>.log`.

`.githooks/pre-push` runs `tools/check.sh` on macOS in place of `tools/check.ps1`: format, clang-tidy over the changed files, and a build with AddressSanitizer whose tests run without game data, as on Windows. So run `tools/build-mac.sh -t` before a push. Files only the Windows build compiles are checked there.

## Unseen and silent

With `-background`, `-shot`, `-scenario` or `SLAVEZERO_BACKGROUND=1` the window stays hidden, there is no Dock icon, no focus and no sound. The tests always run that way and ask the window server that nothing was on a screen. The autopilot unseen:

```
.local/bin-mac/slavezero -data ~/Games/slavezero -level m01_a -autopilot 60 -shot /path/picture.bmp
```

A hidden game takes input from the file `SLAVEZERO_INPUT` names, one event a line, read as lines are appended: `key 87` and `up 87` (Windows virtual key codes), `move 320 188`, `click 320 188`. Such a game ends with the program that started it, so a test that is cut off leaves none behind. On Windows the tests post messages to the window instead.

## One implementation per platform

CMake picks them, the rest of the engine knows only the headers.

| Header | Windows | macOS |
|---|---|---|
| `platform/window.h` | `window.cpp`, GDI | `window_sdl.cpp` on `re::sdl::Window` (anvil) |
| `platform/speaker.h` | `speaker.cpp`, `waveOut` | `speaker_sdl.cpp` on `re::sdl::AudioOutput` (anvil) |
| `platform/system.h` (files, clock, dialog) | `system.cpp` | `system_posix.cpp` |
| `platform/keys.h` (`VK_*`) | `windows.h` | the same values from `re/vk.h` |
| `make_d3d9_renderer` | `d3d9_renderer.cpp` | `d3d9_none.cpp`: always the software renderer, still called `gdi` in the log and for `-renderer` |
| `tests/platform.h` | `platform_win32.cpp` | `platform_mac.cpp` |

`-ffp-contract=off` keeps clang from fusing multiplications and additions, which would change the steps of the game.

## Compared with Windows

Measured on 2026-12-22, the same commit on both (Windows: 32 bit, `v141_xp`):

- `battle_autopilot_plays_the_first_mission` plays both sections of the first mission to victory. All 120 lines of its trace agree in time, enemies, ammunition and position. Nine lines differ in the printed health by 1: the value ends in exactly .5 there, and `%.0f` rounds that up in the Windows runtime and to the even number on macOS.
- The menu, a free camera in m01_a and m01_a after 60 s of autopilot, drawn by the software renderer: no pixel differs.

## Known gaps

- No Direct3D: the comparisons of both renderers are skipped, and changes to `d3d9_renderer.cpp` need Windows. The software renderer draws the "auto" resolution in 640x480 and SDL scales it up; a frame of a large level takes 11 to 13 ms on an M-series Mac.
- The launcher program is built on Windows only. Its controls (`launcher/slavezero.cpp`) are built and tested on macOS too, the box window not yet.
- The comparisons with pictures of the original are skipped without `.local/oracle/runs` in the main work tree. Taking new ones needs Windows (`docs/oracle.md`).
- `tools/build.py`, `setup.py`, `shots.ps1`, `check.ps1` and recording the progress (`tools/progress.py --record`) are for Windows.
- A visible window, fullscreen, mouse look and audible sound were only run with SDL's dummy drivers, nobody has played it by hand yet.
- No app bundle, no signature, no Intel build.
