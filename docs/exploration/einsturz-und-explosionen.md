[Exploration](../exploration.md)

## Einsturz und Explosionen

Stand 20.12.2026, umgesetzt in `engine/game/zexplosion`, `engine/game/battle` und `engine/scene`.

### Belegt (aus `zBuilding.dll`, `zHyena.dll`, `zExplosion.dll`, `zSpecialEffect.dll` und den Leveldateien gelesen)

- Ein `zBuilding` nennt in seinen Werten den Ton (Wörter 3 bis 10), die Vorlage seiner Explosion (Wörter 11 bis 18, etwa `e_explosion_zbuilding`), ihren Radius (Wort 19) und ihren Schaden (Wort 20).
- Radius und Schaden gehen unverändert an `zExplosion` (`zBuilding.dll` 0x10001370 und 0x10001b40), der Ort ist der des Gebäudes. Wen sie trifft, steht unter [Treffer und zerstörte Dinge](treffer-und-zerstoerte-dinge.md#treffer-und-zerstörte-dinge): dieselbe Regel wie bei den Generatoren, nur das Gebäude selbst ist ausgenommen. Auch andere Gebäude nehmen den Schaden an (0x10001640). Üblich sind Radius 60 und Schaden 1 bei 5 bis 20 Leben, deshalb reißt kaum ein Haus das nächste mit. Test: `battle_falling_building_hurts_what_stands_around_it`.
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
