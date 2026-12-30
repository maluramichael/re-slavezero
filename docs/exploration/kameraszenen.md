[Exploration](../exploration.md)

## Kameraszenen

Stand 22.12.2026, umgesetzt in `engine/game/zfma`.

### Belegt (aus `zFMA.dll` und den Leveldateien gelesen)

- Jedes Objekt des Skripts gehört zu einer Szene (Wort 0) und hat eine Sorte (Wort 1): 0 Darsteller, 1 Kamera, 2 Regisseur. Wort 2 ist die Nummer einer Kamera, ab Byte 12 steht beim Darsteller der Name des Objekts, das er bewegt (`PlayerCtrl1` ist die Spielfigur).
- Ein Regisseur startet, wenn seine Zahl (Wort 11) kommt und keine Szene läuft. Steht Wort 12 auf 1, startet er von selbst mit dem Level und hört auf keine Zahl. In `m01_a` ist das der Vorspann des Abschnitts (`fmadirector`, 2477 Ticks).
- Ereignisse des Regisseurs: `camera <n>` schaltet auf die Kamera n der Szene, `trigger_<Zahl>` schickt eine Zahl, `screenshake_<Stärke>_<Sekunden>_<Art>` schüttelt das Bild, `fma_end` beendet die Szene.
- Kameras fahren nach der Animation ihres Modells. Ein Darsteller setzt sein Objekt an seine eigene Stelle, bewegt nach der eigenen Animation; die Ereignisse `@<Name>` und `!<Name>` nennen die Animation, die das Objekt dabei spielt. Danach steht das Objekt wieder an seinem Platz, außer beim Darsteller steht in Wort 13 nicht 0: dann bleibt es, wo die Animation endet (`zFMA::Setup` legt das Wort in das Feld, das am Szenenende zwischen beidem wählt). So fährt der Mech am Anfang von `m02_b` mit dem Lift 1726 Einheiten nach oben.
- Abbrechen lässt den Regisseur seine kurze Animation `skip_fma_anim` spielen und ans Ende springen: nur deren Zahlen kommen, dann endet die Szene.
- Zeile 0 der Kameramatrix ist die Blickrichtung, Zeile 2 oben (an den Daten geprüft: die Kameras zeigen mit Zeile 0 auf ihre Darsteller).
- Auch die Animation eines Darstellers trägt Ereignisse. `hide_<Teil>` und `unhide_<Teil>` blenden dieses Teil seines Objekts samt allem darunter aus und wieder ein. Was `zFMA.dll` nicht kennt, reicht sie als Name an das Objekt weiter. `zGeneric.dll` versteht dort `#hold <n>` (die animierten Texturen bleiben auf Bild n, auch `#hold_<n>` geschrieben, `#play` lässt sie wieder laufen) und `ambient_<x>` (eigenes Grundlicht x). In der ersten Mission kommt das beim Auftritt des Titan vor: `#hold 00`, `hide_a_titan_cluster_fire`, `ambient_0.7`, beim Manta `#hold 01`. Ohne `ambient_0.7` war der Titan in der Engine fast schwarz, an einem Video des Originals ist er beleuchtet.
- Hinter dem Namen der Animation kann `f<Ticks>` stehen: sie beginnt so weit hinten (`!slave0_roar f300 t60`).
- Die Spielfigur versteht außerdem (`zPlayer.dll`, `0x100028f0`): `give_weapon_<Waffe>`, `aim_at_<Objekt>` und `aim_off`, `hand_fire_on/off`, `rocket_fire_on/off`, `switch_weapon`, `remove_weapons`, `restore_weapons`, `give_ammo X Y Z`. Feuer läuft durch den normalen Waffencode: Arm heben, 40 Ticks später der erste Schuss. Das Ziel ist der Darsteller dieses Namens und wandert mit ihm. Solange es gilt, dreht und neigt sich der Rumpf dorthin (`0x100094b0`, gemessen ab 40 über den Füßen), der Kopf bleibt in Ruhelage. Jeder Schuss streut je Achse um bis zu 6 (`0x1000bf00`).
- `remove_weapons` merkt sich Waffen, Munition und Gesundheit (Nachricht `0x415`), nimmt alle Waffen weg und setzt die Munition auf 0. `restore_weapons` gibt alles zurück (`0x416`); eine Waffe, die allein auf dem Rücken hing, ist danach in der Hand. `give_weapon_` ersetzt die Waffe derselben Art an ihrem Platz, Hand oder Rücken (`0x1000ae80`), ohne Ton. `give_ammo X Y Z` setzt Patronen, Energie und Raketen, höchstens bis zum Höchstwert. `switch_weapon` wirkt wie die Taste, mit derselben Animation.
- Was ein Ereignis an den Waffen ändert, bleibt nach der Szene, solange kein `restore_weapons` kommt: Am Ende der Szene (Nachricht `0x407`, Wert 4) schreibt `zPlayer.dll` nur eine Warnung, wenn es fehlt.
- Schüsse einer Szene brauchen keine Munition (`0x5e1` der Waffen, solange `GetGameMode()+8` gesetzt ist), ziehen aber je Schuss welche ab, nie unter 0 (`0x1000c230`). In den Spieldaten merkt man das nicht: Wo der Spieler schießt, ist die Munition vorher weggenommen (`m02_a`, `m07_a`) oder es ist der Vorspann.
- Beim Abbrechen spielen auch die Darsteller ihre Animation `skip_fma_anim`, und alle ihre Ereignisse kommen auf einmal. So bekommt der Spieler in `m02_a` und `m07_a` seine Waffen zurück.
- Verwendet: `m01_a` (Avenger, Shrieker, `give_ammo 100 20 20`), `m02_a` (wegnehmen, Iron Roar, Shrieker, Feuer, zurück), `m07_a` (wegnehmen, Iron Roar sofort auf den Rücken, vor dem Feuer in die Hand, zurück), `m08_a` (Szene 45: nur `switch_weapon`, der Spieler geht so in den nächsten Abschnitt). `give_weapon 100 0 5` in `m01_a` kennt keine DLL, es bewirkt nichts.
- Die Schritte der Figur sind Ereignisse ihrer Animationen (`left_step`, `right_step`), sie kommen auch, wenn ein Darsteller sie bewegt. Die anderen Darsteller der ersten Mission haben in ihren Szenen keine.
- Beim Start einer Szene stellt `zFMA.dll` die Lautstärke der Musik auf 0,5 und danach wieder auf die aus den Optionen, die da schon 0,5 sind (siehe [Ton](ton.md#ton), "Fehler des Originals"). Dass es die Musik ist, sagt der Regler des Menüs (`zSlider.dll`), der dieselbe Funktion ruft.

Szenen der ersten Mission: in `m01_a` der Vorspann (Kanal, Rebellenbasis, Straße) und die Tür am Ende (13, `fma_chunkdir`), in `m01_b` der Auftritt des Titan (6010), sein Ende (6020) und der Abspann (45678).

### Vermutet oder vereinfacht

- Während einer Szene steht der Kampf: Gegner und Geschosse halten an, die Figur nimmt keine Tasten an. Autos, Fußgänger, Türen und Zeitgeber laufen weiter.
- Abgebrochen wird mit neu gedrücktem Feuer (ein schon gehaltenes zählt nicht), ohne kurze Animation kommen die noch offenen Zahlen.
- `@` läuft in Schleife, `!` einmal, `t<Ticks>` ist die Dauer der Überblendung (ohne Angabe 20).
- Der Titan ist nicht zu sehen, solange er auf seine Zahl wartet: die Szene bringt ihn herein.
- Schüsse einer Szene verschwinden mit ihr. Fehlt nach `remove_weapons` das `restore_weapons`, gibt die Engine die Waffen am Ende der Szene trotzdem zurück; in den Spieldaten kommt das nicht vor.
- Objekte ohne eigenes Skript bedient `zGeneric.dll` (sonst hätten `#hold` und `ambient_` keinen Empfänger).
- `ambient_<x>` nimmt die Engine als Helligkeit x der Flächen ohne Lichtkarte, nicht am Original nachgemessen.
- Ist die Musik leiser als 0,5 eingestellt, bleibt sie in der Szene so (das Original stellt sie dann lauter).
- Vor dem Leiserstellen fragt `zFMA.dll` eine Nachricht (`0x42a`) ab; wer sie beantwortet, ist offen. Die Engine stellt immer leiser. Das gilt auch im Vorspann, dort liegen Sprache und Musik in einer Spur.
