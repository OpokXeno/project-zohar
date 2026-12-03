#!/usr/bin/env python3
"""Makes the "OPTIONS" entry of Episode II's title screen (games/x2/src/ov02/title_options_label.inc).

  x2_title_label_gen.py [--font FILE] [--out FILE] [--text TEXT] [--png FILE]

The entries "NEW GAME", "CONTINUE" and the others are rows of the picture yajima\\titleobj.xtx: 120
by 18 texels each, black capitals on a white bar. The title draws the selected entry at that size
and the others at 80 by 12. The disc has no entry for the options the port adds, so this tool
draws one in the same way: Nimbus Sans (URW's metric copy of Helvetica) at 16 pixels, the
baseline under row 15, centred on column 60, in the sixteen grey levels of the disc's entries.
Drawn so, "CONTINUE" matches the disc's row to within the antialiasing of a few edges.

The bar of every entry has one shape: its alpha is the product of a profile across and a profile
down, which the table gives as they are in the disc's rows (on a scale of 255). The table holds
one grey level per texel, row by row, then the two profiles. --png writes the entry as a picture
to compare. Needs Pillow.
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
DEFAULT_FONT = "/usr/share/fonts/urw-base35/NimbusSans-Regular.otf"
DEFAULT_OUT = "games/x2/src/ov02/title_options_label.inc"

# The alpha of the disc's bars across a row and down a column (the bar is their product / 255).
ACROSS_HALF = [0, 0, 1, 2, 5, 11, 20, 32, 46, 60, 75, 90, 105, 120, 135, 150, 165, 180, 195, 209, 223, 234, 244, 249, 253, 254]
ACROSS = ACROSS_HALF + [255] * (WIDTH - 2 * len(ACROSS_HALF) + 1) + ACROSS_HALF[:0:-1]
DOWN = [26, 56, 99, 156, 199, 229, 246, 253, 255, 255, 255, 253, 246, 229, 199, 156, 99, 56]


def coverage(font, text, x):
    picture = Image.new("L", (WIDTH, HEIGHT), 0)
    ImageDraw.Draw(picture).text((x, BASELINE), text, font=font, fill=255, anchor="ls")
    return picture


def label(font_path, text):
    font = ImageFont.truetype(font_path, SIZE)
    left, _, right, _ = coverage(font, text, 0).getbbox()
    ink = coverage(font, text, round(CENTRE - (left + right) / 2.0)).load()
    return [[255 - 17 * round(ink[x, y] * 15 / 255.0) for x in range(WIDTH)] for y in range(HEIGHT)]


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--font", default=DEFAULT_FONT)
    parser.add_argument("--out", default=DEFAULT_OUT)
    parser.add_argument("--text", default=TEXT)
    parser.add_argument("--png")
    args = parser.parse_args()
    assert len(ACROSS) == WIDTH
    rows = label(args.font, args.text)
    if args.png:
        picture = Image.new("RGBA", (WIDTH, HEIGHT))
        for y in range(HEIGHT):
            for x in range(WIDTH):
                grey = rows[y][x]
                picture.putpixel((x, y), (grey, grey, grey, round(ACROSS[x] * DOWN[y] / 255.0)))
        picture.save(args.png)
        return 0
    with open(args.out, "w", encoding="ascii") as out:
        out.write("/* The title's \"OPTIONS\" entry: %d by %d grey levels, row by row, then the alpha of the bar\n" % (WIDTH, HEIGHT))
        out.write(" * across and down. Written by tools/port/x2_title_label_gen.py, which says how it is drawn. */\n")
        out.write("static const unsigned char titleOptionsGrey[%d * %d] = {\n" % (HEIGHT, WIDTH))
        for row in rows:
            out.write("    " + ", ".join("%3d" % v for v in row) + ",\n")
        out.write("};\n")
        out.write("static const unsigned char titleOptionsAcross[%d] = {\n    " % WIDTH)
        out.write(", ".join("%d" % v for v in ACROSS) + "};\n")
        out.write("static const unsigned char titleOptionsDown[%d] = {\n    " % HEIGHT)
        out.write(", ".join("%d" % v for v in DOWN) + "};\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
