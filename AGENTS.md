# For coding agents

re-slavezero is an unofficial fan-made engine for Slave Zero (1999), written from scratch in C++. It reads the data files of the player's own copy and has to behave like the original game. People read [CONTRIBUTING.md](CONTRIBUTING.md); this file is the short version for you, plus what you would otherwise search for.

## Hard limits

- Never add game files, original programs or decompiler output, also not renamed or translated line by line. Your user may decompile their own copy and you may read the result to understand the behaviour. Then write down in words what it does, and write new code from that, in the structure of this engine. Name program and address as the source, for example `zHyena.dll 0x100012b0`.
- Never download the game or ask for a download. Without game data, work with the tests that need none.
- Do not invent how the original behaves. Look in `docs/`, measure, or ask your user. Mark what is a guess as a guess, in the code comment and in the pull request.
- Do not claim a test, a level or a screenshot you did not run. Say what is untested.
- Do not open issues or pull requests without your user having read them.

## Build and test

| System | Command |
|---|---|
| Windows | `uv run --no-project python -I tools/build.py [test name]` builds and tests what your change can reach |
| macOS | `tools/build-mac.sh -t [test name]`, with AddressSanitizer: `-a -t` |
| Linux | `tools/build-linux.sh`, same switches ([docs/linux.md](docs/linux.md)) |
| Before a pull request | Windows `uv run --no-project python -I tools/check.py`, macOS `tools/check.sh`; everywhere `uv run --no-project python -I tools/check_files.py`; Windows also `uv run --no-project python -I tools/sauber.py --gate` |

Requirements: [docs/building.md](docs/building.md), [docs/macos.md](docs/macos.md). Tests that need game data skip themselves without it, so "passed" with many skipped cases says little about the game: report the number of skipped cases.

### Which tests a change needs (Windows)

`tools/test.py` picks them from the files you changed since `origin/master`, `--list` shows them. It runs each case in a process of its own, on at most half of the cores.

`uv run --no-project python -I tools/affected.py` lists the cases your change can break by what each case ran, each with its reason, `--run` builds and runs them, the push hook and `tools/check.py` run them too (`--explain <case>`, `--full`; how it chooses: the head of [tools/affected.py](tools/affected.py)).

| Change | Run |
|---|---|
| anything | `uv run --no-project python -I tools/test.py` (build first, `tools/build.py` does both) |
| movement, enemies, weapons, level flow | the same: the `replay_*` cases play recorded runs of every mission section again, in seconds |
| the autopilot (`engine/game/autopilot.*`) | no replay, they do not plan. Record the missions it can reach: `tools/test.py --record m05` |
| behaviour changed on purpose and a replay differs | record that mission again, commit the files in `tests/replays` |
| before a release | `tools/build.py --all`: every case, with all autopilot missions |

A replay names the first state that differs, every 900 steps (30 seconds of play). Recordings are made with the Release build of `tools/build.py` (v141_xp) and replayed in that build only, every other build skips them: v143 with AddressSanitizer already ends some sections elsewhere, from the last digit of a float on. They hold keys, mouse and end states, no game data.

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
| `tools/anvil_bump.py --to latest --cmd "<check command>"` | raises the anvil tag and puts the old one back if the command fails; always pass `--cmd`: Windows `uv run --no-project python -I tools/check.py`, macOS `tools/build-mac.sh -t` (without it a plain cmake build runs, which this repo refuses on Windows) |

Also useful: the list of features in `progress/features.txt`, the installer in [docs/installer.md](docs/installer.md), other projects and licenses in [docs/quellen.md](docs/quellen.md), the plan in [docs/plan.md](docs/plan.md).

## Code quality

Write simple, direct code that reads from top to bottom, and leave every place you work in a little cleaner than you found it. Read these two before larger work, they hold for all our game engines: [50 C++ mistakes and how to avoid them](https://github.com/maluramichael/anvil/blob/master/docs/cpp-rules.md) and [clean code](https://github.com/maluramichael/anvil/blob/master/docs/clean-code.md) (structure, managers, ECS, call chains, comments). What this file says about this project goes first.

- Search before you write: use or extend the helper that exists. The same logic or value in two places becomes one, when both change for the same reason.
- Do not let huge files and functions grow. Put new code into a file of its own and move out the part you work on, by topic.
- Every resource has one owner that frees it. No `new`, `delete` or `malloc`, a raw pointer never owns, every member has a value where it is declared.
- Game files, saves and network data are untrusted: check sizes, counts, offsets and nesting before you allocate, index or loop. Broken data throws an exception that names the file, it never crashes.
- No chains like `a->b()->c()->d()`: pass in what is needed. Name a class after what it does, not `Manager`, `Helper` or `Util`.
- A variable earns its line when it names something new, is used more than once or is expensive. No leftovers in the diff.
- A comment says only what the code cannot: a trap, a reason, the source of a fact, an oddity of the original. Never what the next line does. Comments get old, so read the code itself, and change or delete the comment together with the code.
- A clean-up changes no behaviour and gets its own commit. Anything larger or elsewhere: tell your user and suggest a pull request of its own.
- Changed a lot? Run the tests of the modules you changed and of those that use them, and compare with the state before. A test that passed before and fails now is yours to fix, not to adapt or skip.
- Everything others see is in English: code, names, comments, commits, branches, issues, pull requests, reviews, messages to other developers and their agents. What you talk about with your own user is up to you.

## Conventions the compiler does not tell you

- The original behaviour is the default or stays selectable. An improvement is an option.
- A new switch or setting gets its control in `launcher/slavezero.cpp` in the same commit.
- A new text that only the engine has gets its German, French, Italian and Spanish version in `engine/assets/language.*` in the same commit.
- `windows.h` only in `platform`, the Direct3D renderer, setup, launcher and tests. Windows XP has to keep working: 32 bit, no newer imports.
- Both renderers show the same picture. `gfx_d3d9_matches_soft` checks it.
- Windows, tests and `-shot` run unseen and silent (`SLAVEZERO_BACKGROUND=1`). A test never opens a visible window.
- Only `tools/oracle/` attaches to the running original. The engine has no hooks and loads no original DLL.
- Linux and macOS build with warnings as errors, also for implicit int to float conversions that MSVC accepts.
- A change to player movement ends the replays elsewhere and sends the autopilot other ways: record all missions again (`tools/test.py --record`).
- Code, comments, commit messages and new documentation in English. `docs/progress.*` and the status block in the README are generated, do not edit them.
- One topic per pull request. Clean-up of the code you touch belongs to it as its own commit, other clean-up does not ([Code quality](#code-quality)). Fill in the template, with screenshots when something can be seen.
