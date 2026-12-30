[Exploration](../exploration.md)

## Hauptmenü

Stand 18.12.2026, gemessen an Bildern des Originals (`oracle.md`), umgesetzt in `engine/menu/`.

- Das Menü ist die Karte `m00_startup`: eine 3D-Szene (Region `r_startup_menu`), davor 3D-Texte, die `wHud.dll` erzeugt. Die Texte stehen in `r_startupMenuIncludeRegion.reg` (`main_*`, `new_game_*`, `options_*`) vor `menu_origin`, gesehen entlang +x mit 90 Grad Bildwinkel: in Abstand 10 sind es 32 Pixel je Einheit.
- Texel zu Pixel (640x480): Menüeinträge 0,625 breit und 0,625 x 4/3 hoch, Rückfrage 0,7, Hilfetext 0,35, Mauszeiger 1. Einträge stehen mittig auf ihrem Ankerpunkt, der Hilfetext links bei x = 20.
- Das Original (Direct3D 6) tastet Texturen an ganzen Pixelkoordinaten ab, nicht in der Pixelmitte. Ohne das liegt der helle Eintrag um einen halben Pixel daneben.
- Farben (`zButton.dll`, an Pixeln geprüft): gewählt (0,2 | 0,9 | 0), nicht gewählt (0 | 0,25 | 0), Hilfetext (0,2 | 1 | 0), Frage rot. Der Wechsel geht je Bild um ein Drittel zum Ziel.
- Maus wählt, Enter löst aus. Neues Spiel führt zur Schwierigkeit (Easy, Medium, Hard, Back), Beenden fragt nach (vorgewählt "No"). Die Tafel dahinter ist die Farbe aus `i_menu_dialogback.tex`.
- Logo und Rechtszeile sind im Original Objekte der Szene; die Engine zeichnet `i_logo_infogrames_small.tex` und `i_legal.tex` flach an den gemessenen Stellen. Not every edition has these two files (GitHub #1): without them the menu shows neither.
- Abweichungen der Engine: Die Figuren in den Fenstern und die Animationen der Szene fehlen. Ein Mausklick löst ebenfalls aus, Esc führt zurück. "Multiplayer" ist ohne Funktion. Die Optionen stehen im Abschnitt "Optionen". "Load Game" öffnet die Ladeliste (Abschnitt "Menü im Spiel und Listen der Plätze").
