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

The report (one JSON object, base/include/zohar/zreport.h) has the program's members, the same
for every game: exit_reason, frames, logic_frames, gpu_errors, asserts {invariant, limit,
original_bug}, draw, vertex_stage, the missing parts (missing_natives: [{name, calls}]),
stand_ins ([{name, calls, battle_calls, natives: [{name, calls}]}]), problems {errors,
warnings, notes, list: [{id, severity, count, first_frame, last_frame, title, developer, where,
details_kept, details: [{text, count}]}]}, debug_actions {session_changes, modified, requests,
records: [{frame, line, status, changes_game, result}]}, messages_dropped and messages
([{channel, level, count, battle_count, text}]). The game's section adds Episode I's members
(games/x1/include/x1_run_report.h): flips, scene_entered, scene_entry_frame, frames_in_game,
session_ends, frames_by_mode, final_mode, final_event_id, final_script, final_script_kind,
scripts, scenes, threads, natives, script_faults, battle (null when the battle entry started
none), end and scene. A run with debug_actions.modified 1 was changed by a debug action.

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
                [--deep [--stall N] [--capture-every N] [--hang-seconds S]]

Deep mode (--deep): each scene is PLAYED until its event ends, with an input policy instead of
the pads at rest, and the program ends the run itself when the event is over (the game argument
end=1, see `zohar --help`):

    zohar --game x1 --hidden --step --frames <cap> --replay <out>/deep.zrec
          --game-arg scene=<id> --game-arg end=1,stall=<n> --report <run>/report.json
          --capture <run>/f%05d.png --capture-every <n>

The policy (one recording for all scenes, deterministic): Cross once at frame 90, then from
frame 110 on a button held for 3 frames every 20 frames, Circle seven times out of eight and
Down the eighth time. Circle is what the text windows wait for (TWSYS: the page, scroll and
clear waits) and what decides a choice (its first item, or the second after a Down). The one
Cross answers the chapter save prompt that a scene's resource script shows first (command save,
Intermission: Circle opens the save menu, which only Cross leaves, Cross goes on without
saving); before frame 110 no window of a scene waits. Cross is not pressed again (it cancels a
choice), nor Triangle (it skips a movie) or Start (it pauses). The field's own use of Circle
(talk, save, shop) is never reached: the run ends on the first frame the field gives the player
control, before the field reads the pad. A scene ends (the "end" column) with jump (a move to
another scene was asked for: which one), battle (a battle was asked for, not played: stage and
monster set), minigame, control (the event is over and the player has the field), game_over,
title, stall (no script native for --stall frames while no full-screen movie plays) or frames
(the frame cap). A run that makes no new capture for --hang-seconds is a hang (the frame
counter stopped), with a backtrace through gdb. A run whose uploads start in the machine's slow
mode is started again. At most two runs at a time.

Deep output (default out/x1/deepsweep1/ of the checkout): results.jsonl, results.csv,
summary.txt as above, captures/<id>_<k>.jpg (six frames at 1/6 to 6/6 of the run), sheets/
(contact sheets, eight scenes per sheet, one row of six frames each) and logs/<id>.txt.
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
import struct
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
    args.entrances = story_entrances(jumps)
    return scenes, names


STORY_JUMP = re.compile(r"jumpCF\((\d+), *(-?\d+)\)")


def story_entrances(jumps):
    """The entrance each field place is entered by in the story: the one the scripts' jumpCF
    calls name most often (the smaller on a tie). A field that no script jumps to has none."""
    counts = collections.defaultdict(collections.Counter)
    for match in STORY_JUMP.finditer(jumps):
        entrance = int(match.group(2))
        if entrance >= 0:
            counts[f"cf{int(match.group(1)):04d}"][entrance] += 1
    return {scene: min(c.items(), key=lambda item: (-item[1], item[0]))[0] for scene, c in counts.items()}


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
        if not any("cannot run on this computer's graphics" in line for line in record["log_tail"]):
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


# ---- Deep mode ----

