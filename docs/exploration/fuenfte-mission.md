[Exploration](../exploration.md)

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
