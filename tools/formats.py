"""Container checks for the Slave Zero data files, read straight from the game's ZIP archives.

uv run --no-project python -I tools/formats.py <installed game folder, or COMMON on the CD>

.con, .reg and .bp files are one or more chunks "CHCH" u32 size u32 type, size counting the whole chunk.
.tex files are u32 width, height, frames, flags, then the pixels of every frame (flags: 0x8 mip levels,
0x200 32 bit, 0x800 8 bit, else 16 bit).
"""

import collections
import struct
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))  # -I leaves the script folder out
import guard  # noqa: E402

CHUNKED = (".con", ".reg", ".bp")


def chunks(data):
    """(type, offset, size) of every top level chunk; ValueError if they do not cover the file."""
    out, at = [], 0
    while at < len(data):
        if data[at:at + 4] != b"CHCH" or at + 12 > len(data):
            raise ValueError(f"no chunk at {at}")
        size, kind = struct.unpack_from("<II", data, at + 4)
        if size < 12 or at + size > len(data):
            raise ValueError(f"bad chunk size {size} at {at}")
        out.append((kind, at, size))
        at += size
    return out


def texture(data):
    """(width, height, frames, flags) of a .tex file whose size matches its header exactly."""
    if len(data) < 16:
        raise ValueError("short texture")
    width, height, frames, flags = struct.unpack_from("<IIII", data)
    pixels, w, h = width * height, width, height
    while flags & 0x8 and w > 1 and h > 1:  # mip levels end when the shorter side reaches 1
        w, h = w // 2, h // 2
        pixels += w * h
    depth = 4 if flags & 0x200 else 1 if flags & 0x800 else 2
    if not pixels or not frames or len(data) != 16 + pixels * frames * depth:
        raise ValueError("texture header does not fit the file")
    return width, height, frames, flags


def check(folder):
    seen, types, bad = collections.Counter(), collections.Counter(), []
    for archive in sorted(Path(folder).glob("*/*.zip")):
        with zipfile.ZipFile(archive) as z:
            for name in z.namelist():
                suffix = Path(name).suffix.lower()
                if suffix not in CHUNKED + (".tex",):
                    continue
                try:
                    data = z.read(name)
                    if suffix == ".tex":
                        texture(data)
                    else:
                        types.update((suffix, kind) for kind, _, _ in chunks(data))
                    seen[suffix] += 1
                except ValueError as error:
                    bad.append(f"{archive.name}/{name}: {error}")
    return seen, types, bad


if __name__ == "__main__":
    guard.limit()
    seen, types, bad = check(sys.argv[1])
    print("files ok:", dict(seen))
    print("chunk types:", {f"{s} {k}": n for (s, k), n in sorted(types.items())})
    print("\n".join(bad[:20]), f"{len(bad)} files do not fit", sep="\n")
    raise SystemExit(1 if bad or not seen else 0)
