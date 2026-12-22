"""Which sound a level plays when, read from the game data: music, speech, placed and ambient sounds, reverb, rain.

uv run --no-project python -I tools/sound_triggers.py [--game <folder>] [--silent] [level ...]

Without a level: all of them. For every number that starts or stops a sound the list names the objects of the level
that send it. --silent lists only the sounds whose start number no object of the level sends: the original never
plays them. What the words mean stands in docs/exploration.md, "Ton".
"""

import argparse
import os
import re
import struct
import sys
import zipfile
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))  # -I leaves the script folder out
import guard  # noqa: E402
import setup  # noqa: E402
from formats import chunks  # noqa: E402

OBJECT, NAME = 132, 32
ANIMATED = (100, 101)  # records that hold a model
# Script -> words whose number it sends (when it is triggered, destroyed or killed).
SENDS = {
    "zarbiter": (9,), "zblackwidow": (9,), "zbloodknight": (6,), "zbuilding": (1,), "zconvoy": (2,), "zcounter": (2,),
    "zdestructible": (2,), "zdropship": (1,), "zembryo": (11,), "zfirefly": (5,), "zjammer": (7,), "zlevel": (0,),
    "zmanta": (34,), "zpiranha": (15,), "zraider": (2,), "zsds": (12,), "zsentinel1": (24,), "zshiva": (16,),
    "zboss3": (26,), "zslave1": (11,), "ztitan": (10,), "ztrain": (11,), "ztrigger": (2,), "zturret": (19,), "zumberknight": (19,),
    "zvoiceover": (12,), "zwolfspider": (7,),
}
# Bosses take their numbers from SlaveZero.dat: script -> keys whose number it sends.
BOSS_SENDS = {
    "zboss1": ("Death Trigger", "Enraged Trigger"),
    "zboss2": ("Death Trigger Sent", "Phase One Shot Start Trigger", "Phase One Shot End Trigger",
               "Phase Two Shot Start Trigger", "Phase Two Shot End Trigger", "Phase Three Shot Start Trigger",
               "Phase Three Shot End Trigger"),
    "zboss3": ("Death Trigger Sent", "Merged Trigger Sent", "Unmerged Trigger Sent",
               *(f"Dark Matter Storm {i} Trigger Sent" for i in range(1, 5))),
    "zboss4": ("Death Trigger",),
    "zboss5": ("Death Trigger", "Weapon Destroyed Trigger Sent", "Phase One End Trigger Sent",
               "Phase Two End Trigger Sent", "FM7 Trigger Sent"),
}
BOSS_DEFAULTS = {("zboss2", "Death Trigger Sent"): 42}  # not in the file, the number is in the script
# Scripts that send the number of an animation event `trigger_<n>`; a path sends it through whoever follows it.
ANIMATION_SENDS = {"zanimplayer", "zdoor", "zfma", "zpath", "ztimer"}
# Script -> word with the number that sets it off, shown behind a sender.
STARTED_BY = {"ztimer": 0, "zcounter": 0, "zanimplayer": 0, "zdoor": 1, "zbuilding": 2, "zdestructible": 3,
              "ztrigger": 3, "zfma": 11}
PLAYER = {17001: "the player's death by a fall", 17004: "the player's death"}
WEATHER = {0: "on", 1: "off"}


def text(data):
    return data.split(b"\0")[0].decode("latin-1")


def records(data, at, end):
    while at + 8 <= end:
        kind, size = struct.unpack_from("<II", data, at)
        if at + 8 + size > end:
            raise ValueError(f"record {kind} at {at} reaches past the end")
        yield kind, at + 8, size
        at += 8 + size


class Thing:
    """One object of a level with a script."""

    def __init__(self, script, name, model, position, properties):
        self.script, self.name, self.model = script, name, model
        self.position, self.properties = position, properties

    def _read(self, kind, word):
        at = word * 4
        return struct.unpack_from(kind, self.properties, at)[0] if at + 4 <= len(self.properties) else 0

    def number(self, word):
        return self._read("<i", word)

    def real(self, word):
        return self._read("<f", word)

    def string(self, at):
        return text(self.properties[at:at + NAME])


