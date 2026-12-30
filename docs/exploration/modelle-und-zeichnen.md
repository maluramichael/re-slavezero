[Exploration](../exploration.md)

### Modelle (`.con`)

Blöcke `"CHCH" | u32 Länge des Blocks`, je ein Vorlagensatz (Typ 100 fest, 101 beweglich). Ein Modell kommt nach Namen aus `_uberchunk.con` der Mission, sonst aus `Data/Gallery.zip` als `<Name>.con` (Fahrzeuge, Aufsammelbares, Fußvolk). Sätze im Modell:

| Typ | Inhalt |
|---|---|
| 100, 101 | Kindmodell |
| 102 | Name, 32 Bytes |
| 103 | 4x4-Matrix und `u32` Flags des Teils (siehe [Streifen und Scheinflächen](#streifen-und-scheinflächen-teilflags-0x2000-und-0x100)) |
| 117 | Polygone je 40 Bytes: Normale (3 `float`) und Abstand, Byte 16 Flags, Byte 17 Zahl der Ecken, ab 20 erste Ecke (`u32`), ab 24 Hüllkugel |
| 118 | Punkte je 24 Bytes: Lage, Normale |
| 119 | Ecken je 12 Bytes: u, v, `u32` Punkt |
| 120 | Texturname je Polygon, 32 Bytes; leer heißt `phoney64` |
| 104, 105, 106 | Animationen des Teils (unten) |
| 116 | Kugeln je 20 Bytes: Mitte (3 `float`), Radius, `u32` Flags; mit Flag `0x1` steht eine Kugel der Figur im Weg |
| 108 | Ereignisse der Animationen je 68 Bytes: Zeit (`float`, in Takten), Name (64 Bytes) |
| 110 | Schlüssel der Deckkraft je 16 Bytes: Zeit, ankommende Tangente, abgehende Tangente, Deckkraft (je `float`); Zahl im Animationssatz ab 72, erster ab 76 |
| 107 | Schlüssel der Größe, aufgebaut wie 106; Zahl im Animationssatz ab 56, erster ab 60 |
| 121 | Lampe, 140 Bytes, statt Satz 102: Name (32 Bytes), ab 32 Flags (`u32`: `0x2` Punkt, `0x4` Kegel, `0x40` und `0x80` siehe [Linsenreflexe](#linsenreflexe), `0x100` nicht für Eckpunkte), dann je `float`: 36 nah, 40 fern, 44 fern im Quadrat, 48 Reichweite, 52 Stärke, 56 Farbe (3), 68 innerer und 72 äußerer Winkel des Kegels |
| 109, 111, 114, 115 | Schlüssel einer Lampe: Farbe (wie 106), Stärke, nah und fern (je wie 110); Zahl und erster im Animationssatz ab 64, 88, 112 und 120 |
| 112, 113, 125 | offen |

Animationen, belegt an `a_slave0_live` (die Figur läuft, springt und steht damit wie im Original):

- Satz 104: je Animation 128 Bytes. Name (32 Bytes), ab 36 Länge (`float`, in Takten), ab 40 Zahl und erster Schlüssel der Verschiebungen (106), ab 48 dasselbe für die Drehungen (105).
- Satz 104 nennt ab 80 auch Zahl und erstes Ereignis (108) der Animation.
- Satz 105: Drehschlüssel je 36 Bytes: Zeit, Quaternion (x, y, z, w), Stützpunkt der Kurve (ein zweites Quaternion). Satz 106: Verschiebungen je 40 Bytes: Zeit, ankommende Tangente, abgehende Tangente, Lage (je 3 `float`). Die Lage steht also ab Byte 28.
- Drehung und Verschiebung kommen auf die Lage des Teils aus Satz 103: `Teil = Drehung x Lage`, dazu die Verschiebung.
- Zwischen zwei Schlüsseln rechnet das Original Drehungen mit `squad` (`slerp(slerp(q0, q1, t), slerp(s0, s1, t), 2t(1-t))`) und Verschiebungen als Hermite-Kurve. Die Engine ebenso.
- Beim Wechsel der Animation blendet das Original über (Aufrufe von `ChangeAnim` in `zPlayer.dll`: 5 bis 70 Takte, meist 20). Die Engine blendet aus der angehaltenen alten Haltung: 20 Takte, seitwärts 15, Landen, Fallen und Stampfen 10.

Deckkraft (Flackern der Neonschilder), aus dem Programm gelesen (`0x4025c0`, `0x405254`, `0x431fc0`, `0x423240`): zwischen zwei Schlüsseln Hermite, davor und danach der Wert am Rand. Ein Objekt spielt ab dem Bauen die erste Animation seines Modells. Die Deckkraft kommt auf die halbe Deckung aus dem Polygonflag obendrauf, ein Teil mit 0 wird nicht gezeichnet. Das gilt auch für Zierde (Objektflag `0x80`): das Wasser der Tanks im Hauptmenü (`s_glasswaterick`, Schlüssel 0,5) und das Glas davor (`s_glasswater`, 0,4) sind erst damit so dunkel wie im Original (gemessen, mittlerer Farbfehler im Tankbereich 1,6 statt 4,0). Solche Zierde mit Deckkraft-Schlüsseln hat nur `m00_startup`. Bis 23.12.2026 ließ die Engine sie stillhalten, gemessen zu einer Zeit, als das Texturflag `0x40` noch zusätzlich halbierte.

Die Matrix der Wurzel ist die Lage beim Bauen und wird nicht angewandt, es gilt die des Objekts. Ein Kind liegt relativ zum Elternteil: `Welt = Kind x Eltern` (Zeilenvektoren).

Polygonflags: `0x4` von beiden Seiten sichtbar, `0x8` halb durchsichtig, `0x10` ohne Licht. Rückseite heißt: `Normale · (Kamera - erste Ecke) <= 0`. Die übrigen Bits sind offen. Die Zeilen der Texturen liegen von unten nach oben, gezeichnet wird mit `1 - v`.

Namen wie `flashing light`, `center orange spot` oder `oldone chair omni` sind Lampen (Satz 121): das Modell besteht nur aus ihr.

### Zeichnen und Licht

Aus dem Zeichencode (`0x423070`, `0x423240`) gelesen: Texturflag `0x1` mischt nach Alpha, `0x4` verlangt Addieren, `0x40` halbiert die Deckung, Polygonflag `0x8` halbiert sie auch. `0x40` wirkt im Auslieferungszustand nie: beim Laden löscht `0x438ba0` das Flag und setzt es nur ohne "Use True Color Textures" wieder. In zwei Aufnahmen decken die Augen und der Schriftzug am Ende des Vorspanns entsprechend voll. Gemessen: der Direct3D-Treiber des Originals addiert nie, `0x4` mischt dort nach Alpha wie `0x1` (Tank im Hauptmenü).

Gemessen an Bildern des Originals (`oracle.md`):

- Flächen mit Lichtkarte: Textur x Lichtkarte, ohne Verdopplung.
- Flächen ohne Lichtkarte und ohne Flag `0x10` beleuchtet das Original je Eckpunkt (`0x4347f0`): Grundlicht 0,1, dazu einen Blitz, falls gerade einer leuchtet (unten). Deckende Flächen erscheinen doppelt so hell (0,2), durchsichtige nicht (0,1).
- Feste Lichtquellen stehen als Lampen in den Levels (Satz 121), einzeln oder als Teil eines Modells. Sie beleuchten nur Darsteller von Kameraszenen, siehe "Licht der Darsteller".
- Zur Laufzeit kommt außer dem Blitz keine Lichtquelle dazu: unter den 369 Einträgen der Skriptfunktionen legt keine eine an. Explosionen beleuchten also nichts.

Wandernde Texturen (`0x434b10`): Objektflags `0x8`, `0x10`, `0x20` ziehen von `v` der Datei die Zeit in Takten ab, ein Umlauf dauert 1024, 256 oder 64 Takte. Sind mehrere gesetzt, gilt das kleinste Flag.

### Streifen und Scheinflächen (Teilflags `0x2000` und `0x100`)

Der Satz 103 jedes Modellteils trägt nach der Matrix (Byte 64) ein `u32` Flags des Teils. `0x1` steht fast überall, `0x2000` an Streifen, die zur Kamera zeigen müssen: die Lichtkegel der Autos im Menü (`box03`, `box13`, Textur `a_spotlight_beam`, ein Trapez von 16,6 Länge und 2,9 Breite, flach), `w_ironroar_tracerpoly`, `w_avenger_gun_flash02`, `dmatbolt_*`, `beam`. Das Original dreht solche Teile in jedem Bild (Zeichnen je Teil `0x00431fc0`, `TurnStripToCamera` `0x00428d50`) um ihre eigene x-Achse, bis die z-Achse zur Kamera zeigt (nur der Anteil des Wegs zur Kamera quer zur x-Achse), und behält die Maßstäbe. Belegt am Bild: ohne das Drehen liegen die zwei Kegel eines Autos als zwei schmale Streifen mit Lücke, mit ihm überlappen sie sich zu einem breiten Strahl (Orakel `menu_cars`, Bilder 30, 90, 240, 450, 660). Die Engine dreht jede Fläche solcher Teile beim Zeichnen (`Scene::draw`, `strip_frame`), also auch die der Figuren und Geschosse, die ein Modell mit dem Flag haben.

Die Funktion `0x00431fc0` prüft die Teilflags selbst, in dieser Reihenfolge: `0x2000` (Streifen), `0x4000` (Drehung um die eigene z-Achse, `FUN_00428f20`), `0x100`. Ein Teil mit `0x100` bekommt statt seiner Drehung die der Kamera und behält Ort und Maßstäbe. So stehen die flachen Scheinflächen mit Fläche in +x da: Flammen, Lichter, Halos, Blutspritzer. Belegt an den brennenden Bäumen von `M07_A` (`p_tree_fire`, Orakel `tree_m07_a`): ungedreht wäre die Flamme von einer Seite unsichtbar und von der anderen zu schmal; gedreht brennen 359 Pixel statt 346 im Original, 345 an derselben Stelle. Die z-Achse des gedrehten Teils zeigt dabei im Bild nach unten. Explosionen richtet die Engine weiter selbst aus (`ZExplosion`).

Die Flamme liegt im Original über den Ästen ihres Baums. In welcher Reihenfolge das Original durchsichtige Flächen zeichnet, ist nicht bekannt; die Engine zeichnet gedrehte Scheinflächen mit Texturflag `0x4` zuletzt.

Glares (part flag `0x4000`, `slavezero.exe` `0x00428f20`): the part turns about its own z axis until its x axis, the face of a flat sprite, points at the camera; scales and place stay, and within one unit of the axis x is the world's x. The street lamps of most missions carry it (posts and glows), as do flares, sparks and fire of explosions and muzzle cores. Without the turn the lamps of `m01_a` stand edge on as a few white dots; with it the four nearest are all but identical to the original (mean colour error 0.27 instead of 7.1, oracle `m01_a`, test `level_m01_a_lamps_like_original`). Strips and glares among the parts of effects turn at the place of the effect (`Scene::puffs`); until SLZ-6224 they turned about the origin of the world and were thrown out of the picture (beams of `a_boss1_beam`, `a_raider_beam`).

### Linsenreflexe

Aus dem Programm gelesen (`0x4233c0`, `0x423370`, `0x423400`), umgesetzt in `engine/scene/flare`. Eine Lampe beleuchtet zur Laufzeit nur Darsteller von Kameraszenen ("Licht der Darsteller"), aber mit Flag `0x40` oder `0x80` zeichnet das Original ihren Reflex in der Linse, mit der Textur `e_lensflare` (drei Bilder: Glühen, Scheibe, Ring).

- **Wann:** Eine Kugel vom Radius 5 um die Lampe liegt im Sichtfeld, keine Wand steht dazwischen, und sie ist näher als Reichweite mal Faktor. Ein Strahler (Flag `0x4`) muss außerdem innerhalb seines Öffnungswinkels stehen, gemessen zwischen seiner z-Achse und der Richtung Kamera zu Lampe.
- **Stärke:** 1 - Entfernung / Reichweite.
- **Flag `0x40`:** das Glühen am Ort der Lampe, ein Quadrat mit 0,1 der Bildbreite als Seite, in der Farbe der Lampe.
- **Form:** `hwAPI_BlitPoly` (`d3d.dll` `0x10001ca0`) streckt die Höhe eines Bilds um 4/3 (`0x1000b070`), die Flächen sind also quadratisch. Die Oberkante liegt, als wäre die Seite ein Anteil der Bildhöhe: y - Größe / 2 mal Höhe. Die Mitte sitzt damit um Größe mal Höhe / 6 unter der Lampe (beim Glühen 8 Zeilen von 480).
- **Flag `0x80`:** neun Scheiben und Ringe auf der Geraden von der Lampe durch die Bildmitte, bei 1, 2, 3, 6, 7, 8, 9, 10 und 11 Vierteln des Wegs zur Mitte, mit eigener Größe, Deckkraft und Färbung (Tabelle `kGhosts`).

In `m01_b` ergibt das die durchscheinende Blase um den Titan beim Auftritt und das gelbe Leuchten seiner Schultern nach der Landung (zwei Strahler am Rumpf, `a_titan_light_glow02` und `_03`), ebenso die sechs gelben Lichter über der Straße hinter dem Tor (`l_glarelight_m8in06`). Verglichen mit einer PC-Aufnahme: gleiche Stellen, gleiche Zeitpunkte, Farbe der Scheibe auf dunklem Grund an drei von vier Messstellen bis auf 4 von 255 Stufen gleich, an der vierten näher am Rand bis auf 7. Auch Geschosse (`w_shrieker_bullet`, `w_stonedog_bullet`, `w_plasma200_bullet` ...) tragen solche Lampen, nur mit Flag `0x80`.

Einige platzierte Lampen tragen das Skript `zdestructible` (`l_generator_02_flash` in `m01_b`, `l_slopemed07` in `m01_a`). Sie haben keine Flächen und keine Kugeln, die Engine behandelt sie deshalb nicht als Ziel.

Vereinfacht: Verdeckt wird nur durch Wände, nicht durch Figuren (welche Objekte der Strahl des Originals trifft, Flags `0x1103`, ist nicht untersucht; an der Aufnahme verdecken Titan und Manta die Lampen nicht). Animierte Werte einer Lampe (Sätze 109, 111, 114, 115) gelten für die Reflexe von allem, was die Engine bewegt; Lampen an stillstehenden Teilen (Alarmleuchten in den Levels) behalten ihre Grundwerte und stehen still.
