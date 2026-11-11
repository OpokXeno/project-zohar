#!/usr/bin/env python3
"""Scene sweep of Episode I: starts the game in every scene resource script and records what
each run met.

Each scene runs in a process of its own, hidden, in the deterministic step mode, with the
pads at rest:

    zohar --game x1 --hidden --step --no-input --frames <entry + N>
          --game-arg scene=<id> --report <run>/report.json --capture <captures>/<id>.png

The game starts the play session in the scene the way a story jump reaches it (see
--game-arg in `zohar --help`) and writes at exit what the run met (--report). A run that
outlives the time limit is stopped (hang), with a backtrace taken through gdb before it is
killed. A run that dies (crash) is run again under gdb for a backtrace.

Output folder (default: x1-sweep in the system temporary folder):
    results.jsonl      one record per scene, the source of everything else (restart point)
    results.csv        one row per scene
    summary.txt        the causes, sorted by how many scenes each one blocks
    captures/<id>.png  the last frame of each scene
    sheets/sheet_NN.png  contact sheets, 20 scenes per sheet
    logs/<id>.txt      the last lines of the log of each scene that did not end ok

Usage:
    x1_sweep.py [--out DIR] [--ids cf0210,ev1010 | --ids-file FILE] [--redo] [--jobs N]
                [--frames N] [--timeout S] [--report-only]
"""
import argparse
import collections
import concurrent.futures
import csv
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SCENE_KEY = re.compile(r"^data\\scene\\((cf|ev)\d{4})\.txt$", re.IGNORECASE)
JUMP_TARGET = re.compile(r"-> ((?:cf|ev)\d{4})\.txt -> (\S+)")
MAX_JOBS = 6
ENTRY_FRAMES = 2  # frames the program takes from its start to the jump into the scene
RENDER_CHANNELS = {"render", "render.scene", "gpu", "x1.nml", "x1.picture", "x1.font", "x1.window", "video"}
RENDER_WORDS = ("not drawn", "twin", "texture", "family", "pass ", "window of the", "drawn")
CSV_FIELDS = [
    "id", "event_id", "name", "outcome", "reason", "seconds", "frames", "scene_entered", "script_ran",
    "final_mode", "final_event_id", "scripts", "native_calls", "missing_natives", "stand_ins",
    "stubbed_natives", "script_faults", "faulted_threads", "asserts_original_bug", "asserts_limit",
    "asserts_invariant", "fault_messages", "renderer_notices", "draw_items", "draw_items_skipped",
    "untextured_runs", "gpu_errors", "blank_picture", "returned_to_title", "crash_signal", "crash_site",
    "capture",
]


def event_id(scene):
    number = int(scene[2:])
    return number + (0x10000000 if scene.lower().startswith("ev") else 0)


def normalize(text):
    text = re.sub(r"0x[0-9a-fA-F]+", "N", text)
    text = re.sub(r"(?<![A-Za-z_])\d+", "N", text)
    text = re.sub(r"\((?:[^()]*/)?([^()/]*\.(?:c|cpp)):N\)", r"(\1)", text)
    return text.strip()


def list_scenes(args):
    tool = os.path.join(os.path.dirname(args.zohar), "..", "tools", "zscript")
    out = subprocess.run([tool, "list", args.pack], capture_output=True, text=True, check=True).stdout
    scenes = sorted({m.group(1).lower() for m in map(SCENE_KEY.match, out.split("\n")) if m})
    names = {}
    jumps = subprocess.run([tool, "jumps", args.pack], capture_output=True, text=True).stdout
    for match in JUMP_TARGET.finditer(jumps):
        names.setdefault(match.group(1).lower(), match.group(2))
    return scenes, names


def tail(path, count):
    try:
        with open(path, encoding="utf-8", errors="replace") as handle:
            return handle.read().splitlines()[-count:]
    except OSError:
        return []