def things(region):
    """The objects with a script of a .reg file."""
    table = {kind: (at, size) for kind, at, size in records(region, 8, len(region))}

    def names(kind):
        at, size = table.get(kind, (0, 0))
        return [text(region[i:i + NAME]) for i in range(at, at + size, NAME)]

    scripts, objects = names(203), names(204)
    first, size = table.get(201, (0, 0))
    values, values_size = table.get(212, (0, 0))
    places = [first + i for i in range(0, size - size % OBJECT, OBJECT)]
    starts = sorted({struct.unpack_from("<I", region, at + 120)[0] for at in places} | {values_size})
    for at in places:
        script, name = struct.unpack_from("<HH", region, at + 112)
        if script >= len(scripts):
            continue
        start = struct.unpack_from("<I", region, at + 120)[0]
        end = next((s for s in starts if s > start), start)
        yield Thing(scripts[script].lower(), objects[name] if name < len(objects) else "",
                    text(region[at + 16:at + 16 + NAME]), struct.unpack_from("<3f", region, at + 96),
                    region[values + start:values + end])


def model_events(data, at, end):
    """(name, numbers its animations send) of a model with everything below it."""
    name, numbers = "", []
    for kind, start, size in records(data, at, end):
        if kind in ANIMATED:
            numbers += model_events(data, start, start + size)[1]
        elif kind == 102:
            name = text(data[start:start + min(size, NAME)])
        elif kind == 108:
            for i in range(start, start + size - 67, 68):
                found = re.match(r"trigger_(\d+)", text(data[i + 4:i + 68]), re.I)
                if found:
                    numbers.append(int(found[1]))
    return name, numbers


def model_numbers(archive):
    """Model name -> numbers that its animations send."""
    out = {}
    for entry in archive.namelist():
        if entry.lower().endswith(".con"):
            data = archive.read(entry)
            for _, at, size in chunks(data):
                for kind, start, length in records(data, at + 8, at + size):
                    if kind in ANIMATED:
                        name, numbers = model_events(data, start, start + length)
                        if numbers:
                            out.setdefault(name.lower(), []).extend(numbers)
    return out


def dat(data):
    """A .dat file (SlaveZero.dat, audio.dat) as {section: {key: value}}, all names in lower case."""
    out, section, at = {}, {}, 28
    while at + 12 <= len(data):
        kind, key_size, value_size = struct.unpack_from("<III", data, at)
        key, at = text(data[at + 12:at + 12 + key_size]).lower(), at + 12 + key_size
        if kind == 1:
            section = out.setdefault(key, {})
        elif kind == 2:
            section[key] = text(data[at:at + value_size])
            at += value_size
        else:
            raise ValueError(f"unknown entry {kind} at {at}")
    return out


def describe(thing):
    out = f"{thing.script} {thing.name}"
    if thing.script == "zfma" and thing.number(12) == 1:
        return out + " (starts with the level)"
    start = thing.number(STARTED_BY[thing.script]) if thing.script in STARTED_BY else 0
    return out + (f" (after {start})" if start > 0 else "")


def senders(objects, models, settings):
    """Number -> who sends it, in the order of the level."""
    out = defaultdict(list)

    def add(number, who):
        if number > 0 and who not in out[number]:
            out[number].append(who)

    for number, who in PLAYER.items():
        add(number, who)
    for thing in objects:
        who = describe(thing)
        for word in SENDS.get(thing.script, ()):
            add(thing.number(word), who)
        for key in BOSS_SENDS.get(thing.script, ()):
            value = settings.get(thing.script, {}).get(key.lower(), BOSS_DEFAULTS.get((thing.script, key), 0))
            add(int(value), f"{who}, {key}")
        for number in models.get(thing.model.lower(), ()) if thing.script in ANIMATION_SENDS else ():
            add(number, who + ", animation")
    return out


def speaker(line):
    """Who says a line, as far as its file name tells: vo_m2_li_03a -> li; "" for a sound that is no speech."""
    words = line.lower().split("_")
    if words[0] != "vo":
        return ""
    names = [w for w in words[1:] if not re.fullmatch(r"m(x|\d+)\w*|\d+\w?|fma\w*|chat|taunt\w*|death|warn", w)]
    return names[0] if names else "?"


