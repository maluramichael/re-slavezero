# For coding agents

re-slavezero is a new engine in C++ for Slave Zero (1999). It reads the data files of the player's own copy and has to behave like the original game. People read [CONTRIBUTING.md](CONTRIBUTING.md); this file is the short version for you, plus what you would otherwise search for.

## Hard limits

- Never add game files, original programs or decompiler output, also not renamed or translated line by line. Your user may decompile their own copy and you may read the result to understand the behaviour. Then write down in words what it does, and write new code from that, in the structure of this engine. Name program and address as the source, for example `zHyena.dll 0x100012b0`.
- Never download the game or ask for a download. Without game data, work with the tests that need none.
- Do not invent how the original behaves. Look in `docs/`, measure, or ask your user. Mark what is a guess as a guess, in the code comment and in the pull request.
- Do not claim a test, a level or a screenshot you did not run. Say what is untested.
- Do not open issues or pull requests without your user having read them.

## Build and test

| System | Command |
|---|---|
| Windows | `uv run --no-project python -I tools/build.py [test name]` builds and tests |
| macOS | `tools/build-mac.sh -t [test name]`, with AddressSanitizer: `-a -t` |
| Before a pull request | Windows `pwsh -File tools/check.ps1`, macOS `tools/check.sh`; everywhere `uv run --no-project python -I tools/check_files.py` |

Requirements: [docs/building.md](docs/building.md), [docs/macos.md](docs/macos.md). Tests that need game data skip themselves without it, so "passed" with many skipped cases says little about the game: report the number of skipped cases. The full run with data plays whole missions and takes long; run the tests of your module first.

See a change without opening a window (needs game data):

```
slavezero -data <game folder> -level m01_a -autopilot 60 -shot picture.bmp
slavezero -data <game folder> -level m01_a -camera x,y,z,yaw,pitch -shot picture.bmp
```

The second one shows only the level, no enemies. Look at the picture before you say it is right.

## Where things are

| Folder | |
|---|---|
| `engine/assets/` | readers for the game files |
| `engine/game/` | player, enemies, weapons, missions |
| `engine/menu/`, `engine/audio/` | menu, sound |
| `app/`, `launcher/`, `setup/` | command line, launcher, installer |
| `tests/` | `test_<module>.cpp`, `RE_TEST(name)`, with game data `RE_TEST_DATA(name)` |

[docs/architecture.md](docs/architecture.md) has the table "I want to ... look at ...". Known facts about the original are in [docs/exploration.md](docs/exploration.md) (formats, programs, menu, sound, languages) and [docs/spielwissen.md](docs/spielwissen.md) (missions, weapons, enemies), both partly in German. What works and what is missing: [docs/progress.md](docs/progress.md).

Tools, all in Python with `uv run --no-project python -I <tool>`:

| Tool | For |
|---|---|
| `tools/setup.py <image of the CD>` | unpacks the game data to `.local/game` |
| `tools/formats.py` | checks the containers of the game data |
| `tools/oracle.py <scenario>` | takes comparison pictures from the running original, Windows ([docs/oracle.md](docs/oracle.md)) |
| `tools/sounds.py sound_m01_a` | compares the sound with the original, first run `tools/oracle.py sound_m01_a` |
| `tools/sound_triggers.py [--silent] [level]` | which sound plays when, and what sends it |
| `tools/shots.py` | takes the gallery again, list in `docs/images/shots.txt`; needs `uv run --no-project --with pillow` |
| `tools/xp_check.py <setup.exe>` | finds imports Windows XP does not have |

Also useful: the list of features in `progress/features.txt`, the installer in [docs/installer.md](docs/installer.md), other projects and licenses in [docs/quellen.md](docs/quellen.md), the plan in [docs/plan.md](docs/plan.md).

## Conventions the compiler does not tell you

- The original behaviour is the default or stays selectable. An improvement is an option.
- A new switch or setting gets its control in `launcher/slavezero.cpp` in the same commit.
- A new text that only the engine has gets its German, French, Italian and Spanish version in `engine/assets/language.*` in the same commit.
- `windows.h` only in `platform`, the Direct3D renderer, setup, launcher and tests. Windows XP has to keep working: 32 bit, no newer imports.
- Both renderers show the same picture. `gfx_d3d9_matches_soft` checks it.
- Windows, tests and `-shot` run unseen and silent (`SLAVEZERO_BACKGROUND=1`). A test never opens a visible window.
- Only `tools/oracle/` attaches to the running original. The engine has no hooks and loads no original DLL.
- Linux and macOS build with warnings as errors, also for implicit int to float conversions that MSVC accepts.
- After a change to player movement run all mission tests (`battle_autopilot`), the autopilot then takes other ways.
- Code, comments, commit messages and new documentation in English. `docs/progress.*` and the status block in the README are generated, do not edit them.
- One topic per pull request, no unrelated clean-up. Fill in the template, with screenshots when something can be seen.
