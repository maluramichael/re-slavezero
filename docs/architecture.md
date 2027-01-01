# Architecture

An unofficial fan-made engine for Slave Zero in C++17. It reads the data files of the player's own copy and contains no code from
the original programs: no hooks, no original DLLs. It shows the main menu in front of its 3D scene, plays the campaign
from mission 1 (a new game, or any section with `-level`) to the credits, saves and loads it, and shows any level with
a free camera (`-level <mission> -camera x,y,z,yaw,pitch`). The autopilot has not proven mission 13 and the end of
mission 14 (`m14_c`).

## Layers

Dependencies point downwards only. The includes follow this order, bottom to top: `assets`, then `gfx` and `platform`,
then `audio`, `scene`, `game`, `menu`. Six known includes point up: `engine/assets/language.cpp` and `zip.cpp` to
`platform/system.h`, `engine/platform/speaker.h` to `audio/mixer.h`,
`engine/audio/audio.h` to `game/settings.h`, `engine/audio/soundscape.h` to `game/zvoiceover.h` and
`engine/scene/scene.cpp` to `game/zfma.h`.

```
launcher       settings and switches as controls; starts app as a program of its own
app            command line, wiring, main loop
  menu         the main menu and the menu of a mission, composed in memory
  game         the player, its camera and keys, what stops it, the fighting, the HUD, the autopilot
  audio        what is heard when: the level's sound objects and the noises of the fight; the mixer
  scene        a level as textured faces, camera, clipping, drawing order
  gfx          renderer behind one interface, 2D drawing
  platform     window, mouse and keys, sound card, background mode
  assets       readers for the original file formats
    anvil      shared code of the re-* games (log, background mode, test frame), zlib for inflate
```

In `engine/game/` a module that stands for an original script DLL has its name (docs/plan.md).

## Modules

| Folder | Responsibility |
|---|---|
| `engine/assets` | ZIP archives (stored and deflated, CRC checked), the `CHCH` chunk container, `.tex`, `.dat`, `.wav` and `.wv2`, the font table, levels (`.reg`) and models (`.con`). Only place that knows file layouts |
| `engine/scene` | `Scene`: one mission or region turned into faces in world coordinates; `Camera`; `Rain`: the drops of a weather object; `flare`: the lens flare of a lamp. No `windows.h` |
| `engine/game` | `zplayer`: the mech's movement and animations; `wcamera`: the follow and first person cameras; `collision`: `World`, the level's triangles in a grid plus the balls of vehicles; `controls`: keys and mouse from `szOptions.ini`; `battle`: weapons, enemies, shots, damage, pickups and destructibles; `messages`: hands the level's numbers round among `ztrigger`, `zcounter`, `ztimer`, `zanimplayer` and the enemies; `zpath`: the route an enemy walks; `zdoor`, `zbuilding`, `zhyena`, `ztrain`: doors, falling buildings, gunships, and the trains, carriers and airships, run by `battle`; `zanimplayer`: animations that send numbers; `zexplosion`: what is to be seen of an explosion, a hit effect or a scorch mark, from its template and `Emitters.dat`; `ztitan`: the mind of the mini boss; `zjammer`: that of the jumping soldier; `zraider`: that of the flying gunner; `zshiva`: that of the white giant; `zboss3`: that of Revenant Prime, the boss of the ninth mission; `zembryo`: the freight tanks of the eighth mission; `zwalker`, `ztraffic`: the walker and the cars along their paths; `zfma`: the camera scenes, run by `messages`: the director, its cameras and actors; `zlevel`, `wgamescript`: the change of level and the end of a mission; `zdestructible`: the generators; `health_meter`: the bar of a generator, boss or base; `zendtext`: the words of the screen after a mission; `whud`: draws health, ammunition, sight, messages and those screens into an `Image`; `autopilot`: plays a fight with key and mouse input; `savegame`: a saved game (the start of a section and every step's input since) and the names of the slots. No windows |
| `engine/audio` | `Audio`: the sound archives, `audio.dat` and the options; `Mixer`: the voices, mixed into one stereo stream; `Soundscape`: what a level plays (`zJukeBox`, `zAmbientAudio`, `z3DAudio`), the line of speech `Battle::voice` names and the `Noise`s the fight reports. `zVoiceOver` itself is game logic (`engine/game/zvoiceover.cpp`): timed in steps, and other scripts wait for its numbers |
| `engine/menu` | `Menu`: the screens of the main menu and of a mission with the save and load lists and the options pages (values in `Settings`, `engine/game/settings.*`, kept by `app` in `slavezero.ini`), selection, drawing into a 640x480 `Image`; what the player picked is handed to `app`. No `windows.h` |
| `engine/gfx` | `Renderer`: Direct3D 9 (`d3d9.dll` loaded at run time) and a software rasterizer shown with GDI; `canvas.h`: rectangles and textured, blended sprites into an `Image` |
| `engine/platform` | `window`: the window, its mouse and keys, background mode (`SLAVEZERO_BACKGROUND`); `speaker`: the sound card on its own thread, silent in background mode; `system`: files, clock, dialog; `keys`: the `VK_*` codes. One implementation for Windows (Win32) and one for macOS (SDL2 through `anvil::sdl`), chosen by CMake: [macos.md](macos.md) |
| `app` | `slavezero.exe`: `-data <game folder>`, `-renderer d3d9\|gdi\|auto`, `-background`, `-shot <file.bmp>`, `-controls modern\|classic`, `-level <mission>`, `-autopilot <seconds>`, `-camera x,y,z,yaw,pitch[,roll]`, `-res <width>x<height>`, `-skipintro`, `-scenario <file>`, `-soundlog <file>`, `-showcase-record <file.mp4>`, `-showcase-speed <n>`, `-showcase-seconds <n>`, `-showcase-nomusic`. `stage.*` turns the state of `Battle` into poses of the `Scene` each frame (`Stage`) |
| `launcher` | `re-slavezero-launcher.exe` is the launcher of anvil (`anvil::launcher`, `anvil::launcher_ui`); `slavezero.cpp` adds one control per setting, key action and command line switch, the ini files as the game reads them, the game folder, the key names and the box art. `test_launcher.cpp` reads `app/main.cpp` and `settings.cpp` and fails when a switch or setting has no control |
| `tests` | `slavezero_test.exe`, one program; cases with game data are skipped without it. `tests/replays` are recorded runs of the missions, played again by `test_replay.cpp` |

