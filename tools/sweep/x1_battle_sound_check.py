#!/usr/bin/env python3
"""The battle sweep (x1_battle_sweep.py, same options) with the sound lines of each battle kept.

    x1_battle_sound_check.py [x1_battle_sweep.py options]

Runs the battle sweep unchanged and, before the sweep deletes the log of a run, copies the
lines of the battle's sound loading to OUT/sound/ID.txt: the container reads (NBread of
data\\yamamoto\\snd), the read sizes, the bank transfers (sndSeTrans with the results of the
two transfers) and every report of the battle sound code and of the sound driver
(dataSndSeLoadSub, dataSndSeLoad and dataSndSeRegLoad skips, sndSeTrans and SetTrans errors,
the music plays, Ssd function errors, the SPU memory check). Then OUT/sound_summary.txt counts
each kind of line over all battles and lists the battles of each error line."""
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import x1_battle_sweep  # noqa: E402
import x1_sweep  # noqa: E402

SOUND = re.compile(r"snd\\|SND |sndSe|SetTrans|dataSndSe|Ssd|SPU|sndMu|MU Play|\*\* snd:", re.IGNORECASE)
ERROR = re.compile(r"err|Ssd function error|no memory|outside the file|banks in a container|SPU", re.IGNORECASE)
NUMBERS = re.compile(r"0x[0-9a-fA-F]+|[0-9A-F]{6,}|\d+")

_tail = x1_sweep.tail
_out = {"dir": None}


def _keep_sound(path, count):
    lines = _tail(path, count)
    if count == 40 and _out["dir"]:
        battle_id = os.path.basename(os.path.dirname(path))
        try:
            with open(path, encoding="utf-8", errors="replace") as handle:
                sound = [line for line in handle.read().splitlines() if SOUND.search(line)]
        except OSError:
            sound = []
        with open(os.path.join(_out["dir"], battle_id + ".txt"), "w") as handle:
            handle.write("\n".join(sound) + "\n")
    return lines


def summarize(out):
    folder = os.path.join(out, "sound")
    kinds = collections.Counter()
    errors = collections.defaultdict(set)
    battles = 0
    for name in sorted(os.listdir(folder)):
        if not name.endswith(".txt"):
            continue
        battles += 1
        battle_id = name[:-4]
        for line in open(os.path.join(folder, name), errors="replace"):
            text = line.split("game:", 1)[-1].strip()
            shape = NUMBERS.sub("N", text)
            kinds[shape] += 1
            if ERROR.search(text):
                errors[shape].add(battle_id)
    with open(os.path.join(out, "sound_summary.txt"), "w") as handle:
        handle.write(f"sound lines of {battles} battles\n\n== line kinds ==\n")
        for shape, count in kinds.most_common():
            handle.write(f"{count:7d}  {shape}\n")
        handle.write("\n== error lines and their battles ==\n")
        for shape, ids in sorted(errors.items(), key=lambda item: -len(item[1])):
            handle.write(f"[{len(ids)}] {shape}\n      {' '.join(sorted(ids, key=x1_battle_sweep.battle_key)[:40])}\n")


def main():
    out = None
    for index, arg in enumerate(sys.argv):
        if arg == "--out" and index + 1 < len(sys.argv):
            out = sys.argv[index + 1]
        elif arg.startswith("--out="):
            out = arg[6:]
    if out is None:
        sys.exit("x1_battle_sound_check.py needs --out")
    _out["dir"] = os.path.join(out, "sound")
    os.makedirs(_out["dir"], exist_ok=True)
    x1_sweep.tail = _keep_sound
    x1_battle_sweep.x1_sweep.tail = _keep_sound
    try:
        x1_battle_sweep.main()
    finally:
        summarize(out)


if __name__ == "__main__":
    main()
