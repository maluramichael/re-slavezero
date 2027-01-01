# Manual

re-slavezero is an unofficial fan-made engine for Slave Zero. It brings no game files, you play with your own copy of the game.

## Install

Get `re-slavezero-setup.exe` from the [latest release](https://github.com/maluramichael/re-slavezero/releases/latest) and run it. It looks for your game (the GOG or Steam release, the default folder of the CD's installer, or the CD itself) or asks for the folder with `Data` and `Missions`. With the CD in the drive, or its image mounted, you do not need the game's own installer: the setup copies the game data (about 250 MB) next to the engine, with texts, speech and prologue in English, German, French, Italian or Spanish. An installed game of the original plays in the language its `szOptions.ini` names (`[Localization] Version`). It installs the engine and the launcher to `%LOCALAPPDATA%\Programs\re-slavezero` for your user, without admin rights, with a Start menu entry and, if you like, a desktop shortcut. Windows SmartScreen may warn about the unsigned file: "More info", then "Run anyway".

Uninstall it under "Apps and features" (or with the button in the setup). Your saves and `slavezero.ini` stay.

Instead of the setup you can unpack `re-slavezero-<version>-portable.zip` anywhere you can write to, but not into the folder of the game (our `slavezero.exe` would overwrite the original), and start the launcher.

The GOG and Steam releases are not tested, the engine is developed against the CD version. The CD's own installer from 1999 is not needed: on Windows 11, run without admin rights, it stopped with "Error 101" (with them it was not tried). Details of the setup: [docs/installer.md](installer.md).

## Launcher

![The launcher: the title picture with Play, five groups of settings and the game folder](images/launcher.png)

`re-slavezero-launcher.exe` shows the title picture with Play and one card for each group of settings (Game, Picture, Sound, Controls, and Workshop with the switches for one start). It has a control for every setting, key and command line switch. It looks for an installed copy (GOG, Steam, the CD's default folder), and "Browse" names another folder with `Data` and `Missions`. Beside an open group of settings stands the spine of the game's case: a click on it, "Back" or Esc leads back. Keys and mouse buttons are bound by pressing them, Backspace clears one.

"Play" and "Save" write what was changed to `slavezero.ini` next to the program, where the game's own options menu keeps its settings too. Keys changed here win over those of `szOptions.ini`, which stays as it is. The launcher remembers the game folder; every Workshop switch is for one start.

It can be driven without a mouse: `-data <folder>`, `-ini <file>`, `-set <id>=<value>` (the key or switch a control stands for, such as `-set "Music On=0"` or `-set -res=1600x1200`), `-save`, `-play`, `-tab <game|picture|sound|controls|workshop>`, `-shot <png>` (a picture of the window), `-size <width>x<height>`, `-background`, `-quit`.

## Controls

In the menu the mouse or the arrow keys select (left and right change a value on the options pages), Tab moves between the buttons of a list, Enter or a click activates, Esc goes back.

In the mission the keys are those of the `[Controls]` section of your `szOptions.ini`, by default: W and S walk, A and D strafe, E jumps, arrows turn and look, End looks ahead again. The mouse turns and looks. Left mouse fires (or punches what is right in front), right mouse fires rockets, F stomps, C changes to the energy weapon. Esc opens the menu of the mission, where the game can be saved into named slots and loaded again. Ctrl+6 quick saves and Ctrl+7 loads that, with modern controls also F5 and F9. The quick save is also written when a new section starts, and the load list shows it first. Saves lie next to the program: `slavezero.sav` and `savegame01.sav` to `savegame99.sav`.

## Options

Easy, Medium and Hard under New Game do not differ yet.

The options menu sets the resolution under Video: "auto" draws the picture as large as it is shown and starts in a window of the largest whole multiple of 640x480 that fits the screen; a fixed size (640x480, the original's default, up to 1920x1440) gives the window that size. `-res` does the same for one start and takes any size, also off screen for `-shot`. "Widescreen" (off unless turned on) fills a wider window with more of the mission to the left and right, with the HUD at the edges; menus stay in the middle and the start screen keeps its black bars. A `-res` wider than 4:3 turns it on for that start.

F10 opens a small settings menu anywhere, in the main menu and in a mission, which stands still meanwhile. Arrows or the mouse change a value, Page Up and Page Down the tab, Esc or F10 closes it. Another F key can be chosen there or in the launcher. In a mission the tab "Saves" writes the quick save and loads it or one of the named saves (the last twelve, the menu behind Esc lists them all). Nothing can be saved there while a camera scene runs or after the mech is destroyed. With "Teleporter for testers" on (launcher, Workshop) it has one more tab, which takes you into every section of every mission. A jump does not write the quick save, the next section you reach by playing does. Mission 13 and the end of mission 14 have not been played through yet.

Ctrl+F11 switches the performance display: off (the default), small (frames per second), detailed (also the frame time, the slowest 1 % and a curve). Its corner is chosen in the F10 menu or the launcher. It is drawn over the window only, never into screenshots or recordings.

Everything the launcher sets can also be changed while the game runs, from the main menu and from the menu of a mission, and counts at once: Video has Gamma, Bump Mapping and Renderer (Direct3D 9 or software) next to the settings above, and Controls > Configure Controls binds the keys (select an action, then press the new key; a key does one thing only, Esc keeps the old one). `-renderer` and `-controls` win over the menu's settings for one start.

`-controls modern` (the default) adds Space to jump and makes mouse up look up; `-controls classic` keeps the file as it is, including its `Invert Mouse` setting.

## Known gaps in the sound

The sound has had one comparison with the original: own shots, steps and landing match, the music is louder and the radio messages are quieter than there ([details](exploration.md), German).
