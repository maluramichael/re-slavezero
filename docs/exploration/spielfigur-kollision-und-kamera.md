[Exploration](../exploration.md)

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
