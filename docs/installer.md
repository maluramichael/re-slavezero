# Setup, portable zip and release

`re-slavezero-setup.exe` (sources in `setup/`) is a small Win32 program with one dialog, built like the engine (v141_xp, static runtime, subsystem 5.01). It carries `slavezero.exe`, the launcher, `LICENSE` and `NOTICE` as resources and no game files. No Inno Setup or NSIS.

## What it does

1. **Game folder.** Prefilled with the one the installed launcher uses, else the first of: GOG (`HKLM\SOFTWARE\GOG.com\Games\1207662553`, value `path`), Steam (uninstall key `Steam App 328470`, value `InstallLocation`), `%ProgramFiles%\Infogrames\Slave Zero` (the default in `install.ini` of the CD). "Browse..." picks another one.
2. **Check** (`setup/game_dir.cpp`): `Data\dat.zip`, `textures.zip`, `Gallery.zip`, `audio.zip`, `i_font_menu.txt` and `Missions\m00_startup.zip`, `m01_a.zip`, `m01_b.zip` must be there and not empty. Without `Data\music.zip` or `vo.zip` it installs and says that music or speech will be missing. No hashes: the engine reads data only, and other releases than the CD's are not measured.
3. **Target folder**, prefilled with the last one, else `%LOCALAPPDATA%\Programs\re-slavezero`. A full path, and never a folder that holds the game: our `slavezero.exe` would overwrite the original `SlaveZero.exe`, file names ignore the case.
4. **Install**, for the signed-in user only: the two programs, `LICENSE.txt`, `NOTICE.txt`, a copy of the setup, `launcher.ini` with the game folder, a Start menu shortcut to the launcher, a desktop shortcut if ticked, and the entry for "Apps and features" under `HKCU`.
5. **Uninstall**: programs, license files, log, `launcher.ini`, shortcuts and the entry go. Saves and `slavezero.ini` stay, and with them the folder. The setup copy deletes itself through a hidden `cmd` that waits for it to end.

Without a window: `/S [/game <folder>] [/dir <folder>] [/desktop]` and `/S /uninstall`. Exit codes 0 ok, 1 failed, 3 no game data. Log: `%TEMP%\re-slavezero-setup.log`. For tests: `/testroot <folder>` puts program, shortcuts and desktop below that folder and the entry to `HKCU\Software\re-slavezero-test`; `/shot <file.bmp>` writes a picture of the window.

## Portable zip

`re-slavezero-<version>-portable.zip` holds `re-slavezero\` with the two programs, `LICENSE.txt`, `NOTICE.txt` and `README.txt` (`setup/portable-readme.txt`). No registry, no Start menu.

## Release

The version is `project(slavezero VERSION ...)` in `CMakeLists.txt`. `pwsh -File tools/release.ps1` tags the pushed `master` with it; `.github/workflows/build.yml` then builds, checks the setup for Windows XP (`tools/xp_check.py`) and makes the GitHub release with `tools/release-notes.md`.

## Tests

`setup_accepts_only_a_game_folder` (no game data) and `setup_installs_starts_and_uninstalls`: refuses a folder without the game (exit 3) and a game folder as target (exit 1), installs into an empty folder, uninstalls without a trace, installs again, plays two seconds of `m01_a` through the installed launcher, uninstalls and keeps the save.

## Open

- Not run on a real Windows XP, only the import check.
- GOG and Steam releases: the folders come from their ids, their file layout is not checked against our list.
- Installing straight from the CD (copying the data, with music and speech from their own folders) does not exist yet: run the game's installer first.
