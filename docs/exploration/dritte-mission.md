[Exploration](../exploration.md)

## Dritte Mission

Stand 23.12.2026. `m03_a` bis `m03_c` mit dem, was die ersten beiden nicht brauchen.

### Belegt (aus den Skript-DLLs, dem Programm, den Leveldateien und den Spieldaten gelesen)

- `zCruiser`: die Nemesis in `m03_b`. Sie wartet am Anfang ihres Wegs, fliegt bei jeder Auslösezahl ein Stück und hält bei `path_halt`. Ihre Todeszahl stellt die Jammer-Luken ab und schickt sie den Weg weiter in die Tiefe. Türen, Geschütze und Jammer-Vorlagen nennt `[zCruiser]` in `SlaveZero.dat`.
- `zTurret`: ein Plasmageschütz. Wort 1 bis 3 wie beim Tank das Drehen, Wort 4 die Sicht, Wort 5 die Reichweite (Wort 17 ungleich 0: jede Entfernung bei freier Sicht), Wort 14 ob es oben beginnt, Wort 15 die Zahl, die es auf und ab schaltet. Unten ist es unverwundbar. Werte aus `[zTurret]`.
- `zBoss1`: Argilus in `m03_c`. Eine Kameraszene bringt ihn in sein Becken, von da an dreht er sich nach dem Spieler, schlägt zu, wer nah kommt, und feuert auf die Zahlen des Levels einen Strahl oder einen Ring. Kopf, Rumpf und Beine haben je eine Panzerung: der Treffer, der sie bricht, kommt nicht bis zum Leben, erst die danach. Unter `Enraged Health` wird er einmal wütend. Werte aus `[zBoss1]`.
- Der Balken eines Bosses ist unter einem Drittel rot, unter zwei Dritteln gelb und sonst cyan (`SlaveZero.exe` `0x00409970`).
- Eine Tür ohne Animation `door_close` bleibt offen: die Ausgangstür in `m03_b` hört die Todeszahl der Nemesis zweimal.

### Vermutet oder vereinfacht

- Der Weg nach dem Abschnitt kommt nur aus einem `zLevel`, dessen Ziel mit `m` beginnt und dessen Wort zum Beenden gesetzt ist: `m03_b` hat ein zweites, das auf `Mission04` zeigt.
- Die Höhe eines Treffers an Argilus entscheidet über das Teil (ab 215 über den Füßen der Kopf, unter 100 die Beine, sonst der Rumpf), das Original prüft die getroffene Kugel seines Modells.
- Der Ring trifft einmal, wenn er den Spieler erreicht und der höchstens 40 Einheiten über oder unter dem Boss steht.
- Die Schläge von Argilus treffen ohne Prüfung der Entfernung beim Ereignis, der Balken füllt sich beim Erscheinen nicht sichtbar auf wie im Original.
- Der Autopilot-Test `battle_autopilot_plays_the_third_mission` beginnt jeden Abschnitt voll versorgt und mit der Plasma 200.
