# Third party code

All are downloaded by CMake at build time, nothing of them is checked in.

| Library | Version | Used for | License |
|---|---|---|---|
| [anvil](https://github.com/maluramichael/anvil) | v0.59.0 | log, background mode, test frame, the launcher and its window | Apache-2.0 |
| [Archivo](https://github.com/Omnibus-Type/Archivo), part of anvil | 2.001 | the type of the launcher, embedded in it | SIL Open Font License 1.1, text in `NOTICE` |
| [stb_truetype](https://github.com/nothings/stb), part of anvil | 1.26 | drawing that type | public domain |
| [zlib](https://github.com/madler/zlib) | 1.4 | inflate and CRC of the ZIP archives | zlib license, copyright notice in `NOTICE` |

## Tools used locally

Not part of this repository and not distributed with it.

| Tool | Used for | License |
|---|---|---|
| [dgVoodoo 2](https://github.com/dege-diosg/dgVoodoo2) by Dege | DirectDraw on the CPU for `tools/oracle.py`, see `docs/oracle.md` | closed source freeware |
