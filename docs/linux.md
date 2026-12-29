# Linux build (native, SDL2)

The engine and its launcher build natively on Linux with gcc or clang and SDL2, from the same POSIX and SDL2 platform parts as macOS ([macos.md](macos.md)). There is no download yet, you build it yourself.

## Build and start

Requirements: cmake 3.20 or newer, a C++17 compiler, SDL2 with development headers. The list of the CI for Ubuntu 24.04:

```
sudo apt-get install -y cmake clang libsdl2-dev libgl1-mesa-dev libfreetype-dev libfontconfig1-dev libpng-dev
```

```
sh tools/build-linux.sh -t                       # builds into .local/bin-linux and runs the tests
cp .local/bin-linux/slavezero .local/bin-linux/re-slavezero-launcher ~/Games/slavezero/
~/Games/slavezero/re-slavezero-launcher          # the launcher, Play starts the game
~/Games/slavezero/slavezero                      # the game without the launcher
```

The first configure downloads anvil (shared code) and zlib. The tests run unseen and silent with SDL's dummy drivers, so they need no screen; a hidden game started by hand without a screen needs `SDL_VIDEODRIVER=dummy` too.

Game folder: `Data` and `Missions` of your own game, for example the folder `tools/setup.py` makes on Windows, copied to `~/Games/slavezero`. The tests take `SLAVEZERO_GAME_DIR`, else `.local/game` of the main work tree, else that folder. `JOBS=4` lowers how much is built and tested at once.

## Launcher

`re-slavezero-launcher` is the launcher of Windows and macOS with the same pages and files. It finds the game data beside itself and starts `slavezero` from its own folder. Browse opens the folder dialog of `zenity` or `kdialog`; without either, type the folder.

## What was tried

The CI (`.github/workflows/platforms.yml`) builds with clang on Ubuntu 24.04 and runs the tests without game data.

On Arch Linux (gcc 16, sdl2-compat over SDL3) it builds without warnings, the launcher tests pass with game data, including the start of the game with the chosen settings, and the launcher finds the data beside it. All of this ran without a window on the screen.

Not tried: a visible window, fullscreen, mouse look, audible sound, Wayland, the folder dialog. Nobody has played it on Linux yet.

## Open

- No setup, no package, no entry in the menu of the desktop.
- No Direct3D: always the software renderer.
