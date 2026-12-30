[Exploration](../exploration.md)

## The SovKhan and the end credits (M15)

`zBoss5.dll`, values in `[zBoss5]` of `SlaveZero.dat`. In the engine: `engine/game/zboss5.*`, `Battle::sovkhan`.

- Starts on 9200. He walks the circle of `a_boss5_path` round the middle of the arena and turns about when the player is behind him (yaw window `0x100044a0`). Stages (`0x10001c70`): 1000 damage sends 667, 2000 more sends 668, each one faster (paths and animations at 1, 1.25, 1.5). Death sends 46, the outro director.
- Attacks after a pause (`0x10003030`): near the blow on the ground, on the podium (5625 to 5627) rockets, below 3000 health the beam from his mouth, else slugs or rockets. Below 75 and below 25 health once each the dark matter storm, which sends 9106. A foot (`0x10004160`) does 100 damage, which kills.
- The file has two lines `Shot Delay Min` (1.0 and 4.0) and no `Shot Delay Max`.
- Only 9106 is ever sent by him. The other pillars (9107 to 9111) and the lines 9100, 9102, 9103 have no sender we found, so the engine leaves them.
- Credits: level `credits`, `[Main Options]` maps `M15_D` to it. Its director sends 17502, on which `wHud.dll` (`0x10002870`, parser `0x100025f0`) scrolls `credits.txt` or the language's file. The engine takes the file's `#scrollspeed` as it is (the prologue's is doubled after recordings; the credits were not compared). Afterwards it returns to the menu and writes `Campaign Finished=1` into `slavezero.ini`; how the original marks it is not known.

Engine simplifications: one upright cylinder for hits with the head on top, the blow on the ground does not throw the mech back, rockets leave the four launchers in turn (the original uses 1, 3, 3, 4).
