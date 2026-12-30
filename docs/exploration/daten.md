[Exploration](../exploration.md)

## Daten

| Archiv | Inhalt |
|---|---|
| `Data/textures.zip` | 1552 `.tex` |
| `Data/Gallery.zip` | 661 `.con`, 21 `.reg`, 1 `.bp` (Modelle, vermutet) |
| `Data/dat.zip` | 13 `.dat`, übersetzte Fassungen der INI-Dateien |
| `Data/audio.zip`, `ambient.zip` | `.wav` und `.wv2` |
| `Missions/*.zip` | 51 Archive: je Abschnitt `.reg`, `_uberchunk.con`, `blueprint.bp` |

Alle Archive sind gewöhnliche ZIP-Dateien, die Einträge liegen teils gespeichert, teils gepackt.

## Easy, Medium and Hard

Read from `slavezero.exe`, `zButton.dll` and the files, in the engine: `battle_tables` and `Hud`.

- `Data/dat.zip` holds one whole table for each difficulty: `SlaveZeroEasy.dat`, `SlaveZero.dat` (Medium), `SlaveZeroHard.dat`. All three have the same 84 sections. `SlaveZeroMulti.dat` is that of a game with others (`slavezero.exe` `0x00407920` picks the name).
- The choice **replaces** the table, it does not override single keys: `ChangeDifficultyLevel` (`0x004081e0`) empties the slot and loads the other file. A key that file lacks gets the default of the script that asks, never the value of Medium.
- The buttons of the menu send 1 for Easy, 0 for Medium, 2 for Hard (`zButton.dll` `0x10004abd`, `0x10004ae6`, `0x10004b0f`).
- A saved game holds the number: `0x004360e0` writes it, `0x00436dc0` calls `ChangeDifficultyLevel` with it on loading.
- `SZoptions.ini` has `Game Difficulty` too, but reads and writes it as a switch (`0x0040b69a`, `0x0040abc7`): Hard comes back as 1, which is Easy. It has no effect on a new game, since the menu asks each time. The engine does not read it.
- What differs: health, damage and pauses between shots of nearly all enemies and bosses, what pickups of ammunition hold (Easy 80 slugs, 70 energy, 20 rockets; else 60, 50, 12) and the damage of a few guns of the player. Not every value rises with the difficulty: an industrial widow's shot does 0.75, 2.5 and 1.5, a wolf spider has 60, 160 and 100 health. The files say so and the engine leaves it.
- Lines Easy and Hard lack, with the default of the script: `Hand Attack Range` 50 and `Punch Damage` 2 of `zTitan` (`0x100014df`, `0x100018bf`), `Death Sound` `v_m99_death` of `zAPC` (`0x1000167a`), all as in Medium, and `Phase1 Health` 10 of `zBoss3` (`0x10003b4b`), which is 1100 in Medium. `Attack Mode 2 Min Health` and `3` of `zBoss5` stand only in Easy and Hard, and no script asks for them.