DEEP_MAX_JOBS = 2
PAD_DOWN, PAD_CIRCLE = 0x40, 0x2000
PAD_CROSS = 0x4000
DEEP_CROSS, DEEP_START, DEEP_STEP, DEEP_PRESS, DEEP_DOWN_EVERY = 90, 110, 20, 3, 8
DEEP_CAPTURES = 6
DEEP_EARLY_STEP, DEEP_EARLY_END = 20, 600  # a capture every 20 frames up to frame 600
RECORDING_RATE = 59940  # millihertz, as the recordings of the program say
SLOW_UPLOAD_LIMIT = 512  # MiB/s: below this the program's uploads are in the slow mode and it crawls
SLOW_UPLOAD_TRIES = 4
UPLOAD_RATE = re.compile(r"uploads at (\d+) MiB/s")
CRAWL_FRAMES = ("wgpuQueueWriteBuffer", "wgpuQueueWriteTexture", "zr_gpu_vertices", "stream_write")
DEEP_CRAWL_WINDOW, DEEP_CRAWL_FPS = 30, 25  # seconds measured, frames per second below which a run is looked at
# Error lines that every scene shows and that are not the scene's: the cut texts of the text table.
BENIGN_ERRORS = ("text ",)
DEEP_FIELDS = [
    "id", "name", "kind", "entrance", "outcome", "end", "end_frame", "end_detail", "reason", "seconds", "frames", "windows",
    "prints", "menus", "movies", "effects", "voices", "last_native", "final_script", "scripts", "scene_changes",
    "script_faults", "faulted_threads", "asserts_original_bug", "asserts_limit", "asserts_invariant",
    "missing_natives", "stand_ins", "errors", "gpu_errors", "fault_messages", "crash_site", "attempts",
]


def deep_recording(path, frames):
    """The deep policy as an input recording (see the module text)."""
    header = bytearray(84)
    struct.pack_into("<II", header, 0, 0x3143525A, 1)  # "ZRC1", version 1
    header[8:10] = b"x1"
    struct.pack_into("<I", header, 16, RECORDING_RATE)
    data = bytearray(header)
    for frame in range(frames):
        buttons = 0
        if DEEP_CROSS <= frame < DEEP_CROSS + DEEP_PRESS:
            buttons = PAD_CROSS
        if frame >= DEEP_START:
            step, phase = divmod(frame - DEEP_START, DEEP_STEP)
            if phase < DEEP_PRESS:
                buttons = PAD_DOWN if step % DEEP_DOWN_EVERY == DEEP_DOWN_EVERY - 1 else PAD_CIRCLE
        record = bytearray(34)
        struct.pack_into("<H", record, 0, buttons)  # port 1: buttons, sticks at rest, connected
        record[2:6] = b"\x80\x80\x80\x80"
        record[14], record[15] = 1, 1
        record[18:22] = b"\x80\x80\x80\x80"  # port 2: not connected
        data += record
    with open(path, "wb") as handle:
        handle.write(data)


def upload_rate(log_path):
    try:
        with open(log_path, encoding="utf-8", errors="replace") as handle:
            match = UPLOAD_RATE.search(handle.read(16384))
    except OSError:
        return None
    return int(match.group(1)) if match else None


def newest_capture(work):
    best = -1
    try:
        for name in os.listdir(work):
            match = re.match(r"f(\d+)\.png$", name)
            if match:
                best = max(best, int(match.group(1)))
    except OSError:
        pass
    return best