def first_game_frame(backtrace):
    """The function of the first frame that is not in the C library, the assertion or the
    signal machinery. A backtrace of several threads gives the first frame of game code
    (x1_) that is not the threads' own waiting."""
    skip = ("raise", "abort", "__pthread_kill", "pthread_kill", "__GI_", "zdbg_assert_fail", "__assert",
            "gsignal", "__restore_rt", "??", "std::", "__libc", "_start", "__memmove", "__memcpy",
            "__memset", "__strlen", "__strcmp", "memcpy", "memmove", "memset", "strlen", "strcmp",
            "__syscall", "syscall", "__futex", "futex", "pthread_cond", "___pthread", "__nanosleep",
            "nanosleep", "clock_nanosleep", "__poll", "poll", "epoll", "sem_", "do_futex", "__lll")
    waiting = ("x1_xglSleep", "x1_xglThread", "x1_session_main_turn")
    if backtrace_has_threads(backtrace):
        # The game thread that is not parked in the cooperative scheduler is the one that runs.
        blocks, block = [], []
        for line in backtrace:
            if line.startswith("Thread ") and block:
                blocks.append(block)
                block = []
            block.append(line)
        blocks.append(block)
        running = [b for b in blocks if any(" x1_" in l for l in b) and not any("zrt_coop_" in l for l in b)]
        if running:
            backtrace = running[0]
    frames = []
    for line in backtrace:
        match = re.match(r"#\d+\s+(?:0x[0-9a-f]+ in )?(\S+) \(", line)
        if not match:
            continue
        name = match.group(1)
        location = re.search(r" at (\S+):(\d+)", line)
        frames.append((name, name + (f" ({os.path.basename(location.group(1))})" if location else "")))
    game = [f for f in frames if f[0].startswith("x1_") and not f[0].startswith(waiting)]
    for name, text in frames:
        if any(name.startswith(s) or s in name for s in skip):
            continue
        if name.startswith(waiting) and game:
            continue
        if game and not name.startswith("x1_") and backtrace_has_threads(backtrace):
            continue
        return text
    return "?"


def backtrace_has_threads(backtrace):
    return any(line.startswith("Thread ") for line in backtrace)


def gdb_backtrace(command, timeout, workdir):
    gdb = ["gdb", "-q", "-batch", "-ex", "set pagination off", "-ex", "handle SIGPIPE nostop noprint",
           "-ex", "run", "-ex", "bt 25", "--args"] + command
    try:
        out = subprocess.run(gdb, capture_output=True, text=True, errors="replace", timeout=timeout, cwd=workdir,
                             env=run_env(), start_new_session=True).stdout
    except subprocess.TimeoutExpired:
        return ["(gdb run timed out)"]
    return [line for line in out.splitlines() if line.startswith("#")]


def gdb_attach_backtrace(pid):
    try:
        out = subprocess.run(["gdb", "-q", "-batch", "-p", str(pid), "-ex", "thread apply all bt 25"],
                             capture_output=True, text=True, errors="replace", timeout=60).stdout
    except subprocess.TimeoutExpired:
        return []
    return [line for line in out.splitlines() if line.startswith(("#", "Thread "))]


def run_env():
    env = dict(os.environ)
    env["SDL_AUDIODRIVER"] = "dummy"
    return env


def blank_picture(path):
    try:
        from PIL import Image
        with Image.open(path) as image:
            low, high = zip(*image.convert("RGB").getextrema())
            return int(max(high) - min(low) < 8)
    except Exception:
        return ""


NO_DEVICE_TRIES = 4

# Scenes that the original game cannot enter either, with the reason. They are not run: each
# would only use up the time limit.
NOT_ENTERABLE = {
    "cf0380": "cut content: the stage script's init loop has no increment and never ends, and its motion "
              "file (guno_301) is not on the disc",
}


