[Exploration](../exploration.md)

## Sprachen

Belegt (aus `slavezero.exe`, `wHud.dll`, `zEndText.dll` und den Daten gelesen):

- Die Sprache steht in `szOptions.ini`, `[Localization] Version`: 0 Englisch, 1 Deutsch, 2 Französisch, 3 Italienisch, 4 Spanisch (`ReadOptionsIni` `0x0040b530`).
- Sie wählt die Texttabelle in `dat.zip` (`strings.dat`, `GermanStrings.dat` und so weiter, `0x00407870`), das Archiv der Sprache (`vo.zip`, `vo_gr.zip`, `vo_fr.zip`, `vo_it.zip`, `vo_sp.zip`, `0x004080e0`; 5 wäre `vo_jp.zip`), den Vorspanntext (`prologue.txt`, `GermanPrologue.txt` und so weiter, `wHud.dll` `0x10002920`) und Texturen mit der Endung `_ge`, `_fr`, `_it`, `_sp` (`0x0043bcc0`).
- Alle fünf Tabellen haben den Abschnitt `English`, die Texte sind Latin-1, und die Menüschrift hat alle Zeichen dafür. Einige Schlüssel sind in den übersetzten Tabellen anders geschrieben oder fehlen (`MENU_HELP_TEXT_Viewport Size`).
- Die Texturen je Sprache (31 je Sprache) gehören zur Dreamcast-Steuerung, zu den Rollbalken der Listen und zu Bildschirmen der Demo. Keine davon zeichnet die Engine, sie lädt deshalb keine.

Engine (`engine/assets/language.*`):

- Die Texte der Sprache liegen über den englischen (Schlüssel ohne Rücksicht auf Groß und klein), was fehlt, bleibt englisch.
- Sprache: das Archiv der Sprache, sonst `vo.zip` (ältere Kopie des Setups mit deutscher Sprache unter diesem Namen), sonst das einer anderen Sprache. Vorspanntext: der der Sprache, sonst `prologue.txt`.
- Die Menüeinträge, die nur die Engine hat (Optionen, Tastenaktionen), sind selbst übersetzt, in der Schreibweise der jeweiligen Tabelle (Deutsch in Großbuchstaben). Was breiter als der Platz wäre, wird schmaler gezeichnet.