def deep_run_once(command, work, log_path, args, record):
    """One start of the program. Returns the exit status, "hang" when no capture came for
    --hang-seconds (a backtrace is taken), "timeout" after the time limit, or "slow" when the
    program's uploads are in the slow mode: it is then stopped at once, since it would crawl."""
    with open(log_path, "w") as log:
        process = subprocess.Popen(["stdbuf", "-oL"] + command, stdout=log, stderr=subprocess.STDOUT, cwd=work,
                                   env=run_env(), start_new_session=True)
        start = time.monotonic()
        last_change, last_capture, rate = start, -1, None
        rate_since, rate_frame = start, -1
        while True:
            try:
                return process.wait(timeout=0.5)
            except subprocess.TimeoutExpired:
                pass
            now = time.monotonic()
            if rate is None:
                rate = upload_rate(log_path)
                if rate is not None and rate < SLOW_UPLOAD_LIMIT:
                    os.killpg(process.pid, signal.SIGKILL)
                    process.wait()
                    return "slow"
            capture = newest_capture(work)
            if capture != last_capture:
                last_capture, last_change = capture, now
            # A run whose upload memory turned slow after its start crawls at a few frames per
            # second, inside a copy of the graphics library: it is the machine's doing.
            if now - rate_since >= DEEP_CRAWL_WINDOW:
                if capture >= 0 and rate_frame >= 0 and (capture - rate_frame) / (now - rate_since) < DEEP_CRAWL_FPS:
                    trace = gdb_attach_backtrace(process.pid)
                    if any(word in line for line in trace for word in CRAWL_FRAMES):
                        os.killpg(process.pid, signal.SIGKILL)
                        process.wait()
                        return "slow"
                rate_since, rate_frame = now, capture
            stuck = now - last_change > args.hang_seconds
            if stuck or now - start > args.timeout:
                if args.gdb:
                    record["backtrace"] = gdb_attach_backtrace(process.pid)
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()
                record["last_capture_frame"] = last_capture
                return "hang" if stuck else "timeout"


def keep_captures(work, scene, args, end_frame):
    """Six captures at 1/6 to 6/6 of the run, as small JPEG files."""
    shots = sorted((int(m.group(1)), os.path.join(work, name))
                   for name in os.listdir(work) for m in [re.match(r"f(\d+)\.png$", name)] if m)
    kept = []
    if not shots:
        return kept
    try:
        from PIL import Image
    except ImportError:
        return kept
    length = end_frame or shots[-1][0]
    for k in range(1, DEEP_CAPTURES + 1):
        target = length * k // DEEP_CAPTURES
        frame, path = min(shots, key=lambda shot: abs(shot[0] - target))
        out = os.path.join(args.out, "captures", f"{scene}_{k}.jpg")
        try:
            with Image.open(path) as picture:
                picture.convert("RGB").resize((320, 224)).save(out, quality=85)
            kept.append((frame, out))
        except Exception:
            pass
    return kept


def deep_end_detail(end):
    reason = end.get("reason", "")
    if reason == "jump":
        return f"{end.get('target_name', '?')},{end.get('entrance', 0)}"
    if reason == "battle":
        return f"{end.get('battle_from', '')} stage {end.get('battle_map')} set {end.get('battle_set')}"
    if reason == "minigame":
        return f"minigame {end.get('minigame')}"
    return ""


def deep_reasons(data, end):
    """Why a deep run that ended did not end ok, from its report."""
    reasons = []
    if data["script_faults"]:
        reasons.append(f"{data['script_faults']} script faults")
    if data["threads"]["last_faulted"]:
        reasons.append(f"{data['threads']['last_faulted']} threads stopped by a guard")
    if data["asserts"]["original_bug"] or data["asserts"]["invariant"]:
        reasons.append("assertion reports")
    if data["stand_ins"]:
        reasons.append(f"{len(data['stand_ins'])} stand-ins")
    if data["missing_natives"]:
        reasons.append(f"{len(data['missing_natives'])} missing natives")
    if data["gpu_errors"]:
        reasons.append(f"{data['gpu_errors']} graphics errors")
    if any(m["level"] == "error" and not m["text"].startswith(BENIGN_ERRORS) for m in data["messages"]):
        reasons.append("error messages")
    if any(movie["failures"] for movie in data.get("scene", {}).get("movies", [])):
        reasons.append("a movie could not be opened")
    if not data["scene_entered"]:
        reasons.append("the scene was not entered")
    if end in ("stall", "frames"):
        reasons.append(f"ended by {end}")
    return reasons