def run_scene(scene, args):
    """One scene. A run that found no graphics device says nothing about the scene (the machine
    refused the device at that moment), so it is run again, a few times."""
    if scene in NOT_ENTERABLE:
        return {"id": scene, "event_id": event_id(scene), "outcome": "not enterable",
                "reason": NOT_ENTERABLE[scene], "crash_signal": "", "crash_site": "", "backtrace": [],
                "seconds": 0.0, "log_tail": [], "report": None, "capture": "", "blank_picture": ""}
    for attempt in range(NO_DEVICE_TRIES):
        record = run_scene_once(scene, args)
        if not any("no graphics device" in line for line in record["log_tail"]):
            break
        record["crash_site"] = "no graphics device"
        record["reason"] = f"no graphics device in {attempt + 1} tries"
        time.sleep(1 + attempt)
    return record


def run_scene_once(scene, args):
    work = os.path.join(args.out, "runs", scene)
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    capture = os.path.join(args.out, "captures", scene + ".png")
    if os.path.exists(capture):
        os.remove(capture)
    report = os.path.join(work, "report.json")
    total = ENTRY_FRAMES + args.frames
    command = [args.zohar, "--game", "x1", "--pack", args.pack, "--data-dir", os.path.join(work, "data"),
               "--hidden", "--step", "--no-input", "--frames", str(total), "--game-arg", "scene=" + scene,
               "--report", report, "--capture", capture, "--capture-frame", str(total)]
    log_path = os.path.join(work, "log.txt")
    record = {"id": scene, "event_id": event_id(scene), "outcome": "ok", "reason": "", "crash_signal": "",
              "crash_site": "", "backtrace": []}
    start = time.monotonic()
    with open(log_path, "w") as log:
        # Line buffered, so that the last lines before a crash reach the log.
        process = subprocess.Popen(["stdbuf", "-oL"] + command, stdout=log, stderr=subprocess.STDOUT, cwd=work, env=run_env(),
                                   start_new_session=True)
        try:
            status = process.wait(timeout=args.timeout)
        except subprocess.TimeoutExpired:
            status = None
            if args.gdb:
                record["backtrace"] = gdb_attach_backtrace(process.pid)
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()
    record["seconds"] = round(time.monotonic() - start, 1)
    data = None
    if os.path.exists(report):
        with open(report, encoding="utf-8") as handle:
            try:
                data = json.load(handle)
            except json.JSONDecodeError as error:
                record["reason"] = f"report unreadable: {error}"
    if status is None:
        record["outcome"] = "hang"
        record["reason"] = f"still running after {args.timeout} s"
        record["crash_site"] = first_game_frame(record["backtrace"]) if record["backtrace"] else ""
    elif status < 0 or data is None:
        record["outcome"] = "crash"
        record["crash_signal"] = signal.Signals(-status).name if status < 0 else f"exit {status}"
        record["reason"] = record["crash_signal"]
        if args.gdb:
            record["backtrace"] = gdb_backtrace(command, args.timeout * 2, work)
            record["crash_site"] = first_game_frame(record["backtrace"])
    record["log_tail"] = tail(log_path, 40)
    record["report"] = data
    record["capture"] = capture if os.path.exists(capture) else ""
    record["blank_picture"] = blank_picture(capture) if record["capture"] else ""
    if data is not None and record["outcome"] == "ok":
        reasons = []
        faulted = data["threads"]["last_faulted"]
        if data["script_faults"]:
            reasons.append(f"{data['script_faults']} script faults")
        if faulted:
            reasons.append(f"{faulted} threads stopped by a guard")
        if data["asserts"]["original_bug"] or data["asserts"]["invariant"]:
            reasons.append("assertion reports")
        if data["gpu_errors"]:
            reasons.append(f"{data['gpu_errors']} graphics errors")
        if not data["scene_entered"]:
            reasons.append("the scene was not entered")
        if data["session_ends"]:
            reasons.append("back to the title")
        if status != 0:
            reasons.append(f"exit status {status}")
        if reasons:
            record["outcome"] = "fault"
            record["reason"] = ", ".join(reasons)
    if record["outcome"] != "ok":
        os.makedirs(os.path.join(args.out, "logs"), exist_ok=True)
        with open(os.path.join(args.out, "logs", scene + ".txt"), "w") as handle:
            handle.write(" ".join(command) + "\n\n" + "\n".join(record["log_tail"]) + "\n")
            if record["backtrace"]:
                handle.write("\nbacktrace:\n" + "\n".join(record["backtrace"]) + "\n")
    shutil.rmtree(work, ignore_errors=True)
    return record


