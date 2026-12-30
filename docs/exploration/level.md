[Exploration](../exploration.md)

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
