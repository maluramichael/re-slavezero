"""uv run --no-project python -I tools/test_sound_triggers.py   (no game data needed)"""

import io
import struct
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sound_triggers import dat, model_numbers, report, speaker, things  # noqa: E402


def record(kind, data):
    return struct.pack("<II", kind, len(data)) + data


def file(*records):
    body = b"".join(records)
    return b"CHCH" + struct.pack("<I", 8 + len(body)) + body


def name(value):
    return value.encode().ljust(32, b"\0")


def words(*values):
    return b"".join(value if isinstance(value, bytes) else struct.pack("<f" if isinstance(value, float) else "<i", value)
                    for value in values)


def region(*objects):
    """A .reg file of (script, object, properties)."""
    placed, values = b"", b""
    for i, (_, label, properties) in enumerate(objects):
        placed += (bytes(16) + name(label)).ljust(96, b"\0") + struct.pack("<3fI", 1, 2, 3, 0)
        placed += struct.pack("<HHIII", i, i, 0, len(values), 0) + bytes(4)
        values += properties
    return file(record(203, b"".join(name(o[0]) for o in objects)), record(204, b"".join(name(o[1]) for o in objects)),
                record(201, placed), record(212, values))


voice = words(7, 0, 3, name("vo_m2_li_01"), 1, 8, 0.5)
level = region(
    ("zJukeBox", "music", words(5, name("song"), 6, 0)),
    ("zVoiceOver", "first", voice),
    ("zVoiceOver", "second", words(8, 0, 5, name("m_noise"), 0, 0, 0.0)),
    ("zTrigger", "touch", words(0, 1, 5, 0, 0)),
    ("zTimer", "clock", words(5, 0, 0)),
    ("zDoor", "door", words(0, 9)),
    ("zAmbientAudio", "hum", words(1, 90.0, 300.0, 500.0, name("wind"))),
    ("zBoss1", "boss", b""),
)
objects = list(things(level))
assert [o.script for o in objects][:2] == ["zjukebox", "zvoiceover"] and objects[1].position == (1, 2, 3)
assert objects[1].properties == voice and objects[-1].number(0) == 0


def event(label):
    return struct.pack("<f", 1) + label.encode().ljust(64, b"\0")


model = record(100, record(102, name("clock")) + record(101, record(108, event("step") + event("trigger_7"))))
packed = io.BytesIO()
with zipfile.ZipFile(packed, "w") as z:
    z.writestr("a.con", file(model) + file(record(100, record(102, name("quiet")))))
with zipfile.ZipFile(packed) as z:
    models = model_numbers(z)
assert models == {"clock": [7]}


def entry(kind, key, value=b""):
    return struct.pack("<III", kind, len(key), len(value)) + key + value


settings = dat(bytes(28) + entry(1, b"zBoss1\0") + entry(2, b"Death Trigger\0", b"6\0"))
assert settings == {"zboss1": {"death trigger": "6"}}

lines = "\n".join(report(objects, models, settings))
assert "5  song\n        start: ztrigger touch\n        stop 6: zboss1 boss, Death Trigger" in lines
assert "7  vo_m2_li_01  speaker li, priority 3, then 8 after 0.5 s, repeats\n        start: ztimer clock (after 5)" in lines
assert "8  m_noise  priority 5\n        start: zvoiceover first" in lines
assert "always  wind  at 1 2 3, full to 300, silent from 500, only 90 degrees to its front" in lines
assert "nobody" not in lines and not list(report(objects, models, settings, silent=True))
assert "start: nobody sends it" in "\n".join(report(objects[:1], {}, {}, silent=True))

assert speaker("vo_boss2_taunt_01") == "boss2" and speaker("VO_MX_TITAN_02") == "titan"
assert speaker("vo_death_oldone_01") == "oldone" and speaker("m_m1_comm_death") == ""
print("ok")
