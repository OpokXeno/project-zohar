#!/usr/bin/env python3
"""Reference capture suite of Episode I: runs the port over capture sets and compares its
pictures with reference pictures of the original and with the port's own regression baseline.

A capture set is a folder outside the repository (it holds game imagery):

    <set>/set.toml        what the set is, how the port starts, the capture points
    <set>/input.zrec      the input per logic frame (or another recording named in set.toml)
    <set>/frames/NNNNNN.png  reference pictures of the original at the listed frame indices
    <set>/events.csv      optional: named events with their frame indices (anchors)
    <set>/masks/*.png     optional: masks for points with a documented reason

set.toml (every key but the point ids and frames is optional):

    [set]
    name = "zone1"                 # default: the folder name
    description = "..."
    origin = "original"            # where frames/ came from: "original" or "none"
    disc = "..."                   # disc identification of the reference
    emulator = "..."               # emulator version and settings of the reference

    [start]
    state = "new game"             # informational: "new game", "save", "scene"
    input = "input.zrec"           # recording, relative to the set folder or absolute.
                                   # Without one the pads are at rest (--no-input)
    game_args = ["scene=cf0210"]   # --game-arg values
    program_args = ["--set", "x=y"]  # further program options
    data = "data"                  # a folder copied into the empty data folder of the run
                                   # (memory card files of a save start)
    frames = 21000                 # run length; default: the last capture frame + 2

    [align]
    offset = [0, 1]                # zimgcmp --offset: the port picture's (x+dx, y+dy) against
                                   # the reference's (x, y)
    search = 0                     # frames before and after the listed index to search
    search_step = 1
    mask = "masks/all.png"

    [thresholds]                   # the validation page's picture metric (defaults)
    channel = 8
    share = 0.5                    # percent
    cluster = 64
    mean = 1.0

    [[point]]
    id = "field-st0210-window"     # unique in the set
    category = "field"
    frame = 8000                   # port frame index, or anchor + offset:
    # anchor = "window_open"       # an event of events.csv (columns event,frame[,port_frame])
    # after = 30                   # logic frames after the anchor
    reference = "frames/008000.png"  # default: frames/<reference frame, 6 digits>.png if present
    search = 10                    # overrides [align]
    offset = [0, 1]
    mask = "masks/x.png"
    reason = "..."                 # the documented reason for a mask
    note = "..."
    # Any [start] key may be given per point (game_args, input, frames, data, program_args):
    # points with the same start share one run.

The runner starts the program once per distinct start, hidden, in the deterministic step mode,
one process at a time, captures the listed frames (and the frames of each search window),
compares each point with build/dev/tools/zimgcmp, and writes:

    <out>/results.json   every point with its result (machine readable)
    <out>/results.csv    one row per point
    <out>/summary.txt    the readable summary: reference results, baseline results, run times
    <out>/pictures/<set>/<point>.png        the port's picture of each point
    <out>/failed/<set>/<point>.side.png     reference | port | difference, for each failed point
    <out>/failed/<set>/<point>.diff.png

Two kinds of comparison, reported separately:
  reference  a picture of the original (frames/ of the set): the validation page's thresholds.
             A point without one is "no reference", never a pass.
  baseline   the port's own picture stored earlier (<suite>/baseline/<set>/<point>.png): only
             says the port still draws what it drew. Compared exactly by default.

Exit status: 0 when every point with a reference passes and every point with a baseline still
matches it (--references-only ignores the baseline), 1 otherwise, 2 for bad input.

Usage:
    x1_suite.py [--suite DIR] [--sets a,b] [--points id,id] [--out DIR] [--write-baseline]
                [--references-only] [--keep-runs] [--list] [--vertex-stage STAGE]

Every run names video.vertex_stage on its command line: precise unless --vertex-stage says
otherwise. The baseline holds pictures of the precise stage, and the fast stage must match it.
"""
import argparse
import csv
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import time
import tomllib

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DEFAULT_SUITE = os.path.join(ROOT, "out", "x1", "suite")
UPLOAD_RATE = re.compile(r"uploads at (\d+) MiB/s")
SLOW_UPLOAD_LIMIT = 512  # MiB/s: below this the program crawls for its whole life
START_TRIES = 10
MACHINE_LIMIT = 5  # wait while more game processes than this run on the machine
FRAMES_PER_SECOND = 150  # a conservative step-run speed, for the time limit
CRAWL_FACTOR = 3  # a run slower than this many times its normal time is a crawl: restart it
POINT_KEYS = {"id", "category", "frame", "anchor", "after", "reference", "search", "search_step", "offset",
              "mask", "reason", "note", "baseline"}