# ---- Causes ----

def causes(record):
    """The causes a scene's record shows, as (category, key) pairs."""
    found = set()
    data = record.get("report")
    if record["outcome"] == "crash":
        found.add(("crash site", record["crash_site"] or record["crash_signal"]))
    if record["outcome"] == "hang":
        found.add(("hang site", record["crash_site"] or "?"))
    if not data:
        return found
    for native in data["missing_natives"]:
        found.add(("missing native", native["name"]))
    for stand_in in data["stand_ins"]:
        found.add(("stand-in", stand_in["name"]))
        for native in stand_in["natives"]:
            found.add(("native reaching a stand-in", f"{native['name']} -> {stand_in['name']}"))
    for message in data["messages"]:
        channel, text = message["channel"], message["text"]
        if "not ported yet" in text:
            continue  # the stand-in counters say it
        if channel == "assert":
            found.add(("fault report", normalize(text)))
        elif channel in RENDER_CHANNELS or any(word in text for word in RENDER_WORDS):
            found.add(("renderer notice", f"{channel}: {normalize(text)}"))
        elif channel == "x1.script" and "has no function" in text:
            continue  # the missing native list says it
        else:
            found.add((f"{message['level']} message", f"{channel}: {normalize(text)}"))
    return found


def csv_row(record):
    data = record.get("report") or {}
    messages = data.get("messages", [])
    row = {key: "" for key in CSV_FIELDS}
    row.update({
        "id": record["id"], "event_id": f"0x{record['event_id']:08x}", "name": record.get("name", ""),
        "outcome": record["outcome"], "reason": record["reason"], "seconds": record["seconds"],
        "crash_signal": record["crash_signal"], "crash_site": record["crash_site"], "capture": record["capture"],
        "blank_picture": record["blank_picture"],
    })
    if data:
        row.update({
            "frames": data["frames"], "scene_entered": data["scene_entered"],
            "script_ran": int(data["threads"]["frames_runnable"] > 0 and data["natives"]["calls"] > 0),
            "final_mode": data["final_mode"], "final_event_id": f"0x{data['final_event_id']:08x}",
            "scripts": " ".join(data["scripts"]), "native_calls": data["natives"]["calls"],
            "missing_natives": " ".join(f"{n['name']}:{n['calls']}" for n in data["missing_natives"]),
            "stand_ins": " ".join(f"{s['name']}:{s['calls']}" for s in data["stand_ins"]),
            "stubbed_natives": " ".join(sorted({n["name"] for s in data["stand_ins"] for n in s["natives"]})),
            "script_faults": data["script_faults"], "faulted_threads": data["threads"]["last_faulted"],
            "asserts_original_bug": data["asserts"]["original_bug"], "asserts_limit": data["asserts"]["limit"],
            "asserts_invariant": data["asserts"]["invariant"],
            "fault_messages": " | ".join(normalize(m["text"]) for m in messages if m["channel"] == "assert")[:400],
            "renderer_notices": sum(m["count"] for m in messages
                                    if m["channel"] in RENDER_CHANNELS
                                    or any(w in m["text"] for w in RENDER_WORDS)),
            "draw_items": data["draw"]["items"], "draw_items_skipped": data["draw"]["items_skipped"],
            "untextured_runs": data["draw"]["untextured_runs"], "gpu_errors": data["gpu_errors"],
            "returned_to_title": data["session_ends"],
        })
    return row


