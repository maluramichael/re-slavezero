[Exploration](../exploration.md)

## Vorspann

Stand 22.12.2026. Ein neues Spiel zeigt `m00_intro` vor `m01_a`, wenn "Skip Movies" (Optionen, Video) aus ist; die Option steht von Haus aus an, `-skipintro` stellt sie an. Feuer oder Esc beenden den ganzen Vorspann.

### Belegt (aus den Leveldateien, `wHud.dll` und drei Aufnahmen des Originals)

- Ablauf: Der Regisseur `fma_prologue` (Szene 2, startet mit dem Level, 16794 Ticks) zeigt den Rollentext vor dem Bild der Galerie und schickt 789. Ein `zTimer` schickt danach 99, damit startet `fma_intro_dir` (Szene 1, 7500 Ticks) mit den Kamerafahrten und schickt am Ende 99999. Darauf hört der `zLevel` des Vorspanns (er nennt `m00`; die Engine geht stattdessen in die erste Mission).
- Ton: zwei `zJukeBox`, `resmix` ab 5901 (bis 5900), `new_intro_test` (Sprache und Musik) ab 5900.
- Rollentext: `wHud.dll` lädt auf 17500 die Datei `prologue.txt`: `#scrollspeed`, `#fontscale`, `#blanks <n>` (Leerzeilen), andere `#` sagen nichts, leere Zeilen zählen nicht. Die erste Zeile beginnt bei 0,75 der Bildhöhe plus einer Zeilenhöhe, der Zeilenabstand ist 1,4 Zeilenhöhen, die Farbe (0,2 / 1,0 / 0). Die Deckkraft ist f^4 mit f = (y - 0,05) * 2,0833 unter y = 0,53, sonst 1 - (y - 0,53) * 2,2727.
- Aufnahmen: Der Text läuft mit dem doppelten Wert von `#scrollspeed` (0,04 Bildhöhen je Sekunde), und der Prolog ist nach rund 70 s vorbei, also läuft sein Regisseur mit 240 statt 120 Ticks je Sekunde; die Kamerafahrten danach laufen normal. Wo das Original verdoppelt, ist nicht gefunden: `zFMA.dll` rechnet nirgends mit einem Faktor, die Zahl 9988, auf die der Regisseur auch hören könnte, schickt niemand, und `wHud.dll` merkt sich nur das Tempo des Textes (`0x100025f0`).
- Aufnahmen: Jede Kameraszene, auch die in `m01_a`, steht zwischen schwarzen Balken (Zeile 0 bis 96 und 409 bis 480 von 480).
- Aufnahme: Das Original zeigt den Vorspann beim Programmstart vor dem Hauptmenü. Die Engine zeigt ihn bei "New Game".
- Die Personen des Vorspanns sind `zGeneric`-Objekte, die von Darstellern bewegt werden.

### Vermutet oder vereinfacht

- Abbrechen beendet den ganzen Vorspann; im Original hat jede der beiden Szenen ihre eigene kurze Animation.
- Die Figur trägt im Vorspann keinen Raketenwerfer (Aufnahme): er kommt erst in `m01_a` mit `give_weapon_w_shrieker_gun`. Die Engine lässt ihn deshalb in `m00_intro` weg.
- Die Aufnahmen des Vorspanns enthalten die Gammarampe nicht: ihre Farbwerte decken sich mit denen der Engine ohne Gamma. Sie laufen gegen `-autopilot <Sekunden>` um rund 1,8 s nach.
