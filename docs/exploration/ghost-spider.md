[Exploration](../exploration.md)

### Ghost Spider

Belegt aus `zghostspider.dll` (`0x100021a0`, `0x10002aa0`, `0x10001f10`), `zwolfspider.dll` (`0x10002ac0`, `0x100044a0`, `0x10002370`) und `zplayer.dll` (`0x100028f0`, `0x1000d750`); Zeiten in Ticks zu 1/120 s.

- **Entladen:** Während `a_wolfspider_unload` (197 Ticks) sitzt die neue Spider auf dem Teil `a_wolfspider_ghost_path`, den `a_wolfspider_ghostpath` (71 Ticks) nach vorn fährt. Am Ende oder beim Tod der Wolfsspinne wird sie losgelassen.
- **Tod der Wolfsspinne:** War die Gesundheit danach über `Explode Hierarchy` (-5), entstehen fünf Spider 20 bis 80 Einheiten um sie herum und laufen 60 bis 180 Ticks mit `Scatter Speed` auseinander.
- **Warten und Laufen:** Sie läuft los, sobald sie den Mech sieht.
- **Sprung:** bei höchstens 200 Einheiten Abstand (den Wert gibt die Wolfsspinne mit) oder nach 1200 Ticks, frühestens nach `Attack Delay`. Die Bahn ist die Spur `ghostspider_jump_path` des eigenen Modells (109 Ticks, etwa 290 weit, 39 hoch).
- **Anklammern:** Wer den Mech berührt, belegt einen der drei Punkte `a_slave0_live_point_blood1` bis `3` (Animation `ghostspider_grab1` bis `3`) und explodiert nach `Attach Time` (5 s). Sind alle belegt, explodiert die Spider sofort.

Abweichungen der Engine: Sie läuft gerade auf den Spieler zu, das Original folgt seiner Duftspur. Vermutet: Getragene und angeklammerte Spider sind nicht zu treffen (das Original setzt Objektflag `0x4000000` beziehungsweise ein Animationsflag).