def sounds(objects):
    """(kind, start number or None when it needs none, stop number, text) of everything that sounds in a level."""
    for thing in objects:
        number, real = thing.number, thing.real
        if thing.script == "zjukebox":
            yield "music", number(0), number(9), thing.string(4)
        elif thing.script == "zvoiceover":
            line = thing.string(12)
            what = f"{line}  " + (f"speaker {speaker(line)}, " if speaker(line) else "") + f"priority {number(2)}"
            if number(12) > 0:
                what += f", then {number(12)} after {real(13):g} s"
            yield "voice", number(0), 0, what + (", repeats" if number(11) else "")
        elif thing.script == "z3daudio":
            what = f"{thing.string(8)}  at {thing.string(40) or '?'}, " + ("loop" if number(19) else "once")
            yield "placed", number(0), number(1), what + (", repeats" if number(20) else "")
        elif thing.script == "zambientaudio":
            x, y, z = thing.position
            what = f"{thing.string(16)}  at {x:.0f} {y:.0f} {z:.0f}, full to {real(2):g}, silent from {real(3):g}"
            yield "ambient", None, 0, what + (f", only {real(1):g} degrees to its front" if number(0) else "")
        elif thing.script == "zreverb":
            yield "reverb", number(4), 0, thing.name
        elif thing.script == "zweather":
            rain, thunder = WEATHER.get(number(1), "as before"), WEATHER.get(number(13), "as before")
            what = f"rain {rain}, thunder {thunder}"
            yield "weather", number(0), 0, what + (f" every {real(16):g} to {real(17):g} s" if number(13) == 0 else "")


def report(objects, models, settings, silent=False):
    """The lines of one level."""
    who = senders(objects, models, settings)
    kinds = defaultdict(list)
    for kind, start, stop, what in sounds(objects):
        if silent and (start is None or who.get(start)):
            continue
        lines = [f"    {'always' if start is None else start}  {what}"]
        if start is not None:
            lines.append(f"        start: {'; '.join(who.get(start) or ['nobody sends it'])}")
        if stop > 0:
            lines.append(f"        stop {stop}: {'; '.join(who.get(stop) or ['nobody sends it'])}")
        if lines not in [known for _, known in kinds[kind]]:
            kinds[kind].append((start or 0, lines))
    for kind in ("music", "voice", "placed", "ambient", "reverb", "weather"):
        if kinds[kind]:
            yield f"  {kind}"
            for _, lines in sorted(kinds[kind], key=lambda entry: entry[0]):
                yield from lines


def default_game():
    """As tools/build-mac.sh: SLAVEZERO_GAME_DIR, .local/game of the main work tree, ~/Games/slavezero."""
    if os.environ.get("SLAVEZERO_GAME_DIR"):
        return Path(os.environ["SLAVEZERO_GAME_DIR"])
    local = setup.game_dir()
    return local if local.is_dir() else Path.home() / "Games" / "slavezero"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", type=Path)
    parser.add_argument("--silent", action="store_true")
    parser.add_argument("level", nargs="*")
    args = parser.parse_args()
    if sys.platform == "win32":
        guard.limit()
    game = args.game or default_game()
    archives = {path.stem.lower(): path for path in sorted((game / "Missions").glob("*.zip"), key=lambda p: p.name.lower())}
    if not archives:
        raise SystemExit(f"no missions in {game}")
    unknown = [name for name in args.level if name.lower() not in archives]
    if unknown:
        raise SystemExit(f"no such level: {', '.join(unknown)}")
    with zipfile.ZipFile(game / "Data" / "dat.zip") as data:
        settings = dat(data.read(next(n for n in data.namelist() if n.lower() == "slavezero.dat")))
    for level in [name.lower() for name in args.level] or archives:
        with zipfile.ZipFile(archives[level]) as archive:
            objects = [thing for name in archive.namelist() if name.lower().endswith(".reg")
                       for thing in things(archive.read(name))]
            print(level)
            for line in report(objects, model_numbers(archive), settings, args.silent):
                print(line)


if __name__ == "__main__":
    main()
