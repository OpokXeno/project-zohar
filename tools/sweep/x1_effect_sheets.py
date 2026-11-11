#!/usr/bin/env python3
"""Contact sheets of an effect probe run (game argument effect=, see x1_boot.h): one sheet per
effect with the captures across its life, from the probe's log lines.

    x1_effect_sheets.py LOG CAPTURE_DIR EVERY OUT_DIR [--rows-json FILE]

CAPTURE_DIR holds fNNNNN.png captures of the run (--capture DIR/f%05d.png --capture-every
EVERY). Each sheet is OUT_DIR/eNNNNN.jpg with up to twelve frames from one capture before the
effect's start to one after its end, each marked with its frame offset from the start."""
import argparse
import json
import os
import re

from PIL import Image, ImageDraw

LINE = re.compile(
    r"effect (\d+) name '([^']*)' owner (-?\d+) kind (-?\d+) present (\d) setup (\d) start (\d+) end (\d+) "
    r"frames (\d+) (\w+) schedulers (-?\d+) particles (\d+) objects (-?\d+) types (\S+)")
KEYS = ("effect", "name", "owner", "kind", "present", "setup", "start", "end", "frames", "how", "schedulers",
        "particles", "objects", "types")


def parse(log):
    rows = []
    with open(log, errors="replace") as handle:
        for line in handle:
            match = LINE.search(line)
            if match:
                row = dict(zip(KEYS, match.groups()))
                for key in KEYS:
                    if key not in ("name", "how", "types"):
                        row[key] = int(row[key])
                rows.append(row)
    return rows


def sheet(frames, capdir, every, row, out, cols=4, count=12, scale=0.5):
    low, high = row["start"] - every, row["end"] + every
    span = [f for f in frames if low <= f <= high]
    if not span:
        return None
    if len(span) > count:
        span = [span[round(i * (len(span) - 1) / (count - 1))] for i in range(count)]
    images = [Image.open(os.path.join(capdir, f"f{f:05d}.png")).convert("RGB") for f in span]
    width, height = int(images[0].width * scale), int(images[0].height * scale)
    lines = (len(images) + cols - 1) // cols
    picture = Image.new("RGB", (cols * width, lines * height + 20), (40, 40, 40))
    draw = ImageDraw.Draw(picture)
    draw.text((4, 4), f"effect {row['effect']} {row['name']} owner {row['owner']} {row['how']} {row['frames']}f "
                      f"sched {row['schedulers']} part {row['particles']} obj {row['objects']} types {row['types']}",
              fill=(255, 255, 0))
    for index, (frame, image) in enumerate(zip(span, images)):
        x, y = (index % cols) * width, 20 + (index // cols) * height
        picture.paste(image.resize((width, height)), (x, y))
        draw.text((x + 3, y + 3), f"+{frame - row['start']}", fill=(255, 255, 255))
    picture.save(out, quality=80)
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("log")
    parser.add_argument("capdir")
    parser.add_argument("every", type=int)
    parser.add_argument("outdir")
    parser.add_argument("--rows-json", help="also write the parsed log lines as JSON")
    args = parser.parse_args()
    os.makedirs(args.outdir, exist_ok=True)
    rows = parse(args.log)
    frames = sorted(int(name[1:6]) for name in os.listdir(args.capdir)
                    if name.startswith("f") and name.endswith(".png"))
    for row in rows:
        sheet(frames, args.capdir, args.every, row, os.path.join(args.outdir, f"e{row['effect']:05d}.jpg"))
    if args.rows_json:
        with open(args.rows_json, "w") as handle:
            json.dump(rows, handle, indent=1)
    print(f"{len(rows)} effects")


if __name__ == "__main__":
    main()