START_KEYS = {"state", "input", "game_args", "program_args", "data", "frames"}
EXACT = {"channel": 0, "share": 0.0, "cluster": 0, "mean": 0.0}
DEFAULT_THRESHOLDS = {"channel": 8, "share": 0.5, "cluster": 64, "mean": 1.0}


class SetError(Exception):
    pass


# ---------------------------------------------------------------------------------------------
# Manifest


def read_events(path):
    """events.csv: event,frame[,port_frame]. The port frame defaults to the reference frame."""
    events = {}
    if not os.path.exists(path):
        return events
    with open(path, newline="", encoding="utf-8") as handle:
        for row in csv.DictReader(handle):
            name = (row.get("event") or "").strip()
            if not name:
                continue
            frame = int(row["frame"])
            port = row.get("port_frame")
            events[name] = (frame, int(port) if port not in (None, "") else frame)
    return events


def resolve(folder, path):
    if path is None:
        return None
    return path if os.path.isabs(path) else os.path.normpath(os.path.join(folder, path))


def load_set(folder):
    """Reads a capture set and returns it with every point resolved (frames, files, alignment)."""
    manifest = os.path.join(folder, "set.toml")
    try:
        with open(manifest, "rb") as handle:
            data = tomllib.load(handle)
    except (OSError, tomllib.TOMLDecodeError) as error:
        raise SetError(f"{manifest}: {error}")
    info = data.get("set", {})
    start = data.get("start", {})
    align = data.get("align", {})
    thresholds = dict(DEFAULT_THRESHOLDS)
    thresholds.update(data.get("thresholds", {}))
    events = read_events(os.path.join(folder, "events.csv"))
    name = info.get("name", os.path.basename(os.path.normpath(folder)))
    unknown = set(start) - START_KEYS
    if unknown:
        raise SetError(f"{name}: unknown [start] keys {sorted(unknown)}")
    points, seen = [], set()
    for raw in data.get("point", []):
        unknown = set(raw) - POINT_KEYS - START_KEYS
        if unknown:
            raise SetError(f"{name}: point {raw.get('id')}: unknown keys {sorted(unknown)}")
        pid = raw.get("id")
        if not pid or pid in seen:
            raise SetError(f"{name}: a point without an id or with an id used twice: {pid!r}")
        seen.add(pid)
        if "frame" in raw:
            port_frame = reference_frame = int(raw["frame"])
        elif "anchor" in raw:
            if raw["anchor"] not in events:
                raise SetError(f"{name}: point {pid}: anchor {raw['anchor']!r} is not in events.csv")
            after = int(raw.get("after", 0))
            reference_frame = events[raw["anchor"]][0] + after
            port_frame = events[raw["anchor"]][1] + after
        else:
            raise SetError(f"{name}: point {pid} has neither frame nor anchor")
        reference = resolve(folder, raw.get("reference"))
        if reference is None:
            candidate = os.path.join(folder, "frames", f"{reference_frame:06d}.png")
            reference = candidate if os.path.exists(candidate) else None
        point_start = {k: raw.get(k, start.get(k)) for k in START_KEYS}
        point = {
            "set": name,
            "id": pid,
            "category": raw.get("category", ""),
            "frame": port_frame,
            "reference_frame": reference_frame,
            "reference": reference,
            "search": int(raw.get("search", align.get("search", 0))),
            "search_step": max(1, int(raw.get("search_step", align.get("search_step", 1)))),
            "offset": list(raw.get("offset", align.get("offset", [0, 0]))),
            "mask": resolve(folder, raw.get("mask", align.get("mask"))),
            "reason": raw.get("reason", ""),
            "note": raw.get("note", ""),
            "start": {
                "input": resolve(folder, point_start["input"]),
                "game_args": list(point_start["game_args"] or []),
                "program_args": list(point_start["program_args"] or []),
                "data": resolve(folder, point_start["data"]),
                "frames": point_start["frames"],
            },
        }
        if point["frame"] < 0:
            raise SetError(f"{name}: point {pid}: negative frame")
        points.append(point)
    return {"name": name, "folder": folder, "info": info, "thresholds": thresholds, "points": points}


