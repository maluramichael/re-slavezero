# Exploration

Stand 18.12.2026, Grundlage ist die CD-Fassung. "Belegt" heißt aus den Dateien gelesen, "vermutet" ist eine Annahme.

## Die CD

- Die Spieldaten liegen offen unter `SETUP/InstData/GameData/`: `COMMON/` (Programm, Skripte, Daten, Missionen), je Sprache `data/vo*.zip`, `MUSIC/data/music.zip`.
- `TOOLS/Ini/` enthält die Spielwerte als Klartext (`SlaveZero.ini`, `SlaveZeroEasy.ini`, `SlaveZeroHard.ini`, `SlaveZeroMulti.ini`, `strings.ini`, `audio.ini`, `Emitters.ini`, `reverb.ini`, `szDestructible.ini`), `TOOLS/Tools/` Werkzeuge der Entwickler (`ini2dat`, `MAKEWAD`, `WADEDIT`, `Texer`, `wavebake`). Die Werkzeuge wurden nicht gestartet.
- Die GOG-Fassung ist noch nicht verglichen.

## Daten

| Archiv | Inhalt |
|---|---|
| `Data/textures.zip` | 1552 `.tex` |
| `Data/Gallery.zip` | 661 `.con`, 21 `.reg`, 1 `.bp` (Modelle, vermutet) |
| `Data/dat.zip` | 13 `.dat`, übersetzte Fassungen der INI-Dateien |
| `Data/audio.zip`, `ambient.zip` | `.wav` und `.wv2` |
| `Missions/*.zip` | 51 Archive: je Abschnitt `.reg`, `_uberchunk.con`, `blueprint.bp` |

Alle Archive sind gewöhnliche ZIP-Dateien, die Einträge liegen teils gespeichert, teils gepackt.

## Formate

### Chunk-Container (`.con`, `.reg`, `.bp`), belegt

`"CHCH" | u32 Größe | u32 Typ | Inhalt`, die Größe zählt den ganzen Chunk mit Kopf. Eine Datei ist eine Folge solcher Chunks (`_uberchunk.con` hat viele hintereinander). `tools/formats.py` prüft das über alle 2169 Dateien dieser Art.

| Endung | Typen auf oberster Ebene |
|---|---|
| `.con` | 100, 101 |
| `.reg` | 200, 201, 205, 213 |
| `.bp` | 303 |

Innen stehen verschachtelte Sätze `u32 Typ | u32 Länge | Daten`, die Länge zählt nur die Daten. Aufbau von `.con` und `.reg` unten.

### Texturen (`.tex`), Aufbau belegt

`u32 Breite | u32 Höhe | u32 Bilder | u32 Flags`, danach je Bild alle Bildpunkte. Flags: `0x8` Verkleinerungsstufen (je Seite halbiert, bis beide 1 sind), `0x200` 32 Bit, `0x800` 8 Bit, sonst 16 Bit. Damit passt die Größe aller 1552 Dateien auf das Byte (`tools/formats.py`). Die Zeilen stehen von unten nach oben (belegt an Schrift und Logos).

Farbformate: 32 Bit sind die Bytes B, G, R, A (belegt), `0x80` ist ARGB1555 (belegt an `i_menu_dialogback.tex`). `0x800` ist 8 Bit Graustufe. Weitere Formate kommen in den Daten nicht vor. Flags zum Mischen: `0x1` Alpha, `0x4` addieren, `0x40` halbe Deckung, aber nur ohne True-Color-Texturen (siehe "Zeichnen und Licht").

### Spielwerte

Die INI-Dateien nennen je Skript einen Abschnitt (`[zPlayer]`, `[zBullet]`, `[zBoss1]` ...). `[Main Options]` legt die Reihenfolge der Karten fest, `[Mission Chunk Names]` die Missionsnamen. Die Engine liest zur Laufzeit die `.dat` aus der Installation.

### Tabellen (`.dat`), belegt an `strings.dat`

Kopf aus sieben `u32` (0, 0, 16, 1, Bytes der Texte, Zahl der Abschnitte, Zahl der Einträge), danach Sätze:

| Satz | Aufbau |
|---|---|
| Abschnitt | `u32 1`, `u32 Länge`, `u32 0`, Name |
| Eintrag | `u32 2`, `u32 Länge Schlüssel`, `u32 Länge Wert`, Schlüssel, Wert |

Die Längen zählen das abschließende Nullbyte mit, Texte sind Latin-1. `strings.dat` hat einen Abschnitt `English` mit 417 Einträgen; die Menütexte heißen `MENU_TEXT_<Name>` und `MENU_HELP_TEXT_<Name>`.

### Schrifttabelle (`Data/i_font_menu.txt`)

Zeile 1 Zellenhöhe, Zeile 2 Breite des Leerzeichens (beide in Texeln von `i_font_menu.tex`), danach je Zeichen `Zeichen x y Breite`. Groß- und Kleinbuchstaben zeigen auf dieselbe Zelle, `^` ist der Mauszeiger des Menüs. Zeilen mit `#` ohne drei Zahlen sind Befehle (Lauftexte, nicht gelesen).

### Level (`.reg`)

Kopf `"CHCH" | u32 Dateilänge`, danach Sätze. Belegt: bei allen `.reg` der 51 Missionen stimmt die Länge und jeder Satztyp ist bekannt (Test `level_all_regions_and_textures_load`). Die Typen stammen aus dem Lader des Programms (`0x42fb60`).

| Typ | Inhalt |
|---|---|
| 200 | feste Objekte, je 132 Bytes |
| 201 | bewegliche Objekte, je 132 Bytes |
| 202 | Verweissätze der festen Objekte, je 32 Bytes |
| 203, 204, 205 | Namen: Skripte, Objekte, Sichtlisten |
| 206 | Octree, je 0x60 Bytes |
| 207, 208 | Listen aus `u32` |
| 209, 210 | Lichtkarten: Köpfe je 52 Bytes, Bildpunkte je `u16` |
| 211 | Eckfarben, kommt in den Daten nicht vor |
| 212 | Eigenschaften der Objekte |
| 213 | Umgebung der Region, 24 Bytes |

Objekt (200 und 201):

| Ab Byte | Inhalt |
|---|---|
| 12 | `u32` Flags, `0x40` = wird nicht gezeichnet (`0x431ab7`) |
| 16 | Name des Modells, 32 Bytes |
| 48 | 4x4-Matrix aus `float`, zeilenweise, Lage in der letzten Zeile |
| 112 | beweglich: Index des Skriptnamens (untere 16 Bit) und des Objektnamens (obere) |
| 120 | beweglich: Lage der Eigenschaften in 212 |
| 124 | fest: Index des Verweissatzes |

Verweissatz: ab Byte 16 steht die Nummer der ersten Lichtkarte des Objekts, -1 ohne. Jedes Polygon hat eine eigene. Die Reihenfolge ist die der Polygone, Kindmodelle danach (vermutet, die Bilder passen dazu).

Kopf einer Lichtkarte: `u32` Lage der Bildpunkte in `u16`-Schritten, ab Byte 4 vier Paare (u, v) aus `float` für die Ecken, Byte 44 die Größe (obere vier Bit log2 der Breite, untere log2 der Höhe), Byte 45 Flags (offen). Bildpunkte sind ARGB1555. Welches Paar zu welcher Ecke gehört, wenn ein Polygon mehr als vier hat, ist offen (die Engine zählt reihum).

`r_00_sky.reg` ist der Himmel, er wird zuerst und ohne Tiefe gezeichnet (vermutet). Die Kulissen daneben (`r_00dave_skystuff.reg` in `m01_b`, `r_aregionskystuff.reg` in `m03_c`) sind dagegen Regionen wie alle anderen, mit Tiefe und ohne Himmelsschalter: in der Straße `r_14b_genc` steht der blaue Turm der Kulisse vor den Häusern dahinter (belegt, `tools/oracle.py m01_b_sight`, Test `level_draws_the_skyline_like_a_region`). Die Engine lässt durch die Kulissen hindurchgehen: eines ihrer Hochhäuser steht sonst quer über einer Straße des Levels (vermutet, die Kollision ist nicht am Original verglichen). Regionen mit `MenuIncludeRegion` im Namen sind die Menütafeln, sie liegen abseits des Levels.

#### Was gezeichnet wird (belegt, am Original verglichen)

Das Original zeichnet nur die Region, in der die Kamera steht, und die Regionen aus deren Sichtliste (`RenderRegionTree` `0x00431140`). Die Liste ist Satz 205: Namen zu je 32 Bytes, eine Ergänzung oder Gegenrichtung gibt es nicht (`LoadLevel` `0x00423f10` verknüpft sie nur). Auch Kulissen wie `r_00dave_skystuff` erscheinen nur, wo eine Liste sie nennt: aus der Arena des Titan nicht, dort ist die Lücke links dunkler Nachthimmel. Der Himmel `s_sky` geht nach seinem Schalter, nicht nach den Listen.

Das gilt auch für alles, was sich bewegt: Figuren, Geschosse, Funken und die Darsteller der Kameraszenen hängen in der Liste ihrer Region und werden nur mit ihr gezeichnet (`LightVertices` `0x004347f0` läuft die Liste je gezeichneter Region ab, Laternen ebenso in `0x00423370`). Das Original bestimmt die Region in jedem Bild vor Skript und Animation neu (`0x0041cf08`, `UpdateControllerRegion` `0x0041ce00`): solange der Punkt in der alten liegt, bleibt sie, sonst die Region am Punkt, und wo keine ist, wieder die alte. Angehängte Teile nehmen die Region ihres Trägers. Am Original verglichen über dem Wasser am Start von `m01_a` (900, -2766, 241 nach Norden): in den Straßen dahinter stehen Autos und Figuren, gezeichnet wird keine (Test `level_draws_no_figure_outside_the_drawn_regions`).

In der Engine hat ein Akteur vor seinem ersten Bild keine Region. Liegt er dann in keiner (die Piranhas unter dem Wasser), nimmt sie die der Datei, die das nächste Objekt dieser Vorlage setzt (Ersatz für die Datei des Objekts selbst, nicht am Original verglichen). Der Regen bleibt an keine Region gebunden (nicht untersucht).

Die Region eines Punkts steht in `blueprint.bp` der Mission (Kopf wie `.reg`): Satz 300 Knoten eines Baums zu 24 Bytes (Vater, Kind, Geschwister, Anzahl der Grenzen, erste Grenze, Region, je `i32`, -1 ohne), Satz 301 Grenzen zu 12 Bytes (`u32` Richtung 0 bis 8, `float` von, bis), Satz 302 Namen der Regionen zu 36 Bytes. Anzahl 999999 heißt Quader: die drei folgenden Grenzen sind x, y, z. Sonst zählen die Richtungen x, y, z, (x-y), (y+x), (y-z), (z+y), (x-z), (z+x), die schrägen mal 0,7071. Der Baum wird von der Wurzel ins erste Kind, das den Punkt enthält, abgestiegen (`0x0043b660`, `0x0043b3e0`). Liegt die Kamera in keiner Region, gilt die letzte weiter (`0x0040bd60`).

Das Original zeigt dadurch an engen Stellen selbst leere Stadt, wenn die Kamera noch in der alten Region hängt, etwa in `m01_a` bei 720.7, -2225.6, 318.5 nach Norden (`tools/oracle.py m01_a_sight`, Test `level_draws_only_the_regions_the_original_draws`). Die Engine macht es genauso, auch in der freien Kamera.

`zVisibility` (`zVisibility.dll` `0x100015c0`, in `m03` bis `m15`) ändert die Liste einer Region, sobald seine Nummer kommt. Werte: Wort 0 die Nummer, ab Byte 4 die Region, ab 36 zehn Namen dazu, ab 356 zehn Namen weg, Byte 676 0 heißt nur einmal.

Offen: Was sich bewegt (Figuren, Geschosse, Effekte, was eine Kameraszene führt), zeichnet die Engine überall, das Original nur in sichtbaren Regionen.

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

### Objekte ohne Skript: Autos, Antenne, brennende Bäume

