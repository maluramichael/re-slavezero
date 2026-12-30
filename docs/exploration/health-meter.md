[Exploration](../exploration.md)

## Health meters

The meter of a boss, a generator, a dropship, an endoskeleton or a base. The scripts hold it and let the program draw it once a tick: `DisplayHealthMeter`, `slavezero.exe` `0x00409970`, set up by `InitializeHealthMeter` (`0x00409940`). In the engine: `engine/game/health_meter.h` and `Hud::draw_events`.

Read from the program, places in a picture of 640x480:

- A number of the level shows it, another hides it. Hidden, it stands still. Each script sets the label just above the picture.
- The label (128x32) slides down one row a tick until its corner is at (10, 10). Only then the bar starts, empty, and grows to the health that is left at 1/600 of its full length a tick: five seconds from empty to full. Later it runs down to a lower health at the same speed.
- The bar (`i_hud_bosshealth`) starts at (45, 26). Its full length is a share of the width of the screen, see below. It is red below 0.333, yellow below 0.667 and cyan from there on, by the length it has at that moment.
- When the health is lower than the last time, the label doubles in size and turns red, and shrinks and pales back within 60 ticks. It grows about its middle.
- Label and bar are half transparent, and opaque for 30 ticks after a hit (the scripts set that time).

Measured on footage of the PC version: heights count in 1/640 of the width where the places count in 1/480 of the height. So the label is 32 rows high, the bar 32/3, of which the rim of its texture leaves about eight to see, and the growing label moves down a little. The program itself only passes the numbers on to the renderer. Shiva and the first generator, at 854x480 and 640x360, fit in place, width and speed.

| Script | Full length in percent of the screen |
|---|---|
| `zDestructible` | `Health Meter Screen Percentage` in `szDestructible.dat`, 95 without one (generators, Train Array, Nemesis: 90) |
| `zBoss1` to `zBoss5` | `Health Meter Screen Percentage` in `SlaveZero.dat` (90) |
| `zTitan` | word 24 (90) |
| `zShiva` | word 30 (25), shown by the number in word 28 |
| `zDropShip` | word 21 (90 and 95) |
| `zTrain` | word 16 (90) |
| `zHealthMeter` | word 12 (90) |
