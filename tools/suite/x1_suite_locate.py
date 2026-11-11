#!/usr/bin/env python3
"""Finds the port frames that best match reference pictures taken without exact frame indices
(screenshots of the original taken in real time). Used to build a capture set from such pictures:
the frames it finds become the points' frames, and the suite's search window covers what is left.

    x1_suite_locate.py --captures DIR --refs a.png,b.png [--range A-B] [--offset 0,1] [--top 3]

DIR holds captures of one port run named f<frame>.png (any number of digits), for example from
`zohar ... --capture DIR/f%06d.png --capture-every 5`. Each reference is compared with every
capture in the range on pictures reduced to a quarter (mean absolute difference after the
alignment offset) and the best frames are printed, one line per reference:

    reference  best_frame  mean_error  [next best frames]

Needs Python's imaging library (PIL) and numpy.
"""
import argparse
import os
import re
import sys


def load(path, offset, size):
    from PIL import Image
    import numpy
    with Image.open(path) as image:
        picture = numpy.asarray(image.convert("RGB"), dtype=numpy.int16)
    dx, dy = offset
    # The port's (x + dx, y + dy) against the reference's (x, y): drop what has no partner.
    picture = picture[max(dy, 0):picture.shape[0] + min(dy, 0), max(dx, 0):picture.shape[1] + min(dx, 0)]
    return picture[::size, ::size]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--captures", required=True)
    parser.add_argument("--refs", required=True, help="comma separated reference pictures")
    parser.add_argument("--range", default="", help="first-last frame to consider")
    parser.add_argument("--offset", default="0,1", help="dx,dy of the port picture against the reference")
    parser.add_argument("--top", type=int, default=3)
    parser.add_argument("--reduce", type=int, default=4)
    args = parser.parse_args(argv)
    import numpy
    dx, dy = (int(v) for v in args.offset.split(","))
    first, last = (int(v) for v in args.range.split("-")) if args.range else (0, 1 << 30)
    captures = sorted((int(m.group(1)), os.path.join(args.captures, name)) for name in os.listdir(args.captures)
                      for m in [re.match(r"f(\d+)\.png$", name)] if m and first <= int(m.group(1)) <= last)
    if not captures:
        print("no captures in the range", file=sys.stderr)
        return 2
    port = [(frame, load(path, (dx, dy), args.reduce)) for frame, path in captures]
    for ref in args.refs.split(","):
        # The reference loses the rows and columns the offset uncovers on the port side.
        reference = load(ref, (-dx if dx < 0 else 0, -dy if dy < 0 else 0), 1)
        h, w = port[0][1].shape[0] * args.reduce, port[0][1].shape[1] * args.reduce
        reference = reference[:h:args.reduce, :w:args.reduce]
        scores = sorted((float(numpy.abs(p[:reference.shape[0], :reference.shape[1]] - reference).mean()), frame)
                        for frame, p in port)
        best = scores[: args.top]
        print(f"{os.path.basename(ref)} {best[0][1]} {best[0][0]:.2f} "
              + " ".join(f"{f}:{e:.2f}" for e, f in best[1:]), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
