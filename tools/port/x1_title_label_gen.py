#!/usr/bin/env python3
"""Makes the "Options" label of Episode I's title screen (games/x1/src/ov02/title_options_label.inc).

  x1_title_label_gen.py [--font FILE] [--out FILE]

The labels "New Game" and "Continue" are rows of the picture data\\yajima\\title_obj.xtx: 120 by
18 texels each, grey type on white, which the title stretches to 180 by 18 pixels for the
selected entry and to 140 by 12 for the others. The disc has no label for the options entry the
port adds, so this tool draws one in the same way: Nimbus Sans Bold (URW's metric copy of
Helvetica Bold, in the urw-base35 fonts) at 13 pixels with the font's own hinting, the baseline
on row 14, centred on column 60, in the grey of the disc's labels (62) with a light copy one row
lower. Drawn so, "Continue" matches the disc's row to within the antialiasing of a few edges.

The table holds one grey level per texel, row by row. The game takes it as an opaque picture
(title.c). Needs Pillow.
"""

import argparse
import sys

from PIL import Image, ImageDraw, ImageFont

WIDTH = 120
HEIGHT = 18
SIZE = 13
BASELINE = 14
CENTRE = 60.0
INK = 62
SHADOW = 0.15
TEXT = "Options"
DEFAULT_FONT = "/usr/share/fonts/urw-base35/NimbusSans-Bold.otf"
DEFAULT_OUT = "games/x1/src/ov02/title_options_label.inc"


def coverage(font, x):
    picture = Image.new("L", (WIDTH, HEIGHT), 0)
    ImageDraw.Draw(picture).text((x, BASELINE), TEXT, font=font, fill=255, anchor="ls")
    return picture


def label(font_path):
    font = ImageFont.truetype(font_path, SIZE)
    first = coverage(font, 0)
    left, _, right, _ = first.getbbox()
    ink = coverage(font, round(CENTRE - (left + right) / 2.0)).load()
    rows = []
    for y in range(HEIGHT):
        row = []
        for x in range(WIDTH):
            a = ink[x, y] / 255.0
            above = ink[x, y - 1] / 255.0 if y > 0 else 0.0
            grey = 255 - a * (255 - INK)
            grey = min(grey, 255 - above * SHADOW * (255 - INK))
            row.append(int(round(grey)))
        rows.append(row)
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--font", default=DEFAULT_FONT)
    parser.add_argument("--out", default=DEFAULT_OUT)
    args = parser.parse_args()
    rows = label(args.font)
    with open(args.out, "w", encoding="ascii") as out:
        out.write("/* The title's \"Options\" label: %d by %d grey levels, row by row. Written by\n" % (WIDTH, HEIGHT))
        out.write(" * tools/port/x1_title_label_gen.py, which says how it is drawn. */\n")
        for row in rows:
            out.write("    " + ", ".join("%3d" % v for v in row) + ",\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