## A mission step

The level's still geometry goes into `World` once. Objects a script runs are left out of it (`battle_moves`): `Scene`
keeps their models for posing, and `Battle::enter` adds the walls of destructibles, doors, blockers and buildings to
`World` so they can be removed again (and the walls of a ruin added). Doors and buildings keep their light maps: the
`Scene` makes an actor of each when it loads (`actor_of`, `fell`). Triggers, counters, timers and paths come from `Scene::placed()`, hidden objects included. Each step of 1/30 s: keys (or `Autopilot::step`, which returns the same keys and mouse counts), `Player::step`,
`Battle::step`, then `Battle::visuals` says where to pose what, and `Soundscape::step` gets `Battle::noises` and the new `Battle::numbers`. Sound is not part of the state a saved game rebuilds, the radio lines of `zVoiceOver` are.

`sz::Save::step` runs the two steps and writes the input down. A step depends on nothing but the state before it and
the input (own random numbers, no clock), so loading a game plays the section's steps again without drawing. Anything
new that a step depends on must keep it so: `battle_autopilot_plays_the_first_mission` compares a loaded game with the
played one.

## The renderer contract

Screen coordinates cross the boundary. `sz::Triangle` carries one colour: both renderers produce the same pixels
(pixel centres at +0.5, top-left rule, coordinates rounded to 1/16, `gfx_d3d9_matches_soft`). `polygon` draws a convex
textured polygon with depth, a light map, a shade, and alpha or additive blending; textures are handed over once with
`add_texture`. Depth is `near / distance`, the larger one is in front.
The Direct3D renderer collects polygons that share texture, light map and blending into one call, and `Scene` packs
the light maps of a level into 512x512 textures so that they often do: a level has over 20 000 faces, too many for one
call each. It asks for hardware vertex processing although the corners arrive transformed: with software processing a
large level took about 35 ms a frame, with hardware about 9. `Scene` leaves out what the
level's visibility lists leave out, as the original does (`exploration.md`, "Level"; `level_frame_times` prints the
times).

`gfx_textured_d3d9_matches_soft` compares textured polygons. Exact equality is not required there, because a graphics
chip interpolates and filters with its own precision: at most 1 % of the pixels may differ by more than 3 of 255, at
most 0.1 % by more than 48. On the reference machine it is exact. The same holds for the menu screenshot.

A texture may bring smaller levels along (`add_texture` with `levels`), and both renderers take the nearest one per pixel.
Where the levels meet, a graphics chip picks with its own shortcut, so `gfx_mipmaps_d3d9_matches_soft` allows 5 % of the
pixels of a floor with one colour per level to differ.

`Renderer::picture` lays an `Image` over the frame one to one (`gfx_picture_same_in_both_renderers`); the high byte of
a pixel says how much of the frame shows through. The menu is composed that way, so filtering and blending are the same
everywhere.

## Rules

- `windows.h` is included by `platform`, the Direct3D renderer, the setup, the launcher and `tests` only; everything else asks `platform/`, so that it builds on macOS too.
- Runs on Windows XP: `v141_xp`, 32 bit, static runtime, no import that XP lacks.
- Tests and screenshots are invisible: the window sits off all screens and never takes the focus.
- `tools/sauber.py --gate` holds the layers and the file sizes: no file may have more findings of a rule than `.sauber-basis.json` lists, and these numbers may only go down.

## Where things are

| I want to | Look at |
|---|---|
| add a command line switch or a setting | `app/main.cpp`, `parse`, or `engine/game/settings.cpp`, and in the same commit its control in `launcher/slavezero.cpp` |
| change how the mech moves | `engine/game/zplayer.cpp`, tested by `tests/test_player.cpp` |
| change how enemies or weapons behave | `engine/game/battle*.cpp` (`setup`, `weapons`, `shots`, `enemies`, `enemy_scripts`, `bosses`, `world`, `traffic`), tested by `tests/test_battle.cpp` |
| change what sets enemies off | `engine/game/messages.cpp` and the script's module, tested by `tests/test_battle.cpp` |
| read another file format | `engine/assets/` |
| change what something sounds like | `engine/game/battle_noises.cpp`, the `noise` calls; level sounds in `engine/audio/soundscape.cpp`, the reverb of the modern mode in `engine/audio/reverb.cpp`, tested by `tests/test_audio.cpp` |
| add a test | `tests/test_<module>.cpp`, `RE_TEST(name)` or `RE_TEST_DATA(name)` |
| build and test | `tools/build.py` and `tools/test.py` (runs cases in parallel), on macOS `tools/build-mac.sh -t`; format, lint, AddressSanitizer: `tools/check.py` |
| update the pictures and the progress chart of the README | `tools/shots.py` with `docs/images/shots.txt`, `tools/progress.py` |