def candidate_frames(point):
    """The frames compared for a point: the listed one and its search window."""
    step, reach = point["search_step"], point["search"]
    frames = {point["frame"]}
    k = step
    while k <= reach:
        frames.add(point["frame"] + k)
        if point["frame"] - k >= 0:
            frames.add(point["frame"] - k)
        k += step
    return sorted(frames)


def start_key(point):
    s = point["start"]
    return (s["input"] or "", tuple(s["game_args"]), tuple(s["program_args"]), s["data"] or "")


def plan_runs(points):
    """Groups points that share a start into one program run each."""
    runs = {}
    for point in points:
        key = start_key(point)
        run = runs.setdefault(key, {"start": dict(point["start"]), "points": [], "captures": set()})
        run["points"].append(point)
        run["captures"].update(candidate_frames(point))
        if point["start"]["frames"]:
            run["start"]["frames"] = max(run["start"]["frames"] or 0, int(point["start"]["frames"]))
    plans = []
    for run in runs.values():
        last = max(run["captures"])
        run["frames"] = max(int(run["start"]["frames"] or 0), last + 2)
        run["captures"] = sorted(run["captures"])
        plans.append(run)
    return plans


# ---------------------------------------------------------------------------------------------
# Running the program


def game_processes():
    try:
        out = subprocess.run(["pgrep", "-x", "zohar"], capture_output=True, text=True).stdout
    except OSError:
        return 0
    return len(out.split())


