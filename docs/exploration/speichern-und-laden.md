[Exploration](../exploration.md)

## Speichern und Laden

Stand 19.12.2026, umgesetzt in `engine/game/savegame`.

Aus dem Original (belegt, aus den Skript-DLLs, dem Programm und `strings.dat` gelesen):

- `wGameScript.dll` speichert und lädt schnell über die Datei `sz_quicksave.slz`. Die Abfrage verlangt Strg und die Taste `0x36` zum Speichern, `0x37` zum Laden.
- Dazu gibt es eine Liste mit benannten Plätzen (`savegame%02d.slz`, `zListBox.dll`) samt Rückfrage vor dem Überschreiben.
- Meldungen: `SAVE_GAME_MESSAGE`, `QUICK_SAVE_GAME_MESSAGE`, `QUICK_LOAD_GAME_MESSAGE`, `SAVE_GAME_FAILURE_MESSAGE`.

So macht es die Engine:

- Neben dem Programm liegen der Schnellspielstand `slavezero.sav` und die benannten Plätze `savegame01.sav` bis `savegame99.sav`. Strg+6 speichert schnell, Strg+7 lädt (dass die Codes Windows-Tastencodes sind, ist angenommen), mit modernen Tasten auch F5 und F9. Die Plätze füllt und lädt das Menü; der Schnellspielstand steht in der Ladeliste oben als "QUICK: ...". Datum und Uhrzeit einer Zeile sind die der Datei.
- Von selbst gespeichert wird, wenn ein neuer Abschnitt erreicht ist. Tot oder auf dem Endbild wird nicht gespeichert.
- In der Datei stehen der Anfang des Abschnitts (Level, Schwierigkeit, Waffen, Munition, Leben, Ansicht) und je Schritt die Eingaben: Tasten und Blickrichtung. Beim Laden spielt die Engine sie ohne Bild erneut ab. Das geht, weil ein Schritt nur vom Stand davor und den Eingaben abhängt (eigene Zufallszahlen, keine Uhr). So braucht kein Objekt eigenen Speichercode, und neues Verhalten ist von selbst dabei.
- Dateien der Fassung 1 kennen keine Schwierigkeit, sie gelten als Medium.
- Endet das Abspielen nicht an der gespeicherten Stelle und mit dem gespeicherten Leben, beginnt der Abschnitt von vorn. Das trifft Spielstände, die eine ältere Fassung der Engine geschrieben hat.
- Grenze: Das Laden dauert umso länger, je länger der Abschnitt gespielt wurde.

Die Dateien des Originals liest die Engine nicht.