def run_scene_deep(scene, args):
    record = {"id": scene, "event_id": event_id(scene), "kind": scene[:2], "outcome": "ok", "end": "", "end_frame": 0,
              "end_detail": "", "reason": "", "crash_signal": "", "crash_site": "", "backtrace": [], "attempts": 0,
              "seconds": 0.0, "log_tail": [], "report": None, "captures": []}
    if scene in NOT_ENTERABLE:
        record.update({"outcome": "not enterable", "reason": NOT_ENTERABLE[scene]})
        return record
    work = os.path.join(args.out, "runs", scene)
    report = os.path.join(work, "report.json")
    log_path = os.path.join(work, "log.txt")
    # A field place starts at the entrance the story enters it by (its entry event may depend
    # on it, and entrance 0 is often a place the story never puts the player).
    record["entrance"] = args.entrances.get(scene, 0) if args.story_entrance else 0
    command = [args.zohar, "--game", "x1", "--pack", args.pack, "--data-dir", os.path.join(work, "data"),
               "--hidden", "--step", "--frames", str(args.frames), "--replay", args.recording,
               "--game-arg", "scene=" + scene + (f",{record['entrance']}" if record["entrance"] else ""),
               "--game-arg", f"end=1,stall={args.stall}",
               "--report", report, "--capture", os.path.join(work, "f%05d.png"),
               "--capture-every", str(args.capture_every),
               # Short runs (a field that gives control at once) need captures of their own.
               "--capture-frames", ",".join(str(f) for f in range(DEEP_EARLY_STEP, DEEP_EARLY_END + 1, DEEP_EARLY_STEP))]
    slow = no_device = 0
    while True:
        shutil.rmtree(work, ignore_errors=True)
        os.makedirs(work)
        record["attempts"] += 1
        record["backtrace"] = []
        start = time.monotonic()
        status = deep_run_once(command, work, log_path, args, record)
        record["seconds"] = round(time.monotonic() - start, 1)
        if status in ("hang", "timeout") and any(w in line for line in record["backtrace"] for w in CRAWL_FRAMES):
            status = "slow"  # it was copying into the slow upload memory: a crawl, the machine's doing
        if status == "slow":
            slow += 1
            if slow < SLOW_UPLOAD_TRIES:
                time.sleep(10)
                continue
            break
        if (not isinstance(status, str) and not os.path.exists(report) and
                any("cannot run on this computer's graphics" in line for line in tail(log_path, 60))):
            no_device += 1
            if no_device < NO_DEVICE_TRIES:
                time.sleep(5 + no_device)
                continue
        break
    data = None
    if os.path.exists(report):
        with open(report, encoding="utf-8") as handle:
            try:
                data = json.load(handle)
            except json.JSONDecodeError as error:
                record["reason"] = f"report unreadable: {error}"
    record["log_tail"] = tail(log_path, 40)
    if status == "slow":
        record["outcome"], record["reason"] = "no_device", f"slow upload mode in {SLOW_UPLOAD_TRIES} starts"
    elif status in ("hang", "timeout"):
        record["outcome"] = "hang"
        record["reason"] = (f"no new frame for {args.hang_seconds} s after frame {record.get('last_capture_frame')}"
                            if status == "hang" else f"still running after {args.timeout} s")
        record["crash_site"] = first_game_frame(record["backtrace"]) if record["backtrace"] else ""
    elif status < 0 or data is None:
        record["outcome"] = "crash"
        record["crash_signal"] = signal.Signals(-status).name if status < 0 else f"exit {status}"
        record["reason"] = record["crash_signal"]
        if any("cannot run on this computer's graphics" in line for line in record["log_tail"]):
            record["outcome"], record["reason"] = "no_device", "no graphics device"
        elif args.gdb:
            record["backtrace"] = gdb_backtrace(command, args.timeout, work)
            record["crash_site"] = first_game_frame(record["backtrace"])
    record["report"] = data
    end_frame = 0
    if data is not None:
        end = data.get("end", {})
        record["end"] = end.get("reason", "")
        record["end_frame"] = end_frame = end.get("frame", data["frames"])
        record["end_detail"] = deep_end_detail(end)
        if record["outcome"] == "ok":
            reasons = deep_reasons(data, record["end"])
            if reasons:
                record["outcome"] = "fault"
                record["reason"] = ", ".join(reasons)
    record["captures"] = keep_captures(work, scene, args, end_frame)
    if record["outcome"] != "ok":
        os.makedirs(os.path.join(args.out, "logs"), exist_ok=True)
        with open(os.path.join(args.out, "logs", scene + ".txt"), "w") as handle:
            handle.write(" ".join(command) + "\n\n" + "\n".join(record["log_tail"]) + "\n")
            if record["backtrace"]:
                handle.write("\nbacktrace:\n" + "\n".join(record["backtrace"]) + "\n")
    shutil.rmtree(work, ignore_errors=True)
    return record


