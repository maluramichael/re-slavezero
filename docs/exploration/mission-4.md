[Exploration](../exploration.md)

## Mission 4

Belegt aus den Skript-DLLs, wenn nichts anderes dabeisteht.

**Verteidigung der Basis (`m04_b`).** `zHealthMeter` zählt die Lebensenergie einer Gruppe: Wort 0 die Gruppe, 1 bis 8 die Beschriftung (`i_hud_rebelbase`), 9 und 10 die Zahlen, die den Balken zeigen und verstecken, 11 die Art (2: Gebäude), 12 die Breite des Balkens. Ein `zBuilding` nennt seine Gruppe in Wort 22; die fünf Gebäude der Basis haben zusammen 840, fällt eines, schickt es 9000, die dritte 9000 (5500) ist die Niederlage. Die Angreifer nennen die Gruppe, auf die sie losgehen: `zSentinel1` in Wort 11, `zPiranha` in Wort 42 (`zSentinel1.dll` `0x10002700`); sie nehmen das nächste stehende Gebäude, erst ohne eines den Spieler. Die Engine lässt Schüsse der Gegner nur diesen Gebäuden schaden.

**Runde Türen (`zDoor`).** Wort 0: ein Treffer öffnet sie. Ohne Wort 2 schließen sie Wort 3 Sekunden nach dem letzten Treffer wieder. Die Engine schließt sie nicht, solange die Figur im Rahmen steht; das Original kann sie dort einklemmen.

**Wolfsspinne (`zWolfSpider`, `m04_a`).** Keine eigene Waffe. Wort 4 und 5 die Abstände, 6 die weckende Zahl (25), 7 die beim Tod, 16 wie nah der Spieler sein muss, damit sie eine `zGhostSpider` loslässt (höchstens `Max Ghosts Spiders` zugleich, alle `Shot Delay` Sekunden), 19 wie viele beim Tod herauskommen (nicht, wenn der Schuss sie unter -5 bringt), 20 was sie fallen lässt (6: `p_health_full`). Die Ghost Spider sitzt bis zum Ende von `a_wolfspider_unload` auf ihr, springt und klammert sich fünf Sekunden an die Figur, bevor sie explodiert (`Battle::litter`, `Battle::carry`, Test `battle_a_ghost_spider_rides_jumps_and_clings`).

**PS(7) (`zPlasmaBurstCannon`).** Ersetzt den Plasma 200, bringt keine Munition mit. Je Schuss sieben Kugeln und sieben Energie, ohne sieben kein Schuss: eine geradeaus, sechs im Kegel von 3,5 Grad, je Schuss um bis zu 30 Grad verdreht. Werte in `[zPlasmaBurst]`, Flug wie beim Plasma 200.

**Raketen im Vorspann (`zRocket`).** Ein Objekt ohne Werte steht still und gehört der Kameraszene: die Ereignisse seines Darstellers `smoke_begin` und `smoke_end` schalten Rauch und Fluggeräusch, `collision` setzt `e_explosion_core` mit `[zRocket] ExplosionSound`, ohne Schaden.

**Wand im Sprung.** Die Figur landet nicht auf einem Boden ohne Kopffreiheit: In `m04_a` gibt es eine 56 hohe Nische (Figur 70), in die ein Sprung sonst führt und aus der nichts mehr herausführt: die Engine lässt die Figur nicht im Sprung auf einen Boden mit weniger als 60 Kopffreiheit (bei 70 bliebe `m03_b` stecken). Wie das Original dort prüft, ist offen.