Die vier Autos hinter dem Menü (`v_hovercar_a_live` bis `_live03`) und die Antenne haben kein Skript: sie spielen ab dem Laden die erste Animation ihres Modells in Schleife (`test` 3240 Takte, `testrun` 600, `light_pulse` 312). Die Drehung der Animation kommt auf die Lage des Objekts, ihre Verschiebung auf dessen Ort. An der Antenne schwillt die Reichweite ihrer fünf Lampen nacheinander von 0 auf 80 und zurück, dazu blendet je eine Fläche ein. Verglichen mit Bildern des Originals (Orakel, 40 Bilder über 40 s): mit zwei Bildern Versatz des Orakels liegen Autos, Reflexe und Blinken an derselben Stelle, das Glühen der Antenne in Mitte und Helligkeit innerhalb eines Prozents. Die Lichtkegel der Autos (`box03`, `box13` mit `a_spotlight_beam`) sind zwei flach liegende Streifen mit Teilflag `0x2000`, siehe [Streifen](#streifen-und-scheinflächen-teilflags-0x2000-und-0x100); gedreht zur Kamera überlappen sie sich zu einem breiten Strahl wie im Original (mittlerer Farbfehler im Strahl bei Bild 90: 3,6 statt 7,4, Test `level_menu_beams_like_original`).

Das gilt in jedem Level (`Scene::play`, nach den Schritten der Mission, im Pausenmenü steht es still): jedes sichtbare Objekt ohne Skript, das keine Zierde ist und dessen erste Animation es bewegt, dreht, in der Größe oder an seinen Lampen ändert. 425 platzierte Objekte, alle Animationen laufen in Schleife (Flags im Animationssatz ab 32 sind 0; `0x004037c0` hielte bei Flag `0x2` am Ende an). Die toten Bäume in `M07_A` und `M08_C` (`p_tree_dead*`, Animation `death`, 560 Takte) verlieren die Krone, der Stamm brennt, ein Stumpf bleibt, dann beginnt alles neu; so auch im Original (Orakel: Flammen bei den Bildern 910 und 1000, bei 975 aus). Dazu kommen schwenkende Scheinwerferziele und Ähnliches. Die Wände eines solchen Objekts bleiben dort, wo es steht. Was eine Kameraszene bewegt, wartet auf seine Szene (vermutet, dass das Original es bis dahin auch spielt).

### Gewitter

Aus `zWeather.dll` und dem Programm gelesen (`0x43e1ab`, `0x424920`). Ein Objekt mit Skript `zweather` handelt, wenn seine eigene Nummer (Wort 0) als Nachricht kommt, meist von einem Auslöser. Seine Werte als `u32`: Wort 13 gleich 0 schaltet den Blitz ein, gleich 1 aus, sonst bleibt er wie er ist; Wort 14 wählt das Muster (0 bis 4), Wörter 16 und 17 sind kürzeste und längste Pause in Sekunden (`float`). Der erste Blitz kommt sofort beim Einschalten, jeder weitere nach einer Pause. Mit jedem Blitz kommt ein Donner, zufällig einer aus vier (`e_thunder_ambient_01` bis `_04`, Namen aus dem Abschnitt `zWeather` in `SlaveZero.dat`, sonst aus dem Skript), ohne Ort und einmal abgespielt. Die Lautstärke kommt aus `audio.dat` (Einträge ` (2D)`, `Volume` 50). Der Regen desselben Objekts steht unter [Regen](#regen).

Ein Blitz ist eine Folge von Farben, jede ein Bild lang, auf jede folgt ein Bild ohne Blitz (`rainTimeSlice` `0x43d340`, Tabellen ab `0x45a6d0`). Das Programm rückt den Zeiger vor, bevor es die Farbe liest, darum endet jede Folge mit der ersten Farbe der nächsten Tabelle. Mit `1` für Weiß, `0` für Bläulich (0,7 / 0,7 / 1) und Lücke für das Bild ohne Blitz: Muster 0 `1 0`, 1 `0 1`, 2 `1 1 1 0`, 3 `0 0 0 0`, 4 `1 0 1 1`.

Licht: In einem Blitzbild hat die Levelgeometrie kein eigenes Licht, Lichtkarte und Grundlicht fallen weg. Jede Fläche bekommt die Blitzfarbe mal `min(nz + 0,2, 0,7)` (`nz` ist der Anteil der Normale nach oben), Böden also 0,7 und Wände 0,2, in den 5 Bit je Kanal einer Lichtkarte (`0x426c40`). Flächen, die weiter als -0,2 nach unten sehen, bleiben wie sie sind (aus dem Programm gelesen, an keinem Bild geprüft). Verglichen mit Blitzbildern aus `m14_a` (`tools/oracle.py weather_m14_a`, Test `level_m14_a_lightning_like_original`): die Engine gleicht ihnen zu 98 %. Figuren beleuchtet das Original je Eckpunkt (`0x424920`, nach oben zeigend das Dreifache), das macht die Engine ebenso, an Bildern geprüft ist es nicht.

In `m14_a` schaltet ihn der Auslöser ein, in dem der Spieler startet (4100), in `M07_B` ein Auslöser unterwegs (4106), in `m15_c` der Auslöser des Endkampfs am Spielerstart (9200) und davor der Vorspann (12033). In `m01_a` gibt es keinen. Annahmen der Engine: Ein Bild des Musters dauert 1/30 s, die Pausen folgen fest aus der Nummer des Blitzes, welcher Donner kommt, folgt ebenfalls fest aus der Nummer des Blitzes, ein späteres Gewitter ersetzt das frühere (im Original blitzen dann beide weiter).

### Regen

Aus `zWeather.dll` (`0x10001370`, `0x100016b0`) und dem Programm gelesen (`0x43dd20`, `0x43d340`, `0x43d9a0`, `0x43db00`). Das Wetterobjekt schaltet mit Wort 1 den Regen: 0 ein, 1 aus, sonst bleibt er wie er ist. Dazu gehören der Ton und die Tropfen.

- **Ton:** die Schleife `e_rain_ambient_01` (`Rain Sound` im Abschnitt `zWeather`), ohne Ort, bis zum Ausschalten.
- **Tropfen:** das Modell `e_raindrop` aus `Gallery.zip`, ein schmales Dreieck von 56 Einheiten Länge. Es fallen nur Tropfen vor der Kamera, im Raum zwischen den Entfernungen aus Wort 4 und 5.

| Wort | Bedeutung | Grenzen |
|---|---|---|
| 2 | Tropfen in der Luft (`u32`) | 5 bis 500 |
| 3 | neue Tropfen je Takt höchstens (`u32`) | 1 bis 100 |
| 4, 5 | nächste und fernste Entfernung (`float`) | 10 bis 200, 201 bis 2000 |
| 6 | Falltempo je Takt (`float`), je Tropfen das 0,8- bis 1,2-fache | 10 bis 60 |

Ein Tropfen beginnt über dem höchsten Punkt des sichtbaren Raums und verschwindet unter dem tiefsten. Verlässt er das Bild seitlich, kommt er auf der anderen Seite wieder herein; kommt ihm die Kamera zu nah, fällt er in der Ferne weiter. Nach dem Ausschalten fallen die letzten zu Ende. Dächer halten ihn nicht auf, dafür schalten Auslöser den Regen in Innenräumen aus.

Regen schalten Objekte in `m03_a`, `m03_c`, `m04_a`, `m05_a`, `m05_b`, `m06_a`, `m07_b`, `m14_a`, `m15_b` und `m15_c` ein. Meist sind es nur 10 bis 40 Tropfen, 200 in `m14_a` ab Nummer 4106, 250 im Vorspann von `m15_c` und 400 in `m03_c`.

Verglichen mit dem Original in `m14_a` (`tools/oracle.py weather_m14_a`, Test `level_m14_a_rain_like_original`): in der Luft sind mit der Einstellung vom Start (20 Tropfen) im Mittel 18,3, nach 4106 (200 Tropfen, 4 neue je Takt) 81,6, in der Engine 18,4 und 81,6. Mehr werden es mit 4 neuen je Takt nicht, weil ein Tropfen nach rund 20 Takten unten ist. Die Zahl liest der Lauf aus dem Speicher (500 Plätze, `0x457678` zählt die freien). Die hellste Farbe eines Tropfens ist in beiden Rot 40, Grün 59, Blau 79: 0,4 der Textur, damit zeichnet die Engine (das Original nimmt vermutlich das Licht des Bodens). Der Timer `h_timer_101` des Levels sendet um Bild 694 noch einmal 4100 und stellt auf 20 Tropfen zurück.

Annahme der Engine: ein Takt ist 1/30 s. Das Original bewegt den Regen einmal je gezeichnetem Bild, er fällt also auf einem schnellen Rechner schneller (Video von `m14_a`, PC).

### Himmel und Nebel

Aus `zWeather.dll` (`0x10001370`, `0x100016b0`), dem Programm (`0x408ab0` `SetSky`, `0x43b300`, `0x43d340`, `0x43dd20`) und `d3d.dll` gelesen.

**Himmel:** Wort 18 des Wetterobjekts schaltet das Objekt `s_sky` des Levels (aus `r_00_sky.reg`): 0 ein, 1 aus, sonst bleibt es wie es ist. Beim Laden eines Levels ist er aus, bis ein Wetterobjekt ihn einschaltet, meist mit dem Auslöser am Spielerstart. Ohne Himmel bleibt der Hintergrund schwarz. Aus geht er in `m03_c`, `m07_c`, `m13_c`, `m15_a` und `m15_b`, soweit dort jemand die Nummer sendet. Auf 4300 in `m03_c` hören zwei Objekte, eines schaltet ein, eines aus: im Video des Originals ist der Himmel zu sehen, also gilt das zuerst platzierte. Vermutet: Neue Objekte kommen im Original vorn in die Liste, das zuerst platzierte hört die Nachricht zuletzt. Die Engine geht deshalb rückwärts durch Objekte mit gleicher Nummer. In der freien Kamera zeigt sie den Himmel immer.

Verglichen in `M07_C` (`tools/oracle.py weather_m07_c`, Test `level_m07_c_sky_like_original`): hoch über dem Start zeigen beide Wolken und die ferne Stadt, nach 5107 ist alles schwarz, die Engine gleicht den Bildern zu 100 %. Nicht gebaut sind die Lichtkegel der Suchscheinwerfer (`zSpotlight`), die im Original über der Zugstrecke stehen.

**Nebel:** Das Original zeichnet mit Direct3D keinen, die Engine darum auch nicht. Die Wörter 7 (0 ein, 1 aus), 8 bis 10 (Rot, Grün, Blau, 0 bis 255), 11 und 12 (nah, fern, `float`) füllen die Leveldaten zwar aus, das Skript reicht sie auch weiter (Wort 7 nicht), aber `SetWeatherState` liest sie nicht: Farbe und Entfernungen im Programm bleiben 0. In `d3d.dll` meldet `hwAPI_CanDoFogging` außerdem immer 0, und `hwAPI_BuildFogTable` schaltet den Nebel von Direct3D nur ab. Der Glide-Renderer `3dfx.dll` könnte Nebel zeichnen, bekommt vom Wetter aber dieselben Nullen (sein Bild ist nicht geprüft). Dazu passt der Vergleich mit dem Original in `m01_a`: Das Level verlangt Nebel von 100 bis 2000, die Bilder gleichen sich ohne Nebel zu über 99 %. Auch im Vorspann (Video, Nebel ab 300 bis 1200 verlangt) stehen ferne Hochhäuser klar im Bild. Wort 15 (Blitz hellt den Nebel auf) bleibt damit ohne Wirkung, es ist in allen Leveln 0.

### Gebäude

Ein Gebäude mit Skript `zbuilding` liegt bis zu dreimal in seiner Region, wenige Einheiten auseinander: das Objekt selbst (ohne Lichtkarten), das stehende Modell mit Lichtkarten (meist `<name>_static`) und `<name>_husk` als Ruine. Solange es steht, zeigt das Original das stehende Modell (gemessen an `m01_a`, `m14_a` und `M09_C`). Die Engine zeichnet Ruine und graues Doppel nicht, solange das Gebäude steht. Wie es fällt, steht unter [Einsturz und Explosionen](#einsturz-und-explosionen).

All 645 `zbuilding` objects of the shipped levels have a standing model, and `zBuilding.dll` `0x10002bc0` reports an error for one without. So no ruin of a shipped level shows while its building stands. Checked with `d_weird_thing` of `M04_B` against the original, before and after it falls (SLZ-6263). A `_husk` that no building claims is an ordinary static object and goes by its own flags.

### Animierte Texturen

Eine `.tex`-Datei trägt im Kopf die Zahl ihrer Bilder, die Bilder folgen aufeinander, bei Flag `0x8` jedes mit seinen Verkleinerungsstufen. Das Original startet jede mit 15 Bildern je Sekunde (`0x4051da`, Wechsel in `0x403520`); Skripte können das Tempo ändern (vermutet).

Verkleinerungsstufen: `d3d.dll` des Originals nimmt die gespeicherten Stufen und je Bildpunkt die nächste (`D3DTFP_POINT`, mit einer Option in den Einstellungen linear; gelesen ab `0x100065b6`). Die Engine tut das in beiden Renderern. Der Software-Renderer bestimmt die Stufe aus der längeren Achse der Ellipse, die ein Bildpunkt in der Textur abdeckt; das liegt am nächsten an Direct3D 9 auf der geprüften Grafikkarte. Damit gleichen die Bilder aus `m01_a` dem Original zu 99,8 % (Start) und 99,2 % (nach einem Lauf), ohne waren es 97,6 % und 97,7 %.

### Kamera

Das Original hält sie ab `0x4e28c0`: 4x4-Matrix mit den Spalten rechts, oben, vorne (dort ist y oben), dazu die Lage in Weltkoordinaten (z oben). Bildwinkel 90 Grad in der Breite (Brennweite 320 Pixel bei 640). Das Orakel schreibt sie zu jedem Bild ins Protokoll. Im Menü steht sie auf dem Objekt `menu_start_1` in `r_startup_menu.reg` (erste Zeile vorne, dritte oben).

### Ton

Die Archive unter `Data/`: `audio.zip` (Geräusche, `.wav` mit PCM), `ambient.zip` (Umgebung), `music.zip` (Musik) und `vo.zip` (Sprache), die letzten drei `.wv2`. `music.zip` und die Sprache liegen auf der CD getrennt, `tools/setup.py` holt sie mit (Sprache: Englisch; welches Archiv gilt: "Sprachen").

**`.wv2`** (belegt, aus `wDSound.dll` gelesen): IMA/DVI-ADPCM, 4 Bit je Wert, oberes Halbbyte zuerst. Kopf zu 28 Byte:

| Offset | Inhalt |
|---|---|
| 0 | `WAV2` |
| 4 | u32 Art: `0xC0000001` ADPCM, `0x80000001` PCM |
| 8 | u32 Länge dekodiert |
| 12 | u16 Kanäle, u16 Bits (16) |
| 16 | u32 Abtastrate (11025 oder 22050) |
| 20 | u32 Länge dekodiert, u32 Länge der Daten |

Die Daten stehen in Blöcken zu 500 Byte, bei Stereo ist die erste Hälfte jedes Blocks links, die zweite rechts. Vorhersage und Index beginnen bei 0 und laufen über die Blöcke weiter. Der Decoder der Engine (`engine/assets/sound.cpp`) wurde auf allen 652 `.wv2` mit dem Decoder des Originals (Funktion bei `0x10001580`) verglichen: Wert für Wert gleich. Fünf Musikstücke tragen 47 Byte mehr Daten, als der Kopf angibt; die Engine hört bei der angegebenen Länge auf. Was das laufende Original wann wie laut spielt, schreibt das Orakel mit (`docs/oracle.md`, "Tonprotokoll").

**Prüfen ohne Ton** (belegt, Lauf der Exe): Im Hintergrundmodus und ohne Soundkarte wird im Takt der Karte gemischt und das Ergebnis verworfen. Nach jeder Kameraszene steht `scene sound: x of y s` im Log, `x` sind die Sekunden, in denen der Mischer nicht nur Stille geliefert hat. Ein Lauf durch Vorspann und Eröffnung von `m01_a` ergibt 69,8 von 69,8, 61,5 von 61,5 und 20,7 von 20,7 s. Der Test `app_new_game_plays_the_intro` hält das auf dem Weg des Spielers fest (Hauptmenü, neues Spiel). Ungeprüft bleibt nur die Ausgabe über die Soundkarte selbst.

**Welcher Ton wann** (belegt, wo nichts anderes steht: aus den Skript-DLLs, `wDSound.dll`, `SlaveZero.exe` und den Leveldateien gelesen, nicht am laufenden Original gemessen; Adressen in Klammern; 120 Ticks sind eine Sekunde). Was je Level spielt und welches Objekt die Zahl dazu schickt, listet `tools/sound_triggers.py [Level ...]`, mit `--silent` nur das, was niemand startet.

- `SlaveZero.dat` nennt je Abschnitt die Geräusche (`FireSound`, `Death Sound`, `Step Sound`, `Ouch Sound 1` bis `4` ...). Die Modelle tragen Animationsereignisse (`left_step`, `right_step`, `step` ...), daran hängen die Schritte.
- `szOptions.ini`, `[Audio]`: `Audio On`, `Music On`, `Ambient On`, `Music Volume`, `SFX Volume`.

Die Skriptobjekte im Level (Werte als u32, Namen ab dem genannten Byte):

| Skript | Werte | Verhalten |
|---|---|---|
| `zJukeBox` | Wort 0 Startnummer, Byte 4 das Stück, Wort 9 Stoppnummer; Wort 10 (1 bis 10 als float) liest das Skript nicht | läuft in Schleife ohne Überblendung; die Stoppnummer entfernt das Objekt, es startet nie wieder (`0x10001390`). Mehrere Stücke laufen unabhängig, wer wechseln will, stoppt das alte mit derselben Zahl |
| `zVoiceOver` | Wort 0 Startnummer, Wort 1 Musik absenken (nur ob, nicht wie viel; keine Lautstärke der Zeile), Wort 2 Rang, Byte 12 die Zeile, Wort 11 wiederholbar, Wort 12 Nummer danach, Wort 13 Pause in Sekunden (float) | siehe unten (`0x10001410`, `0x100015b0`) |
| `zAmbientAudio` | Wort 0 nur nach vorn hörbar, Wort 1 Winkel dazu (90 Grad zu jeder Seite), Wort 2 volle Lautstärke bis, Wort 3 Hörweite (beide float, Wort 1 auch), Byte 16 der Ton | keine Startnummer: läuft in Schleife, solange die Kamera in Hörweite ist (`0x10001460`), immer mittig. Nur ein Objekt von 244 hat Wort 0 ungleich 0 |
| `z3DAudio` | Wort 0 Start, Wort 1 Stopp, Byte 8 der Ton, Byte 40 der Name des Objekts, von dem er kommt, Wort 18 Höhe darüber, Wort 19 Schleife, Wort 20 wiederholbar | folgt dem Objekt, endet mit dessen Zerstörung (`0x10001410`, `0x10001510`) |
| `zReverb` | Wort 4 Startnummer; Worte 0 bis 3 vermutet Hallwerte, das Skript nutzt sie nicht erkennbar | schaltet den Hall aus `reverb.dat`, Abschnitt mit dem Namen des Objekts (`EAX Environment`); immer nur einer (`0x100012f0`). Im Original nur mit 3D-Hardware zu hören, in der Engine mit der Option `Reverb` (siehe "Hall und Verdeckung") |
| `zWeather` | Wort 0 Startnummer, Wort 1 Regen (0 an, 1 aus, sonst unverändert), Wort 13 Gewitter (ebenso), Worte 16 und 17 Sekunden zwischen den Donnern | Regen `e_rain_ambient_01` in Schleife; der erste Donner sofort, dann in zufälligem Abstand einer von vier gleich wahrscheinlichen (`0x100012b0`, `0x100016b0`) |

Musik und Umgebung schließen sich aus: Umgebung und ihre Ton-Ströme spielen nur, wenn die Musik aus und `Ambient On` an ist (`zAmbientAudio` `0x10001460`, `wDSound.dll` `0x10004bd0`). Der Regler im Menü kennt vier Arten: Musik, Umgebung, nur Geräusche, alles aus (`SetAudioMode`, `SlaveZero.exe` `0x439430`).

Musik (belegt aus den Skript-DLLs, `wDSound.dll`, `SlaveZero.exe` und dem Tonprotokoll, umgesetzt):

- Jedes `zJukeBox` gilt für sich: Die Startnummer erreicht es nur, solange es noch nicht gespielt hat, die Stoppnummer beendet es für den Rest des Levels, auch wenn es noch wartet. Stücke wechseln hart, ohne Überblendung. Die Schleife beginnt am Ende der Datei nahtlos von vorn (`wDSound.dll` `0x10006970`).
- Die Musik endet mit dem Level: `UnloadLevel` (`SlaveZero.exe` `0x424200`) löscht alle Objekte. Auch zwischen den Abschnitten einer Mission trägt sich nichts weiter; das neue Level ist still, bis eine seiner Zahlen kommt. Nach dem Laden eines Spielstands beginnt das laufende Stück von vorn (`zJukeBox` `0x10001300`).
- Im Menü einer Mission läuft die Musik weiter, Geräusche und Sprache halten an (Tonprotokoll `sound_music`). Angehalten wird die Musik nur, wenn das Fenster den Fokus verliert (Nachricht 0x430).
- Kein Kampf und kein Boss wechselt die Musik von sich aus, nur die Zahlen der Level. Tod, Sieg und Niederlage schicken keine, die Musik läuft weiter.
- Der Regler wirkt mit 3322 · log10(Wert) Millibel, also 10 dB je Halbierung (`wDSound.dll` `0x100070c0`), dazu kommen `Volume` − `Base Volume`: voll aufgedreht -400, halb -1400.
- **Fehler des Originals:** Eine Kameraszene stellt die Musik auf 0,5 und am Ende auf den Wert der Optionen zurück. `wDSound.dll` schreibt aber jeden gesetzten Wert in eben diese Optionen (`0x1000806c`): Zurückgestellt wird auf 0,5. Ab der ersten Szene bleibt die Musik 10 dB leiser, auch in den folgenden Levels, bis der Spieler den Regler bewegt (Tonprotokoll: in `m01_a` durchgehend -1399, in `m01_b` ohne Szene -400). Die Engine spielt es genauso, ändert aber die gespeicherte Einstellung nicht und macht eine leiser gestellte Musik nicht lauter.

Sprache (`zVoiceOver`):

- Eine Zeile hört auf ihre Startnummer nur, solange sie ruht: nicht, während sie spricht oder ohne Wiederholbarkeit ihre Pause abwartet (Zustand 1 in `0x10001410`).
- Rang: je kleiner die Zahl, desto wichtiger. Eine neue Zeile unterbricht eine laufende mit gleicher oder größerer Zahl; ist die laufende wichtiger, fällt die neue weg und wird nicht nachgeholt.
- Nach dem Ende einer Zeile, auch einer unterbrochenen, vergeht die Pause (Sekunden mal 120 Ticks), dann schickt sie ihre Nummer danach, wenn diese größer als 0 ist. So hängen die Funksprüche aneinander.
- Ohne Nummer danach und ohne Wiederholung ist das Objekt nach dem Ende weg, die Zeile kommt also einmal.
- Die Zahl 17005 bricht die laufende Zeile samt Folge ab; bereits laufende Pausen gehen weiter. Sie kommt aus den Animationen von Kameraszenen (`trigger_17005` in Direktor-Modellen, etwa `m00_intro`, `m01_a`, `m02_a`), keine Skript-DLL außer `zvoiceover.dll` kennt die Zahl. Pause und Fortsetzen folgen dem Menü.
- Nach dem Laden eines Spielstands spielt eine Zeile, die gerade lief, wieder von vorn (vermutet: Nachricht 0x850 lädt und startet sie, `0x10001340`).
- Auf dem HUD zeigt eine Sprachzeile nichts: Das Skript ruft nur Tonfunktionen und schickt seine Nummer. Die Missionsmeldungen sind ein eigenes Skript (`zMessage`).
- Die Figur schickt 17004 beim Tod (`zPlayer::StartDeath` `0x1000cfc0`); in `m01_b` hängt daran `vo_m1cgw_li_12`.
- Die Absenkung der Musik kommt aus `audio.dat` (`VO Volume Decrement`) und steht dort auf 0: Sie ist in den Daten abgeschaltet.
- Wer spricht, sagt nur der Dateiname (`vo_m2_li_03a`: Li, `oldone`, `sentinel`, `sovkhan` ...). Belegt ist damit der Name, nicht die Stimme.

**In der Engine** (`engine/game/zvoiceover.cpp`): Die Zeilen sind Teil der Spiellogik und nicht der Tonausgabe, weil andere Skripte auf die Folgenummern warten (Trigger, Zähler, Türen, Warnleuchten und das Levelende in `m05_a`, `m05_b`, `m06_a`, `m11_a`, `m11_b`, `m14_c`) und ein Spielstand sie auf denselben Schritt zurückbringen muss. Die Länge einer Zeile kommt aus `vo.zip`. Der Test `voice_lines_of_every_level` hält für alle 51 Level fest, welche Zeilen die Engine auslösen kann. Die übrigen haben entweder keinen Absender (nächster Absatz) oder einen, dessen Skript oder Ereignis noch fehlt:

| Level | Absender, der in der Engine fehlt |
|---|---|
| `m05_a`, `m05_b`, `m09_b`, `m09_c`, `m11_a` bis `m13_b`, `m03_b` | Ereignisse auf Wegen (`zPath`) von Fahrzeugen und Gegnern, die es noch nicht gibt (Konvoi, Manta, UmberKnight, Landeschiff, Nemesis) |
| `m15_c` | Phasen des Endgegners (`zBoss5`) |

In `m01_a` und `m01_b` fehlt kein Absender. Gegen das Tonprotokoll des Originals (`sound_m01_a`) setzen alle sechs Funksprüche der Eröffnung höchstens ein Bild versetzt ein und sind gleich laut (Test `app_radio_like_original`).

Zahlen ohne Absender: In 35 der 51 Level haben zusammen 290 Einträge von `zVoiceOver` eine Startnummer, die kein Objekt des Levels schickt (`--silent`). Dem Anschein nach sind es Reste kopierter Sätze, etwa die Spottzeilen `vo_mx_titan_*` und `vo_mx_umberknight_*` in den Missionen 11 bis 13 und in `m01_a` die Zahlen 2512 bis 2517. Keine der Skript-DLLs enthält diese Zahlen, `vo_`-Namen oder Rechnungen, die sie ergäben: Vermutet wird deshalb, dass das Original sie nie spielt. `m01_a`: Die dritte Musik (5902) startet niemand, und die zweite stoppt niemand.

Töne der Spielskripte:

| Skript | Ton und Auslöser |
|---|---|
| `zDoor` (`0x100013d0`, `0x100016d0`, `0x100020d0`) | Wort 4: 0 Tor (Auftakt, danach Schleife, am Ende der Animation Abschluss, je für Öffnen und Schließen), 1 Irisblende (ein Ton je Richtung). Beim Ereignis `door_halt` in `door_open` hört die Schleife auf, der Klemmton spielt und das Tor steht, bis seine Zahl noch einmal kommt; dann geht es mit dem Auftakt von dort weiter. In `door_close` tut das Ereignis nichts. Kein Level hat ein Tor mit `door_halt` |
| `zPlayer` Schritte (`0x100049a0`) | Ereignisse `left_step` und `right_step`, Abspielrate zufällig um −4000 bis +3000 Hz versetzt; steht der Fuß im Wasser, `WaterStepSoundLeft` und `Right` |
| `zPlayer` Boden (`0x10005b90`) | `LandSound` bei jeder Bodenberührung |
| `zPlayer` Strafe (`0x1000e770`, `0x10002080`) | `StrafeIntroSound`, nach der Animation `StrafeLoopSound` bis zum Ende; derselbe Auftakt beim Hochziehen (`0x10006f90`) |
| `zPlayer` Faust (`0x10008810`, `0x10008a70`, `0x10008e70`) | Luftton `Punch 1` bis `4 Whiff` je nach Schlag, mit Träger `Girder Whiff`; Treffer `Punch n Hit` oder `Girder Hit`; Rate −3000 bis +1000 Hz |
| `zPlayer` Stampfen (`0x10009170`) | beim Ereignis `stomp` einer der Treffertöne der Faust, ohne versetzte Rate; die Stelle des Landegeräuschs wird gesetzt, gespielt wird es nicht |
| `zPlayer` Treffer und Tod (`0x1000caa0`, `0x1000cfc0`) | einer von vier `Ouch Sound` mit gleicher Wahrscheinlichkeit und zufälliger Rate; `DeathSound` |
| `wHud` (`0x10003fb0`, `0x100043a0`, `0x10002d90`) | alles ohne Ort: `i_hud_reticule_track` einmal je neuem Ziel, `i_hud_reticule_lock` in Schleife, sobald die Marke nach 60 Ticks sitzt; `i_hud_display` je Meldung; `i_hud_health_warn` immer wieder, solange die Panzerung bei höchstens 20 liegt. In Kameraszenen still |
| `zPlayer` Visier (`0x10009b00`) | `ReticuleChangeSound`, wenn sich die Art des Ziels ändert |
| `zTraffic` (`0x10002100`) | Hupe: eine von zweien, beim Laden je zur Hälfte gelost; hupt im Fahren, wenn ein Objekt näher als 60 Einheiten ist oder die Figur nah vor ihm steht, und nur, wo die Kamera hinsieht |
| `zHover` (`0x10001b70`) | `v_hovercar_A_doppler`, solange die Figur auf 500 Einheiten heran ist: Das Skript ruft das Abspielen jedes Bild ohne Schleife auf, der Ton (0,93 s) beginnt also nach seinem Ende neu und klingt nach dem Entfernen aus. Er folgt dem Wagen. Abgeschossen `e_explosion_small_01` bei jeder Explosion |
| `zPickup` (`0x100013b0`, `0x10001730`) | Heilkugeln: `p_health_idle_loop` dauernd; beim Aufnehmen `PickupHealthSound` oder `PickupSound` |
| `zDestructible` (`0x10001640`, `0x10001d20`) | ab Byte 16 ein Dauerton ab Levelstart (so brummen die Generatoren); den Ton ab Byte 48 gibt es an seine Explosionen weiter und spielt ihn beim Ereignis `play_death_audio` selbst, nur wenn er `e_explosion_generator` heißt |
| `zAnimPlayer` (`0x100019d0`, `0x10001670`) | ab Byte 48 Schleife während der Animation, ab Byte 80 Ton am Ende oder bei `anim_halt` |
| `zBuilding` (`0x10001820`), `zConvoy`, `zZeppelin` | ab Byte 12 der Einsturz; ab Byte 56 und 32 der Motor in Schleife |
| `zExplosion` (`0x100012b0`, `0x100014c0`) | Flag 0x2 einmal, mit −3000 bis +2000 Hz; Flag 0x40 in Schleife. Explosionen, die eine Explosion nachzieht (Ereignisse `explosion_<Vorlage>`), erben den Ton und klingen jede selbst |
| `zBullet` (`0x100022d0`, `0x10001450`) | ohne eigenen Treffer-Ton der Waffe einer von drei Querschlägern, Rate −4000 bis +2000 Hz, und nur bei jedem fünften Einschlag (ein Zähler für alle Geschosse, auch Treffer auf Gegner). Im Wasser derselbe Ton mit `_w`, mit eigenem Zähler. Mit eigenem Treffer-Ton bei jedem Einschlag, −100 bis +100 Hz |
| `zPed`, `zDriver` | Schrei, einer von zehn, beim Laden gelost: wenn die Figur näher als 80 Einheiten und zu sehen ist; ein Platschen beim Zertreten |
| `zTrain` (`0x10001c30`) | Motor in Schleife vom Anfang bis zum Ende des Wegs |
| `zDarkTarget` | nennt ab Byte 4 einen Ton, liest ihn aber nach dem Laden nicht mehr |
| `zFMA` (`0x100012b0`) | siehe [Kameraszenen](#kameraszenen): stellt für die Szene auf Musik (außer bei ganz ausgeschaltetem Ton) und deren Lautstärke auf 0,5 |

`RoarSound` und `StrafeOutroSound` stehen in `SlaveZero.dat`, `zPlayer.dll` liest sie nicht.

Waffen der Figur: Ein Ton je Schuss, der den vorigen abbricht: Avenger (das Kettengewehr), Plasma 200, Plasmasalve, Plasma-Rail, Shrieker, Valhalla, Belagerungskanone, StoneDog, Zulu, die mit Plasma, Shrieker, Valhalla und Rail mit zufälliger Rate. Schleife beim Feuern und Abschluss beim Loslassen: Cyclone, Ironroar, Plasma 400, DMAT-Gewehr. Dazu Ziehen, Wegstecken und Leerklicken (nur, wenn es nicht schon klickt). Raketen und Plasmageschosse tragen im Flug eine Schleife und haben einen Trefferton.

Gegner: Die Namen stehen im Abschnitt des Gegners in `SlaveZero.dat`, je Bezirk ein eigener. Gemeinsames Muster: Schritt am Ereignis der Animation, ein Ton je Treffer und Tod.

| Skript | Darüber hinaus |
|---|---|
| `zPiranha` | Schleife beim Feuern (`0x10007ef0`), Abschluss am Ende der Salve (`0x10003980`) |
| `zSentinel1`, `zUmberKnight`, `zArbiter`, `zJammer`, `zRaider` | ein Ton je Schuss. Dazu Schild an, getroffen und zerstört (`zArbiter` `0x100037a0`, `zUmberKnight` an), Düsen (`zArbiter`, `zJammer`), Flug in Schleife (`zRaider`) |
| `zBlackWidow` | Schleife und Abschluss (`0x10005f30`), Aufrichten und Absenken |
| `zBlackWidow`, `zBloodKnight`, `zWolfSpider` | zwei Treffertöne, einer davon gelost |
| `zWolfSpider`, `zGhostSpider` | beim Loslassen einer Ghost Spider `a_wolf_fire`; der `Fire Sound` der Wolfsspinne wird geladen und nie gespielt. Ghost Spider: Schritte in Schleife, `a_ghost_beep` in Schleife während des Sprungs, angeklammert still, Explosion (belegt aus den DLLs) |
| `zTitan` | Aufladen, Schuss, Raketen, Armhieb und Landung (`0x10003ac0`, `0x10005ab0`, `0x10005c90`, `0x10003db0`, `0x10005ed0`) |
| `zShiva` | Aufladen in Schleife, Schuss, Raketen |
| `zTank`, `zHyena`, `zAPC`, `zFireFly`, `zManta`, `zCruiser` | Motor in Schleife ab der Startzahl; `zAPC` außerdem Türen auf und zu und das Absetzen |
| `zCommando` | Schuss; `a_ped_squish` bei jedem Tod, ob Schuss, Stampfen oder Explosion, und wenn etwas in ihn hineinläuft (`0x10001830`, `0x10001960`) |
| `zTurret`, `zSDS` | Schuss; Schleife der Bewegung und Abschluss |
| `zBoss1` bis `zBoss5` | eigene Sätze je Angriff und Phase, die Zahlen stehen in `SlaveZero.dat` |

Wer die Zahlen schickt (0x3f9, siehe [Auslöser](#auslöser)): Außer den dort genannten Skripten sind es beim Tod `zArbiter` Wort 9, `zBlackWidow` 9, `zBloodKnight` 6, `zConvoy` 2, `zDropShip` 1, `zEmbryo` 11, `zJammer` 7, `zManta` 34, `zRaider` 2, `zSDS` 12, `zShiva` 16, `zSlave1` 11, `zTitan` 10, `zTrain` 11, `zTurret` 19, `zUmberKnight` 19 und `zWolfSpider` 7, bei `zLevel` Wort 0 zum Levelstart und bei `zVoiceOver` Wort 12. Die Bosse nehmen ihre aus `SlaveZero.dat`. Die Figur schickt 17001 beim Todessturz und 17004 beim Tod. Dazu kommen die Ereignisse `trigger_<Zahl>`.

Lautstärke und Ort (`wDSound.dll`):

- `audio.dat` hat je Ton `Volume` (Millibel), `MinDis` (sonst 300), `MaxDis` (sonst 1500), `Priority`, `Allow Cut Off`, `Streamed Audio`, `Music Stream`, `Ambient Stream`, `Never Unload`, `Force Software` und `Enabled` (`0x100040c0`). Einträge mit ` (2D)` gelten für Töne ohne Ort. `loop` und `DCVolume` liest kein Programm des PC: Ob ein Ton in Schleife läuft, bestimmt das Skript beim Abspielen.
- Millibel = `Volume` + Regler − `Base Volume` (400) + Entfernung. Erst die Summe wird auf −10000 bis 0 begrenzt (`0x10004bd0`, `0x10004e90`): Ein Ton mit `Volume` über 400 ist bei halbem Regler leiser als seine Datei, nicht erst ab der Summe aller Abzüge darunter.
- Regler (`SFX Volume` für alles außer Musik, auch die Umgebung; `Music Volume` für die Musik): 3322 · log10(Stellung) Millibel, halb sind also −10 dB (`0x10005ca0`, `0x10005c50`). Die Logarithmen kommen aus einer Tabelle in Tausendstelschritten, Nachkommastellen fallen weg (`0x100070c0`, `0x10007070`).
- Hörer ist die Kamera, nicht die Figur: Entfernung im Raum und Richtung zählen von ihr aus.
- Entfernung (`0x10005680`): 3322 · log10(`MinDis` / Entfernung) Millibel, also 10 dB leiser je Verdopplung, bis `MinDis` voll und ab `MaxDis` stumm.
- Links/rechts (`0x10005460`): nur die Himmelsrichtung zählt, nicht die Höhe. Mit dem Winkel a weg von der Linie vorn–hinten, höchstens 90 − `Pan Skew` (25) = 65 Grad, verliert das ferne Ohr −3322 · log10(1 − a/90) Millibel (höchstens 1846), das nahe bleibt voll. Vorn und hinten klingen gleich.
- Umgebung (`zAmbientAudio` `0x10001460`): `MinDis` und `MaxDis` sind die Worte 2 und 3 des Objekts, `Volume` aus dem Eintrag `(2D)`. Das Skript stellt den Ton jedes Bild in seiner Entfernung gerade vor die Kamera: immer mittig.
- `z3DAudio` setzt den Ton um Wort 18 über sein Objekt und führt ihn mit (`0x10001510`). Die Engine nimmt den Ort des Objekts beim Levelstart.
- Die Abspielrate ist die der Datei plus der genannte Versatz in Hz (`0x10005110`).
- **Nachgerechnet** (belegt, Test `audio_mix_like_original`): `tools/oracle.py sound_mix` schreibt zu jedem Ton die Kamera desselben Bildes mit. Die Mischung der Engine kommt bei 2921 von 2932 Tönen auf höchstens 25 mB Unterschied in der Lautstärke und 60 mB in der Balance (im Median 1 bis 3 mB). Die übrigen 11 sind das erste Abspielen des Generatorbrummens, das das Original startet, bevor es ihm den Ort nennt.

**Hall und Verdeckung** (belegt, `wDSound.dll` `0x10002ce0`): Beide gibt es nur mit 3D-Hardware, also Hardware-Stimmen mit den Eigenschaftssätzen von EAX 2.0 oder I3DL2, oder über A3D. Auf einer gewöhnlichen DirectSound-Karte und ab Windows Vista ohne Zusatzprogramm spielt das Original weder das eine noch das andere. Die CD bringt `Use EAX=1`, `Use Hardware=1` und `Use Occlusion=0` mit. Hall: `zReverb` schaltet auf sein Signal die Vorgabe seines Namens aus `reverb.dat`. Verdeckung (`0x10005a60`): frei, Sicht verdeckt (−2800 mB) oder außerhalb des sichtbaren Bereichs (−6400 mB, Werte in `audio.dat`). Die Engine baut die Verdeckung nicht und den Hall nur als Option.

**Hall im Original** (belegt):

- `reverb.dat` hat je Raum nur eine Zahl, `EAX Environment` 0 bis 25 (Schreibweise von Schlüssel und Namen schwankt). Fehlt der Raum, etwa `h_reverb_start` in `m01_a`, ist es 0 (`zreverb.dll` `0x10001380`). Vor dem ersten Signal ist der Hall aus (Raum auf −10000 mB). Über 25 meldet das Original einen Fehler und lässt alles, wie es ist.
- `ApplyReverbSetting` (`wDSound.dll` `0x10003990`) hat zwei Wege. Mit EAX geht nur die Nummer an die Karte (Eigenschaft 11 des Hörers), die Klangwerte stehen in der Karte. Mit I3DL2, das zuerst gefragt wird, gehen zwölf Werte aus einer eigenen Tabelle hinaus (`0x1000b2c8`, Schritt 0x30).
- Hall bekommen nur Töne mit Ort im Level: Sie liegen in 3D-Puffern der Hardware (`0x10003b90`, Schalter 0x200b4). Töne aus einem Eintrag `(2D)` und solche mit `Force Software` liegen in Software-Puffern ohne 3D (0xe8) und bleiben trocken, also die eigenen Töne der Figur, der Funk und die Umgebung.

**Hall in der Engine** (Tests `audio_reverb`, `audio_reverb_of_a_level`): Option `Reverb` im Menü "Audio", im Launcher und in `slavezero.ini`, ab Werk aus. Sie wirkt nur zusammen mit `Modern Controls`; ohne sie ist die Mischung Wert für Wert die alte. `Use EAX` aus `szOptions.ini` schaltet sie nicht ein. Welcher Raum gilt und welche Töne hallen, ist wie im Original.

- Der Klang ist ein eigener Software-Hall (`engine/audio/reverb.cpp`): sechs erste Echos und acht verkoppelte Verzögerungen, gemischt in Mono und auf beide Ohren verteilt. Die Werte je Nummer sind die veröffentlichten der EAX-Umgebungen (`docs/quellen.md`), nicht die Tabelle aus `wDSound.dll`, die in den Pegeln abweicht.
- Vermutet, weil keine Aufnahme mit EAX-Karte vorliegt: die Lautstärke des Halls gegen den trockenen Ton und dass er mit der Entfernung genauso leiser wird wie dieser.
- Nicht umgesetzt: Dichte und Modulation der Vorgaben. Ein `Decay HF Ratio` über 1 zählt als 1.

Fahrzeuge (belegt, `GetRandomExplosionName`): `Explosion Type` (bei `zFireFly` `Explosion Sound Type`) im Abschnitt von `SlaveZero.dat` wählt den Topf, 0 `e_explosion_small_01` bis `05`, 1 `e_explosion_glass_01` bis `03`, 2 `e_explosion_big_01` bis `05`; das Original lost je Objekt beim Laden. Das gilt für Autos, Läufer, `zAPC`, `zHyena`, `zFireFly`; `zPiranha` und `zTank` nennen keinen Typ. `v_car_crash` nennt kein Programm und kein Level.

In der Engine (belegt, Tests `battle_noises`, `battle_steps_sound_and_splash`, `battle_punch_and_stomp_sound_where_they_land`, `battle_visor_sounds_on_an_enemy`, `battle_doors_orbs_and_machines_sound`, `battle_a_car_hoots_at_who_is_in_its_way`, `battle_a_shot_car_blows_up_and_falls_over`, `battle_fallen_building_throws_out_its_girder`, `battle_stuck_gate_sounds`, `battle_launchers_sound_when_taken_and_when_empty`, `battle_commandos_squish`, `battle_titan_drops_and_lands`, `battle_bomber_blows_up_with_the_sound_of_its_bombs`, `battle_hovercars_rush_by`, `audio_intros_channels_and_placed_loops`): alle Zeilen der Tabellen oben für Figur, Visier, Tore, Verkehr, Heilkugeln, Zerstörbares, Gebäude, Explosionen und die gebauten Waffen. Abweichungen:

- Schwebeautos: Der Ton läuft als Schleife und hört bei 500 Einheiten auf, statt auszuklingen.
- Kommandos: Nur die Figur läuft einen um. Im Original zählt jedes Objekt, auch ein Fahrzeug.
- Hupe: "gesehen" ist freie Sicht vom Kopf der Figur zum Wagen, das Original fragt die sichtbare Menge der Kamera. Der Fahrer, der danach aussteigt, fehlt.
- Raketenwerfer: Der Bereit-Ton kommt beim Aufnehmen (ein Shrieker liegt in `m05_a`, `m07_b`, `m09_a` und `m15_b`), in Szenen nicht (Wort `+0x98` der Figur ist dann 0). Ihren `StowSound` laden `zShrieker` und `zStoneDog` und spielen ihn nie, die Nachricht 0x5dd kennt keins der beiden Skripte (`0x10001600`, `0x10001650`).
- `zHyena`: Was eine Hyena abfeuert, steht in Wort 11, welche Töne sie lädt, in Wort 12 (je 0 Streifen, 1 Torpedo, 2 Bombe; `0x100012b0`, `0x10001520`, `0x10002a70`). Wort 9 ist nicht die Waffe, sondern die Angriffsgruppe zu Wort 0 = 2. In allen Levels ist Wort 11 null: Keine Hyena des Spiels wirft Torpedos oder Bomben. Nur zwei in `m15_a` laden die Töne der Torpedos (Wort 12 = 1): ihre eigene Explosion ist `e_explosion_generic_01`, sie feuern trotzdem Streifen. Eine Bombe ist beim Abwurf stumm und klingt beim Einschlag wie jedes Geschoss von `zBullet`.
- Ohne die Animationen (Tests auf gemachten Daten) treffen Faust und Stampfen sofort.
- Gegner: Die Werte `Fire Pitch Min` und `Max` und `Hit Pitch Min` und `Max` versetzen die Rate (vermutet; `zPiranha.dll` und `zSentinel1.dll` nennen die Schlüssel). `zPiranha` spielt je Schuss den Abschluss statt Schleife und Abschluss.
- Das Ziel des Visiers ist der Gegner unter dem Fadenkreuz, Autos und Läufer zählen nicht (vermutet).
- Die Ton-Auswahl hat eigene Zufallszahlen und ändert den Kampf nicht.

Nie gespielte Geräusche aus `audio.zip`, nach Grund (belegt: welche Skript-DLL, Tabelle oder welches Level den Namen nennt; "ungenutzt" ist vermutet, weil ein Name auch zusammengesetzt werden kann):

| Gruppe | Grund |
|---|---|
| `mp_*` | Mehrspieler, nicht gebaut; kein Skript nennt sie |
| `b_boss1_intro_raise`, `b_boss3_plasma_storm`, `a_blackwidow_rise`, `a_blackwidow_lower`, `e_sdl_alarm_loop` | Gegner gebaut, aber die Engine liest den Schlüssel aus `SlaveZero.dat` nicht (`Intro Rise Sound`, `plasma storm`, `Rise Sound`, `Lower Sound`, bei `zSDS` `Move Loop Sound` und `Warning Sound`) |
| `a_ped_scream_*`, `a_ped_splat`, `w_slave0_pipe_*` | Schreie, Platschen und Träger-Töne: nicht gebaut (`Scream1Sound`, `Splat Sound`, `Girder Whiff`, `Girder Hit` liest die Engine nicht) |
| `e_blackwidow_step`, `a_umberknight_*`, `a_slivergun_*`, `a_sovkhan_*`, `a_spawn_*`, `a_spotlight_death`, `a_slave0_surf_*`, `v_truck_*`, `v_cruiser_*` | `SlaveZero.dat` nennt sie nicht; wer sie im Original spielt und ob die Engine sie spielt, ist nicht geprüft |
| `a_wolf_step`, `a_ghost_step_water_loop`, `w_plasmaburst_bullet_hit` | geladen, im Original ohne Anlass: die Animationen der Wolfsspinne haben kein Ereignis, die anderen liest kein Code (belegt) |
| `e_swr_door_jaw_open_stuck` | gebaut, aber ohne Anlass: Kein Level hat ein Tor mit `door_halt` |
| `w_stonedog_dry`, `w_stonedog_ready`, `w_stonedog_stow`, `w_stonedog_reload`, `w_stonedog_gun_dry`, `_fire`, `_ready`, `_stow` | `SlaveZero.dat` nennt für den StoneDog andere: Leerklicken und Schuss des Shrieker, zum Laden `w_stonedog_gun_reload` |
| `v_car_a_loop`, `v_car_b_loop`, `a_slave0_strafe_outro`, `w_avenger_gun_fire_loop`, `_outro` | in einer Tabelle oder nur im Archiv, kein Programm liest sie |
| `v_car_crash`, `v_car_crushed`, `e_building_*_death_*`, `e_crate_death_*`, `claxon`, `e_claxon_loop`, `e_fire_*`, `e_flavor_glass_shatter`, `m_m1_comm_signal_*`, `m_m1_comm_thrum`, `a_slave0_hit_slug`, `a_slave0_land_water`, `a_enemy_*`, `i_hud_pickup_*`, `i_splashscreen_intro`, `e_explosion_*_w`, `w_firestreak_bullet_hit*`, `w_ironroar_shell_land`, `w_weapon_stow` (`zAvenger` und `zPlasma200` laden `StowSound` und spielen ihn nie), `w_avenger_gun_reload` und die übrigen `_reload`, `_stow`, `_ready` ohne Tabelleneintrag | im Original vermutlich ungenutzt |

Alles Übrige mit `e_`, `m_` und `vo_` hängt an Objekten der Level (Umgebung, `z3DAudio`, Explosionen) und spielt, sobald das Level gebaut ist.

Offen: was die Worte 0 bis 3 von `zReverb` und Wort 10 von `zJukeBox` bedeuten sollten, ob der Warnton bei wenig Panzerung noch an einer zweiten Bedingung hängt (vermutet: die Figur lebt) und was die 3D-Hardware aus den Entfernungen macht.

Vergleich mit dem Tonprotokoll des Originals (`sound_m01_a`, die ersten 46 s von `m01_a`, belegt):

- Gleich: Kettengewehr (28 von 28 Schüssen), Schritte samt 5 und 5 Wasserschritten in der Eröffnungsszene, Landung, Schrei, Funksprüche, Raketenwerfer, Generatorbrummen.
- Nur im Original: 36 mal `e_explosion_small_01`. Dort stehen am Anfang Autos ineinander und gehen hoch, weil das Orakel den Zufall durch einen Zähler ersetzt; die Engine kennt keine Zusammenstöße.
- Nur in der Engine oder anders oft: `v_car_a_honk` (dort hupen wegen des Zählers alle mit `v_car_b_honk`), andere `Ouch Sound` und Querschläger (Auslosung), häufigere Treffer an der Figur (Verhalten der Gegner).

### Ghost Spider

Belegt aus `zghostspider.dll` (`0x100021a0`, `0x10002aa0`, `0x10001f10`), `zwolfspider.dll` (`0x10002ac0`, `0x100044a0`, `0x10002370`) und `zplayer.dll` (`0x100028f0`, `0x1000d750`); Zeiten in Ticks zu 1/120 s.

- **Entladen:** Während `a_wolfspider_unload` (197 Ticks) sitzt die neue Spider auf dem Teil `a_wolfspider_ghost_path`, den `a_wolfspider_ghostpath` (71 Ticks) nach vorn fährt. Am Ende oder beim Tod der Wolfsspinne wird sie losgelassen.
- **Tod der Wolfsspinne:** War die Gesundheit danach über `Explode Hierarchy` (-5), entstehen fünf Spider 20 bis 80 Einheiten um sie herum und laufen 60 bis 180 Ticks mit `Scatter Speed` auseinander.
- **Warten und Laufen:** Sie läuft los, sobald sie den Mech sieht.
- **Sprung:** bei höchstens 200 Einheiten Abstand (den Wert gibt die Wolfsspinne mit) oder nach 1200 Ticks, frühestens nach `Attack Delay`. Die Bahn ist die Spur `ghostspider_jump_path` des eigenen Modells (109 Ticks, etwa 290 weit, 39 hoch).
- **Anklammern:** Wer den Mech berührt, belegt einen der drei Punkte `a_slave0_live_point_blood1` bis `3` (Animation `ghostspider_grab1` bis `3`) und explodiert nach `Attach Time` (5 s). Sind alle belegt, explodiert die Spider sofort.

Abweichungen der Engine: Sie läuft gerade auf den Spieler zu, das Original folgt seiner Duftspur. Vermutet: Getragene und angeklammerte Spider sind nicht zu treffen (das Original setzt Objektflag `0x4000000` beziehungsweise ein Animationsflag).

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

## Original-Programm

- Engine laut `readme.txt`: "Ecstasy Engine".
- `SlaveZero.exe` (368 KB, Linker 5.10) exportiert 382 Symbole. Keine Videodateien auf der CD; die Zwischensequenzen laufen vermutet in der Engine (`zFMA.dll`, Regionen `r_fma_*`).
- Die Spiellogik steckt in 107 DLLs unter `Scripts/`: je Gegner, Waffe und Ablauf eine (`zPlayer`, `zPath`, `zTrigger`, `zBoss1`, `wHud`, `wCamera` ...). Die Engine schreibt deren Verhalten neu; die Originale werden nur gelesen.
- Renderer als eigene DLLs: `d3d.dll`, `3dfx.dll`, `3DeepGlide.dll`. `szOptions.ini` nennt den Renderer (`Renderer DLL=`), jede exportiert 33 Funktionen `hwAPI_*`.
- Das Original läuft nativ auf heutigem Windows 11, ohne Wine und ohne 3D-Karte: `d3d.dll` über dgVoodoo 2 auf WARP. Nötig ist eine Änderung im Speicher (Taktmessung mit `cli` bei `0x41d840`). Daraus kommen die Vergleichsbilder, siehe `oracle.md`.
- Die Karte steht in `szOptions.ini` unter `Level Zip Name`; leer startet den Vorspann `m00_intro`, `m00_startup` ist das Hauptmenü.

### Funktionen für die Skripte

Stand 22.12.2026. Belegt: Jedes Skript bekommt mit der Nachricht zum Anlegen (0) und zum neuen Setzen (12) einen Zeiger auf eine Tabelle bei `0x4e3358` in `SlaveZero.exe`. Sie wird erst zur Laufzeit gefüllt. Am laufenden Original ausgelesen (`tools/oracle.py script_api`): 369 Einträge, jeder zeigt auf eine exportierte Funktion, die Namen stammen also vom Original. Wichtig für den Ton: `+0x350` bis `+0x3b0` sind die Audio-Funktionen (`AudioUnload` bis `AudioSetListenerOrientation`), `+0x57c` ist `SetSFXVolume`, `+0x584` `SetMusicVolume`. Die ganze Tabelle, die Namen der Funktionen in den Skript-DLLs und das Ghidra-Projekt liegen im privaten Repo `re-slavezero-ghidra`.

## Hauptmenü

Stand 18.12.2026, gemessen an Bildern des Originals (`oracle.md`), umgesetzt in `engine/menu/`.

- Das Menü ist die Karte `m00_startup`: eine 3D-Szene (Region `r_startup_menu`), davor 3D-Texte, die `wHud.dll` erzeugt. Die Texte stehen in `r_startupMenuIncludeRegion.reg` (`main_*`, `new_game_*`, `options_*`) vor `menu_origin`, gesehen entlang +x mit 90 Grad Bildwinkel: in Abstand 10 sind es 32 Pixel je Einheit.
- Texel zu Pixel (640x480): Menüeinträge 0,625 breit und 0,625 x 4/3 hoch, Rückfrage 0,7, Hilfetext 0,35, Mauszeiger 1. Einträge stehen mittig auf ihrem Ankerpunkt, der Hilfetext links bei x = 20.
- Das Original (Direct3D 6) tastet Texturen an ganzen Pixelkoordinaten ab, nicht in der Pixelmitte. Ohne das liegt der helle Eintrag um einen halben Pixel daneben.
- Farben (`zButton.dll`, an Pixeln geprüft): gewählt (0,2 | 0,9 | 0), nicht gewählt (0 | 0,25 | 0), Hilfetext (0,2 | 1 | 0), Frage rot. Der Wechsel geht je Bild um ein Drittel zum Ziel.
- Maus wählt, Enter löst aus. Neues Spiel führt zur Schwierigkeit (Easy, Medium, Hard, Back), Beenden fragt nach (vorgewählt "No"). Die Tafel dahinter ist die Farbe aus `i_menu_dialogback.tex`.
- Logo und Rechtszeile sind im Original Objekte der Szene; die Engine zeichnet `i_logo_infogrames_small.tex` und `i_legal.tex` flach an den gemessenen Stellen. Not every edition has these two files (GitHub #1): without them the menu shows neither.
- Abweichungen der Engine: Die Figuren in den Fenstern und die Animationen der Szene fehlen. Ein Mausklick löst ebenfalls aus, Esc führt zurück. "Multiplayer" ist ohne Funktion. Die Optionen stehen im Abschnitt "Optionen". "Load Game" öffnet die Ladeliste (Abschnitt "Menü im Spiel und Listen der Plätze").

## Menü im Spiel und Listen der Plätze

Stand 20.12.2026, gemessen an Bildern des Originals (Szenario `pause_menu`), umgesetzt in `engine/menu/`.

- Die Objekte stehen in `r_gameMenuIncludeRegion.reg` der Missionen (`main_*`, `save_game*`, `load_game*`, `*_listbox`, `menu_origin`).
- Einträge: Resume Game, Restart Level, New Game, Load Game, Save Game, Multiplayer, Options, Quit, mittig, mit Hilfetext. Das Spiel dahinter ist stark abgedunkelt (gemessen 7 bis 27 % der Helligkeit), ohne HUD.
- Listen: rechts der Kasten (x 283 bis 629, y 57 bis 362) mit 13 Zeilen im Abstand 23,33, links rechtsbündig "Save" bzw. "Load Game", "Delete", "Back". Die Speicherliste beginnt mit der Zeile "NEW SAVE" auf dunkelgrünem Balken. Eine Zeile ist Levelname (`SlaveZero.dat`, `Mission Chunk Names`), Datum und Uhrzeit.
- Vor dem Überschreiben fragt das Original "OVERWRITE SAVED GAME?" (vorgewählt "NO"), vor dem Löschen in der Speicherliste "ARE YOU SURE?".
- In den Listen wirken im Original nur die Tasten: Pfeile und Tab, die Maustaste tut nichts.
- Abweichungen der Engine: Die Ladeliste fragt vor dem Löschen auch (das Original löscht dort sofort). Ein Mausklick wählt Zeilen und Knöpfe. Das Menü beginnt immer auf "Resume Game" (das Original merkt sich den letzten Eintrag), es dunkelt fest auf 25 % ab. Geräusche und Sprache halten an, die Musik läuft wie im Original weiter. "Multiplayer" ist ohne Funktion, "Options" öffnet die Optionen, "Quit" beendet das Programm.

## Optionen

Stand 21.12.2026, umgesetzt in `engine/menu/` und `engine/game/settings.*`. Die Seiten selbst sind nicht am Original gemessen (belegt sind nur die Texte und Hilfetexte in `strings.dat`); die Maße der Seite davor (Audio, Video, Controls, Back) sind die des Originals.

- Belegt: `strings.dat` kennt für das Optionsmenü u. a. `Audio Enable`, `Music Volume`, `SFX Volume`, `Mouse Speed`, `Invert Mouse`, `First Person View`, `Fog`, `Gamma`, `Resolution`, `Wait for VSync`, `Clip Range`, `Shadows` (je `MENU_TEXT_` und `MENU_HELP_TEXT_`). `szOptions.ini` hat dazu `[Audio]`, `[Video]` und in `[Settings]` `Mouse Sensitivity`, `Invert Mouse`, `Fly Mode`.
- Die Engine baut drei Seiten: Audio (Ton, Musik, Umgebung, Musik- und Effektlautstärke, Hall), Video (Vollbild, Auflösung, Breitbild, Gamma, Renderer, Skip Movies), Controls (Mausgeschwindigkeit 0,25 bis 3, Maus umkehren, Ich-Ansicht, moderne Steuerung, Configure Controls) und dahinter die Tastenseite. Alles, was der Launcher einstellt, steht damit auch im Spiel (Test `menu_changes_every_setting`). Pfeile links und rechts ändern den Wert, Enter und Klick schalten weiter, ein Klick in den Balken setzt den Wert dort. Esc und "Back" führen zurück zur Optionsseite.
- Gespeichert wird in `slavezero.ini` neben dem Programm, im Format von `szOptions.ini`. Sie wird nach `szOptions.ini` gelesen und gewinnt; die Datei des Originals bleibt unberührt. Eigene Schlüssel der Engine: `Modern Controls` (`[Controls]`), `Fullscreen`, `Resolution`, `Widescreen`, `Renderer` (`auto`, `d3d9`, `gdi`) und `Skip Movies` (`[Video]`). `Fly Mode` schreibt die Engine als 3 (Ich-Ansicht) oder 0.
- Töne und Lautstärken, Maus und Vollbild gelten sofort, auch in einer laufenden Mission (die Musik wird nur leiser, sie startet nicht neu). Auch die Ich-Ansicht dreht sofort um (wie ein Druck auf V, damit ein Spielstand sie nachspielt), ein neuer Renderer baut Fenster und Texturen neu auf. `-controls classic|modern` und `-renderer` auf der Kommandozeile gewinnen für einen Start über die Seite.
- Vollbild ist ein Fenster ohne Rahmen über dem ganzen Bildschirm. Im Hintergrundmodus (`SLAVEZERO_BACKGROUND`) tut es nichts, damit Tests nie den Bildschirm belegen; deshalb ist es nicht getestet.
- `Gamma` ist ein Regler von 1 bis 3 in Schritten von 1/15, so ist die Vorgabe 1,866667 des Originals einer davon.
- Tasten (Seite hinter Controls): Zeile wählen, Enter oder Klick, dann die neue Taste oder Maustaste; Esc behält die alte. Die Aktion hat danach genau diese eine Taste, jede andere Aktion verliert sie. Geschrieben als `NAME_1` bis `NAME_3` unter `[Controls]`. Moderne Steuerung legt Leertaste (Sprung) und V (Ansicht) nur dazu, wenn die Taste nicht vergeben ist.
- Nicht gebaut, weil die Engine die Sache nicht hat: Nebel, Sichtweite, Schatten, vsync, Fadenkreuz.
- `Resolution` (Video, seit 22.12.2026, Schlüssel `[Video] Resolution` in `slavezero.ini`: Zeilen des 4:3-Bilds, 0 = automatisch): Die Engine zeichnet die 3D-Ansicht in 640x480, 800x600, 1024x768, 1280x960, 1600x1200, 1920x1440 oder so groß, wie das Bild gezeigt wird (Vorgabe). HUD und Menü bleiben 640x480 und werden auf diese Größe gestreckt. Belegt: Das Original stellt die Auflösung im Spielmenü um (`readme.txt`), und an Videos des Originals in höherer Auflösung behält das HUD seine Proportionen (https://youtu.be/XQX61lqeso4). Im Fenster nimmt das Fenster die gewählte Größe an, soweit der Bildschirm reicht; bei "auto" startet es im größten ganzen Vielfachen von 640x480, das passt. `-res BxH` gibt Fenster und Bild für einen Start. Der GDI-Renderer zeichnet bei "auto" weiter 640x480.
- `Widescreen` (Video, Schlüssel `[Video] Widescreen`, Vorgabe aus; das Original kennt nur 4:3): Ist das Fenster breiter als 4:3, zeigt die 3D-Ansicht der Mission seitlich mehr statt Balken, die Höhe des Blickfelds bleibt, die Mitte ist das 4:3-Bild. Die Munition bleibt am linken, die Lebensanzeige am rechten Rand, Fadenkreuz, Meldungen und das Pausenmenü bleiben in der Mitte. Das Hauptmenü behält seine Balken: Die Kulisse dahinter ist nur für 4:3 gebaut. Ein `-res` breiter als 4:3 schaltet Breitbild für diesen Start ein. Im Fenster nimmt es 16:9 an.

## Gamma

Stand 22.12.2026.

- Belegt: `szOptions.ini` hat `[Video] Gamma=1.866667`. `hwAPI_SetGammaCorrection` in `d3d.dll` (`0x10007ab0`) setzt damit die Rampe der Anzeige (`IDirectDrawGammaControl`): je Stufe `255 * (i/255)^(1/Gamma)`, abgeschnitten, für Rot, Grün und Blau gleich, gültig von 0 bis 20. Sie wirkt auf das ganze Bild, also auch auf HUD und Menüs. Im Fenstermodus setzt die DLL stattdessen die Rampe `0x1000c408` und `hwAPI_CanSetGamma` meldet nein.
- Die Bilder des Orakels sind aus dem Back Buffer gelesen, also vor der Rampe. Vergleiche mit ihnen laufen in der Engine deshalb ohne Gamma (`Renderer::gamma` steht anfangs auf 1).
- Die Engine zeigt jedes Bild durch dieselbe Tabelle (`gamma_ramp`): der Software-Renderer rechnet sie nach, Direct3D 9 zieht das fertige Bild durch einen Pixel-Shader 2.0 (`engine/gfx/gamma_shader.h`). Gelesen aus `szOptions.ini`, dann `slavezero.ini`.
- Gemessen am Start von `m01_a` gegen ein Video des Originals (https://youtu.be/NsPf5WecQB0): mittlere Helligkeit 96 bis 99 % des Videos, ohne Gamma 32 bis 40 %.

## Spielfigur, Kollision und Kamera

Stand 18.12.2026, umgesetzt in `engine/game/`. Verhalten aus `zPlayer.dll`, `wCamera.dll` und dem Programm gelesen und neu geschrieben, Maße am Original mit dem Orakel nachgemessen (`m01_a`, Kamera je Bild im Protokoll, 30 Bilder je Sekunde Spielzeit).

Die Spielzeit läuft in Takten von 1/120 s, ein Bild sind vier.

| Am Original gemessen | Wert |
|---|---|
| vorwärts und seitwärts | 168 Einheiten je Sekunde |
| rückwärts | 60 je Sekunde |
| Drehen mit Tasten | 120 Grad je Sekunde |
| Sprung | 114,25 hoch, nach 34 Bildern wieder am Boden |

Aus dem Code: je Takt vorwärts 1,4, rückwärts 0,5, seitwärts 1,4, Absprung 3,28 nach oben, Schwerkraft 0,05, Blick höchstens 70 Grad auf und ab, Stufen bis 25 hoch, Figur 70 hoch. Vorwärts und seitwärts zugleich sind schneller als eines allein.

Objekte der Region, an denen die Figur nicht anstößt (Flags der Instanz): `0x4` bewegt sich, `0x80` Zierde, `0x400` Wasser. Versteckt (`0x40`) und zugleich `0x10000` hält nur Gegner auf (`invisoramp01`, die Blockierkästen); andere versteckte Objekte halten auch die Figur auf.

### Wände, Boden, Kanten

Aus dem Programm gelesen (`0x41adc0`, `0x42e4a0`) und am Kameraprotokoll Bild für Bild geprüft:

- Ein Schritt, der in einer angelaufenen Wand enden würde, wird nicht gemacht, sondern an ihr entlang gedreht, höchstens dreimal. Die Figur rückt also nicht bis an die Wand auf.
- Geprüft wird eine Kugel (Radius 16) gegen die Fläche, die um den Radius vergrößert ist, mit eckigen Ecken.
- Ein Boden trägt, bis die Mitte einen Radius über seine Kante hinaus ist.
- Was höher als eine Stufe ist (bis 33), zieht sich die Figur beim Dagegenlaufen hoch. Das Original spielt dabei `slave0_hoist`; die Engine hebt nur die Figur an.
- Im Fallen fängt sich die Figur an einer Kante (`slavezero.exe 0x0041b560`, `zPlayer.dll 0x100028f0` Nachricht `0x3ee`, `0x10006f90`): geprüft wird ein Punkt 20 voraus, 10 links und 75 über den Füßen. Ist er frei und der Boden darunter mehr als 60 über den Füßen, hängt sie 75 unter der Kante (`slave0_jump_hang_idle`). Vorwärts oder Sprung zieht sie hoch (`slave0_hoist`, 61 Takte), rückwärts lässt los. So kommt man in `m04_b` die Röhre zu `h_trigger_62` hinauf. Die Engine zieht gerade hoch und dann vor statt entlang der Kurve von `a_slave0_path`; deshalb greift sie nur, wo der Weg nach vorn oben frei ist (sonst steckt die Figur in `m02_b` in einer Wand). Sie nimmt jeden Boden als Kante; das Original nimmt Level und Gebäude, keine anderen Objekte.
- Aus demselben Code, in der Engine noch nicht gebaut: Ab 30 bis 60 über den Füßen zieht sich das Original aus dem Stand mit `slave0_hoist_small` hoch.
- Bewusst anders: Käme die Figur nach einer Stufe in keine Richtung mehr weg (ein Spalt in `m04_a`), macht die Engine den Schritt nicht. Vermutet: Das Original prüft den Weg nach oben mit derselben Kollision wie den zur Seite.

Die Engine hält seitwärts auf 0,1 Einheiten dort, wo das Original hält, und fällt an der Brückenkante am Start im selben Bild.

### Was im Weg steht

- Straßenlaternen halten auch im Original nicht auf (Flag `0x80`), die frühere Angabe war falsch.
- Fahrzeuge halten mit den Kugeln ihres Modells auf (Satz 116, Flag `0x1`). In der Engine tun das Panzer, APC und FireFly, solange sie leben.
- Bewusst anders: Der zivile Verkehr hält nicht auf. In der Engine steht er still, im Original ist er längst weitergefahren.
- Bewusst anders: An der Ladenfront neben dem Startsteg von `m01_a` kam das Original 15 Einheiten näher heran. Das ist keine Kollision: das Levelskript sprengt das Gebäude, während man die Straße entlanggeht. Die Engine führt noch keine Auslöser aus, das Gebäude bleibt stehen (folgt mit den Karten zu Auslösern und zerstörbaren Gebäuden).

### Kamera der Figur

Verfolgerkamera: Drehpunkt 60 über den Füßen, 80 dahinter. Beim Blick nach unten rückt sie heran (bis 20), dazu kommt ein Fünftel des Blickwinkels als Höhe. Steht eine Wand dazwischen, rückt sie davor.

Ich-Ansicht: Das Original wählt sie mit `Fly Mode=3` in `szOptions.ini` (Optionsmenü, keine Taste). Das Auge sitzt bei geradem Blick 2,4 vor und 63,4 über den Füßen und wandert mit dem Blickwinkel mit dem Kopf (am Original gemessen, Szenario `first_person`), das Bild neigt sich um das 1,4-fache des Zielwinkels. Die Engine liest dieselbe Einstellung und schaltet mit modernen Tasten zusätzlich mit V um, weil die Optionsseite fehlt. Das Mitwippen des Kopfes in anderen Animationen fehlt.

Bildwinkel (Stand 22.12.2026, Protokoll des Orakels): Das Original zeichnet 640x480 mit halbem Öffnungswinkel 45 Grad in der Breite, also Brennweite 320 Pixel und rund 74 Grad in der Höhe. Die Engine rechnet genauso und zeigt das 4:3-Bild in jedem Fenster mit Rändern. Die Lage der Verfolgerkamera stimmt bei Blickwinkeln von -70 bis 51 Grad mit dem Protokoll überein.

Wackeln beim Aufsetzen (`zPlayer.dll`, `wCamera.dll`): Fällt die Figur schneller als 3 je Takt auf, wackelt die Kamera 80 Takte lang, alle 6 Takte ein neuer zufälliger Versatz, anfangs höchstens 6 Einheiten, abklingend. Beginn und Ende stimmen bildgenau, die Zufallswerte sind eigene.

### Blick, Oberkörper und Mündungen

Stand 22.12.2026.

Belegt:

- Die Geh-Animation beim Drehen (`slave0_walk`) starten nur die Drehtasten (`zPlayer.dll` bei `0x10006f90`). Unter der Maus dreht sich die Figur, ohne die Beine zu bewegen.
- Rumpf (`a_slave0_live_body_torso`) und Kopf (`a_slave0_live_head_skull`) neigen sich mit dem Blick: `zPlayer.dll` (`0x100098f0`) setzt ihre Matrix je Bild auf Drehung um den Blickwinkel mal Ausgangsmatrix. Am Original mit dem Orakel gesehen (Szenario `pitch`): Oberkörper und Waffe folgen dem Blick. Die Animation des Teils läuft weiter, die Neigung kommt darunter.
- Das Waffenskript antwortet dem Spielerskript mit der Weltmatrix des Teils `..._emitter` der Waffe (`zAvenger.dll`).
- Auf der linken Schulter sitzt sichtbar der Raketenwerfer (`w_shrieker_gun` bzw. `w_stonedog_gun` am Teil `a_slave0_live_point_rocket`).

Vereinfacht oder vermutet:

- Ein Schuss der Handwaffe beginnt in der Engine am Ende des Laufs (Höhe des Emitters, so weit entlang der Waffe, wie ihr Netz reicht), eine Rakete am Emitter des Werfers. Steht eine Wand dazwischen, beginnt er diesseits.

### Kopf und Neigung in der Kurve

Aus dem Code gelesen (22.12.2026), nachgebaut in `Player::sway`:

- Kopf (`zPlayer.dll`, `0x100096d0`): Je Bild kommt die Hälfte der Mausdrehung dazu, dann bleiben 80 Prozent. Über 45 Grad springt er im nächsten Bild auf 45 zurück. Drehtasten bewegen ihn nicht, beim Hochziehen bleibt er stehen.
- Neigung (`0x10006f90`): Beim Gehen vorwärts oder rückwärts kommt je Bild ein Zehntel der Drehung dazu, höchstens 5 Grad, nach rechts in der Rechtskurve. Die Drehtasten zählen direkt, die Maus als Mittel der letzten drei Bilder. Ohne Drehung, im Stand und in der Luft bleiben je Bild `(1,01 - Takte / 120) * 0,8` davon, also 78 Prozent bei 30 Bildern je Sekunde.
- Die Figur dreht sich um ihre Längsachse, die Füße bleiben. `wCamera.dll` (`0x100014f0`) dreht das Bild der Verfolgerkamera um denselben Winkel zur selben Seite, Ort und Blickrichtung bleiben. Die Ich-Ansicht neigt sich nicht.
- Das Original rechnet je gezeichnetem Bild, die Wirkung hängt also an der Bildrate. Die Engine rechnet mit 30 Bildern je Sekunde wie das Orakel und zeichnet dazwischen fließend.

Am Video des PC-Originals gesehen (`knR6zvpDl_0`, 2:54): In der Linkskurve im Lauf kippen die senkrechten Hauskanten im Bild nach rechts, nach der Kurve steht das Bild wieder gerade. Winkel und Ablauf sind nicht mit dem Orakel gemessen.

### Licht der Figur

Aus dem Code gelesen: Vor dem Zeichnen fragt das Original die Figur nach ihrem Grundlicht (Nachricht `0x40a`, `RetrieveAmbientLightLevel` bei `0x4254d0`). Es ist der Bildpunkt der Lichtkarte unter ihr (Lage im Rechteck der Bodenfläche entlang x und y) plus die 0,1 des Levels, und es ersetzt für die Eckpunkte der Figur das Grundlicht. Die Engine rechnet genauso (`Scene::floor_light`, `Scene::light`), in der Luft bleibt das Licht des letzten Bodens. Gemessen am Start von `m01_a`: ohne Verdopplung, anders als bei den Flächen des Levels. Der mittlere Farbfehler an der Figur sinkt gegenüber der festen Helligkeit von 27 auf 23, auf den abgewandten Flächen von 21 auf 9.

Dazu kommt ein weißes Licht, das fest links von der Kamera steht (belegt: Code bei `0x424870` und Messung der Eckpunktfarben im laufenden Original). Je Eckpunkt wird die Normale in den Kameraraum gedreht, zu jedem Farbkanal kommt `max(0, -x)` hinzu (x zeigt nach rechts), begrenzt auf 1. Deshalb erscheinen die nach links zeigenden Panzerplatten fast weiß. Das Original schaltet es je Objekt ein (Objektflag `0x02000000`), für die Figur ist es an. Die Engine rechnet genauso, auch für die Waffe in der Hand (am Bild verglichen).

### Licht der Gegner

Die Nachricht `0x40a` geht an jedes Objekt mit Objektflag `0x20000` (`LightVertices` bei `0x4347f0`, für Anbauteile `0x431fc0`), das Kameralicht an jedes mit `0x02000000`. Welche Flags und welche Antwort, steht in den Skripten (Flags aus dem Setup, Antwort aus dem Handler, am laufenden Original nachgemessen an `m01_a`):

| Skript | Antwort | Kameralicht |
|---|---|---|
| `zsentinel1`, `zpiranha`, `zjammer`, `zblackwidow`, `ztitan` | Bodenlicht | ja |
| `ztank` | Bodenlicht + 0,6 | ja |
| `zapc` | Bodenlicht + 0,6 | nein |
| `zfirefly` | Bodenlicht + 0,3 | nein |
| `zturret` | Bodenlicht, einmal beim Aufbau | nein |
| `zboss1`, `zboss2`, `zboss3` | fest (0,3 / 0,65 / 0,3) | ja |
| `zhyena` | fest 0,5 | nein |
| `zcommando` | fest 0,9 | nein |

Der Zuschlag ist `Ambient Modifier` aus `SlaveZero.dat`, addiert von `GetModifiedAmbientColor` (`0x408e00`) und auf 0 bis 1 begrenzt. `zHyena.dll` fragt nach `Ambient Value`, den die Datei nicht hat, es gilt der Wert im Code. Ebenfalls mit Kameralicht: `zarbiter`, `zbloodknight`, `zboss4`, `zboss5`, `zdropship`, `zghostspider`, `zraider`, `zshiva`, `zslave1`, `zumberknight`, `zwolfspider`.

Bodenlicht gibt es nur, wenn das Objekt seinen Boden kennt. Den merkt sich `LegalizeVelocity` (`0x4048a0`) mit Flag `0x80`, also bei der Kollision in der Bewegung. Ein Gegner, der noch nie bewegt wurde, antwortet nicht und bekommt nur das Grundlicht 0,1 (am Original gemessen: Piranhas, Sentinel und Fireflies vor dem Aufwachen). Ein Tank rechnet schon, sobald er in Sicht ist. Die Engine hält es so: Geschütze und Tanks haben immer ihren Boden, die übrigen erst, wenn sie wach sind (`app/main.cpp`, `Stage::light`). Offen: ob fliegende Gegner im Kampf in jedem Zustand einen Boden behalten (`zJammer` bewegt sich meist ohne Flag `0x80`).

Verglichen an `m01_a` mit dem Szenario `m01_a_enemies`, mittlerer Farbfehler auf den betroffenen Punkten vorher zu nachher: Tank 19 zu 13, Sentinel 47 zu 29, Piranha 41 zu 23.

### Licht der Autos, Aufheber und Zerstörbaren

Dieselbe Nachricht `0x40a`, aus den Skript-DLLs gelesen (Basis `0x10000000`). Gefragt wird nur, wer das Objektflag `0x20000` hat; was das Setup nicht setzt, bekommt das Grundlicht des Levels (0,2).

| Skript | Setup-Flags | Antwort | Engine |
|---|---|---|---|
| `zhover` | `0xc20010` | fest 0,5 grau (`0x10001b0b`) | ja, auch für das Wrack |
| `ztraffic` | `0x821010` | fest 0,5 grau (`HandleMessage` `0x10001dd0`) | ja, auch für das Wrack |
| `zpickup`, Waffen (`zavenger`, `zironroar`, `zplasma200`, `zplasmaburstcannon`, `zvalhalla`, `zshrieker`, `zstonedog`) | `0x21040`, Waffen `0x29040` (`zshrieker` `0x1029040`) | pulsierendes Grau von 0,1 bis 1 (`HandleMessage` `0x100013b0`) | ja, Aufheber am Boden, ohne Träger |
| `zdestructible` | `0x20000` zusätzlich, immer | `Red`, `Blue`, `Green Ambient Value` seines Eintrags in `szDestructible.dat`, Vorgabe 0,2 | ja |
| `zdoor` | `0x20100` | `[zDoor]` 0,2 / 0,2 / 0,2 (`OnMessage3` `0x100020d0`) | schon so: 0,2 ist das Grundlicht |
| `zsds` | `8` zusätzlich | `Ambient Value` (`SlaveZero.dat` 0,3) als Grau, aber ohne `0x20000` | nein |
| `ztrain` | `0x20000` zusätzlich | `[zTrain] Ambient Value` 0,3 als Grau | nein |

Keiner dieser Aufheber, Autos oder Zerstörbaren setzt `0x2000000`, hat also Kameralicht; auch `zshrieker` und `zstonedog` nicht (nur `zshrieker` hat `0x1000000`). Das Bodenlicht fragt keines von ihnen ab.

Der Aufheber antwortet mit dem alten Wert und rechnet dann weiter: Wert (Struktur +0x84) und Richtung (+0x88) beginnen mit 0, die erste Antwort ist also 0. Danach `Wert += Ticks seit dem letzten Bild * Richtung * Schritt`; bei höchstens 0,1 gilt 0,1 und Richtung +1, bei mindestens 1,0 gilt 1,0 und Richtung -1. Ein Bild der Engine sind 4 Ticks (120 je Sekunde). Der Schritt je Tick ist 0,01; `zshrieker`, `zstonedog` und `zvalhalla` nehmen 0,05. Die anderen Waffen nehmen 0,05 nur, solange ein Zeitgeber zwischen 0 und 240 läuft; Annahme: am Boden ist er 0. Trägt jemand die Waffe (`unknown38+0xc`), antwortet sie einen gespeicherten Wert: nicht gebaut, die Waffen des Spielers sind eigene Objekte. Die Engine hält je Aufheber einen `Glow` (`engine/game/battle.h`), der nur vorrückt, wenn der Aufheber zu sehen ist (Annahme: das Original fragt nur, was es zeichnet), und lässt Balken (`p_girder_*`, `w_slavepipe`) aus: das sind keine `zpickup`.

Die Antwort des Zerstörbaren steht in der Reihenfolge Rot, "Blue", "Green" in den drei Zahlen der Nachricht (rot, grün, blau). Der Wert "Blue" färbt also den grünen Kanal und "Green" den blauen (belegt am Lesen des Skripts, nicht an einem Bild: kein Level hat einen Eintrag, in dem sich die beiden unterscheiden und der zu sehen wäre). `Generic Destructible` hat 0,3 / 0,4 / 0,4, `Train_array` 0,1 / 0,4 / 0,3, die übrigen 0,2.

Verglichen mit dem Original (`tools/oracle.py m01_a_glow`, dasselbe Bild der Engine mit der Kamera des Originals): Der Medi-Aufheber am Start hat im Original auf dem Kasten die mittlere Farbe (26, 24, 27) und zwölf Bilder später (60, 50, 55). Die Engine hatte vorher festes (48, 42, 46), jetzt (23, 21, 24) und (53, 46, 50): mittlerer Farbfehler 17 zu 5. Die Phase stimmt, weil beide beim ersten Bild des Kampfes mit 0 anfangen. Autos: der Körper eines Wagens hat im Original die mittlere Helligkeit 26 bis 30, in der Engine vorher 47, jetzt 36. Der Rest ist ein anderer Lack (die Engine zeigt grünliche Wagen, das Original schwarze): Wagen wechseln im Original ihre Textur, das ist hier nicht gebaut; deshalb sind die Farbfehler der Wagen nur als Helligkeit verglichen.

### Licht der Darsteller

Gelesen: `zFMA.dll` setzt seinem Zielobjekt für die Dauer der Szene das Flag `0x1000000` (`0x10001460`). `LightVertices` (`0x4347f0`) rechnet dann je Eckpunkt (`0x433020`, `0x4243e0`, `0x424560`) die Lampen seiner Region und der sichtbaren Regionen auf das Grundlicht 0,1, ohne Verdopplung:

- Farbe x Stärke x Kosinus zwischen Normale und Richtung zur Lampe, bei zweiseitigen Flächen der Betrag. Bis "nah" voll, bis "fern" linear auf 0.
- Kegel: innerhalb des inneren Winkels voll, bis zum äußeren linear auf 0.
- Lampen mit Flag `0x100` zählen nicht. Objekte mit Kameralicht (`0x2000000`) bekommen keine Lampen.
- Ist eine Lampe Teil eines Darstellers, wandert sie mit ihm und spielt ihre Schlüssel mit: `5_dyn_light` flackert im Vorspann mit dem Mündungsfeuer.

Die Engine nimmt alle Lampen in Reichweite statt nur die sichtbarer Regionen (Annahme: bei den kleinen Reichweiten dasselbe). An einer Aufnahme verglichen: Der Mech der letzten Einstellung ist grün von links beleuchtet.

Tasten: `szOptions.ini`, Abschnitt `[Controls]`, je Aktion `_1` bis `_3`. `JUMP` liegt auf E. Die Maus dreht mit 0,25 Grad je Schritt mal `Mouse Sensitivity` (belegt: `wInputKBM.dll`, `0x10002f6f` und `0x100036ea`). Das Original schneidet Schritte mal Empfindlichkeit je Bild auf ganze Zahlen ab, die Engine nicht, damit langsame Bewegungen nicht verloren gehen. `SUPER_JUMP` tut im Einzelspieler nichts.

## Auslöser

Stand 19.12.2026, umgesetzt in `engine/game/` (`messages`, `ztrigger`, `zcounter`, `ztimer`, `zpath`, `zdoor`, `zbuilding`, `zanimplayer`, `zhyena`, die Gegner samt `zapc` und `zcommando` in `battle`).

### Belegt (aus den Skript-DLLs und dem Programm gelesen)

Die Skripte reden in Zahlen: eines schickt eine Nachricht (`0x3f9`) mit einer Zahl an alle, jedes vergleicht sie mit Wörtern seiner eigenen Eigenschaften (je 4 Bytes, ab 0 gezählt).

| Skript | Wörter |
|---|---|
| `zTrigger` | 0 immer wieder (ungleich 0), 1 wie oft noch, 2 gesendete Zahl, 3 Zahl, die ihn einschaltet (bis dahin ist er aus), 4 Zahl, die ihn ausschaltet |
| `zCounter` | 0 gehörte Zahl, 1 wie oft, 2 gesendete Zahl, 3 danach von vorn |
| `zTimer` | 0 Zahl, die ihn startet, 1 Zahl, die ihn anhält, 2 Art (0 einmal, 1 und 3 in Schleife, 2 anhaltbar und wieder startbar; `zTimer.dll` `0x10001330`, die Zahl zum Anhalten hört er nur, solange er steht) |
| `zPath` | 0 Art des Wegs (1 oder 2), nur für die Skripte, die fragen |
| `zDoor` | 0 öffnet bei Benutzung, 1 Zahl, die sie umschaltet, 2 nicht von selbst schließen, 3 Sekunden offen |
| `zBuilding` | 0 Leben, 1 Zahl beim Einsturz, 2 Zahl, die es einstürzen lässt |
| `zDestructible` | 0 Leben, 1 kann beschädigt werden, 2 Zahl bei der Zerstörung, 3 Zahl, die es zerstört |
| `zAnimPlayer` | 0 gehörte Zahl, 1 bei 0 verschwindet das Objekt nach der Animation, ab 3 Name der Animation, 11 setzt beim Start die Flags `0x500` |
| `zHyena` | 0 Zielwahl (0 nach Name ab Byte 4, 2 Gruppe aus Wort 9), 9 Gruppe, 11 Waffe, 12 Töne, 13 geradeaus statt gezielt, 14 Reichweite, 15 Streuung zur Seite, 16 Streuung in der Höhe (14 bis 16 als Float, `0x100012b0`), 17 Zahl, auf die sie wartet, ab Byte 72 der Weg |

- Eine Tür hört ihre Zahl: zu spielt sie `door_open`, offen `door_close`, beim Schließen kehrt sie an derselben Stelle um, beim Öffnen hört sie nicht.
- Eine Hyena hat 1 Leben, wartet unsichtbar, folgt dann ihrem Weg und verschwindet an dessen Ende. Liegt ihr Ziel in Reichweite und höchstens 45 Grad neben der Nase, feuert sie eine Salve aus `Num Fire Streaks` Geschossen (`zFirestreak`, 2 Schaden je Treffer), danach Pause zwischen `Shot Delay Min` und `Max` (`[zHyena]` in `SlaveZero.dat`). Die 45 Grad zählen nur in der Drehung, nicht in der Höhe (`InFOV`, `slavezero.exe` `0x00406110`). Die Angriffsklappen öffnet sie schon bei doppelter Reichweite (`0x10002040`).
- Das Original verlangt keine freie Sicht, feuert aber nur, solange die Kamera die Hyena sehen könnte (`InCameraPVS`, `0x10002040`). Die Engine nimmt für den Spieler stattdessen die freie Sicht, für Gebäude keine.
- Angriffsgruppe (Wort 0 = 2): Ziel ist das nächste Mitglied der Gruppe aus Wort 9, erst ohne Mitglied der Spieler (`0x100012b0`, `0x10001d00`). Auf die Frage `0x404` melden sich `zBuilding` mit Wort 22 und `zDestructible` mit Wort 32. In den Leveln sind das nur die Brücken `d_superbridge` (`m07_a`, Gruppe 1, sieben Hyenas) und `d_superbridge01` (`m07_b`, Gruppe 2, drei). In `m07_b` sprengen die Wege der drei die Brücke selbst (`trigger_1101`), danach gilt der Spieler.
- Reichweiten der Level: 100 bis 1200. In `m01_a` und `m01_b` steht bei einem Teil der Hyenas 1: sie fliegen vorbei und feuern nie.
- Torpedos und Bomben (im Skript vorhanden, von keinem Level benutzt, in der Engine nach Wort 11 gebaut) fliegen in Flugrichtung, nicht auf das Ziel. Zwischen den Wegereignissen `guns_on` und `guns_off` (nur bei Wort 12 ungleich 0, `0x10001e80`) feuert jede Waffe ohne Blick auf Reichweite und Winkel. Kein Weg einer Hyena hat diese Ereignisse. Torpedo: 20 Schaden, 10 im Umkreis von 20, 18 Einheiten je Bild, 4,2 je Bild schneller nach unten (`zTorpedo.dll` `0x100012b0`, `0x100018b0`); unter Wasser liefe er weiter, die Engine lässt ihn dort zünden. Bombe: `Bomb Damage`, `Bomb Speed`, `Bomb Gravity` aus `[zHyena]`, kein Umkreis.

- Ein Auslöser feuert beim Hineingehen (Berührung `0x3ff`, im Bild davor keine) und versteckt sein Objekt. Sein Raum ist die Kugel seines Modells (Satz 116). Manche haben keine, sondern sind eine flache Fläche quer über den Weg (`s_invisimeshline02` vor der Arena in `m01_b`): dort nimmt die Engine den Quader um die Ecken der Fläche.
- Zähler und Zeitgeber enden bei den Zahlen 17001 und 17004.
- Ein Zeitgeber spielt die Animation seines Modells. Bei jedem Ereignis `trigger_<Zahl>` darin schickt er diese Zahl.
- Türen (`zDoor.dll` `0x10001e80`) und `zAnimPlayer` (`0x10001740`) schicken ebenso die Zahlen ihrer Animationen, bei Türen von `door_open` und `door_close`. Nach 17001 oder 17004 bleiben beide stumm, laufen aber weiter.
- `zAnimPlayer` hört seine Zahl nur, solange er steht. Bei `anim_halt` bleibt er stehen und spielt bei der nächsten Zahl von dort weiter. Wort 1: 0 weg nach der Animation, 1 danach für immer still, 2 von vorn (`0x100019d0`, `0x10001670`).
- Jede Animation beginnt bei Tick 1 (`StartAnimation`, `slavezero.exe` `0x004016e0`): Ein Ereignis bei 0 kommt nie, etwa `trigger_4643` beim Schließen von `h_door_60` in `m11_b`. Eines genau am Ende kommt noch (`nemesis_door_01` in `m03_b`, `AdvanceAnimation` `0x004037c0`).
- Ein Weg ist die Animation des Modells des Wegobjekts: Verschiebungen ab null und Ereignisse (`path_halt`, `path_weapon_ready`, `trigger_<Zahl>`, `deploy_troops` und weitere). Er beginnt am Ort des Wegobjekts: beim Levelstart setzt `InitPathFollowing` einen Gegner ohne Elternobjekt an den Anfang seines Wegs, und kommt seine Zahl, legt das Skript das Wegobjekt an die Stelle des Gegners und folgt ihm.
- Die Lage eines Gegners mit Weg in der Leveldatei ist ein Parkplatz außerhalb des Levels (in `m01_a` ohne Boden darunter), die Lage seines Wegobjekts liegt auf dem Boden oder, für die Gegner, die von unten auftauchen, so tief darunter, dass der Weg sie hinaufbringt.
- Jedes Gegnerskript wartet auf eine Zahl und schickt beim Tod eine:

| Skript | wartet auf Wort | schickt beim Tod Wort |
|---|---|---|
| `zPiranha` | 14 | 15 |
| `zFireFly` | 4 | 5 |
| `zSentinel1` | 23 | 24 |
| `zTank` | 11 | 22 (liegt hinter seinen 22 Wörtern, also nichts) |
| `zAPC` | 14 | keines |

- Ein Weg wartet, solange etwas im Weg ist: `FollowPath` (`SlaveZero.exe`, `0x42c060`) zählt die Zeit weiter, bewegt den Gegner mit Kollision und nimmt die Zeit zurück, wenn er sich nicht bewegt hat.
- Verkettete Wege macht nicht das Programm, sondern die Skripte: `zFireFly` merkt sich beim Ereignis `path_next_<Name>` den Namen und folgt am Ende seines Wegs dem Weg dieses Namens. Solche Ereignisse gibt es ab der vierten Mission (`M04_B` bis `M09_C`), in der ersten nicht.
- `zAPC` beim Ereignis `deploy_troops` (in `m01_a`, `m02_a`, `M07_A`): Ton, Animation `open`, danach fünf `a_commando` mit Skript `zcommando`, je 30 Einheiten entfernt und bis 45 Grad zur Seite, nach 360 Ticks Animation `close`. Der APC folgt dabei weiter seinem Weg.
- `zCommando`: kein Lebenswert, jeder Treffer fällt ihn (`commando_fallback`). Salven von 3 bis 9 Schüssen im Abstand von 30 Ticks, dazwischen 120 bis 600 Ticks Pause, Schaden und Tempo aus `[zCommando]` in `SlaveZero.dat`. Er schießt bis 150 Einheiten und läuft nicht näher als 75 heran.

### Mission 7: Züge, Träger, Arbiter

Belegt aus den Skript-DLLs (Adressen im Ghidra-Repo), gebaut in `engine/game/ztrain.h` und `battle`.

| Skript | Wörter und Verhalten |
|---|---|
| `zTrain` (`0x100012b0`) | 0 Startzahl, 1 wie oft er fährt (int32; in der Stadt die Bits von 20.0, also praktisch immer), ab 2 der Weg, 10 Versatz auf dem Weg in Ticks (die Wagen eines Zugs 1, 70, 135, 205, 275), 11 Zahl bei Zerstörung, 16 Leben. Berührung (`0x10001640`): Schaden `Impact Damage`, Stoß und Umwerfen, in jedem Bild |
| `zManta` (`0x100012b0`, `0x10001880`) | 8 Startzahl, ab 9 sein Weg, 17 trägt Last, ab 18 das getragene Objekt (ein Titan), ab 26 dessen Weg, 34 Zahl beim Tod. Der Weg der Last weckt den Titan mit `trigger_<Zahl>`, der des Trägers meldet `cargo_deployed` |
| `zArbiter` (`0x100012b0`) | 0 Sorte (0 Police, sonst Military), 4 bis 7 Abstände, 8 Zahl, die ihn weckt, 9 Zahl beim Tod, 19 Sichtweite, 20 was er hergibt. Der Schild nimmt die Treffer zuerst (`0x100037a0`) |
| `zZeppelin` (`0x10001aa0`) | fährt seinen Weg ab dem Start, Ton ab Byte 32, alle `Advertisement Time` Ticks die nächste von sechs Werbungen |
| `zCyclone` (`0x100027f0`) | Kanone anstelle der Iron Roar: Strahl je Schuss, `BulletDamage` 7, `FireDelay` 0,125, Schleife und Abschluss |
| `zPlasmaRailCannon` (`0x10002640`) | Energiewaffe XGR-90 Hellspike: `Damage` 60, `FireDelay` 2, 4 Einheiten Energie je Schuss |

M07_C ist gewonnen, wenn die Verladeanlage `train_array` fällt (ein Zerstörbares mit 1425 Leben, eigener Balken `i_hud_trainarray`, kein Umkreisschaden): sie sendet 27, das die Abschlussszene startet.

Vereinfacht: Die Geschütze der Träger fehlen (in Mission 7 reichen sie eine Einheit weit), Zeppeline lassen sich nicht abschießen, Züge stoßen die Figur nicht weg, die beiden neuen Waffen verschießen schnelle Geschosse statt Strahlen. Beim Arbiter ist die Zuordnung der vier Abstände vermutet; er weicht nicht seitlich aus, sondern geht auf die Figur zu und schlägt mit dem Schild.

### Mission 8: Fracht, fliegende Schützen, der weiße Riese

Belegt aus den Skript-DLLs (Adressen im Ghidra-Repo), gebaut in `engine/game/` (`zraider`, `zshiva`, `zembryo.h`) und `battle`.

| Skript | Wörter und Verhalten |
|---|---|
| `zRaider` (`0x100012b0`) | fliegender Schütze. 0 Sorte (0 Police, sonst Military), 1 Zahl, die ihn weckt, 2 Zahl beim Tod, 3 gleich 0: er fliegt erst seinen Weg herein, 13 Schussweite (Float), 20 was er hergibt. Er bewegt sich nur auf seinem Weg vor und zurück, bremst vor dem Schuss und dem Wenden ab und feuert bei jedem Ereignis `fire` seiner Animation eine Rakete |
| `zShiva` (`0x100012b0`) | 0 Sorte (0 Military, sonst Sovkhan), 1 bis 4 und 8, 9 Abstände für Plasmaschuss, Strahl und Raketen, 5 bis 7 wie der Strahl nachführt, 13 ab wo er hinterherläuft, 14 bis wohin, 15 Zahl, die ihn weckt, 16 Zahl beim Tod, 27 was er hergibt, 28 und 29 Zahlen seines Balkens (mit Balken ist er Zwischenboss und hat `Mini Boss Health`). Angriffe reihum Raketen, Strahl, Plasmaschuss je nach Abstand, aus der Nähe ein Faustschlag; ein Treffer ab `Big Hit Damage` wirft ihn zurück |
| `zEmbryo` (`0x100012b0`) | Tank der Fracht. 0 Zahl, die ihn losschickt, 1 sein Weg, 9 Leben (Float), 11 Zahl bei Zerstörung, 12 gleich 0: am Ende des Wegs verschwindet er. Zerstört spielt er nur `e_explosion_big_04`, an seine Stelle tritt das Wrack `a_slaveembryotank2_dead` (`0x10001500`) |
| `zTurret` (`0x100012b0`), Wort 0 ungleich 0 | Flak: 1 bis 3 wie sie nachführt, 4 Sichtweite, 5 Schussweite, Werte `Flak *` aus `[zTurret]`; ihre Funken fallen mit `Flak Shot Gravity` |
| `zPlasma400` (`0x10001590`) | PS-400, die der Riese fallen lässt (Gegenstand 14, `DispenseItem` `slavezero.exe` `0x004092e0`): Dauerstrahl, `BeamDamage` je `DamageDelay` Ticks |

Die vier Tanks in `m08_c` senden bei Zerstörung 4500 bis 4503. Die Kameraszenen darauf senden 17002, die Mission ist verloren.

Vereinfacht oder vermutet: Die Faust des Riesen stößt die Figur nicht zurück, seine Raketen drehen mit gesetzter Rate nach, die PS-400 des Spielers verschießt alle zwei Bilder ein schnelles Geschoss mit dem Schaden dieser Zeit statt eines Strahls.

### Mission 9: Revenant Prime, Stürze in die Tiefe

Belegt aus `zBoss3.dll`, `zPlayer.dll`, `SlaveZero.dat` (Abschnitt `[zBoss3]`) und den Leveldateien, gebaut in `engine/game/zboss3` und `battle`.

| Skript | Wörter und Verhalten |
|---|---|
| `zBoss3` (`0x10001430`, Schritt `0x10002890`) | drei Controller, Wort 0: Alpha, Beta, Delta. 1 Zahl, die ihn weckt, 2 Weg des Vorbeiflugs, 10 Fluchtpunkt, 18 Weg hinaus, 26 Zahl danach, 27 Zahl, die die zweite Phase beginnt. Alle drei teilen das Leben der zweiten Phase (`Phase2 Health`) |
| `zDarkTarget` | 0 Zahl, 1 Explosion, 9 Ton, 17 Radius und 18 Schaden (Floats). Bei seiner Zahl explodiert die Stelle und trifft, was im Radius steht |

Ablauf der zweiten Phase: Alpha und Beta tauchen abwechselnd um das Dach auf, auf dem die Figur steht (`Building <n> Trigger Received`), und feuern. Fällt das gemeinsame Leben unter die Schwelle `Attack Target <n> Health` für die Zahl der noch stehenden Türme, verschmelzen beide zu Delta. Delta dreht sich zu einem Turm, lädt den Dark Matter Storm und lässt ihn einstürzen, dann teilen sie sich wieder. Verschmolzen zählt ein Treffer mit `Merge Damage Multiplyer`. Delta hat den Balken `i_hud_boss3`.

Die Gebäude der vier Türme in `m09_c` tragen das Teilflag für Dekoration (`0x80`), man steht aber auf ihren Dächern: Alle Gebäude außer denen im Himmel sind fest.

Sturz: Unter den Hochstraßen liegen Auslöser, die 17001 (`0x4269`) senden. `zPlayer.dll` (`0x10002970`) spielt dann `slave0_fall_to_death`, die Figur ist tot. Zähler und Timer enden mit derselben Zahl.

Fundstücke auf den Turmdächern liegen im Quader des Gebäudes. Anders als solche in einem geschlossenen Raum (kein Boden zwischen Fundstück und Quaderoberkante) lassen sie sich aufsammeln.

Ein Springer (`zJammer`) der Engine setzt mit seinen Düsen nicht mehr über Abgründe, die tiefer als 600 Einheiten sind: in `m09_c` kam er von dort nie zurück, und der Aufzug wartet auf seinen Tod. Ob das Original das so hält, ist nicht geprüft.

Vereinfacht oder vermutet: Die Plasmaschüsse fliegen gerade mit zufälliger Streuung, die Blitze und Strahlen des Sturms sind nur die Effekte des Levels.

### Missionen 11 und 12: Dropships, Endoskelette

Belegt aus den Skript-DLLs (Adressen im Ghidra-Repo) und den Leveldateien, gebaut in `engine/game/ztrain.h` und `battle`.

| Skript | Wörter und Verhalten |
|---|---|
| `zDropShip` (`0x100012b0`, Ereignisse `0x10001ba0`, Schritt `0x10001dc0`) | Truppenschiff auf Beinen. 0 Zahl, die es losschickt, 1 Zahl beim Abschuss, 2 sein Weg, 10 der Slave, dessen Kopien es absetzt, 18 Zahl, die einen absetzt (an einem seiner Teile `a_m11_emit01` bis `04`), 19 und 20 Zahlen seines Balkens, 22 Beschriftung des Balkens. `Health` aus `[zDropShip]` (2000). Am Ende des Wegs bleibt es stehen |
| `zTrain` mit Balken (`0x100012b0`) | die Endoskelette: 14 und 15 Zahlen des Balkens `i_hud_endoskeleton`, 16 Leben, 11 Zahl bei Zerstörung. `zSentinel1` (Wörter 2, 3) und `zPiranha` (33, 34) gehen auf das genannte Objekt statt auf die Figur |
| `zSlave1` (`0x100012b0`, Schritt `0x10005140`) | 0 Sorte (sonst `zSlave2`), 1 wartet, 2 und 3 Waffen (1 Iron Roar, 2 Plasma 200, 3 Plasma Burst, 4 Plasma Rail), 4 Raketen (1 Shrieker, 2 Stone Dog), 6 läuft, 8 und 9 Abstände, 10 Weckzahl, 11 Zahl beim Tod, 32 bis 37 Reichweiten je Waffe, 38 Gegenstand, 39 Zahl, die ihn tötet. Er wechselt alle 10 s die Waffe |
| `zUmberKnight` (`0x100012b0`, Schritt `0x10003be0`) | 12 Reichweite, 13 und 14 Streuung, 15 bis 17 Verfolgen, 18 Weckzahl, 19 Zahl beim Tod, 20 Wegart, 21 Weg, 30 Gegenstand, 31 Schild. Er stellt bei der ersten Gelegenheit seinen Schild ab (`a_umbershield`), lehnt sich zum Schuss daneben hinaus oder tritt heraus, wenn die Figur mehr als 60 Grad seitlich steht, und schießt mit `w_siegecannon_bullet` |
| `zSiegeCannon` (`0x10001330`) | SGS-3A: schwere Granate im Bogen (`BulletGravity`), 10 Ballistikmunition je Schuss, Explosion |
| `zZuluMEMS` (`0x10001400`, Rakete `0x10002360`) | gelenkte Raketen auf der Schulter. Solange die Taste gehalten wird, merkt es bis zu 14 Ziele und schickt jedem eine Rakete |

Verlust eines Skeletts beendet die Mission: in `m12_a` startet seine Zahl 2345 den Timer `h_timer_2345` und dessen Kameraszene sendet 17002, in `m12_b` schickt `h_slaveskeleton27` 17002 selbst. `h_manta_51` in `m12_b` sendet beim Abschuss ebenfalls 17002.

Vereinfacht oder vermutet: Ein Slave weicht nicht aus und zuckt nicht, sein Waffenwechsel hat keine Armbewegung, er verfolgt geradeaus statt einer Fährte. Der Schildträger hat weder Lanze noch Armschild, sein abgestellter Schild ist kein eigener Körper: er hält von vorn (60 Grad) alles ab, solange der Ritter dahinter steht. Die Zulu schickt je Schuss eine Rakete auf das anvisierte Ziel. Feindliche Schüsse treffen nur Züge, auf die ein Gegner angesetzt ist. Explosionen verletzen außer Booten nur das Dropship, andere Züge nicht. Das zerstörte Schiff hinterlässt kein Wrack.

### Vermutet oder vereinfacht

- Nur der Spieler löst aus. Er zählt als stehender Zylinder gegen die Kugel, das Original prüft die Kugeln seines Modells.
- Die Engine stellt jeden Gegner mit Weg an dessen Anfang. Gelesen ist der Aufruf beim Levelstart für `zFireFly` und `zTank`, für die anderen spricht, dass ihre Plätze in der Datei außerhalb des Levels liegen.
- Wer auf eine Zahl wartet, reagiert nicht auf Sicht, nur auf seine Zahl oder einen Treffer.
- Im Weg stehen für die Engine nur der Spieler und andere Gegner, jeweils als stehender Zylinder. Wände prüft sie auf einem Weg nicht (Wege beginnen unter der Straße und steigen auf), Kisten und Gebäude auch nicht, Lader und Autos ebenfalls nicht.
- Dass alle Skripte `path_next_` wie `zFireFly` behandeln, ist angenommen. Der Folgeweg beginnt an seinem eigenen Ort.
- Die Commandos stehen auf der Seite, in die der APC blickt (dort liegt seine Rampe). Ihr Lauftempo (1,5 je Bild), ihre Sichtweite (600) sind gesetzt, ebenso, dass ihr Geschoss (`e_spark_streak_a`, aus `zCommando.dll`) ohne Fall fliegt. Ihr Blut und die Töne fehlen. Ein APC, der vorher zerstört wird, setzt niemanden ab.
- Der erste Generator in `m01_a` ist ein `zDestructible` und schickt bei der Zerstörung die 3: daraufhin hebt sich die unsichtbare Sperre `s_invisblocker` und drei Hyenas kommen. Die 19, auf die drei weitere Hyenas warten, schickt in `m01_a` niemand.
- Was ein Skript bewegt (Tür, sichtbares zerstörbares Objekt, Sperre), hält die Figur auf, auch mit dem Flag `0x4`, das es aus den festen Wänden des Levels nimmt. Dass die Sperre trotz der Flags `0x500` aufhält, ist aus dem Levelaufbau geschlossen, nicht gelesen.
- Zu einem `zBuilding` gehört als stehendes Gebäude das Objekt ohne Skript mit derselben Nummer im obersten Byte der Flags, gleich welche unteren Flags es hat (`0x1` oder `0x81`) und wie es heißt, und als Ruine das Objekt `<Objektname>_husk` (manche Gebäude haben keine). Belegt: `zBuilding.dll` `0x10002bc0`. Bis 24.12.2026 verlangte die Engine die Flags genau `0x1` und zeichnete sonst das unbeleuchtete Doppel und die Ruine über das stehende Modell (die hellen Bögen am Start von `m14_a`). Die Ruine zeichnet die Engine ohne ihre Lichtkarten, die schwarz sind.
- Was in einem stehenden Gebäude liegt (Beute innerhalb seines Quaders), ist erst nach dem Einsturz zu nehmen. Wie es fällt, steht unter [Einsturz und Explosionen](#einsturz-und-explosionen).
- Die unsichtbare Sperre bleibt, bis ihre Animation `up` durchgelaufen ist, und ist dann weg; ob das Original ihre Wand schon während des Hebens freigibt, ist offen.
- Die Feuerstreifen von Hyena, FireFly und APC (`zFirestreak.dll` `0x100013b0`) nehmen ihr Tempo selbst aus `startspeed` in `[zFirestreak]`, in Einheiten je Tick (120 je Sekunde). `zFireFly` (`0x10003560`) und `zAPC` (`0x10002e60`) geben keines mit: `Shot Speed` in `[zFireFly]` wird gelesen und nie benutzt.
- Ein Treffer eines Feuerstreifens macht fest 2 Schaden (`zFirestreak.dll` `0x100014b0`). `Shot Damage` in `[zFireFly]` (0,5) und `[zAPC]` (1,0) zählt nie.
- `zAPC` schießt fünf Streifen auf einmal (`0x10002e60`) und lädt dann 120 bis 600 Takte, zufällig. Jeder Streifen zielt auf den Spieler in Höhe 40, verschoben um bis zu Wort 11 entlang x und bis zu Wort 12 entlang y der Welt. Das Skript kennt auch eine zweite Salve 30 Takte später, ihre Anzahl ist aber `ftol` einer Zufallszahl zwischen 1 und 2 (`slavezero.exe` `0x004048c0`) und damit praktisch immer 1.

## Mission 4

Belegt aus den Skript-DLLs, wenn nichts anderes dabeisteht.

**Verteidigung der Basis (`m04_b`).** `zHealthMeter` zählt die Lebensenergie einer Gruppe: Wort 0 die Gruppe, 1 bis 8 die Beschriftung (`i_hud_rebelbase`), 9 und 10 die Zahlen, die den Balken zeigen und verstecken, 11 die Art (2: Gebäude). Ein `zBuilding` nennt seine Gruppe in Wort 22; die fünf Gebäude der Basis haben zusammen 840, fällt eines, schickt es 9000, die dritte 9000 (5500) ist die Niederlage. Die Angreifer nennen die Gruppe, auf die sie losgehen: `zSentinel1` in Wort 11, `zPiranha` in Wort 42 (`zSentinel1.dll` `0x10002700`); sie nehmen das nächste stehende Gebäude, erst ohne eines den Spieler. Die Engine lässt Schüsse der Gegner nur diesen Gebäuden schaden.

**Runde Türen (`zDoor`).** Wort 0: ein Treffer öffnet sie. Ohne Wort 2 schließen sie Wort 3 Sekunden nach dem letzten Treffer wieder. Die Engine schließt sie nicht, solange die Figur im Rahmen steht; das Original kann sie dort einklemmen.

**Wolfsspinne (`zWolfSpider`, `m04_a`).** Keine eigene Waffe. Wort 4 und 5 die Abstände, 6 die weckende Zahl (25), 7 die beim Tod, 16 wie nah der Spieler sein muss, damit sie eine `zGhostSpider` loslässt (höchstens `Max Ghosts Spiders` zugleich, alle `Shot Delay` Sekunden), 19 wie viele beim Tod herauskommen (nicht, wenn der Schuss sie unter -5 bringt), 20 was sie fallen lässt (6: `p_health_full`). Die Ghost Spider sitzt bis zum Ende von `a_wolfspider_unload` auf ihr, springt und klammert sich fünf Sekunden an die Figur, bevor sie explodiert (`Battle::litter`, `Battle::carry`, Test `battle_a_ghost_spider_rides_jumps_and_clings`).

**PS(7) (`zPlasmaBurstCannon`).** Ersetzt den Plasma 200, bringt keine Munition mit. Je Schuss sieben Kugeln und sieben Energie, ohne sieben kein Schuss: eine geradeaus, sechs im Kegel von 3,5 Grad, je Schuss um bis zu 30 Grad verdreht. Werte in `[zPlasmaBurst]`, Flug wie beim Plasma 200.

**Raketen im Vorspann (`zRocket`).** Ein Objekt ohne Werte steht still und gehört der Kameraszene: die Ereignisse seines Darstellers `smoke_begin` und `smoke_end` schalten Rauch und Fluggeräusch, `collision` setzt `e_explosion_core` mit `[zRocket] ExplosionSound`, ohne Schaden.

**Wand im Sprung.** Die Figur landet nicht auf einem Boden ohne Kopffreiheit: In `m04_a` gibt es eine 56 hohe Nische (Figur 70), in die ein Sprung sonst führt und aus der nichts mehr herausführt: die Engine lässt die Figur nicht im Sprung auf einen Boden mit weniger als 60 Kopffreiheit (bei 70 bliebe `m03_b` stecken). Wie das Original dort prüft, ist offen.

## Einsturz und Explosionen

Stand 20.12.2026, umgesetzt in `engine/game/zexplosion`, `engine/game/battle` und `engine/scene`.

### Belegt (aus `zBuilding.dll`, `zHyena.dll`, `zExplosion.dll`, `zSpecialEffect.dll` und den Leveldateien gelesen)

- Ein `zBuilding` nennt in seinen Werten den Ton (Wörter 3 bis 10), die Vorlage seiner Explosion (Wörter 11 bis 18, etwa `e_explosion_zbuilding`), ihren Radius (Wort 19) und ihren Schaden (Wort 20).
- Radius und Schaden gehen unverändert an `zExplosion` (`zBuilding.dll` 0x10001370 und 0x10001b40), der Ort ist der des Gebäudes. Wen sie trifft, steht unter [Treffer und zerstörte Dinge](#treffer-und-zerstörte-dinge): dieselbe Regel wie bei den Generatoren, nur das Gebäude selbst ist ausgenommen. Auch andere Gebäude nehmen den Schaden an (0x10001640). Üblich sind Radius 60 und Schaden 1 bei 5 bis 20 Leben, deshalb reißt kaum ein Haus das nächste mit. Test: `battle_falling_building_hurts_what_stands_around_it`.
- Beim Einsturz verliert das Gebäude alles über einem Hundertstel seiner Höhe in sechs Spalten längs x und zwei längs y, das hintere Ende zuerst. Jeder Eckpunkt fällt mit eigener Beschleunigung auf einen eigenen Boden knapp über dem Fuß, driftet nach außen, ein Teil zittert, und der Haufen verblasst in 300 Ticks.
- Die Kamera wackelt je nach Abstand bis zu 500 Einheiten, Stärke 10, eine halbe Sekunde. Das sind die Voreinstellungen des Skripts, `SlaveZero.dat` nennt keine.
- In der Hälfte der Fälle wirft das Gebäude ein Teil aus: einen von `w_slavepipe` und `p_girder_01` bis `p_girder_03`, 35 Einheiten über seinem Ort.
- Eine abgeschossene Hyena trudelt mit 0,8-facher Geschwindigkeit weiter, dreht sich um alle drei Achsen, sinkt je Schritt um 0,3 schneller (höchstens 7) und zündet `e_explosion_aircar`.
- Eine Explosionsvorlage ist ein Modell mit Animation. Ereignisse `explosion_<Name>` an ihren Teilen zünden weitere Vorlagen, `emit_start` und `emit_stop` schalten die Partikelquellen, deren Werte in `Data/dat.zip: Emitters.dat` unter dem Namen des Teils stehen.
- Partikelwerte: `EmitTime` sind Ticks zwischen zwei Partikeln, sechs Einheiten von `EmitVelocity` sind eine Einheit je Tick, `ParticleGravity` zieht je Tick 0,06 ihres Werts davon ab, `ParticleLife` und `ParticleFadeOut` sind Sekunden.
- Die unsichtbare Sperre spielt beim Auslösen `up`.

### Vermutet oder vereinfacht

- Die Hyena explodiert beim Aufschlag, über dem Nichts nach 5 Sekunden. Ein zweiter Treffer im Fall sprengt sie sofort.
- Welches Teil ein Gebäude auswirft, steht in der Engine je Gebäude fest. Es bleibt liegen: aufheben und damit schlagen fehlt.
- `ParticleAnimFPS` liest die Engine als Tempo der Animation (ohne Angabe 1), `ParticleTextureFPS` ohne Angabe als 15.
- Der Würfel der Partikel ist ein eigener, kein Nachbau des Originals.

## Treffer und zerstörte Dinge

Stand 22.12.2026, umgesetzt in `engine/game/battle`, `engine/game/zexplosion` und `engine/scene`.

### Belegt (aus den Skript-DLLs, den Leveldateien und `Gallery.zip` gelesen)

- `zBullet` ist das allgemeine Geschoss. Die Waffe gibt ihm Brandfleck, Treffereffekt, Treffereffekt auf Wasser und Explosion mit. Jeder Treffer an Wand oder Figur setzt den Effekt (`zEffect`), ausgerichtet an der Flächennormale, eine Wand bekommt zusätzlich den Fleck (`zPatch`).

| Geschoss | Effekt | Fleck |
|---|---|---|
| Avenger | `w_avenger_hitfx` | `w_avenger_patch` |
| IronRoar | `w_ironroar_hitfx` | `w_ironroar_patch` |
| Plasma | `w_plasma200_hit` | `w_plasma200_patch` |
| Rakete, StoneDog | `e_explosion_core` | `w_shrieker_patch` |
| Piranha | `e_spark_center` | `w_ironroar_patch` |
| Commando | `e_spark_commando` | `w_ironroar_patch` |
| Panzer (Schienenschuss) | `w_m99_hitfx` | |
| Titan (Schienenschuss) | `w_titanrail_hitfx` | |
| Titan (Salve) | `e_explosion_core` | `w_shrieker_patch` |

- Beim Tod zünden `zPiranha`, `zTitan` und `zWalker` `e_explosion_core`, `zTank` `e_explosion_corew`, `zAPC` dazu `e_slavestomp_wave`, `zFireFly` `e_explosion_aircar`. `zSentinel1` nennt keine Explosion.
- Ein `zDestructible` nennt in seinen Werten den Ton (ab Wort 12), eine Betriebsart (Wort 20, 1: Kadaver, keine Explosion) und die Vorlage seiner Explosion (ab Wort 43, in `m01` `e_explosion_default`).
- Die Druckwelle eines `zDestructible`: Wort 30 ist ihr Radius, Wort 31 ihr Schaden (Generatoren 250 oder 200 und 50, die meisten anderen Objekte 10 und 1). Sie kommt nur, wenn die Animation `death` des Wracks (Name ab Wort 51, sonst `live` durch `dead` ersetzt) das Ereignis `radius_damage` trägt (`zDestructible.dll` 0x100021a0). Das haben in allen Missionen nur die Wracks der Generatoren, bei Tick 165 von 280: `m01_a` (1), `m01_b` (2) und `m13_b` (2).
- Wen sie trifft (`zExplosion.dll` 0x10002180 und 0x10001a40, `slavezero.exe` 0x42b020): alle Objekte, deren Kugel in den Radius ragt, je einmal mit dem vollen Schaden, ohne Abnahme mit der Entfernung und ohne Rücksicht auf Wände. Das sind Spieler, Gegner, Fußgänger und Autos, Gebäude, Türen und andere `zDestructible`. Das Original sucht nur in der eigenen Region und ihren Nachbarn, die Engine überall.
- `Accept Splatter Damage` in `szDestructible.dat`: bei 0 nimmt ein `zDestructible` keinen Schaden von Explosionen in der Nähe (`zDestructible.dll` 0x10002af7). Das gilt nur für `Train_array`.
- `zPlayer` nennt `w_slave_punchsparks` für den Faustschlag und `e_slavestomp_wave` für das Stampfen.
- Am Original mit dem Orakel gesehen (Avenger, `m01_a`): oranges Feuer an der Mündung, eine kleine gelbliche Wolke am Einschlag, kleine schwarze Punkte, die auf dem Boden bleiben.

### Vermutet oder vereinfacht

- Dass die Feuerstrahlen der Hyena und des Titan in `e_explosion_firestreak` enden, ist aus `zFirestreak` geschlossen.
- Höchstens 64 Brandflecken, der älteste weicht, keiner verblasst. Sie liegen 0,3 über der Fläche, auf Beweglichem entsteht keiner.
- Wo Blut (`a_commando_blood`) und Funken des Faustschlags sitzen, ist gesetzt.
- Der Skalierungsschlüssel bei Tick 0 ist die Ruhelage in voller Größe. Partikel wachsen deshalb ab Tick 1, sonst zeigt Rauch für einen Schritt eine 120 Einheiten breite Fläche.
- Es fehlen: der zweite Zweig des Panzers mit `e_slavestomp_wave` und `ParticleVelScale`.

### Treffer auf Wasser

Stand 22.12.2026, umgesetzt in `engine/game/battle`, `engine/game/zexplosion` und `Scene::water()`.

Belegt (aus `slavezero.exe`, den Skript-DLLs, `Gallery.zip` und den Leveldateien gelesen):

- Wasser ist ein Objekt der Region mit dem Flag `0x400`. Die Kollision meldet es dem Skript als Trefferart `0x200` (`0x42e45a`, `0x42afbe`), die feste Welt als `0`. Sie sucht erst das nächste Wasser, dann die nächste Wand (`0x42dde0`), das Skript behält den näheren Treffer. Flächen zählen nur von vorn: aus dem Wasser heraus geht ein Schuss hindurch.
- Auf Wasser setzt das Geschoss nur seinen Wassereffekt, ausgerichtet an der Fläche, mit dem Ton des Wandtreffers. Es gibt keinen Fleck und keinen Schaden im Umkreis.

| Geschoss | Effekt auf Wasser |
|---|---|
| Avenger | `w_avenger_water_hitfx` |
| IronRoar | `w_ironroar_water_hitfx` |
| Plasma | `w_plasma200_water_hitfx` |
| Raketen (Shrieker, StoneDog, Sentinel), Titansalve | `e_explosion_water` |
| Piranha, Commando | keiner, das Geschoss verschwindet |

- Bei den Raketen ist `e_explosion_water` die Vorgabe von `zRocket` und `zGuidedRocket`, die Waffen nennen nichts eigenes.
- Die Vorlagen sind mit x aus der Fläche heraus modelliert: Ringe (`..._spread`) liegen flach, Säulen und Kronen (`..._splash`, `..._spray`) sind Körper und drehen sich nicht zum Betrachter.

Vermutet: `zFirestreak` kennt die Trefferart `0x200` nicht, seine Geschosse (Hyena, APC) explodieren auf Wasser wie an einer Wand. Die Strahlen von Panzer und Titan gehen durch Wasser hindurch. Ein Vergleich mit Bildern des Originals steht aus.

### Strahl und Rauchspur

Beide sind Effektobjekte aus einem Streifen von einer Einheit Länge, von einem Punkt zum anderen gestreckt. Belegt aus `zTank.dll`, `zTitan.dll`, `zRocket.dll`, `zGuidedRocket.dll`, `zTitanCluster.dll` und der Zeichenschleife der Engine (`0x4347f0`):

- Der Panzer schießt keinen Körper. Sein Schuss ist ein Strahl `w_m99_rail` ab `v_m99_gun_emitter` entlang des Turms, höchstens 1000 weit, der sofort trifft. Am Ende zündet `w_m99_hitfx`. Er steht 5 Takte voll und verliert dann 0,05 Deckung je Takt. `Shot Speed` und `Shot Gravity` liest das Skript und benutzt sie nicht.
- Vor dem Schuss prüft das Skript nur Sichtweite und Wartezeit, keinen Winkel. Die erste Wartezeit würfelt es wie die späteren.
- Der Turm läuft nach (`GetLagYaw`, `0x409110`): Höchsttempo, Anfahren und Bremsen stehen in den Wörtern 18 bis 20 des Panzers (360, 360 und 2800 Grad je Sekunde). Er schwingt über das Ziel hinaus und kommt zurück.
- Auch der Schienenschuss des Titan ist ein Strahl (`0x10005ab0`): 1000 weit, sofort, 5 Takte voll, dann 0,05 je Takt, am Ende `w_titanrail_hitfx`. Ursprung und Richtung stehen seit `stop_tracking` fest (`0x10002b80`, `0x10003320`): ab `a_titan_gun_emitter` auf den Spieler, um bis zu Wort 4 daneben (in x) und bis zu Wort 5 zu hoch oder tief, höchstens `Max Rail Yaw` und `Max Rail Pitch` (Voreinstellung 55 Grad) vom Titan aus.
- Die Vorlage des Strahls steht bei so vielen Ticks ihrer Animation, wie der Strahl lang ist (`0x10004240`, beim Panzer ebenso). Bei `w_titan_railcore` streckt das den Balken (12 breit, flach liegend) und trägt den Glanz `titanbeam_contact_glare` ans Ziel; zwei weitere Glanzflächen stehen am Lauf.
- Hinter den Raketen von Shrieker und Sentinel (`w_rockettrail_medium`), StoneDog (`w_rockettrail_large`) und der Titansalve (`w_rockettrail_medium`) entsteht jeden zweiten Schritt ein Stück Rauch vom letzten Punkt bis zur Rakete, 3 Einheiten länger als der Weg. Es steht 36 Takte voll und verliert dann je Takt 0,005 (Shrieker, Sentinel) bzw. 1/350 (die anderen). Das Objektflag `0x100000` dreht den Streifen um seine Länge zur Kamera, der Panzerstrahl hat es nicht.

- Eine Rakete wird mit dem Quadrat der Zeit schneller (`zRocket.dll` `0x100019c0`, `zGuidedRocket.dll` `0x10001880`, ebenso `zFirestreak.dll` `0x10001670`): Tempo = Start + (Ende - Start) * (t / T)², ab T das Endtempo, bei T = 0 sofort. t zählt Ticks. Nach der halben Zeit hat sie erst ein Viertel des Zuwachses.

| Rakete | Start | Ende | T in Ticks |
|---|---|---|---|
| Sentinel (`zSentinel1.dll` `0x1000158a`, `0x10005af0`) | `Missile Start Speed` | `Missile Max Speed` | `Missile Acceleration` mal 120, der Wert ist also eine Zeit in Sekunden |
| Shrieker (`zShrieker.dll` `0x10001600`) | 2 | `MissileSpeed` | 80 |
| StoneDog (`zStoneDog.dll` `0x100021d0`) | 2 | `missilespeed` | 70 |

- Die Titansalve (`zTitanCluster.dll` `0x10001e30`) wird nicht schneller: sie zieht mit 1,5 Einheiten je Tick gerade zum Ziel, dazu kommt als Höhe ein halber Sinus über den Weg mal `Height` aus `[zTitanCluster]`. Nach 98 Prozent des Wegs fällt sie frei weiter, die Schwerkraft nimmt je Bild 0,5 vom Tempo nach oben (`slavezero.exe` `0x00404880`).
- Das Plasmageschoss (`zPlasmaBullet.dll` `0x10001880`) wird gleichmäßig schneller, um 1 / `Acceleration` je Tick (Vorgabe 60, in der Datei fehlt der Wert) von `ShotStartSpeed` bis `ShotMaxSpeed`.
- Kugeln (`zBullet.dll` `0x10001a30`) fliegen mit festem Tempo und höchstens 960 Ticks, alle anderen Geschosse 1200. Piranha (`0x100046a0`) und Commando (`0x10002260`) geben ihr eigenes `Shot Speed` mit.

Vereinfacht: Der ganze Panzer dreht sich mit dem Turm, das Rohr neigt sich nicht sichtbar (der Strahl schon). Ohne Sicht bleibt der Turm stehen, im Original dreht er zurück. Ob die Wartezeit auch ohne Sicht läuft, ist nicht gelesen: in der Engine läuft sie nur mit Sicht.

## Düsen des Mechs

Stand 22.12.2026, umgesetzt in `engine/game/zplayer`, `engine/scene` und `app/main.cpp`.

### Belegt (aus `zPlayer.dll`, `Gallery.zip` und einem Video des Originals)

- Die weißen Flammen sind ein eigenes Modell `a_slave0_jets` am Teil `a_slave0_live_point_jets_master` (Rücken). Es spielt die Animation des Mechs gleichen Namens, die Länge und Dicke der Flammen stehen in seinen Skalierungsschlüsseln.
- Beim Start zur Seite: `slave0_strafe_left_launch` oder `_right_launch`, an dessen Ende `_apex` in Schleife. Taste losgelassen, ohne vor oder zurück: `slave0_flaredown`. Beim Hochziehen an einer Kante: `slave0_hoist`. Sonst `slave0_hide`, auch beim Sprung: ein Sprung zündet die Düsen nicht.
- Wer beim Gleiten zur Seite über eine Kante rutscht, behält die Flammen bis zur Landung.
- Im Video sind die Flammen genau bei diesem Gleiten zu sehen, beim Vorwärtslaufen nicht.
- Staub unter den Füßen gibt es nicht: die Vorlagen `e_slave_jump_dust` und `e_slave_step_dust` nennt weder ein Skript noch das Programm, sie liegen nur in der Region `R_RM10`.

### Vermutet oder vereinfacht

- Das Original blendet in 15 bis 70 Ticks von der alten in die neue Animation der Düsen, die Engine schaltet hart um.
- `a_slave0_jets_light` legt das Original beim Start zur Seite an. Es hat keine Flächen und wird nicht nachgebaut.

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
- Beim Start einer Szene stellt `zFMA.dll` die Lautstärke der Musik auf 0,5 und danach wieder auf die aus den Optionen, die da schon 0,5 sind (siehe [Ton](#ton), "Fehler des Originals"). Dass es die Musik ist, sagt der Regler des Menüs (`zSlider.dll`), der dieselbe Funktion ruft.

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

## Speichern und Laden

Stand 19.12.2026, umgesetzt in `engine/game/savegame`.

Aus dem Original (belegt, aus den Skript-DLLs, dem Programm und `strings.dat` gelesen):

- `wGameScript.dll` speichert und lädt schnell über die Datei `sz_quicksave.slz`. Die Abfrage verlangt Strg und die Taste `0x36` zum Speichern, `0x37` zum Laden.
- Dazu gibt es eine Liste mit benannten Plätzen (`savegame%02d.slz`, `zListBox.dll`) samt Rückfrage vor dem Überschreiben.
- Meldungen: `SAVE_GAME_MESSAGE`, `QUICK_SAVE_GAME_MESSAGE`, `QUICK_LOAD_GAME_MESSAGE`, `SAVE_GAME_FAILURE_MESSAGE`.

So macht es die Engine:

- Neben dem Programm liegen der Schnellspielstand `slavezero.sav` und die benannten Plätze `savegame01.sav` bis `savegame99.sav`. Strg+6 speichert schnell, Strg+7 lädt (dass die Codes Windows-Tastencodes sind, ist angenommen), mit modernen Tasten auch F5 und F9. Die Plätze füllt und lädt das Menü; der Schnellspielstand steht in der Ladeliste oben als "QUICK: ...". Datum und Uhrzeit einer Zeile sind die der Datei.
- Von selbst gespeichert wird, wenn ein neuer Abschnitt erreicht ist. Tot oder auf dem Endbild wird nicht gespeichert.
- In der Datei stehen der Anfang des Abschnitts (Level, Waffen, Munition, Leben, Ansicht) und je Schritt die Eingaben: Tasten und Blickrichtung. Beim Laden spielt die Engine sie ohne Bild erneut ab. Das geht, weil ein Schritt nur vom Stand davor und den Eingaben abhängt (eigene Zufallszahlen, keine Uhr). So braucht kein Objekt eigenen Speichercode, und neues Verhalten ist von selbst dabei.
- Endet das Abspielen nicht an der gespeicherten Stelle und mit dem gespeicherten Leben, beginnt der Abschnitt von vorn. Das trifft Spielstände, die eine ältere Fassung der Engine geschrieben hat.
- Grenze: Das Laden dauert umso länger, je länger der Abschnitt gespielt wurde.

Die Dateien des Originals liest die Engine nicht.

## Kampf

Stand 18.12.2026, umgesetzt in `engine/game/` (`battle`, `whud`, `autopilot`). Die Werte für Schaden, Tempo, Munition, Leben der Gegner und die Plätze der Anzeige liest die Engine zur Laufzeit aus `SlaveZero.dat` (`[zPlayer]`, `[zAvenger]`, `[zIronRoar]`, `[zPlasma200]`, `[zShrieker]`, `[zPiranha (...)]`, `[zSentinel1 (...)]`, `[zTank]`, `[zAPC]`, `[zFireFly]`, `[zTitan (...)]`, `[zStoneDog]`, `[wHud]`). Fehlt ein Wert, bricht sie mit Meldung ab. Die Tempowerte in der Datei sind im Original Einheiten je Tick (120 je Sekunde): `zRocket`, `zGuidedRocket`, `zBullet`, `zPlasmaBullet` und `zFirestreak` nehmen sie mal `GetDeltaFrameCount`. Die Engine rechnet alle Geschosse so. Die Verzögerungen sind Sekunden.

Aus den Daten gelesen (belegt):

- Gegner sind bewegliche Objekte mit Skript (`zpiranha`, `zsentinel1`, `ztank`, `zapc`, `zfirefly`, `zhyena`, `ztitan`, dazu die abgesetzten `zcommando`). Sichtweite und Abstände stehen in den Eigenschaften des Objekts (Zuordnung der Felder vermutet).
- Ein Gegner mit dem Namen eines `zpath`-Objekts in den Eigenschaften steht am Anfang dieses Wegs und läuft ihn, wenn seine Zahl kommt (Abschnitt "Auslöser").
- Beute sind `zpickup`, `zironroar`, `zplasma200`; zerstörbare Objekte `zdestructible`, ihr Leben steht im ersten Wort (vermutet).

Am Original verglichen (belegt):

- Die Waffe in der Hand ist das Modell `w_avenger_gun`, `w_ironroar_gun` oder `w_plasma200_gun` am Teil `a_slave0_live_point_weap_master`. Beim Schuss zeigt die Waffe ihr Mündungsfeuer: die Teile `..._flash01` und `..._flash02`, 15 Ticks lang nach den Skalierungsschlüsseln der Animation `fire`.
- Waffenarm (`zPlayer.dll`, Stand 22.12.2026). Am Original mit dem Orakel Bild für Bild gemessen (`m01_a`, Feuer auf eine Taste gelegt, Avenger) und an zwei Videos des Originals gegengeprüft:
  - Feuer hebt den Arm in die Zielhaltung (`slave0_fireweap_type1_idle`), nach etwa 2 Bildern (8 Takte) steht sie. Der erste Schuss folgt 40 Takte nach dem Druck, auch wenn die Taste schon los ist (ein Klick, ein Schuss). Danach fällt alle 16 Takte ein Schuss (`FireDelayS=0.125`).
  - Der Arm bleibt 500 Takte nach dem letzten Feuer oben (gemessen: Senken 504 Takte nach dem letzten Schuss) und geht dann über 20 Takte hinunter. Ein Schuss aus dem gehobenen Arm fällt sofort.
  - Rückstoß je Schuss (Funktion bei `0x1000dcd0`): `slave0_fireweap_type1_fire1` oder `_fire2` (Art 1, zufällig, 18 Takte), `type2_fire_s` oder `_fire_p` (14 bzw. 121 Takte), ebenso für Art 3 und 4; Art 5 (`zdmatrifle`) `slave0_fireweap_dmat_idle`. `PlayAnim` bekommt 20 als Überblendung, deshalb schlägt der Arm nur halb so weit aus wie in der Animation.
  - Die Animationen laufen auf dem Kanal `a_slave0_live_body_torso`, die Beine laufen weiter. Bei Art 1 nimmt das Original `a_slave0_live_arm_l_tendon` aus: der linke Arm bewegt sich wie vorher.
  - Schlüssel 0 dieser Animationen ist die Ruhehaltung, die Zielhaltung beginnt bei Takt 1. Die Raketen (rechte Maustaste) heben den Arm nicht.
  - Vermutet: Art 1 sind Avenger und Plasma 200, Art 2 der Iron Roar (`_s` für Slug, `_p` für Plasma), und die 500 Takte gelten für alle Waffen (im Code nur für Arten unter 3 gesehen). Der Zufall zwischen `fire1` und `fire2` ist in der Engine ein Wechsel. Ob Faust und Stampfen den gehobenen Arm ersetzen, ist angenommen.
- Waffenwechsel (`zPlayer.dll`, `0x100079c5`, `0x10002080`, `0x1000c320`; Stand 23.12.2026), an [V1] ab 12:24 Bild für Bild gegengeprüft (dort rund 34 Bilder zu 1/30 s mit Überblendung):
  - Die Taste startet `slave0_fireweap_stow01` auf `a_slave0_live_body_mid` und allem darüber, die Beine laufen weiter. 117 Takte in doppeltem Tempo, 25 Takte Überblendung.
  - An deren Ende tauschen die Waffen die Plätze: die eine hängt ab dann an `a_slave0_live_point_back_dock`, die andere an der Hand. Erst jetzt kommt `ReadySound`. Danach `slave0_fireweap_unstow01`, gleich lang und ohne Überblendung, dann über 20 Takte zurück.
  - Bis dahin feuert nichts, auch keine Rakete und keine Faust. War der Arm vorher oben, zielt er danach sofort weiter, sonst kommt er neu hoch (40 Takte).
  - Nochmal gedrückt beginnt der Wechsel von vorn. Beim Stampfen und Hochziehen geht er nicht los.
  - Mit nur einer Waffe geht er auch: dann ist die Hand leer bis zum nächsten Druck.
  - `stow02` und `unstow02` mit `a_slave0_live_point_bk_dock2` gehören zu Plasma 400 und Siege Cannon. Die Engine hat beide Waffen, spielt diese zwei Animationen aber nicht (`Player::stow_gun`).
  - Vermutet: Stampfen mitten im Wechsel verdeckt ihn nur.
- Anzeige (`wHud.dll`): Alle drei Munitionszeilen stehen von Anfang an da, auch die der Energiewaffe ohne Waffe. Rechts vom Symbol bei (36, 5) der Vorrat (`%3d`), bei (75, 10) das Maximum (`/%d`) aus `[zPlayer] Max * Ammo`, beides in halber Schriftgröße. Das Leben steht bei (36, 0) in voller Größe. Grün `0x00FF00` oder rot, zu drei Vierteln deckend.

Vereinfacht oder angenommen (nicht aus den Skript-DLLs nachgeschlagen):

- Gegner drehen sich zum Spieler, halten ihren Abstand und schießen. Ohne Sicht bleiben sie stehen. Keine Deckung, kein Knien, kein Ausweichen, keine Wegsuche.
- Gegnergeschosse (aus den Skript-DLLs gelesen, an einem Video des Originals gesehen): Piranha `w_ironroar_bullet` (Leuchtspur), Sentinel `w_shrieker_bullet` mit `w_rockettrail_medium`, FireFly `w_firestreak_bullet`, APC `w_titan_firestreak`, Commando `e_spark_streak_a`. Es sind Modelle: dünne Streifen und kleine Raketen mit Schein, keine Kugeln. `w_dmat_bullet` (flache Scheibe mit schwarzem Loch, 50 Einheiten) benutzt keiner davon; bis 22.12.2026 tat es die Engine, und das sah aus wie flache violette Kugeln. Ein Geschoss spielt wie jedes Objekt ab dem Bauen die erste Animation seines Modells, samt Skalierungsschlüsseln: `tolength` zieht die Leuchtspur von `w_ironroar_bullet` und `w_avenger_bullet01` in 6 Takten von 57 auf 171 Einheiten (aus den Modellen gelesen; die langen dünnen Linien sind im Video zu sehen). Panzerstrahl und Rauchspur stehen unter [Strahl und Rauchspur](#strahl-und-rauchspur). Offen: Was die Polygonbits `0x40` und `0x80` an den quadratischen Scheinflächen tun: die Zeichenroutine bei `0x423070` prüft sie nicht, und `0x40` steht auch auf den Flächen des Autokörpers, es ist also kein Zeichen zum Drehen (das tun die Teilflags, siehe [Streifen](#streifen-und-scheinflächen-teilflags-0x2000-und-0x100)).
- Startmunition (100 / 20 / 20), Heilung (20 bzw. 100), Abklingzeiten von Faust und Stampfen und die Schussfrequenz des APC stehen nicht in der Datei und sind gesetzt.
- Beute nimmt man beim Darüberlaufen, auch Waffen (im Original mit Taste).
- Lenkraketen: die Raketen der Zulu suchen ihr Ziel (`Battle::fly_shots`). Was Treffer und zerstörte Dinge zeigen, steht unter [Treffer und zerstörte Dinge](#treffer-und-zerstörte-dinge).
- Von den 39 Gegnern, die in `m01_a` liegen, steht einer (`h_a_piranha24`) außerhalb des Levels über dem Nichts und ist nicht zu treffen, und drei Hyenas kommen in diesem Abschnitt nie. Dazu kommen bis zu 15 Commandos aus drei APCs.

### Lackierungen und Mündungsfeuer der Gegner

Stand 24.12.2026, umgesetzt in `held_frame`, `battle` und `Overlay::shot`.

Belegt:

- Die mehreren Bilder einer Gegnertextur sind Lackierungen. Das Skript hält beim Aufbau eines mit 0 Bildern je Sekunde fest: `SetTextureAnimation(Objekt, 0, 0, Bild)`, Platz `0x318` der Skripttabelle, `slavezero.exe` `0x004070a0`; weitergeschaltet wird nur bei einer Rate ungleich 0 (`0x00403520`). Ein Knoten beginnt mit `0xf00`, was kein Skript anfasst, läuft also mit.
- Bild je Skript (die Aufrufstellen sind im Ghidra-Repo kommentiert): `zPiranha` Wort 1: 0 Industrie 0, 1 Polizei 1, sonst Militär 2. `zSentinel1` Wort 1: 0 Industrie 0, sonst 1. `zJammer` und die Spinnen: Wort 0 nicht 0 ergibt 1. `zBlackWidow` nur bei Wort 1 gleich 0: Wort 2 nicht 0 ergibt 1; die Recluse läuft mit. `zPed`: Wort 8, höchstens 5. `zAPC`, `zTank`, `zTurret`, `zHyena`, `zHover`, `zTraffic`, `zTrain`, `zWalker`, `zConvoy`, `zSpotlight` und `zCommando` halten Bild 0.
- Das Mündungsfeuer sind Teile, die in Ruhe winzig sind und erst die Größenschlüssel der Schussanimation aufblasen. `zPiranha` spielt `a_pirahna_shoot_fire` während einer Salve auf dem Oberkörper, sonst `shoot_idle` (`zPiranha.dll` `0x10007ef0`, `0x100032e0`), der Regulator `regulator_weapon_fire` je Rakete (`zSentinel1.dll` `0x10003bd0`), der Jammer `a_jammer_fireweap_fire` je Schuss (`zJammer.dll` `0x10002789`).
- Im Original (Orakel, `m01_a`) behalten Piranha und Sentinel ihre Lackierung über mehrere Aufnahmen; ein Video zeigt kurze gelbe Blitze an der Waffe der Gegner nur beim Schuss.

Angenommen: Black Widow (`blackwidow_fire_weapon` am Geschütz), Panzer (`fire` am Rohr) und Commando (`commando_shooting`) spielen ihre Schussanimation genauso je Schuss, abgelesen an den Namen der Animationen. Beim Geschützturm (`m03_b`) tragen nur die Schlüssel von `a_plasmaturret_fire` den Blitz auf das 36-Fache, er wird deshalb mit Größenschlüsseln gezeigt. Seine Schadensbilder (`zTurret.dll` `0x10001d41`) sind nicht nachgebaut.

### Regulators (`zSentinel1.dll`)

- Parameter word 1 picks the section, 0 `[zSentinel1 (Industrial)]`, else `[zSentinel1 (Military)]`, for values and sounds (`0x100014bf`, `0x10001ca0`). The military one has 50 health, 10 missile damage, a top speed of 4.5 and single rockets. It asks for `Missile Speed`, which the file lacks, so it starts at 2 (`0x100018c3`).
- `Shot Delay` is the pause between two salvos, counted down before the gun is drawn (`0x10005a15`), `Shot Delay2` the one between the shots of a salvo (`0x10005572`).

### Zweiter Abschnitt: Titan, Lader, Verkehr

Stand 19.12.2026, umgesetzt in `ztitan`, `zwalker.h`, `ztraffic.h`, `zhover.h` und `battle`.

Aus den Skript-DLLs, der Leveldatei und `SlaveZero.dat` gelesen (belegt):

- `zTitan`, Wörter: 0 Sorte (0 Polizei, sonst Militär), 1 Sichtweite der Kanone, 7 ab diesem Abstand läuft er hinterher, 8 so nah bleibt er stehen, 9 Zahl, auf die er wartet, 10 Zahl beim Tod (in `m01_b` die 6005 der Tür `h_door`), 22 und 23 Zahlen, die den Lebensbalken `i_hud_boss0` ein- und ausschalten. Mit Balken gilt `Mini Boss Health` statt `Health`.
- Er wartet unter der Straße am Anfang seines Wegs und kommt auf seine Zahl herauf. Der Schienenschuss folgt dem Spieler bis zum Ereignis `stop_tracking` der Animation `a_titan_fireweap_antic`, danach steht die Richtung fest; der Schuss am Ende der Animation ist ein Strahl (siehe "Strahl und Rauchspur"). Näher als `Hand Attack Range` schlägt er mit dem Säbel (Ereignis `hand_attack_hit`).
- Sein Modell hat vier Effektteile, die das Skript bei jeder neuen Animation versteckt (Flag `0x40`, `zTitan.dll` `0x10002aa0`) und nur dort zeigt, wo sie gebraucht werden: `suck` (türkise Teilchen am Geschütz) und `swell` (Blitz) beim Aufladen (`0x10003ac0`) und im Säbelhieb, `sweep` (Schweif des Säbels) ab dem Ereignis `effect_start` von `a_titan_sweepfx` (Takt 190), `a_titan_cluster_fire` beim Werfen der Feuerstreifen. `suck` und `swell` sind Quadrate unter einer halben Einheit, erst die Größenschlüssel der Animation blasen sie auf das Hundertfache auf. Auch im Rückstoß nimmt das Skript das Flag weg; zu sehen ist dort im Video nichts mehr (vermutet: die Deckkraft bleibt auf dem letzten Wert der Aufladung, 0).
- Die Texturen mit mehreren Bildern sind bei ihm die Lackierung: Das Skript hält Bild 0 (Polizei) oder 1 (Militär) fest (`0x100012b0`, `SetTextureAnimation` mit 0 Bildern je Sekunde), die Effektteile laufen mit 15 Bildern je Sekunde.
- Ein Treffer lässt ihn zucken (höchstens alle 240 Takte). Ist er dann nicht schussbereit, schließt er seinen Schild (`a_titan_shellup`): darin ist er unverwundbar und wirft nach `Cluster Shot Delay` fünf Feuerstreifen im Bogen (Scheitelhöhe 150, `[zTitanCluster]`). Ihre Ziele liegen auf einem Kreis vom Radius 80 um den Spieler, Mitte 40 über den Füßen (Antwort auf Nachricht `0x402`), je 72 Grad auseinander (`zTitan.dll` `0x10005c90`). Der Kreis liegt in der Ebene der zweiten und dritten Achse des Raketen-Emitters `a_titan_rocket_emitter`: im Panzer steht er senkrecht und quer zur Blickrichtung des Titan, das erste Ziel genau über dem Spieler (an `m01_b` in der Engine nachgerechnet).
- Steht er mehr als `Fall Height` über dem Boden, fällt er (`0x10005ed0`): `a_titan_fall`, je Sekunde um `Fall Acceleration` schneller, höchstens `Max Fall Speed` je Bild. Unten spielt er `a_titan_land` und den `Land Sound` `a_sentinel_land_heavy`. Wort 11 ist 3 bei denen, die in der Luft auf ihre Zahl warten und dann abspringen, etwa `h_city_titan_02` in `m07_a` (Zahl 137).
- `zPlayer` Faust (`0x10008810`, `0x10008a70`, `0x100049a0`): Beim Druck wählt sie ihr Ziel, der Schaden kommt beim Ereignis `punch`, und nur, wenn das Ziel dann noch da und in Reichweite ist. Sonst gibt es bloß Funken.
- `zHover` (`0x100012b0`, `0x10001b70`): Bytes 0 bis 31 Weg, Wort 8 Richtung (0 vorwärts, sonst rückwärts), Wort 9 weitere Wagen auf demselben Weg. Jeder Treffer lässt ihn trudeln, mit 0,5 je Bild schneller bis 10, und alle 120 bis 300 Takte in `e_explosion_aircar_01` aufgehen; mit 30 % platzt er gleich, an einer Wand mit 10 %, spätestens nach 1200 Takten oder wenn er liegt (`e_explosion_aircar`). Nach 30 bis 600 Takten fliegt er wieder am Anfang seines Wegs los.
- Stirbt er, spielt er `a_titan_death`, schickt seine Zahl und schadet allem im `Death Radius`.
- `zWalker` läuft seinen Weg, rennt mit doppeltem Tempo, wenn der Spieler näher als 80 ist und gesehen wird, und geht an jedem Treffer zugrunde.
- `zStoneDog` ersetzt die Raketen durch seine ungelenkten (`MissileDamageDumb`, `missilespeed`, Splitter aus `[zStoneDog]`).

Vereinfacht oder angenommen:

- Schrittweite des Titan 2 und Drehung 3 Grad je Schritt: die Animation trägt keine Bewegung.
- Der Strahl des Titan trifft wie der des Panzers nur Spieler und Wände, keine anderen Figuren, und stößt nicht zurück (im Original mit Stärke 100).
- Der APC der Engine schießt nur mit Sicht und dreht sich vorher zum Spieler; das Original feuert nach dem Entdecken auch ohne Sicht, solange er in Reichweite ist, und nicht, während er vor einem zu nahen Spieler zurückweicht (`zAPC.dll` `0x10002280`). Die Streifen starten in der Engine über der Fahrzeugmitte, ohne die seitliche Streuung von bis zu 10.
- Schwebeautos: Die eines Wegs sind gleichmäßig verteilt, im Original lost jeder seinen Anfang. Beim Aufgehen fliegt das Modell `v_hovercar_*_dead` davon (`0x100016a0`, `0x10001910`, `zEffect.dll` `0x10001b20`): ein Teil mit Flächen, mit 0,98 der Fahrt, davon ein Sechstel je Takt, 0,3 je Takt schneller nach unten, 10 bis 22 Sekunden lang. Das Original blendet es danach aus, die Engine lässt es verschwinden. Wie sehr eine Wand bremst und wie das Stück an Boden und Wand stößt, ist angenommen.
- Der Titan zuckt im Fall und beim Aufsetzen nicht (angenommen). Über dem Nichts bleibt er stehen.
- Autos (`ztraffic`, 17 in `m01_b`) fahren auf ihrem Weg Runde um Runde, die eines Wegs gleichmäßig verteilt. Sie weichen nicht aus. Jeder Treffer des Spielers (Schuss oder Splitter) lässt ein Auto in `e_explosion_car` aufgehen (Ton `v_car_crash`); an seine Stelle tritt das Wrack `v_car_*_dead`, das eine seiner drei Animationen (`endover`, `nosestub`, `roll`) einmal abspielt und liegen bleibt (die Namen stehen im Modell und in `zTraffic.dll`, belegt; dass jeder Treffer genügt und die Wahl der Animation nach der Nummer des Autos, ist angenommen: `zTraffic` liest kein `Health` aus `SlaveZero.dat`, und was bei Faust, Wurf oder Tritt geschieht, ist nicht nachgebaut). Der Lader geht seinen Weg hin und zurück.

Der Autopilot (`-autopilot <Sekunden>`) spielt mit denselben Eingaben wie ein Mensch (Tasten, Maustasten, Mausbewegung). Seine Wege findet er, indem er die Schritte und Sprünge des Spielers im Level ausprobiert. Findet er keinen Gegner, den er treffen kann, läuft er in einen noch ungenutzten Auslöser. Der Test `battle_autopilot_plays_the_first_mission` spielt die ganze Mission am Stück und verlangt, dass er alle erreichbaren Gegner besiegt (jeden abgesetzten Commando eingeschlossen; Hyenas, die am Ende ihres Wegs davongeflogen sind, zählen nicht, aber mindestens eine muss abgeschossen und explodiert sein) und von dort aus `m01_b` lädt, mit Leben, Waffen und Munition. In `m01_b` besiegt er den Titan, geht durch das Tor und zerstört den letzten Generator bis zum Sieg, mit den Waffen, die er aus `m01_a` mitbringt. Danach lädt er beide Abschnitte aus einem Spielstand und vergleicht Figur, Vorrat und jeden Gegner. In den Prüf-Builds (AddressSanitizer, Debug-Heap der Leckprüfung) spielt derselbe Test nur die ersten zehn Sekunden jedes Abschnitts, speichert und lädt sie: dort braucht ein Schritt ein Vielfaches, und die ganze Mission läuft in die Zeitgrenze von 30 Minuten je Testfall. In den Schild des Titan schießt er nicht. Ohne Munition schlägt er mit der Faust, und Gebäude lässt er stehen, außer sie schließen Munition oder Leben ein, die er gerade braucht. Solche Gebäude öffnet er schon unter 60 Schuss, und die letzten Schüsse hebt er dafür auf. Piranha und Sentinel schlägt er unter 80 Schuss mit der Faust, solange noch ein Generator steht und kein Titan lebt. Trifft er ein Ziel anderthalb Sekunden lang nicht, geht er näher heran. Den Arm hebt er, sobald er ein Ziel hat, noch während er zielt. Führt von einer Stelle kein Weg weiter, springt er in eine neue Richtung und sucht von dort, erst nach 16 Sprüngen gibt er auf.

## Zweite Mission

Stand 22.12.2026. `m02_a` und `m02_b` mit dem, was die erste Mission nicht braucht.

### Belegt (aus den Skript-DLLs, den Leveldateien und den Spieldaten gelesen)

- `zSDS`: eine Luke im Boden. Wort 0 die Zahl, die sie öffnet, Wort 1 ihre Gesundheit, Wort 2 die Zahl, die sie stilllegt, Wort 3 die Gegnerart, ab Byte 16 der Name eines Gegners im Level, der die Vorlage ist: er steht versteckt da und zählt nicht. Wort 12 schickt sie, wenn sie zerstört wird. Beim Öffnen läuft `sds_open` (120 Ticks), beim Ereignis `sds_enemyspawn` (Tick 61) entsteht die Kopie am Teil `p_sds_enemyspawnNN`, am Ende wird sie losgelassen und bekommt ihre Weckzahl. Zerstört bleibt nur `p_sds_basedoor_deadNN`, dazu `e_explosion_sds` und der Rauch `e_sds_fire`. Namen und Ton stehen in `[zSDS]` der `SlaveZero.dat`.
- `zAnimPlayer` (siehe oben) als Aufzug: Wort 11 sagt, ob er im Weg steht, ab Byte 48 der Ton der Fahrt, ab Byte 80 der Ton beim Halt. `h_finallift_02` fährt 160 hoch, wartet und kommt zurück.
- `zJammer`: Wort 0 militärisch oder Industrie, Wort 2 die Art, den Pfad zu nehmen, Wort 3 ob er sich von selbst bewegt, Wort 4 ab welchem Abstand er nachsetzt, Wort 5 unter welchem er zurückweicht, Wort 6 weckt ihn, Wort 7 schickt er beim Tod, der Pfad ab Byte 32, Wort 17 die Schussweite, Wort 18 und 19 die Streuung. `path_flying` im Pfad lässt ihn abheben. Er schießt Plasma.
- `zJammer` im Kampf (`zJammer.dll` `0x10003530`, Zeiten in Ticks zu 1/120 s): Frühestens alle 180 Ticks, bei Wort 3 ungleich 0 und freier Sicht, bewegt er sich. Am Boden mit halber Chance 120 Ticks lang ein paar Schritte vor oder zurück (0,3833 je Tick, bis 20 Grad schräg), sonst ein Sprung: zu 60 % Start nach oben, sonst zur Seite. In der Luft ebenso, mit einer Chance von 1 zu 3 einmal noch höher. Die Sprungbahnen liegen im Modell (`a_jammer_live` in `Gallery.zip`, Teil `a_jammer_live_path`, je Animation eine Spur `a_jammer_path*`, seitlich 80 Einheiten, hoch 203 und noch einmal 118). Nach 600 Ticks in der Luft sinkt er, bis er steht. Ein Treffer (`0x10002f00`, höchstens alle 240 Ticks) lässt ihn zucken und dann springen. In der Luft getötet fällt er und zerplatzt beim Aufschlag (`0x10005090`), unter -5 Gesundheit zerplatzt er sofort. Das Skript fragt `Dodge Up Percentage`, die Datei schreibt `Dodge Up Percent`: es gelten die eingebauten 60 %.
- `zBlackWidow`: Wort 4 die Art, den Pfad zu nehmen (1 lose: sie verlässt ihn, sobald sie den Spieler 120 Ticks lang sieht; 2 streng: bis zum Ende; 3 reaktiv), Wort 8 weckt sie, Wort 9 schickt sie beim Tod, der Pfad ab Byte 40, Wort 6 und 7 die Abstände, Wort 30 die Schussweite, Wort 31 und 32 die Streuung, Wort 33 was sie fallen lässt. Der Turm `a_blackwidow_turret` ist ein eigenes Modell am Teil `a_blackwidow_turret_emitter`. Die Skripte fragen nach `BW Shot Delay ...`, die Datei hat diese Schlüssel nicht, also gelten die Werte aus der DLL: 2 bis 6 s zwischen den Salven, 0,25 bis 0,5 s zwischen den Schüssen.
- Wandlaufen: die Drehschlüssel des Pfads drehen die ganze Spinne (`FollowPath`, `slavezero.exe` `0x0042c060`); die Pfade in `m04_a` bis `m06_a`, `m13_c` und `m15_b` kippen sie an Wände und Decken. Auf dem Pfad wirkt keine Schwerkraft. Reaktiv (`zBlackWidow.dll` `0x10003cb0`, Pfadereignis `path_reactive`) wählt sie Stehen, Vor oder Zurück, je nachdem, was sie dem Spieler am nächsten bringt, wartet nach einem Halt 2,5 s und läuft nach langem Stehen 1,5 s in eine geloste Richtung.
- Tod der Black Widow (`0x100033b0`): sie lässt ihren Gegenstand an ihrer Stelle fallen. Steht sie dabei nicht (Rücken weiter als 60 Grad vom Senkrechten), zerplatzt sie sofort. Im Video des Originals (M04, `docs/quellen.md`) sitzen die Spinnen an den Wänden des runden Raums.
- `zAvenger` als Fund (`h_pickup_08`): die Waffe, die der Mech schon trägt.

### Vermutet oder vereinfacht

- Eine Luke hat höchstens zwei ihrer Gegner gleichzeitig draußen.
- Jammer und Black Widow: der Jammer setzt nicht nach (Wort 4 ist fast überall 5000), und ob etwas im Weg seiner Sprünge steht, prüft die Engine einfacher als das Original. Verlässt eine Spinne ihren Pfad über dem Boden, fällt sie und steht dann aufrecht (das Original dreht sie langsam auf die Fläche und spielt Fall und Landung). Ohne Boden darunter bleibt sie hängen. Die Seitensprünge der Spinne nach einem Treffer fehlen.
- Der Avenger bleibt liegen: der Mech hat nie weniger.
- Der Autopilot-Test nimmt in der zweiten Mission Gesundheit und Vorrat von Abschnitt zu Abschnitt mit; nur der erste beginnt voll. Dafür geht der Autopilot sparsam vor: Raketen nur auf zähe Gegner (ab 30 Gesundheit) oder bei mehr als 30 Stück, und was an Leben oder Munition näher als 300 Einheiten liegt und nicht verfällt, nimmt er mit.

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

## Fünfte Mission

Stand 23.12.2026. `M05_A` und `M05_B`: der Geleitzug und was die ersten vier Missionen nicht brauchen.

### Belegt (aus den Skript-DLLs, dem Programm, den Leveldateien und den Spieldaten gelesen)

- `zConvoy`: ein Boot, sechs je Abschnitt. Wort 0 Leben (40 das Transportboot, 20 die anderen), Wort 1 die Zahl zum Weiterfahren (17100), Wort 2 die Zahl beim Sinken (17199), Wort 5 die Sorte (0 Begleiter, 1 Kanonenboot, 2 Transporter), ab Wort 14 der Motorenton. Der Weg steuert es: `path_halt` hält, bis 17100 kommt (ein früheres 17100 zählt für den nächsten Halt), `path_next_<Name>` nennt den Weg danach, `trigger_<Zahl>` schickt Zahlen ans Level. Läuft die Figur ihm vor den Bug, steht der ganze Zug 600 Ticks und bis sie 100 Einheiten weg ist, dann fährt er langsam wieder an.
- Sechs versenkte Boote sind verloren (17002). Am Ende von `M05_A` zählt das Level die angekommenen und versenkten (1190) und schaltet mit 1192 den Auslöser zum Ausgang frei.
- `zWarningLights`: Wort 1 schaltet die Lampe um, `alarm_on` oder `alarm_off`.
- Gegner und Kisten geben beim Zerstören einen Gegenstand her (`DispenseItem`, `SlaveZero.exe` `0x004092e0`): 1 Iron Roar, 2 Shrieker, 3 Patronen, 4 Raketen, 5 kleine Heilung, 6 volle Heilung, 7 Plasma 200, 8 Energie, 12 PS(7), 15 Valhalla, 16 Stone Dog, 19 ein Träger. Das Wort dafür: `zDestructible` 33, `zBlackWidow` 33, `zSentinel1` 43, `zJammer` 20, `zPiranha` 49, `zWolfSpider` 20.
- `zValhalla`: Schultergeschütz (Fund in `M05_B`), Werte aus `[zValhalla]`. Das Geschoss teilt sich nach `SplitDistance` oder beim zweiten Drücken in sechs fallende Teile; die Teilung trifft im Umkreis.
- `[Main Options]` in `SlaveZero.dat` bildet Levelnamen ab: `M05_B` nennt als Nachfolger `M05_C`, das es nicht gibt, dort steht dafür `m06_A`.

### Vermutet oder vereinfacht

- Das Bremsen und Anfahren der Boote (mal 0,75 und mal 1,25) zählt die Engine je Schritt, das Original je Bild.
- Die sechs Teile der Valhalla verteilen sich gleichmäßig ringsum mit 10 bis 20 Grad Abweichung, die eigenen Zufallswerte je Teil aus dem Skript sind nicht nachgebaut.
- Die Waffen der späteren Missionen aus `DispenseItem` (9 bis 11, 13, 14, 17, 18) kommen mit ihren Missionen.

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

## Missions 13 and 14

Read from the script DLLs of the original; the engine files name the addresses.

- **zBloodKnight** (mission 14): runs up to the player, jumps at one of the three mech points the ghost spider uses and
  drains health while it hangs there. It dodges sideways when aimed at. Parachute knights wait for a number.
- **zBoss4, Maloar** (m13_c): holds 200 units distance, strafes, shoots one ball of dark matter per attack. Closer than
  180 units, or shot at once it is down to "Phase Health", it shifts to one of `h_phase1..4` and burns with the beam
  from its mouth. At half health the gun breaks and drops the Dark Matter rifle (item 18). Each number 9120 lets a
  small spider (`h_recluse_01`, settings `[zBlackWidow (Recluse)]`) out of the gun.
- **zDMATRifle** (item 18, an energy gun): while fire is held it takes ten energy every half second, at most eight
  times; on release it fires one ball whose damage and blast are ten per step taken.
- **Simplified:** Maloar's head is not turned after the player and its beam has no hit effect; a spider comes out
  straight onto the floor.
- **Open:** the autopilot gets through m14_a and m14_b; m14_c and mission 13 are not proven.

## Bump mapping

Only the player's mech has it: `a_Slave0_live_Limbs` and `a_Slave0_live_Torso` are the only textures with flag `0x20`. The switch is `[Video] Master Bumpmapping` in `szOptions.ini`, 0 as shipped; the engine reads the same key and starts with it off.

- `d3d.dll` tries four ways when it starts and keeps the first the card can do (`0x10008620`). Way 1 is environment bump mapping, the others are embossing in several passes or stages. Way 1 takes `_bump1` (colour without painted light) and `_bump2` (heights), the others `_bump3` and `_bump4`. The engine has way 1 only.
- Loading swaps the texture for the colour (`slavezero.exe 0x00438ba0`). From the heights come two slopes a texel, the difference to the next one to the right and to the next row of the file, cut to a byte (`d3d.dll 0x100057d0`).
- Drawing (`0x100044d0`, corners `0x10003100`): colour times `grad256.tex`, a round light. The place in it is the direction the corner's normal has in view space, (x + 1) / 2 and (y + 1) / 2, plus the slopes, unscaled. The light of the corners is not used: no lamps, no floor light, no flash of lightning.
- What shows through takes the ordinary way with the new colour (`0x10003a90` is asked for opaque polygons only).
- In the engine: `engine/scene/relief.*`, `Renderer::add_slopes`. Direct3D 9 uses its fixed stages for it; a card without them keeps the ordinary texture.
- **Not compared** with a picture of the running original yet. That the view's y points up in the original's matrix is an assumption; it only turns the relief upside down if wrong.

## Offen

- Innerer Aufbau der Chunks für Skriptwerte; der Octree der Regionen (206 bis 208), die Engine benutzt ein eigenes Raster.
- Ton gegen das Original: die Abweichungen aus dem Tonprotokoll (Abschnitt "Ton"), Entfernungen, Hall.

## The SovKhan and the end credits (M15)

`zBoss5.dll`, values in `[zBoss5]` of `SlaveZero.dat`. In the engine: `engine/game/zboss5.*`, `Battle::sovkhan`.

- Starts on 9200. He walks the circle of `a_boss5_path` round the middle of the arena and turns about when the player is behind him (yaw window `0x100044a0`). Stages (`0x10001c70`): 1000 damage sends 667, 2000 more sends 668, each one faster (paths and animations at 1, 1.25, 1.5). Death sends 46, the outro director.
- Attacks after a pause (`0x10003030`): near the blow on the ground, on the podium (5625 to 5627) rockets, below 3000 health the beam from his mouth, else slugs or rockets. Below 75 and below 25 health once each the dark matter storm, which sends 9106. A foot (`0x10004160`) does 100 damage, which kills.
- The file has two lines `Shot Delay Min` (1.0 and 4.0) and no `Shot Delay Max`.
- Only 9106 is ever sent by him. The other pillars (9107 to 9111) and the lines 9100, 9102, 9103 have no sender we found, so the engine leaves them.
- Credits: level `credits`, `[Main Options]` maps `M15_D` to it. Its director sends 17502, on which `wHud.dll` (`0x10002870`, parser `0x100025f0`) scrolls `credits.txt` or the language's file. The engine takes the file's `#scrollspeed` as it is (the prologue's is doubled after recordings; the credits were not compared). Afterwards it returns to the menu and writes `Campaign Finished=1` into `slavezero.ini`; how the original marks it is not known.

Engine simplifications: one upright cylinder for hits with the head on top, the blow on the ground does not throw the mech back, rockets leave the four launchers in turn (the original uses 1, 3, 3, 4).
