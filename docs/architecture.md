# Architecture

An own engine for Slave Zero in C++17. It reads the data files of the player's own copy and contains no code from
the original programs: no hooks, no original DLLs. So far it is a skeleton: it reads the archives and draws a test
picture with two renderers.

## Layers

Dependencies point downwards only.

```
app            command line, wiring, main loop
  gfx          renderer behind one interface
  platform     window, background mode
  assets       readers for the original file formats
    anvil      shared code of the re-* games (log, background mode, test frame), zlib for inflate
```

`engine/game/` comes later: one module per original script DLL, with the same name (docs/plan.md).

## Modules

| Folder | Responsibility |
|---|---|
| `engine/assets` | ZIP archives (stored and deflated, CRC checked), the `CHCH` chunk container. Only place that knows where bytes come from |
| `engine/gfx` | `Renderer`: Direct3D 9 (`d3d9.dll` loaded at run time) and a software rasterizer shown with GDI |
| `engine/platform` | Win32 window, background mode (`SLAVEZERO_BACKGROUND`) |
| `app` | `slavezero.exe`: `-renderer d3d9\|gdi\|auto`, `-background`, `-shot <file.bmp>` |
| `tests` | `slavezero_test.exe`, one program; cases with game data are skipped without it |

## The renderer contract

`sz::Triangle` crosses the boundary: screen coordinates and one colour. Both renderers produce the same pixels:
pixel centres at +0.5, top-left rule, coordinates rounded to 1/16. `gfx_d3d9_matches_soft` compares them; anything
added to the interface (textures, depth, blending) keeps that test.

## Rules

- `windows.h` is included by `platform`, the renderer backends, `app` and `tests` only.
- Runs on Windows XP: `v141_xp`, 32 bit, static runtime, no import that XP lacks.
- Tests and screenshots are invisible: the window sits off all screens and never takes the focus.

## Where things are

| I want to | Look at |
|---|---|
| add a command line switch | `app/main.cpp`, `parse` |
| read another file format | `engine/assets/` |
| add a test | `tests/test_<module>.cpp`, `RE_TEST(name)` or `RE_TEST_DATA(name)` |
| build and test | `tools/build.py`; format, lint, AddressSanitizer: `tools/check.ps1` |