def deep_row(record):
    data = record.get("report") or {}
    messages = data.get("messages", [])
    scene = data.get("scene", {})
    row = {key: "" for key in DEEP_FIELDS}
    row.update({key: record.get(key, "") for key in ("id", "name", "kind", "entrance", "outcome", "end", "end_frame", "end_detail",
                                                     "reason", "seconds", "crash_site", "attempts")})
    if data:
        errors = [m for m in messages if m["level"] == "error" and not m["text"].startswith(BENIGN_ERRORS)]
        row.update({
            "frames": data["frames"], "windows": scene.get("windows", ""), "prints": scene.get("prints", ""),
            "menus": scene.get("menus", ""),
            "movies": " ".join(m["name"].split("\\")[-1] + ("!" if m["failures"] else "")
                               for m in scene.get("movies", [])),
            "effects": scene.get("effects_started", ""), "voices": scene.get("voices_keyed", ""),
            "last_native": scene.get("last_native", "").replace("Java_xeno_", ""),
            "final_script": data.get("final_script", ""), "scripts": " ".join(data["scripts"]),
            "scene_changes": " ".join(f"0x{v['event_id']:x}" for v in data["scenes"]),
            "script_faults": data["script_faults"], "faulted_threads": data["threads"]["last_faulted"],
            "asserts_original_bug": data["asserts"]["original_bug"], "asserts_limit": data["asserts"]["limit"],
            "asserts_invariant": data["asserts"]["invariant"],
            "missing_natives": " ".join(f"{n['name']}:{n['calls']}" for n in data["missing_natives"]),
            "stand_ins": " ".join(f"{s['name']}:{s['calls']}" for s in data["stand_ins"]),
            "errors": len(errors), "gpu_errors": data["gpu_errors"],
            "fault_messages": " | ".join(normalize(m["channel"] + ": " + m["text"]) for m in messages
                                         if m["channel"] == "assert" or m in errors)[:600],
        })
    return row


