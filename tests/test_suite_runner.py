#!/usr/bin/env python3
"""Tests of the capture suite runner (tools/suite/x1_suite.py) with tiny pictures made here and a
stand-in program that writes them: manifest reading, search windows, run grouping, the result
kinds, the baseline and the exit status. usage: test_suite_runner.py ZIMGCMP"""
import os
import shutil
import struct
import sys
import tempfile
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tools", "suite"))
import x1_suite  # noqa: E402

W, H = 16, 8
failures = 0


def check(condition, text):
    global failures
    if not condition:
        failures += 1
        print(f"FAIL: {text}")


def png(path, rows):
    """Writes an RGB picture given as rows of (r, g, b) tuples."""
    raw = b"".join(b"\0" + bytes(c for pixel in row for c in pixel) for row in rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)

    with open(path, "wb") as handle:
        handle.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def frame_rows(frame):
    """The stand-in program's picture of a frame: every frame differs from its neighbours."""
    return [[((x * 16 + frame * 37) % 256, (y * 30 + frame * 11) % 256, frame % 256) for x in range(W)]
            for y in range(H)]


FAKE_PROGRAM = r'''#!/usr/bin/env python3
import sys, os
sys.path.insert(0, %r)
from test_suite_runner import png, frame_rows
args = sys.argv[1:]
value = lambda key: args[args.index(key) + 1]
print("[info] gpu: device, uploads at 9000 MiB/s", flush=True)
pattern = value("--capture")
frames = [int(f) for f in value("--capture-frames").split(",")]
limit = int(value("--frames"))
for f in frames:
    if f < limit:
        png(pattern.replace("%%06d", "%%06d" %% f), frame_rows(f))
with open(os.path.join(os.path.dirname(os.path.dirname(pattern)), "args.txt"), "w") as h:
    h.write(" ".join(args))
print("state-hash frames=%%d picture=0" %% limit)
'''


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as handle:
        handle.write(text)


def test_manifest(root):
    folder = os.path.join(root, "m")
    os.makedirs(os.path.join(folder, "frames"))
    png(os.path.join(folder, "frames", "000120.png"), frame_rows(120))
    write(os.path.join(folder, "events.csv"), "event,frame,port_frame\nwindow,100,90\nmenu,200,\n")
    write(os.path.join(folder, "set.toml"), """
[set]
name = "m"
[start]
input = "input.zrec"
[align]
offset = [0, 1]
search = 2
[[point]]
id = "a"
anchor = "window"
after = 20
[[point]]
id = "b"
anchor = "menu"
search = 0
offset = [0, 0]
[[point]]
id = "c"
frame = 50
game_args = ["scene=cf0210"]
""")
    s = x1_suite.load_set(folder)
    a, b, c = s["points"]
    check(a["frame"] == 110 and a["reference_frame"] == 120, "anchor + after gives the port and reference frames")
    check(a["reference"] == os.path.join(folder, "frames", "000120.png"), "default reference path")
    check(b["frame"] == 200 and b["reference"] is None, "port frame defaults to the event frame, no picture")
    check(a["offset"] == [0, 1] and b["offset"] == [0, 0], "offset from [align] and per point")
    check(a["start"]["input"] == os.path.join(folder, "input.zrec"), "input relative to the set")
    check(x1_suite.candidate_frames(a) == [108, 109, 110, 111, 112], "search window")
    check(x1_suite.candidate_frames({"frame": 1, "search": 4, "search_step": 2}) == [1, 3, 5],
          "search window stops at frame 0 and honours the step")
    runs = x1_suite.plan_runs(s["points"])
    check(len(runs) == 2, "points with another start get their own run")
    first = [r for r in runs if not r["start"]["game_args"]][0]
    check(first["captures"] == [108, 109, 110, 111, 112, 200] and first["frames"] == 202,
          "captures and length of a run")
    # Bad manifests.
    for text, what in (("[[point]]\nid = \"x\"\n", "no frame"), ("[[point]]\nid = \"x\"\nframe = 1\nbogus = 2\n", "key"),
                       ("[[point]]\nid = \"x\"\nframe = 1\n[[point]]\nid = \"x\"\nframe = 2\n", "duplicate"),
                       ("[[point]]\nid = \"x\"\nanchor = \"nothing\"\n", "anchor")):
        write(os.path.join(root, "bad", "set.toml"), text)
        try:
            x1_suite.load_set(os.path.join(root, "bad"))
            check(False, f"bad manifest accepted ({what})")
        except x1_suite.SetError:
            pass


def test_ranking():
    p = {"pass": True, "differing_share": 0.004, "mean_error": 0.9}
    f1 = {"pass": False, "differing_share": 0.01, "mean_error": 0.5}
    f2 = {"pass": False, "differing_share": 0.02, "mean_error": 0.1}
    check(x1_suite.best_candidate({10: f1, 11: p, 12: f2}) == 11, "a passing candidate wins")
    check(x1_suite.best_candidate({10: f2, 12: f1}) == 12, "then the fewest differing pixels")
    check(x1_suite.best_candidate({10: {"error": "x"}, 12: f2}) == 12, "an error ranks last")
    check(x1_suite.exit_status([{"reference_result": "no reference", "baseline_result": "no baseline"}]) == 0,
          "points without a reference do not fail the run")
    check(x1_suite.exit_status([{"reference_result": "pass"}, {"reference_result": "fail"}]) == 1,
          "a failing reference point fails the run")
    check(x1_suite.exit_status([{"reference_result": "pass", "baseline_result": "differs"}]) == 1,
          "a changed baseline fails the run")
    check(x1_suite.exit_status([{"reference_result": "pass", "baseline_result": "differs"}], True) == 0,
          "unless only references count")


