# Help us test

re-slavezero is an unofficial fan-made engine for Slave Zero, and it gets better with every fan who tries it. You need your own copy of the game and an evening. No code, no tools. The best testers are people who remember how Slave Zero felt.

The automated tests know that a mission can be won. They do not know whether the mech feels right. That is what we ask you for.

## How it works

1. Install the [latest release](https://github.com/maluramichael/re-slavezero/releases/latest) and point it to your game ([manual](manual.md)).
2. Pick a mission from the table. To get there, turn on "Teleporter for testers" under Workshop in the launcher, start the game and press F10: the tab Teleporter takes you to any section, from the main menu or out of a mission. You choose whether you keep your weapons, start as in a new game or get everything.
3. Play it next to the original: the real game if you can run it, otherwise the video.
4. [Open an issue](https://github.com/maluramichael/re-slavezero/issues/new) and tell us what differs. "Everything felt right" is a useful report too.

You do not have to finish a mission. Ten minutes in one level, looked at closely, help more than a quick run through all of them.

## Missions

| Mission | Levels | Video |
|---|---|---|
| 1 Comm Tower | `m01_a`, `m01_b` | [2:14](https://www.youtube.com/watch?v=knR6zvpDl_0&t=134s) |
| 2 Lower City | `m02_a`, `m02_b` | [5:36](https://www.youtube.com/watch?v=knR6zvpDl_0&t=336s) |
| 3 Lab Attack | `m03_a`, `m03_b`, `m03_c` | [9:33](https://www.youtube.com/watch?v=knR6zvpDl_0&t=573s) |
| 4 Sewer War | `m04_a`, `m04_b` | [17:12](https://www.youtube.com/watch?v=knR6zvpDl_0&t=1032s) |
| 5 Escort Run | `m05_a`, `m05_b` | [22:34](https://www.youtube.com/watch?v=knR6zvpDl_0&t=1354s) |
| 6 Escort Run, the boss | `m06_a` | [31:46](https://www.youtube.com/watch?v=knR6zvpDl_0&t=1906s) |
| 7 Trainwreck | `m07_a`, `m07_b`, `m07_c` | [36:16](https://www.youtube.com/watch?v=knR6zvpDl_0&t=2176s) |
| 8 Embryos | `m08_a`, `m08_b`, `m08_c` | [43:17](https://www.youtube.com/watch?v=knR6zvpDl_0&t=2597s) |
| 9 High Climb | `m09_a`, `m09_b`, `m09_c` | [48:45](https://www.youtube.com/watch?v=knR6zvpDl_0&t=2925s) |
| 11 Dropships | `m11_a`, `m11_b`, `m11_c` | [54:50](https://www.youtube.com/watch?v=knR6zvpDl_0&t=3290s) |
| 12 Exo Rescue | `m12_a`, `m12_b`, `m12_c` | [1:03:39](https://www.youtube.com/watch?v=knR6zvpDl_0&t=3819s) |
| 13 DMAT Rifle | `m13_a`, `m13_b`, `m13_c` | [1:12:45](https://www.youtube.com/watch?v=knR6zvpDl_0&t=4365s) |
| 14 Upper City | `m14_a`, `m14_b`, `m14_c` | [1:24:58](https://www.youtube.com/watch?v=knR6zvpDl_0&t=5098s) |
| 15 Apocalypse | `m15_a`, `m15_b`, `m15_c` | [1:30:54](https://www.youtube.com/watch?v=knR6zvpDl_0&t=5454s) |

Missions 11 to 15 are new in release 0.3.2 and need testing most. You can probably play almost all of the game, from Comm Tower to the credits: our autopilot gets through everything but mission 13 and `m14_c` (the end of mission 14), partly with extra health and ammo or weaker bosses. There is no mission 10. The video and the screens of the game count without the gap: their mission 10 is our 11, and so on to their 14, our 15.

## What to look at

**Feel.** Is the mech as heavy as you remember? Do walking, turning, jumping and landing have the right weight? Does the camera follow the way it did? Does aiming feel too fast, too slow, too smooth?

**Speed.** How long does the mech take from one landmark to the next? How fast do enemies, cars and shots move? How quickly does a weapon fire?

**Health and damage.** How many shots does an enemy take, with which weapon? How much health and ammunition does a hit cost you, and how much does a pickup give back? Read the numbers off the HUD, in the original and here.

**Mechanics.** Weapon changes, rockets, stomping, pickups, doors, lifts, destructible buildings. Does anything work that should not, or the other way round?

**Enemies.** Are they in the same places, in the same number? When do they notice you, and what do they do then? How does a boss fight run?

**The mission.** Goals, camera scenes, radio messages, music and sounds: at the right moment, in the right order? Do winning and losing work?

**Languages.** The CD has English, German, French, Italian and Spanish. Play in yours: are texts, speech and prologue in the right language? Is anything cut off, missing, left in English, or are letters with accents broken? Do the few texts we translated ourselves read naturally?

## What a good report has

- the level and roughly where you were
- what happens here, and what the original does
- how you know: the real game (which version), a video with the time, or your memory. Memory is fine, just say so
- a screenshot or a short clip if something can be seen
- the version of the engine (bottom left in the launcher), your system, and whether your game is the CD, GOG or Steam version
- the language, the difficulty (Easy, Medium or Hard) and whether you used modern or classic controls

Numbers beat adjectives, but a feeling is a start. "The jump seems too short" is enough for us to go and measure it. If you can measure it yourself: "from the ramp to the gate, 9 seconds in the original, 7 here".

Please do not attach files of the game. Screenshots and clips are fine.

Whoever sends a report that helps gets a place with their avatar in the [README](../README.md#contributors), if they like. Just say so in the issue.

## Also wanted

- Does it run with the GOG or the Steam version?
- Does it run on a real Windows XP machine?
