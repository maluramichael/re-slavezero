[Exploration](../exploration.md)

## Menü im Spiel und Listen der Plätze

Stand 20.12.2026, gemessen an Bildern des Originals (Szenario `pause_menu`), umgesetzt in `engine/menu/`.

- Die Objekte stehen in `r_gameMenuIncludeRegion.reg` der Missionen (`main_*`, `save_game*`, `load_game*`, `*_listbox`, `menu_origin`).
- Einträge: Resume Game, Restart Level, New Game, Load Game, Save Game, Multiplayer, Options, Quit, mittig, mit Hilfetext. Das Spiel dahinter ist stark abgedunkelt (gemessen 7 bis 27 % der Helligkeit), ohne HUD.
- Listen: rechts der Kasten (x 283 bis 629, y 57 bis 362) mit 13 Zeilen im Abstand 23,33, links rechtsbündig "Save" bzw. "Load Game", "Delete", "Back". Die Speicherliste beginnt mit der Zeile "NEW SAVE" auf dunkelgrünem Balken. Eine Zeile ist Levelname (`SlaveZero.dat`, `Mission Chunk Names`), Datum und Uhrzeit.
- Vor dem Überschreiben fragt das Original "OVERWRITE SAVED GAME?" (vorgewählt "NO"), vor dem Löschen in der Speicherliste "ARE YOU SURE?".
- In den Listen wirken im Original nur die Tasten: Pfeile und Tab, die Maustaste tut nichts.
- Abweichungen der Engine: Die Ladeliste fragt vor dem Löschen auch (das Original löscht dort sofort). Ein Mausklick wählt Zeilen und Knöpfe. Das Menü beginnt immer auf "Resume Game" (das Original merkt sich den letzten Eintrag), es dunkelt fest auf 25 % ab. Geräusche und Sprache halten an, die Musik läuft wie im Original weiter. "Multiplayer" ist ohne Funktion, "Options" öffnet die Optionen, "Quit" beendet das Programm.
