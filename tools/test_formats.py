"""uv run --no-project python -I tools/test_formats.py   (no game data needed)"""

import struct
import sys
import tempfile
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from formats import check, chunks, texture  # noqa: E402


def chunk(kind, payload=b""):
    return b"CHCH" + struct.pack("<II", 12 + len(payload), kind) + payload


def fails(function, data):
    try:
        function(data)
    except ValueError:
        return True
    return False


two = chunk(100, b"abcd") + chunk(201)
assert chunks(two) == [(100, 0, 16), (201, 16, 12)]
assert fails(chunks, two + b"x") and fails(chunks, two[:-1]) and fails(chunks, b"CHCH" + bytes(8))
tex = struct.pack("<IIII", 2, 2, 1, 128) + bytes(8)
assert texture(tex) == (2, 2, 1, 128)
assert fails(texture, tex[:16]) and fails(texture, tex + b"x") and fails(texture, b"")
# 8x2 with mip levels: 8x2 and 4x1, two frames of 32 bit
assert texture(struct.pack("<IIII", 8, 2, 2, 0x208) + bytes((16 + 4) * 2 * 4))[2] == 2

with tempfile.TemporaryDirectory() as folder:
    (Path(folder) / "Data").mkdir()
    with zipfile.ZipFile(Path(folder) / "Data/a.zip", "w") as z:
        z.writestr("good.reg", two)
        z.writestr("bad.con", b"nope")
        z.writestr("t.tex", tex)
    seen, types, bad = check(folder)
    assert seen == {".reg": 1, ".tex": 1} and len(bad) == 1 and types[(".reg", 201)] == 1
print("ok")
