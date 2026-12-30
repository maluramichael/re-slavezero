[Exploration](../exploration.md)

## Bump mapping

Only the player's mech has it: `a_Slave0_live_Limbs` and `a_Slave0_live_Torso` are the only textures with flag `0x20`. The switch is `[Video] Master Bumpmapping` in `szOptions.ini`, 0 as shipped; the engine reads the same key and starts with it off.

- `d3d.dll` tries four ways when it starts and keeps the first the card can do (`0x10008620`). Way 1 is environment bump mapping, the others are embossing in several passes or stages. Way 1 takes `_bump1` (colour without painted light) and `_bump2` (heights), the others `_bump3` and `_bump4`. The engine has way 1 only.
- Loading swaps the texture for the colour (`slavezero.exe 0x00438ba0`). From the heights come two slopes a texel, the difference to the next one to the right and to the next row of the file, cut to a byte (`d3d.dll 0x100057d0`).
- Drawing (`0x100044d0`, corners `0x10003100`): colour times `grad256.tex`, a round light. The place in it is the direction the corner's normal has in view space, (x + 1) / 2 and (y + 1) / 2, plus the slopes, unscaled. The light of the corners is not used: no lamps, no floor light, no flash of lightning.
- What shows through takes the ordinary way with the new colour (`0x10003a90` is asked for opaque polygons only).
- In the engine: `engine/scene/relief.*`, `Renderer::add_slopes`. Direct3D 9 uses its fixed stages for it; a card without them keeps the ordinary texture.
- **Not compared** with a picture of the running original yet. That the view's y points up in the original's matrix is an assumption; it only turns the relief upside down if wrong.
