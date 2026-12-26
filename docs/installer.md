# Setup, portable zip and release

`re-slavezero-setup.exe` (sources in `setup/`) is a small Win32 program with one dialog, built like the engine (v141_xp, static runtime, subsystem 5.01). It carries `slavezero.exe`, the launcher, `LICENSE` and `NOTICE` as resources and no game files. No Inno Setup or NSIS.

## What it does

1. **Game folder.** Prefilled with the one the installed launcher uses, else the first of: GOG (`HKLM\SOFTWARE\GOG.com\Games\1207662553`, value `path`), Steam (uninstall key `Steam App 328470`, value `InstallLocation`), `%ProgramFiles%\Infogrames\Slave Zero` (the default in `install.ini` of the CD), a CD drive with the disc or its mounted image. "Browse..." picks another one.
2. **Check** (`setup/game_dir.cpp`): `Data\dat.zip`, `textures.zip`, `Gallery.zip`, `audio.zip`, `i_font_menu.txt` and `Missions\m00_startup.zip`, `m01_a.zip`, `m01_b.zip` must be there and not empty. A disc is taken instead of a game folder (next section). Without `Data\music.zip` or any speech archive (`vo.zip`, `vo_gr.zip` and so on) it installs and says that music or speech will be missing. No hashes: the engine reads data only, and other releases than the CD's are not measured.
3. **Target folder**, prefilled with the last one, else `%LOCALAPPDATA%\Programs\re-slavezero`. A full path, and never a folder that holds the game: our `slavezero.exe` would overwrite the original `SlaveZero.exe`, file names ignore the case.
4. **Install**, for the signed-in user only: the two programs, `LICENSE.txt`, `NOTICE.txt`, a copy of the setup, `launcher.ini` with the game folder, a Start menu shortcut to the launcher, a desktop shortcut if ticked, and the entry for "Apps and features" under `HKCU`.
5. **Uninstall**: programs, license files, log, `launcher.ini`, shortcuts and the entry go. Saves and `slavezero.ini` stay, and with them the folder. The setup copy deletes itself through a hidden `cmd` that waits for it to end.

Without a window: `/S [/game <folder or disc>] [/dir <folder>] [/desktop] [/lang <language>]` and `/S /uninstall`. Exit codes 0 ok, 1 failed, 3 no game data. Log: `%TEMP%\re-slavezero-setup.log`. For tests: `/testroot <folder>` puts program, shortcuts and desktop below that folder and the entry to `HKCU\Software\re-slavezero-test`; `/shot <file.bmp>` writes a picture of the window.

## Installing from the CD

The CD holds the game unpacked below `SETUP\InstData\GameData`: `COMMON` (data, missions, `szOptions.ini`, the prologue texts), `MUSIC\data\music.zip` and per language `<LANGUAGE>\data\vo*.zip`. The setup accepts the root of the drive (or of a copy of the disc) and the `COMMON` folder.

- **What is copied**, into `<install folder>\game` (about 250 MB): `Data`, `Missions`, `music.zip`, the speech of the chosen language (`Data\vo.zip`, `vo_gr.zip` and so on) and its prologue (`prologue.txt`, `GermanPrologue.txt` and so on) under their names on the disc, and `szOptions.ini` with `[Localization] Version` set to that language. A copy over an older one removes what only the older one had. Not the original's program and libraries. `launcher.ini` points to this folder.
- **Language**: English, German, French, Italian or Spanish, in the window or with `/lang english|german|french|italian|spanish`; else the language of Windows, else the first on the disc. It sets what the engine takes from `szOptions.ini`: texts of menu and missions, speech and prologue. The setup's own window and the launcher are English. A copy made by an earlier version (speech as `vo.zip`, `Version=0`) keeps its speech and prologue and has English texts until `Version` is changed. The non-English speech archives of the CD lack 53 to 65 of the 568 English files; such a line is silent.
- **Uninstall** removes the files listed in `game\copied-files.txt` and the folders if nothing else lies in them.
- A `game` folder that holds a game this setup did not copy is never written to.
- While it copies, the window shows the percentage and "Cancel" stops it.

The CD's own installer is InstallShield 5. Tried on Windows 11 23.12.2026 without admin rights (`__COMPAT_LAYER=RunAsInvoker`, on a hidden desktop): it asks for the language and then stops with "Setup is unable to find a hard disk location to store temporary files ... Error 101", also in the compatibility modes NT 4 and Windows 2000. With admin rights, which a double click asks for, it was not tried.

## Portable zip

`re-slavezero-<version>-portable.zip` holds `re-slavezero\` with the two programs, `LICENSE.txt`, `NOTICE.txt` and `README.txt` (`setup/portable-readme.txt`). No registry, no Start menu.

## Release

The version is `project(slavezero VERSION ...)` in `CMakeLists.txt`. `uv run --no-project python -I tools/release.py` tags the pushed `master` with it; `.github/workflows/build.yml` then runs `tools/check.ps1 -Full`, builds, checks the setup for Windows XP (`tools/xp_check.py`) and makes the GitHub release with `tools/release-notes.md`.

## Tests

`setup_accepts_only_a_game_folder` (no game data) and `setup_installs_starts_and_uninstalls`: refuses a folder without the game (exit 3) and a game folder as target (exit 1), installs into an empty folder, uninstalls without a trace, installs again, plays two seconds of `m01_a` through the installed launcher, uninstalls and keeps the save. `setup_copies_a_disc` (no game data) checks detection, languages, copy, cancel and removal on a made-up disc; `setup_installs_from_a_disc` builds the CD's layout from the game data with hard links, installs from it, plays `m01_a` with music and speech and uninstalls down to the save.

## Open

- Not run on a real Windows XP, only the import check.
- GOG release (installer 2.1.0.13, listed with `innoextract` 23.12.2026, not installed): `Data` and `Missions` hold the same 115 file names as the CD, speech in all five languages, and its game id is 1207662553. The Steam release is not checked.
