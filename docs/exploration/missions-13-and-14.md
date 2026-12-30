[Exploration](../exploration.md)

## Missions 13 and 14

Read from the script DLLs of the original; the engine files name the addresses.

- **zBloodKnight** (mission 14): runs up to the player, jumps at one of the three mech points the ghost spider uses and
  drains health while it hangs there. It dodges sideways when aimed at. Parachute knights wait for a number.
- **zBoss4, Maloar** (m13_c): holds 200 units distance, strafes, shoots one ball of dark matter per attack. Closer than
  180 units, or shot at once it is down to "Phase Health", it shifts to one of `h_phase1..4` and burns with the beam
  from its mouth. At half health the gun breaks and drops the Dark Matter rifle (item 18). Each number 9120 lets a
  small spider (`h_recluse_01`, settings `[zBlackWidow (Recluse)]`) out of the gun.
- **zDMATRifle** (item 18, an energy gun): while fire is held it takes ten energy every half second, at most eight
  times; on release it fires one ball whose damage and blast are ten per step taken.
- **Simplified:** Maloar's head is not turned after the player and its beam has no hit effect; a spider comes out
  straight onto the floor.
- **Open:** the autopilot gets through m14_a and m14_b; m14_c and mission 13 are not proven.