def deep_outputs(args, records, scenes_total):
    records = sorted(records.values(), key=lambda r: (r["event_id"] >= 0x10000000, r["id"]))
    with open(os.path.join(args.out, "results.csv"), "w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=DEEP_FIELDS)
        writer.writeheader()
        for record in records:
            writer.writerow(deep_row(record))
    outcomes = collections.Counter(r["outcome"] for r in records)
    ends = collections.Counter(r.get("end") or "-" for r in records)
    by_cause = collections.defaultdict(list)
    for record in records:
        for cause in causes(record):
            by_cause[cause].append(record)
    lines = [f"Deep scene sweep of Episode I: {len(records)} of {scenes_total} scenes, cap {args.frames} frames",
             "outcomes: " + ", ".join(f"{k} {v}" for k, v in sorted(outcomes.items())),
             "ends: " + ", ".join(f"{k} {v}" for k, v in sorted(ends.items())),
             f"frames played: {sum((r.get('report') or {}).get('frames', 0) for r in records)}", "",
             "Causes: [scenes that met it and did not end ok] all scenes that met it", ""]
    order = sorted(by_cause.items(), key=lambda item: (-sum(1 for r in item[1] if r["outcome"] != "ok"),
                                                       -len(item[1]), item[0]))
    for (category, key), hit in order:
        bad = sum(1 for r in hit if r["outcome"] != "ok")
        sample = " ".join(r["id"] for r in hit[:10]) + (" ..." if len(hit) > 10 else "")
        lines.append(f"[{bad:3d}] {len(hit):4d}  {category}: {key}\n             {sample}")
    with open(os.path.join(args.out, "summary.txt"), "w") as handle:
        handle.write("\n".join(lines) + "\n")
    deep_sheets(args, records)
    return outcomes


def deep_sheets(args, records, per_sheet=8):
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        return
    folder = os.path.join(args.out, "sheets")
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    cell_w, cell_h, label = 240, 168, 16
    colours = {"ok": (40, 160, 60), "fault": (220, 170, 0), "crash": (210, 40, 40), "hang": (150, 60, 200),
               "not enterable": (110, 110, 110), "no_device": (90, 90, 160)}
    for sheet in range(0, len(records), per_sheet):
        chunk = records[sheet:sheet + per_sheet]
        image = Image.new("RGB", (DEEP_CAPTURES * cell_w, len(chunk) * (cell_h + label)), (24, 24, 24))
        draw = ImageDraw.Draw(image)
        for row, record in enumerate(chunk):
            y = row * (cell_h + label)
            colour = colours.get(record["outcome"], (128, 128, 128))
            draw.rectangle([0, y, DEEP_CAPTURES * cell_w - 1, y + label - 1], fill=colour)
            text = (f"{record['id']},{record.get('entrance', 0)} {record.get('name', '')} {record['outcome']} end={record.get('end', '')} "
                    f"{record.get('end_detail', '')} @{record.get('end_frame', '')} {record['reason']}")
            draw.text((4, y + 2), text[:190], fill=(0, 0, 0))
            for k, (frame, path) in enumerate(record.get("captures", [])):
                if os.path.exists(path):
                    with Image.open(path) as picture:
                        image.paste(picture.convert("RGB").resize((cell_w, cell_h)), (k * cell_w, y + label))
                    draw.text((k * cell_w + 3, y + label + 3), str(frame), fill=(255, 255, 0))
        image.save(os.path.join(folder, f"sheet_{sheet // per_sheet + 1:03d}.jpg"), quality=80)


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
    parser.add_argument("--deep", action="store_true", help="play each scene until its event ends (see above)")
    parser.add_argument("--stall", type=int, default=1800, help="deep: frames without a script native that end a run")
    parser.add_argument("--capture-every", type=int, default=120, help="deep: frames between two captures")
    parser.add_argument("--hang-seconds", type=int, default=60, help="deep: seconds without a new capture: a hang")
    parser.add_argument("--entrance-zero", dest="story_entrance", action="store_false",
                        help="deep: start every field at entrance 0, not at the entrance the story uses")
    args = parser.parse_args()
    if args.deep:
        if args.out == parser.get_default("out"):
            args.out = os.path.join(ROOT, "out", "x1", "deepsweep1")
        if args.frames == 300:
            args.frames = 40000
        if args.timeout == 90:
            args.timeout = args.frames // 100 + 120
        args.jobs = min(args.jobs, DEEP_MAX_JOBS)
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
    if args.deep:
        todo.sort(key=lambda scene: (int(scene[2:]), scene))  # story order: the ids follow the chapters
    print(f"{len(scenes)} scenes in the pack, {len(wanted)} asked, {len(todo)} to run, {args.jobs} at a time",
          flush=True)

    if args.deep:
        args.recording = os.path.join(args.out, "deep.zrec")
        if not args.report_only:
            deep_recording(args.recording, args.frames + 1)
    run = run_scene_deep if args.deep else run_scene
    lock = threading.Lock()
    started = time.monotonic()
    done = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        futures = {pool.submit(run, scene, args): scene for scene in todo}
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
                      + (f"end={record['end']} {record['end_detail']} @{record['end_frame']} " if args.deep else "")
                      + f"({record['seconds']} s)", flush=True)
        except KeyboardInterrupt:
            for future in futures:
                future.cancel()
            raise
    # The records file keeps the last record of each scene only.
    with open(results_path + ".tmp", "w", encoding="utf-8") as handle:
        for record in records.values():
            handle.write(json.dumps(record) + "\n")
    os.replace(results_path + ".tmp", results_path)
    outcomes = (deep_outputs if args.deep else write_outputs)(args, records, len(scenes))
    print(f"{len(records)} records: " + ", ".join(f"{k} {v}" for k, v in sorted(outcomes.items())) +
          f", {time.monotonic() - started:.0f} s. Results in {args.out}")


if __name__ == "__main__":
    main()