# One run's program, and anything it starts, is its own group: a process group on Windows, a session elsewhere.
GROUP_OPTIONS = ({"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if os.name == "nt" else {"start_new_session": True})


def kill_group(process):
    if os.name == "nt":
        subprocess.run(["taskkill", "/T", "/F", "/PID", str(process.pid)], capture_output=True)
        try:
            process.wait(timeout=2)
        except subprocess.TimeoutExpired:
            process.kill()
        return
    for sig in (signal.SIGTERM, signal.SIGKILL):
        try:
            os.killpg(process.pid, sig)
        except (ProcessLookupError, PermissionError):
            return
        try:
            process.wait(timeout=2)
            return
        except subprocess.TimeoutExpired:
            continue


def program_command(args, run, work, pattern):
    command = [args.zohar, "--game", "x1", "--pack", args.pack, "--data-dir", os.path.join(work, "data"),
               "--hidden", "--step", "--frames", str(run["frames"]), "--capture", pattern,
               "--capture-frames", ",".join(str(f) for f in run["captures"]), "--state-hash",
               "--report", os.path.join(work, "report.json")]
    if run["start"]["input"]:
        command += ["--replay", run["start"]["input"]]
    else:
        command += ["--no-input"]
    for value in run["start"]["game_args"]:
        command += ["--game-arg", value]
    # The vertex stage is named on every run, so that the baseline's pictures stay those of the
    # processor's stage (precise) whatever the program's default is.
    command += ["--set", "video.vertex_stage=" + args.vertex_stage]
    command += run["start"]["program_args"]
    return command


def run_program(args, run, work, log=print):
    """Runs the program once for a start, with the machine's rules: one process at a time, a
    start in the slow upload mode or without a graphics device is killed and started again, and
    a run that takes more than three times its normal time is a crawl and is started again."""
    normal = 10 + run["frames"] / FRAMES_PER_SECOND
    limit = normal * CRAWL_FACTOR
    result = {"status": "not run", "tries": 0, "seconds": 0.0, "state_hash": "", "log": ""}
    for attempt in range(START_TRIES):
        while game_processes() > MACHINE_LIMIT:
            time.sleep(5)
        if os.path.exists(work):
            shutil.rmtree(work)
        os.makedirs(os.path.join(work, "captures"))
        if run["start"]["data"]:
            shutil.copytree(run["start"]["data"], os.path.join(work, "data"))
        else:
            os.makedirs(os.path.join(work, "data"))
        pattern = os.path.join(work, "captures", "f%06d.png")
        log_path = os.path.join(work, "log.txt")
        env = dict(os.environ, SDL_AUDIODRIVER="dummy")
        began = time.time()
        with open(log_path, "w") as out:
            process = subprocess.Popen(program_command(args, run, work, pattern), stdout=out,
                                       stderr=subprocess.STDOUT, env=env, **GROUP_OPTIONS)
        result["tries"] = attempt + 1
        verdict = None
        while True:
            try:
                code = process.wait(timeout=0.5)
                verdict = "exited"
                break
            except subprocess.TimeoutExpired:
                pass
            text = read_text(log_path)
            rate = UPLOAD_RATE.search(text)
            if "no graphics device" in text or (rate and int(rate.group(1)) < SLOW_UPLOAD_LIMIT):
                verdict = "slow start"
                break
            if time.time() - began > limit:
                verdict = "crawl"
                break
        if verdict != "exited":
            kill_group(process)
            log(f"    {verdict} (try {attempt + 1}), starting again")
            time.sleep(10)
            continue
        text = read_text(log_path)
        if "no graphics device" in text:
            log(f"    no graphics device (try {attempt + 1}), starting again")
            time.sleep(10)
            continue
        result["seconds"] = round(time.time() - began, 1)
        match = re.search(r"state-hash .*", text)
        result["state_hash"] = match.group(0) if match else ""
        result["status"] = "ok" if code == 0 else f"exit {code}"
        result["log"] = log_path
        return result
    result["status"] = "no fast start"
    return result


def read_text(path):
    try:
        with open(path, encoding="utf-8", errors="replace") as handle:
            return handle.read()
    except OSError:
        return ""


# ---------------------------------------------------------------------------------------------
# Comparing


def zimgcmp(tool, picture, reference, offset=(0, 0), mask=None, thresholds=None, side=None, diff=None):
    """One comparison through zimgcmp. Returns its JSON result, or None when it cannot compare."""
    t = thresholds or DEFAULT_THRESHOLDS
    command = [tool, picture, reference, "--json", "--offset", f"{offset[0]},{offset[1]}",
               "--channel", str(t["channel"]), "--share", str(t["share"]), "--cluster", str(t["cluster"]),
               "--mean", str(t["mean"])]
    if mask:
        command += ["--mask", mask]
    if side:
        command += ["--side", side]
    if diff:
        command += ["--diff", diff]
    out = subprocess.run(command, capture_output=True, text=True)
    if out.returncode not in (0, 1):
        return {"error": out.stderr.strip() or f"zimgcmp exited with status {out.returncode}"}
    try:
        return json.loads(out.stdout)
    except json.JSONDecodeError:
        return {"error": out.stderr.strip() or "zimgcmp produced invalid JSON"}


def rank(result):
    """Order of candidates in a search window: a pass first, then the fewest differing pixels."""
    if result is None or "error" in result:
        return (2, 1.0, 1e9)
    return (0 if result["pass"] else 1, result["differing_share"], result["mean_error"])


def best_candidate(results):
    """results: {frame: zimgcmp result}. Returns the frame of the best one."""
    return min(results, key=lambda frame: (rank(results[frame]), frame))


def compare_point(args, point, thresholds, pictures, out_dir):
    """Compares a point's captures with its reference (searching the window) and with its
    baseline (the listed frame only). pictures: {frame: path}."""
    entry = {"set": point["set"], "id": point["id"], "category": point["category"], "frame": point["frame"],
             "reference": point["reference"] or "", "reason": point["reason"], "note": point["note"]}
    captured = pictures.get(point["frame"])
    entry["captured"] = bool(captured)
    # The reference: the validation page's thresholds over the search window.
    if not point["reference"]:
        entry["reference_result"] = "no reference"
    elif not os.path.exists(point["reference"]):
        entry["reference_result"] = "error"
        entry["reference_error"] = "reference picture missing"
    else:
        candidates = {}
        for frame in candidate_frames(point):
            if frame in pictures:
                candidates[frame] = zimgcmp(args.zimgcmp, pictures[frame], point["reference"], point["offset"],
                                            point["mask"], thresholds)
        if not candidates:
            entry["reference_result"] = "error"
            entry["reference_error"] = "no capture"
        else:
            frame = best_candidate(candidates)
            best = candidates[frame]
            if "error" in best:
                entry["reference_result"] = "error"
                entry["reference_error"] = best["error"]
            else:
                entry["reference_result"] = "pass" if best["pass"] else "fail"
                entry["matched_frame"] = frame
                entry["frame_shift"] = frame - point["frame"]
                for key in ("differing_share", "largest_cluster", "mean_error", "differing_pixels",
                            "compared_pixels"):
                    entry[key] = best[key]
                if not best["pass"]:
                    folder = os.path.join(out_dir, "failed", point["set"])
                    os.makedirs(folder, exist_ok=True)
                    side = os.path.join(folder, point["id"] + ".side.png")
                    diff = os.path.join(folder, point["id"] + ".diff.png")
                    zimgcmp(args.zimgcmp, pictures[frame], point["reference"], point["offset"], point["mask"],
                            thresholds, side=side, diff=diff)
                    entry["side"] = side
    # The baseline: the port's own earlier picture of the listed frame, compared exactly.
    base = baseline_path(args.suite, point)
    if not os.path.exists(base):
        entry["baseline_result"] = "no baseline"
    elif not captured:
        entry["baseline_result"] = "error"
    else:
        result = zimgcmp(args.zimgcmp, captured, base, (0, 0), None, args.baseline_thresholds)
        if "error" in result:
            entry["baseline_result"] = "error"
        else:
            entry["baseline_result"] = "same" if result["pass"] else "differs"
            entry["baseline_differing_pixels"] = result["differing_pixels"]
            if not result["pass"]:
                folder = os.path.join(out_dir, "failed", point["set"])
                os.makedirs(folder, exist_ok=True)
                zimgcmp(args.zimgcmp, captured, base, (0, 0), None, args.baseline_thresholds,
                        side=os.path.join(folder, point["id"] + ".baseline.side.png"))
    return entry


def baseline_path(suite, point):
    return os.path.join(suite, "baseline", point["set"], point["id"] + ".png")


def exit_status(entries, references_only=False):
    """0 only when every point with a reference passes and (unless references_only) every point
    with a baseline still matches it. A point without a reference never counts as a pass, but it
    does not fail the run either: it is reported as "no reference"."""
    for entry in entries:
        if entry.get("reference_result") in ("fail", "error"):
            return 1
        if not references_only and entry.get("baseline_result") in ("differs", "error"):
            return 1
    return 0


# ---------------------------------------------------------------------------------------------
# Reports

CSV_FIELDS = ["set", "id", "category", "frame", "reference_result", "matched_frame", "frame_shift",
              "differing_share", "largest_cluster", "mean_error", "baseline_result", "baseline_differing_pixels",
              "captured", "reference", "reason", "note", "side"]


def summarize(entries, runs, seconds):
    lines = []
    ref = [e for e in entries if e.get("reference_result") != "no reference"]
    counts = lambda key, items: {v: sum(1 for e in items if e.get(key) == v) for v in sorted({e.get(key) for e in items})}
    lines.append(f"points: {len(entries)}  with a reference: {len(ref)}  "
                 f"without: {len(entries) - len(ref)}  runs: {len(runs)}  time: {seconds:.0f} s")
    lines.append("")
    lines.append("REFERENCE (pictures of the original, validation thresholds: share <= 0.5%, "
                 "cluster <= 64, mean <= 1.0)")
    lines.append(f"  {counts('reference_result', ref)}")
    for e in ref:
        if e["reference_result"] in ("pass", "fail"):
            lines.append(f"  {e['reference_result']:5} {e['set']}/{e['id']}  frame {e['matched_frame']} "
                         f"(shift {e['frame_shift']:+d})  share {e['differing_share'] * 100:.3f}%  "
                         f"cluster {e['largest_cluster']}  mean {e['mean_error']:.3f}")
        else:
            lines.append(f"  error {e['set']}/{e['id']}  {e.get('reference_error', '')}")
    lines.append("")
    lines.append("BASELINE (the port's own earlier pictures: only says the port still draws what it drew)")
    lines.append(f"  {counts('baseline_result', entries)}")
    for e in entries:
        if e.get("baseline_result") in ("differs", "error"):
            lines.append(f"  {e['baseline_result']:7} {e['set']}/{e['id']}  frame {e['frame']}  "
                         f"pixels {e.get('baseline_differing_pixels', '')}")
    lines.append("")
    lines.append("CATEGORIES (points / with a reference / with a baseline)")
    categories = sorted({e["category"] for e in entries})
    for c in categories:
        items = [e for e in entries if e["category"] == c]
        lines.append(f"  {c or '-':20} {len(items):4} {sum(1 for e in items if e['reference']):4} "
                     f"{sum(1 for e in items if e.get('baseline_result') != 'no baseline'):4}")
    lines.append("")
    lines.append("RUNS")
    for r in runs:
        lines.append(f"  {r['status']:8} {r['seconds']:7.1f} s  tries {r['tries']}  frames {r['frames']}  "
                     f"points {r['points']}  {r['start']}")
    return "\n".join(lines) + "\n"


def write_reports(out_dir, entries, runs, seconds):
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, "results.json"), "w") as handle:
        json.dump({"points": entries, "runs": runs, "seconds": round(seconds, 1)}, handle, indent=1)
    with open(os.path.join(out_dir, "results.csv"), "w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=CSV_FIELDS, extrasaction="ignore")
        writer.writeheader()
        for e in entries:
            writer.writerow(e)
    text = summarize(entries, runs, seconds)
    with open(os.path.join(out_dir, "summary.txt"), "w") as handle:
        handle.write(text)
    return text


# ---------------------------------------------------------------------------------------------
# Main


def find_sets(suite, names):
    folder = os.path.join(suite, "sets")
    if not os.path.isdir(folder):
        raise SetError(f"no sets folder: {folder}")
    found = sorted(d for d in os.listdir(folder) if os.path.exists(os.path.join(folder, d, "set.toml")))
    if names:
        missing = [n for n in names if n not in found]
        if missing:
            raise SetError(f"unknown sets: {missing}")
        found = [n for n in found if n in names]
    return [os.path.join(folder, d) for d in found]


def describe_start(start):
    parts = []
    if start["input"]:
        parts.append(os.path.basename(start["input"]))
    parts += start["game_args"] + start["program_args"]
    return " ".join(parts) or "new game, no input"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--suite", default=DEFAULT_SUITE, help="suite folder (sets/, baseline/, results/)")
    parser.add_argument("--sets", default="", help="comma separated set names (default: all)")
    parser.add_argument("--points", default="", help="comma separated point ids (default: all)")
    parser.add_argument("--categories", default="", help="comma separated categories (default: all)")
    parser.add_argument("--out", default="", help="result folder (default: <suite>/results/<time>)")
    parser.add_argument("--zohar", default=os.path.join(ROOT, "build", "dev", "app", "zohar"))
    parser.add_argument("--zimgcmp", default=os.path.join(ROOT, "build", "dev", "tools", "zimgcmp"))
    parser.add_argument("--pack", default=os.path.join(ROOT, "out", "x1", "main.zpk"))
    parser.add_argument("--write-baseline", action="store_true",
                        help="store the port's pictures as the regression baseline (replaces existing ones)")
    parser.add_argument("--references-only", action="store_true", help="the baseline does not decide the exit status")
    parser.add_argument("--keep-runs", action="store_true", help="keep the run folders with every capture")
    parser.add_argument("--list", action="store_true", help="list the points and their runs, run nothing")
    parser.add_argument("--vertex-stage", default="precise", choices=["precise", "fast", "very_fast", "compare"],
                        help="video.vertex_stage of every run (default precise: the stage of the baseline)")
    args = parser.parse_args(argv)
    args.baseline_thresholds = EXACT
    try:
        sets = [load_set(folder) for folder in find_sets(args.suite, [s for s in args.sets.split(",") if s])]
    except SetError as error:
        print(f"x1_suite: {error}", file=sys.stderr)
        return 2
    wanted = {p for p in args.points.split(",") if p}
    categories = {c for c in args.categories.split(",") if c}
    began = time.time()
    out_dir = args.out or os.path.join(args.suite, "results", time.strftime("%Y%m%d-%H%M%S"))
    entries, runs = [], []
    for capture_set in sets:
        points = [p for p in capture_set["points"]
                  if (not wanted or p["id"] in wanted) and (not categories or p["category"] in categories)]
        if not points:
            continue
        for index, run in enumerate(plan_runs(points)):
            label = f"{capture_set['name']} run {index + 1}: {describe_start(run['start'])}"
            if args.list:
                print(f"{label}: {run['frames']} frames, points {[p['id'] for p in run['points']]}")
                continue
            print(f"{label}: {run['frames']} frames, {len(run['points'])} points", flush=True)
            work = os.path.join(out_dir, "runs", f"{capture_set['name']}.{index + 1}")
            result = run_program(args, run, work)
            pictures = {}
            folder = os.path.join(work, "captures")
            for name in os.listdir(folder) if os.path.isdir(folder) else []:
                match = re.match(r"f(\d+)\.png$", name)
                if match:
                    pictures[int(match.group(1))] = os.path.join(folder, name)
            keep = os.path.join(out_dir, "pictures", capture_set["name"])
            os.makedirs(keep, exist_ok=True)
            for point in run["points"]:
                if point["frame"] in pictures:
                    kept = os.path.join(keep, point["id"] + ".png")
                    shutil.copyfile(pictures[point["frame"]], kept)
                entry = compare_point(args, point, capture_set["thresholds"], pictures, out_dir)
                entry["run_status"] = result["status"]
                if point["frame"] in pictures:
                    entry["picture"] = os.path.join(keep, point["id"] + ".png")
                if args.write_baseline and point["frame"] in pictures:
                    target = baseline_path(args.suite, point)
                    os.makedirs(os.path.dirname(target), exist_ok=True)
                    shutil.copyfile(pictures[point["frame"]], target)
                    entry["baseline_result"] = "written"
                entries.append(entry)
                if entry["reference_result"] != "no reference":
                    print(f"    {point['id']}: reference {entry['reference_result']}", flush=True)
            runs.append({"set": capture_set["name"], "start": describe_start(run["start"]), "frames": run["frames"],
                         "points": len(run["points"]), "status": result["status"], "tries": result["tries"],
                         "seconds": result["seconds"], "state_hash": result["state_hash"]})
            print(f"    {result['status']} in {result['seconds']} s, {result['state_hash']}", flush=True)
            if not args.keep_runs and os.path.exists(work):
                shutil.rmtree(work)
    if args.list:
        return 0
    if args.write_baseline:
        baseline_dir = os.path.join(args.suite, "baseline")
        os.makedirs(baseline_dir, exist_ok=True)
        with open(os.path.join(baseline_dir, "baseline.json"), "w") as handle:
            json.dump({"written": time.strftime("%Y-%m-%d %H:%M:%S"), "commit": git_head(),
                       "runs": runs}, handle, indent=1)
    text = write_reports(out_dir, entries, runs, time.time() - began)
    print(text)
    print(f"results: {out_dir}")
    return exit_status(entries, args.references_only)


def git_head():
    try:
        return subprocess.run(["git", "-C", ROOT, "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
    except OSError:
        return ""


if __name__ == "__main__":
    sys.exit(main())
