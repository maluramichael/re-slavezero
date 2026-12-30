[Exploration](../exploration.md)

## Sechste Mission

Stand 25.12.2026. `M06_A`: die Flucht durch die Kanalisation und Sangonar im Schacht mit der steigenden Säure.

### Belegt (aus `zBoss2.dll`, `zGuidedRocket.dll`, `zFMA.dll`, den Leveldateien und `SlaveZero.dat` gelesen)

- `zBoss2`, Werte aus `[zBoss2]`: 4000 Leben, keine Panzerung. Er fliegt auf den drei Wegen `h_path_phase01` bis `03` und startet mit der Zahl 997. Phase 1 dauert 4 s mit Plasma, dann steigt er auf `h_path_phase01` davon; der Weg sendet 3801, darauf steigt die Säure.
- In Phase 2 und 3 folgt er auf seinem Weg der Höhe des Spielers (Abstand 50, Ende bei 10). Nach 240 (Phase 3: 300) Schaden taucht er auf `a_boss2_fall to water_path` ab, bleibt 1 s (0,5 s) unten und kommt am Anfang des Wegs wieder hoch. Phase 3 beginnt mit 1203.
- Die Zahlen 1 bis 4 der Phasentimer verlangen Plasma, Raketen, beides, Raketen auf ein Rohrstück. Das Ziel dafür (`1st_pipe_chunk`) hat kein Level, die 4 wird zu Plasma.
- Alle 4 s ohne Treffer kommt der Megastrahl: 2 s Aufladen, 4 s Feuer, 10 Schaden alle 12 Ticks, Drehung höchstens 360 Grad/s mit 300 Grad/s² Anlauf. Jeder Treffer stellt die 4 s neu; 30 Schaden während des Aufladens brechen ihn ab (`0x10001d60`).
- Lenkraketen: nach 0,4 s drehen sie auf den Spieler, höchstens 6 Grad zur Seite und 4 in der Höhe je Bild; 8 s lang mehr als das, und sie geben auf. Lebensdauer 12 s.
- Am Ende sendet er 42, darauf läuft die Schlussszene.
- Die Säure sind zwei `zAnimPlayer` (`boss02_water`, `boss02_water02`), das Ertrinken sind `ztrigger`, die mit ihr nach oben wandern und 8001 senden. Die Fläche des ersten Beckens liegt 100 Einheiten über seinem Ort, die des zweiten auf seinem Ort.
- Die Textur seines Balkens nennt `zBoss2.dll` `i_hud_boss2`, die Datei heißt `i_hud_Boss2.tex`: Namen im Archiv gelten ohne Groß- und Kleinschreibung.
- Eine Figur, die nach einer Kameraszene stehen bleibt (Wort 13 von `zFMA`), steht am Ende ihrer eigenen Animation, nicht am Ende der Regie (`0x10001460`). Nur so kommt der Spieler nach der Einleitung in den Schacht.

### Vermutet oder vereinfacht

- Die Drehung im Schweben ist 1 Grad je Tick (`ApplyTurn`), die Lenkraketen zählen ihre Grade je Schritt der Engine.
- Die Höhe der Säure unter dem Boss ist der Ort des nächsten der beiden Becken; das Original fragt, in welchem Wasser er ist. Beim Ein- und Auftauchen zeigt die Engine `e_explosion_water`.
- Das Abtauchen dreht sich nicht mit seiner Blickrichtung.
- Der Autopilot klettert vor der Säure nach oben, bleibt während des Strahls hinter Deckung und kümmert sich im Kampf nur um Sangonar. Sein Test `battle_autopilot_plays_the_sixth_mission` gibt ihm das Dreißigfache an Leben und Munition und Sangonar 600 statt 4000 Leben: er belegt den Weg durch die Mission und den Spielstand, nicht, dass der Kampf so zu gewinnen ist, wie ein Spieler ihn gewinnt.
