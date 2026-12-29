> [!WARNING]
> **Brand new and barely tested.** We are pushing hard to get this playable, so expect bugs, crashes and things that feel wrong.
>
> **How far can you play?** Probably almost all of it, from Comm Tower to the credits. Our autopilot gets through everything but mission 13 and the end of mission 14, partly with extra health and ammo or weaker bosses. No multiplayer.
>
> **Testers and helpers wanted.** Do you remember how Slave Zero felt? Play a level next to the original and tell us what is off: the weight of the mech, speeds, health and damage, enemies, or the texts and speech in your language. You need your copy of the game, no code. [How to help with testing](https://github.com/maluramichael/re-slavezero/blob/master/docs/testing.md), or come and say hi on [Discord](https://malura.de/go/discord?ref=re-slavezero).

All our rebuilds of classic games: [games.devnetik.de](https://games.devnetik.de)

This release fixes a start error with some editions of the game and adds the missions after the ninth, up to the end credits. You need your own copy of Slave Zero; no game data is included.

**Install:** download `re-slavezero-setup.exe` and run it. It looks for your game (GOG, Steam, the CD's default folder), takes it straight from the CD, or asks for the folder with `Data` and `Missions`, and installs for your user only, without admin rights. Windows SmartScreen may warn about the unsigned file: "More info", then "Run anyway".

**Or** unpack the portable zip anywhere you can write to, but not into the folder of the game, and start `re-slavezero-launcher.exe`.

Updating: install over the old version. Your settings and chosen keys stay. A game saved in the middle of a section with an older version starts that section again, with the weapons you had.

**We need testers.** Play a level next to the original and tell us what is off: speed, health, feel, enemies, sound, your language. No code needed. [How to help](https://github.com/maluramichael/re-slavezero/blob/master/docs/testing.md)

**New in 0.3.2**

- The game starts with editions that lack the publisher's logo. Before, it stopped with "missing in the game data: i_logo_infogrames_small.tex" ([#1](https://github.com/maluramichael/re-slavezero/issues/1)).
- Missions 11 to 15 with their bosses, the Dark Matter rifle and the end credits. Mission 13 and the last section of mission 14 have not been played through yet: tell us if you get stuck there. There is no mission 10 in the game data.
- Glares of lamps and flares face the camera.
- The launcher remembers the size of its window and comes up above the other windows.

**Not there yet:** difficulty levels, missile lock-on, picking up and throwing things, the boss arrows on the HUD, multiplayer.

**Not tested:** the GOG and Steam releases (the engine is developed against the CD version), a real Windows XP machine. If you have one of them, tell us how it went.