def test_run(root, zimgcmp):
    suite = os.path.join(root, "suite")
    folder = os.path.join(suite, "sets", "s")
    os.makedirs(os.path.join(folder, "frames"))
    png(os.path.join(folder, "frames", "000010.png"), frame_rows(10))                 # exact
    png(os.path.join(folder, "frames", "000020.png"), frame_rows(20)[1:] + [[(0, 0, 0)] * W])  # one line up
    png(os.path.join(folder, "frames", "000030.png"), frame_rows(33))                 # 3 frames later
    png(os.path.join(folder, "frames", "000040.png"), [[(255, 255, 255)] * W] * H)     # nothing alike
    write(os.path.join(folder, "set.toml"), """
[set]
name = "s"
origin = "original"
[[point]]
id = "exact"
category = "title"
frame = 10
[[point]]
id = "shifted"
category = "field"
frame = 20
offset = [0, 1]
[[point]]
id = "late"
category = "field"
frame = 30
search = 4
[[point]]
id = "wrong"
category = "battle"
frame = 40
[[point]]
id = "unmatched"
category = "battle"
frame = 45
""")
    fake = os.path.join(root, "fake_zohar")
    write(fake, FAKE_PROGRAM % os.path.dirname(os.path.abspath(__file__)))
    os.chmod(fake, 0o755)
    if os.name == "nt":
        # Windows runs no script by its first line: a batch file starts the stand-in with this Python.
        launcher = fake + ".cmd"
        write(launcher, '@"%s" "%s" %%*\r\n' % (sys.executable, fake))
        fake = launcher
    common = ["--suite", suite, "--zohar", fake, "--zimgcmp", zimgcmp, "--pack", "none"]
    out = os.path.join(root, "r1")
    status = x1_suite.main(common + ["--out", out, "--keep-runs"])
    check(status == 1, "a failing reference point gives exit status 1")
    import json
    with open(os.path.join(out, "results.json")) as handle:
        result = {e["id"]: e for e in json.load(handle)["points"]}
    check(result["exact"]["reference_result"] == "pass" and result["exact"]["differing_share"] == 0, "exact match")
    check(result["shifted"]["reference_result"] == "pass", "a picture one line lower passes with offset 0,1")
    check(result["shifted"]["compared_pixels"] == W * (H - 1), "the line without a partner is left out")
    check(result["late"]["reference_result"] == "pass" and result["late"]["frame_shift"] == 3,
          "the search window finds the frame 3 later")
    check(result["wrong"]["reference_result"] == "fail" and os.path.exists(result["wrong"]["side"]),
          "a failing point has a side-by-side picture")
    check(result["unmatched"]["reference_result"] == "no reference", "no picture: no reference, never a pass")
    check(all(e["baseline_result"] == "no baseline" for e in result.values()), "no baseline yet")
    with open(os.path.join(out, "runs", "s.1", "args.txt")) as handle:
        args = handle.read().split()
    check("--hidden" in args and "--step" in args and "--no-input" in args, "hidden step run, pads at rest")
    check(args[args.index("--capture-frames") + 1] == "10,20,26,27,28,29,30,31,32,33,34,40,45", "capture list")
    with open(os.path.join(out, "summary.txt")) as handle:
        summary = handle.read()
    check("REFERENCE" in summary and "BASELINE" in summary and "fail  s/wrong" in summary,
          "the summary reports both kinds and the failing point")
    # The baseline: written, then matched, then a changed picture is caught.
    x1_suite.main(common + ["--out", os.path.join(root, "r2"), "--write-baseline"])
    check(os.path.exists(os.path.join(suite, "baseline", "s", "unmatched.png")), "baseline written")
    status = x1_suite.main(common + ["--out", os.path.join(root, "r3"), "--points", "exact,unmatched"])
    with open(os.path.join(root, "r3", "results.json")) as handle:
        result = {e["id"]: e for e in json.load(handle)["points"]}
    check(status == 0 and result["unmatched"]["baseline_result"] == "same", "the baseline matches")
    png(os.path.join(suite, "baseline", "s", "unmatched.png"), frame_rows(46))
    status = x1_suite.main(common + ["--out", os.path.join(root, "r4"), "--points", "unmatched"])
    check(status == 1, "a changed picture fails against the baseline")
    status = x1_suite.main(common + ["--out", os.path.join(root, "r5"), "--points", "unmatched", "--references-only"])
    check(status == 0, "--references-only ignores the baseline")


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    zimgcmp = os.path.abspath(sys.argv[1])
    # The stand-in program is no game process: other programs on the machine must not hold it up.
    x1_suite.MACHINE_LIMIT = 1 << 30
    root = tempfile.mkdtemp(prefix="suite-test-")
    try:
        test_manifest(root)
        test_ranking()
        test_run(root, zimgcmp)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    print(f"{failures} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
