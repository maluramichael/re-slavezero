# Launcher

`re-slavezero-launcher` is the launcher of [anvil](https://github.com/maluramichael/anvil) with the controls of
`launcher/slavezero.cpp` (function `declare`). "Play" and "Save" write what was changed.

## Files

The sections named below are how the launcher files the keys; the engine ignores them.

| File | Where | What is in it |
|---|---|---|
| `slavezero.ini` | beside the program | every setting below, under the key names of `szOptions.ini`; read after it, so it wins. The game's options menu writes the same file. `szOptions.ini` is never changed |
| `launcher.ini` | beside the launcher, in the user folder if that cannot be written | the game folder (`[launcher] data`) |

## Game

| Control | What it does | Key in `slavezero.ini` |
|---|---|---|
| Skip movies | starts without the films | `[Video] Skip Movies` |
| Modern controls | Space jumps too, V changes the view, F5 and F9 save and load, mouse up looks up | `[Controls] Modern Controls` |
| First person view | first person camera (3 on, 0 off) | `[Controls] Fly Mode` |
| Key of the settings menu | F1 to F12 | `[Controls] Menu Key` |

## Picture

| Control | What it does | Key in `slavezero.ini` |
|---|---|---|
| Fullscreen (borderless) | window over the whole screen | `[Video] Fullscreen` |
| Resolution | render lines, or automatic | `[Video] Resolution` |
| Widescreen | a wider window shows more instead of black bars | `[Video] Widescreen` |
| Gamma | 1 is off, the original has 1.866667 | `[Video] Gamma` |
| Bump mapping | relief on the mech's armour, off in the original | `[Video] Master Bumpmapping` |
| Renderer | automatic, Direct3D 9 or software | `[Video] Renderer` |
| Performance display | off, small or detailed, Ctrl+F11 in the game | `[Video] performance_display` |
| Corner of the display | where the performance display stands | `[Video] performance_corner` |

## Sound

| Control | What it does | Key in `slavezero.ini` |
|---|---|---|
| Sound | all sound | `[Audio] Audio On` |
| Music | music | `[Audio] Music On` |
| Ambient sound | noises of the surroundings | `[Audio] Ambient On` |
| Music volume | 0 to 1 | `[Audio] Music Volume` |
| Effects volume | 0 to 1 | `[Audio] SFX Volume` |
| Reverb | rooms echo; needs Modern controls | `[Audio] Reverb` |

## Controls

| Control | What it does | Key in `slavezero.ini` |
|---|---|---|
| Invert mouse | mouse up looks down | `[Controls] Invert Mouse` |
| Mouse speed | 0.25 to 3 | `[Controls] Mouse Sensitivity` |
| Move, Look and Fight keys | up to three keys or mouse buttons for each action | `[Controls] <ACTION>_1` to `_3`, for example `FIRE1_1` |

## Cheats and developer switches

The check "Teleporter for testers" (`[Testing] Cheats`), on the page "Workshop", adds a teleporter to the settings menu
of the game that takes you into every mission. The rest of that page holds switches for one start, which are never
stored. All developer switches work on the command line too: [building.md](building.md).
