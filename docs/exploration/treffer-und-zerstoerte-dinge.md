[Exploration](../exploration.md)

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
