[Exploration](../exploration.md)

## Missionsablauf

Stand 19.12.2026, umgesetzt in `engine/game/` (`zfma`, `zlevel`, `wgamescript`, `zdestructible`, `zendtext`, `messages`, `battle`, `whud`).

### Belegt (aus den Skript-DLLs, den Leveldateien und der Installation gelesen)

- `zFMA`: die Kameraszenen, siehe "Kameraszenen". Die Ereignisse `trigger_<Zahl>` eines Regisseurs schicken Zahlen wie ein `zTimer`.
- `zLevel`: Wort 0 wird beim Levelstart geschickt, bei der Zahl in Wort 1 wird das nächste Level geladen, sein Name steht ab Byte 8. Jedes Level der ersten Mission hat ein zweites Objekt des Skripts (`h_buttmunge`) mit Wort 1 gleich 0.
- Ein Generator ist ein `zDestructible`, sein Name steht ab Byte 236 der Eigenschaften (`Power_Generator_1` bis `3`). `szDestructible.dat` (in `Data/dat.zip`) hat je Name einen Abschnitt: die Zahlen, die den Lebensbalken ein- und ausschalten, und das Bild mit dem Namen. Das Original zeichnet den Balken im Programm mit `i_hud_bosshealth.tex`, die Farbe wechselt unter 0,667 und unter 0,333.
- `wGameScript`: 17003 heißt Mission gewonnen, 17002 verloren.
- `zEndText`: zeigt Überschrift und Text aus `strings.dat` (`Mission01SuccessText`, `Mission01FailText`), wenn seine Zahl kommt, und schickt danach 99999.
- Stirbt die Figur, zeigt `zPlayer.dll` die drei Zeilen `Player Death Line1` bis `3`.
- `zMessage`: zeigt bei seiner Zahl den Eintrag aus `strings.dat`, der so heißt wie das Objekt. In `m01_a` und `m01_b` liegt keines.
- Ein geschriebenes Missionsziel gibt es in der Installation nicht, die Ziele sagt die Sprachausgabe. `m01_description` im `zLevel` ist nur der Schlüssel für den Levelnamen und steht nicht in `strings.dat`.

Ablauf der ersten Mission: In `m01_a` schickt ein Auslöser die 13, der Regisseur `fma_chunkdir` 360 Ticks später die 99999, `zLevel` lädt `m01_b`. Dort schickt der dritte Generator die 9, über einen Zeitgeber (45678) und einen Regisseur kommt die 17003 und damit der Sieg.

### Vermutet oder vereinfacht

- Lage und Maße von Balken, Endtext und Todeszeilen sind nach Augenmaß gesetzt, nicht am Original gemessen.
- Sieg: Der Endtext liegt über dem stehenden Bild, nach Feuer oder zehn Sekunden lädt das Level, das `zLevel` nennt, mit Gesundheit, Munition und Waffen (ob das Original sie auffüllt, ist nicht gemessen). Die Engine geht so bis zum Abspann, danach ins Hauptmenü.
- Niederlage: Drei Sekunden nach dem Tod führt Feuer ins Hauptmenü.
- Von den HUD-Meldungen des Originals zeigt die Engine die beim Aufnehmen von Beute, beim Speichern und beim Laden.
