#!/usr/bin/env python3
"""Makes the "OPTIONS" entry of Episode III's title screen (games/x3/src/ov01/title_options_label.inc).

  x3_title_label_gen.py [--font FILE] [--out FILE] [--text TEXT] [--png FILE]

The entries "NEW GAME", "CONTINUE" and "DATA" are rows of the picture mnu\\xx\\titleobj.xtx: 120 by 18
texels each, dark capitals of one colour whose alpha is the coverage of the letters. The title draws
the selected entry at that size over a bar and the others at 80 by 12. The disc has no entry for the
options the port adds, so this tool draws one in the same way: Nimbus Sans (URW's metric copy of
Helvetica) at 16 pixels, the baseline under row 15, centred on column 60. Drawn so, "CONTINUE" is as
wide and as tall as the disc's row.

The table holds the alpha of each texel, row by row, on a scale of 255. --png writes the entry as a
picture to compare. Needs Pillow.
"""

import argparse
import sys

from PIL import Image, ImageDraw, ImageFont

WIDTH = 120
HEIGHT = 18
SIZE = 16
BASELINE = 16
CENTRE = 60.0
TEXT = "OPTIONS"
# The colour of the disc's letters.
INK = 42
DEFAULT_FONT = "/usr/share/fonts/urw-base35/NimbusSans-Regular.otf"
DEFAULT_OUT = "games/x3/src/ov01/title_options_label.inc"


def coverage(font, text, x):
    picture = Image.new("L", (WIDTH, HEIGHT), 0)
    ImageDraw.Draw(picture).text((x, BASELINE), text, font=font, fill=255, anchor="ls")
    return picture


def label(font_path, text):
    font = ImageFont.truetype(font_path, SIZE)
    left, _, right, _ = coverage(font, text, 0).getbbox()
    ink = coverage(font, text, round(CENTRE - (left + right) / 2.0)).load()
    return [[ink[x, y] for x in range(WIDTH)] for y in range(HEIGHT)]


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--font", default=DEFAULT_FONT)
    parser.add_argument("--out", default=DEFAULT_OUT)
    parser.add_argument("--text", default=TEXT)
    parser.add_argument("--png")
    args = parser.parse_args()
    rows = label(args.font, args.text)
    if args.png:
        picture = Image.new("RGBA", (WIDTH, HEIGHT))
        for y in range(HEIGHT):
            for x in range(WIDTH):
                picture.putpixel((x, y), (INK, INK, INK, rows[y][x]))
        picture.save(args.png)
        return 0
    with open(args.out, "w", encoding="ascii") as out:
        out.write("/* The title's \"OPTIONS\" entry: the alpha of %d by %d texels, row by row, and the colour of the\n" % (WIDTH, HEIGHT))
        out.write(" * letters. Written by tools/port/x3_title_label_gen.py, which says how it is drawn. */\n")
        out.write("#define TITLE_OPTIONS_INK %d\n" % INK)
        out.write("static const unsigned char titleOptionsAlpha[%d * %d] = {\n" % (HEIGHT, WIDTH))
        for row in rows:
            out.write("    " + ", ".join("%3d" % v for v in row) + ",\n")
        out.write("};\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