def write_outputs(args, records, scenes_total):
    records = sorted(records.values(), key=lambda r: (r["event_id"] >= 0x10000000, r["id"]))
    with open(os.path.join(args.out, "results.csv"), "w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=CSV_FIELDS)
        writer.writeheader()
        for record in records:
            writer.writerow(csv_row(record))

    outcomes = collections.Counter(r["outcome"] for r in records)
    by_cause = collections.defaultdict(list)
    for record in records:
        for cause in causes(record):
            by_cause[cause].append(record)
    lines = [f"Scene sweep of Episode I: {len(records)} of {scenes_total} scenes, {args.frames} frames each",
             "outcomes: " + ", ".join(f"{k} {outcomes.get(k, 0)}" for k in ("ok", "fault", "crash", "hang", "not enterable")),
             f"script threads ran: {sum(1 for r in records if csv_row(r)['script_ran'] == 1)}, "
             f"blank last picture: {sum(1 for r in records if r['blank_picture'] == 1)}",
             "", "Causes, by the number of scenes each one blocks: [scenes that met it and did not end ok]",
             "then all scenes that met it.", ""]
    def not_ok(hit):
        return sum(1 for r in hit if r["outcome"] != "ok")

    # A cause blocks the scenes that met it and did not end ok. Ties go by all scenes that met it.
    order = sorted(by_cause.items(), key=lambda item: (-not_ok(item[1]), -len(item[1]), item[0]))
    categories = collections.OrderedDict()
    for (category, key), hit in order:
        categories.setdefault(category, []).append((key, hit))
    lines.append("== All causes ==")
    for (category, key), hit in order:
        bad = sum(1 for r in hit if r["outcome"] != "ok")
        lines.append(f"[{bad:3d}] {len(hit):4d}  {category}: {key}")
    for category, items in categories.items():
        lines += ["", f"== {category} =="]
        for key, hit in items:
            bad = sum(1 for r in hit if r["outcome"] != "ok")
            sample = " ".join(r["id"] for r in hit[:8]) + (" ..." if len(hit) > 8 else "")
            lines.append(f"[{bad:3d}] {len(hit):4d}  {key}\n             {sample}")
    with open(os.path.join(args.out, "summary.txt"), "w") as handle:
        handle.write("\n".join(lines) + "\n")
    contact_sheets(args, records)
    return outcomes


def contact_sheets(args, records, per_sheet=20, columns=5):
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        return
    folder = os.path.join(args.out, "sheets")
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    cell_w, cell_h, label = 256, 224, 28
    colours = {"ok": (40, 160, 60), "fault": (220, 170, 0), "crash": (210, 40, 40), "hang": (150, 60, 200), "not enterable": (110, 110, 110)}
    for sheet in range(0, len(records), per_sheet):
        chunk = records[sheet:sheet + per_sheet]
        rows = (len(chunk) + columns - 1) // columns
        image = Image.new("RGB", (columns * cell_w, rows * (cell_h + label)), (24, 24, 24))
        draw = ImageDraw.Draw(image)
        for index, record in enumerate(chunk):
            x, y = (index % columns) * cell_w, (index // columns) * (cell_h + label)
            if record["capture"] and os.path.exists(record["capture"]):
                with Image.open(record["capture"]) as picture:
                    image.paste(picture.convert("RGB").resize((cell_w, cell_h)), (x, y + label))
            else:
                draw.text((x + 10, y + label + 100), "no picture", fill=(200, 200, 200))
            colour = colours.get(record["outcome"], (128, 128, 128))
            draw.rectangle([x, y, x + cell_w - 1, y + label - 1], fill=colour)
            name = record.get("name") or ""
            draw.text((x + 4, y + 2), f"{record['id']} {name}", fill=(0, 0, 0))
            draw.text((x + 4, y + 14), f"{record['outcome']} {record['reason']}"[:42], fill=(0, 0, 0))
        image.save(os.path.join(folder, f"sheet_{sheet // per_sheet + 1:02d}.png"))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--zohar", default=os.path.join(ROOT, "build", "dev", "app", "zohar"))
    parser.add_argument("--pack", default=os.path.join(ROOT, "out", "x1", "main.zpk"))
    parser.add_argument("--out", default=os.path.join(tempfile.gettempdir(), "x1-sweep"))
    parser.add_argument("--ids", default="", help="comma separated scene ids (cf0210,ev1010)")
    parser.add_argument("--ids-file", default="", help="a file with one scene id per line")
    parser.add_argument("--redo", action="store_true", help="run scenes that already have a record again")
    parser.add_argument("--jobs", type=int, default=MAX_JOBS)
    parser.add_argument("--frames", type=int, default=300, help="frames in the scene")
    parser.add_argument("--timeout", type=int, default=90, help="seconds before a run counts as a hang")
    parser.add_argument("--no-gdb", dest="gdb", action="store_false", help="no backtraces")
    parser.add_argument("--report-only", action="store_true", help="only rebuild the CSV, summary and sheets")
    args = parser.parse_args()
    args.jobs = max(1, min(args.jobs, MAX_JOBS))
    args.out = os.path.abspath(args.out)
    args.pack = os.path.abspath(args.pack)
    os.makedirs(os.path.join(args.out, "captures"), exist_ok=True)

    scenes, names = list_scenes(args)
    wanted = scenes
    ids = [i.strip().lower() for i in args.ids.split(",") if i.strip()]
    if args.ids_file:
        with open(args.ids_file) as handle:
            ids += [line.strip().lower() for line in handle if line.strip() and not line.startswith("#")]
    if ids:
        unknown = [i for i in ids if i not in scenes]
        if unknown:
            print("not scenes of the pack: " + " ".join(unknown), file=sys.stderr)
        wanted = [i for i in ids if i in scenes]

    results_path = os.path.join(args.out, "results.jsonl")
    records = {}
    if os.path.exists(results_path):
        with open(results_path, encoding="utf-8") as handle:
            for line in handle:
                if line.strip():
                    record = json.loads(line)
                    records[record["id"]] = record
    todo = [] if args.report_only else [s for s in wanted if args.redo or s not in records]
    print(f"{len(scenes)} scenes in the pack, {len(wanted)} asked, {len(todo)} to run, {args.jobs} at a time",
          flush=True)

    lock = threading.Lock()
    started = time.monotonic()
    done = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        futures = {pool.submit(run_scene, scene, args): scene for scene in todo}
        try:
            for future in concurrent.futures.as_completed(futures):
                record = future.result()
                record["name"] = ((record.get("report") or {}).get("scripts") or [names.get(record["id"], "")])[0]
                with lock:
                    records[record["id"]] = record
                    with open(results_path, "a", encoding="utf-8") as handle:
                        handle.write(json.dumps(record) + "\n")
                    done += 1
                print(f"[{done}/{len(todo)}] {record['id']} {record['name']}: {record['outcome']} {record['reason']} "
                      f"({record['seconds']} s)", flush=True)
        except KeyboardInterrupt:
            for future in futures:
                future.cancel()
            raise
    # The records file keeps the last record of each scene only.
    with open(results_path + ".tmp", "w", encoding="utf-8") as handle:
        for record in records.values():
            handle.write(json.dumps(record) + "\n")
    os.replace(results_path + ".tmp", results_path)
    outcomes = write_outputs(args, records, len(scenes))
    print(f"{len(records)} records: " + ", ".join(f"{k} {v}" for k, v in sorted(outcomes.items())) +
          f", {time.monotonic() - started:.0f} s. Results in {args.out}")


if __name__ == "__main__":
    main()
