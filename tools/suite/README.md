# Reference capture suite of Episode I

The suite runs the port over fixed capture points and compares its pictures with pictures of
the original game (references) and with pictures the port drew before (the regression
baseline). Everything that holds game imagery stays outside the repository, in a suite folder
(by default `out/x1/suite/`):

    sets/<set>/set.toml          the capture set: start, alignment, points
    sets/<set>/input.zrec        the input recording of the set (others may be named per point)
    sets/<set>/frames/*.png      references from the original, 512 x 448
    sets/<set>/events.csv        optional anchors: event,frame[,port_frame]
    sets/<set>/masks/*.png       optional masks of points with a documented reason
    sets/<set>/data/             optional folder copied into the run's data folder (saves)
    baseline/<set>/<point>.png   the regression baseline
    results/<time>/              one run of the suite (results.json, results.csv, summary.txt,
                                 pictures/, failed/ with side-by-side and difference pictures)

## Tools

| Tool | What it does |
| --- | --- |
| `x1_suite.py` | Runs the sets and compares. The module text describes the `set.toml` keys |
| `x1_suite_points.py` | Writes the capture point list of the whole game as sets (no pictures) |
| `x1_suite_locate.py` | Places pictures taken without frame indices (real-time screenshots) on frames of a port run |
| `build/dev/tools/zimgcmp` | The picture metric. `--offset`, `--mask`, `--json`, `--side`, `--diff` |

Typical use:

    python3 tools/suite/x1_suite_points.py              # (re)write the point list
    python3 tools/suite/x1_suite.py                     # run every set, compare
    python3 tools/suite/x1_suite.py --sets story --points field-st0210-window
    python3 tools/suite/x1_suite.py --write-baseline    # store the port's pictures as the baseline
    python3 tools/suite/x1_suite.py --list              # the runs and their points, nothing run

Exit status 0 only when every point with a reference passes and every point with a baseline
still matches it (`--references-only`: the references alone decide). A point without a
reference is reported as "no reference", never as a pass.

## Runs

Points with the same start (recording, game arguments, program options, data folder) share one
run of the program: hidden, deterministic step mode, one process at a time, the listed frames
and the frames of each search window captured. A start whose uploads are in the machine's slow
mode (below 512 MiB/s) or that finds no graphics device is killed and started again, and so is a
run that takes three times its normal time. The runner waits while more than five game
processes run on the machine. Each run also writes the program's run report into its work
folder (`--report`, report.json: the members are listed in the module text of
`tools/sweep/x1_sweep.py`, among them `problems` and `debug_actions`); the suite decides
nothing from it.

## Alignment and metric

A point names a port frame directly (`frame`) or as logic frames after an anchor of
`events.csv` (`anchor`, `after`), where the anchor has a frame on each side. `search = N`
compares the frames N before to N after and keeps the best one (a pass first, then the fewest
differing pixels), and the result says by how much the frame moved. `offset = [dx, dy]`
compares the port's pixel (x + dx, y + dy) with the reference's (x, y): screenshots of the
emulator show the picture one line higher than the port draws it (the original shows it
through its second display circuit, placed one line above the first) and their last line is
black, so sets of such screenshots take `[0, 1]`, and the line without a partner is left out.

The metric is the validation one, computed by zimgcmp on 512 x 448 RGB: a pixel differs when a
channel differs by more than 8, and a point passes when at most 0.5% of the pixels differ, the
largest 4-connected group of differing pixels has at most 64 pixels and the mean absolute
channel difference is at most 1.0. A set may change the thresholds (`[thresholds]`). The
baseline is compared exactly.

## Categories of the point list

`x1_suite_points.py` writes these sets. Each point is a recording and a frame or start arguments
and a frame, so the port reproduces it exactly.

| Set | Category | How the points are defined |
| --- | --- | --- |
| story | title, chapter-1, field, battle, battle-effect, menu, screen-effect | Frames of the long route recording (New Game to Shion's room on the ship) |
| chapters | chapter-1, chapter-2, chapter-3 | `scene=` starts of the first event and a field of each story part and the intermissions |
| menus | menu, save-load | `scene=cf2130` and a recording per main menu page, the pause screen, `terminal=1`, the save, load, shop and settlement screens through `test=EndouTest` |
| title-save | title, save-load | A save put on the card first: the title with Continue and the load screen |
| minigames | minigame | `minigame=12`, `13`, `14` |
| battle-effects | battle-effect | `battle=THINK.SET` with the battle sweep's input policy: attacks, Tech Attacks and hits, the enemy weapon effects (each in a battle whose sweep report started it), Ether, items and A.G.W.S. through the battle menu with `kit=1`, Boost, the Event Slot |
| screen-effects | screen-effect | `scene=` starts of the scenes whose scripts use a screen effect: fades, event fades, depth of field and motion blur, colour tint, freeze-frame afterimage, scanline trail, the Gnosis filter, the movie crossfade, flashes |

## Adding references from the emulator

A reference is a 512 x 448 PNG of the original at the frame the point names, put into the
set's `frames/` folder as `NNNNNN.png` (the frame with six digits) or named by the point's
`reference` key. The set's `input.zrec` must be the input the original received, re-timed
between anchors by the converter (the original loads slower). Pictures taken in real time
without a frame index are placed with `x1_suite_locate.py` on a port run captured every few
frames, and a search window covers what is left. No code changes are needed.
