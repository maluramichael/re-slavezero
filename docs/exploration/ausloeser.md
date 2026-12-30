[Exploration](../exploration.md)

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
- The same group query serves the besiegers (`zPiranha` word 42, `zSentinel1` word 11), and a `zDestructible` answers it with word 32 (`zDestructible.dll` `0x10001730`). The only one with a group is `shootme` in `m08_a` (group 45): it has no walls, so nothing can hit it, and the two arbiters of that group shoot at it and leave the mech alone.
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
| `zShiva` (`0x100012b0`) | 0 Sorte (0 Military, sonst Sovkhan), 1 bis 4 und 8, 9 Abstände für Plasmaschuss, Strahl und Raketen, 5 bis 7 wie der Strahl nachführt, 13 ab wo er hinterherläuft, 14 bis wohin, 15 Zahl, die ihn weckt, 16 Zahl beim Tod, 27 was er hergibt, 28 und 29 Zahlen seines Balkens, 30 dessen Breite (mit Balken ist er Zwischenboss und hat `Mini Boss Health`). Angriffe reihum Raketen, Strahl, Plasmaschuss je nach Abstand, aus der Nähe ein Faustschlag; ein Treffer ab `Big Hit Damage` wirft ihn zurück |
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
| `zSiegeCannon` (`0x10001330`, messages `0x10001640`) | SGS-3A: a heavy shell (`w_siegecannon_bullet`, script `zBullet`) that leaves straight at the aim and falls on its way (`BulletGravity`), 10 slugs a shot. `FireSoundLoop` plays once a shot, nothing reads `FireSoundOutro`. A direct hit takes `BulletDamage` and `Explosion Damage` (`zBullet.dll` `0x100017a0`). The original adds the fall once a frame, so it falls twice as fast at 60 frames a second as at 30; the engine falls as at 30 |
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
- Was in einem stehenden Gebäude liegt (Beute innerhalb seines Quaders), ist erst nach dem Einsturz zu nehmen. Wie es fällt, steht unter [Einsturz und Explosionen](einsturz-und-explosionen.md#einsturz-und-explosionen).
- Die unsichtbare Sperre bleibt, bis ihre Animation `up` durchgelaufen ist, und ist dann weg; ob das Original ihre Wand schon während des Hebens freigibt, ist offen.
- Die Feuerstreifen von Hyena, FireFly und APC (`zFirestreak.dll` `0x100013b0`) nehmen ihr Tempo selbst aus `startspeed` in `[zFirestreak]`, in Einheiten je Tick (120 je Sekunde). `zFireFly` (`0x10003560`) und `zAPC` (`0x10002e60`) geben keines mit: `Shot Speed` in `[zFireFly]` wird gelesen und nie benutzt.
- Ein Treffer eines Feuerstreifens macht fest 2 Schaden (`zFirestreak.dll` `0x100014b0`). `Shot Damage` in `[zFireFly]` (0,5) und `[zAPC]` (1,0) zählt nie.
- `zAPC` schießt fünf Streifen auf einmal (`0x10002e60`) und lädt dann 120 bis 600 Takte, zufällig. Jeder Streifen zielt auf den Spieler in Höhe 40, verschoben um bis zu Wort 11 entlang x und bis zu Wort 12 entlang y der Welt. Das Skript kennt auch eine zweite Salve 30 Takte später, ihre Anzahl ist aber `ftol` einer Zufallszahl zwischen 1 und 2 (`slavezero.exe` `0x004048c0`) und damit praktisch immer 1.
