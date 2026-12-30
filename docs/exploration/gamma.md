[Exploration](../exploration.md)

## Gamma

Stand 22.12.2026.

- Belegt: `szOptions.ini` hat `[Video] Gamma=1.866667`. `hwAPI_SetGammaCorrection` in `d3d.dll` (`0x10007ab0`) setzt damit die Rampe der Anzeige (`IDirectDrawGammaControl`): je Stufe `255 * (i/255)^(1/Gamma)`, abgeschnitten, für Rot, Grün und Blau gleich, gültig von 0 bis 20. Sie wirkt auf das ganze Bild, also auch auf HUD und Menüs. Im Fenstermodus setzt die DLL stattdessen die Rampe `0x1000c408` und `hwAPI_CanSetGamma` meldet nein.
- Die Bilder des Orakels sind aus dem Back Buffer gelesen, also vor der Rampe. Vergleiche mit ihnen laufen in der Engine deshalb ohne Gamma (`Renderer::gamma` steht anfangs auf 1).
- Die Engine zeigt jedes Bild durch dieselbe Tabelle (`gamma_ramp`): der Software-Renderer rechnet sie nach, Direct3D 9 zieht das fertige Bild durch einen Pixel-Shader 2.0 (`engine/gfx/gamma_shader.h`). Gelesen aus `szOptions.ini`, dann `slavezero.ini`.
- Gemessen am Start von `m01_a` gegen ein Video des Originals (https://youtu.be/NsPf5WecQB0): mittlere Helligkeit 96 bis 99 % des Videos, ohne Gamma 32 bis 40 %.
