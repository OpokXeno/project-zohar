#!/usr/bin/env python3
"""Battle sweep of Episode I: starts every battle definition of the game with scripted input
and records what each battle met.

A battle definition is a monster set of a think file, data\\yamamoto\\think\\thinkNNN.bin: the
set names the battle stage, the scripts of the set (start, turn start, turn end) and a spawn
list of one to five enemies with their positions and AI scripts (attack, damage). The id of a
definition is THINK.SET, for example 68.0. The sweep reads the 100 think files of the pack and
writes the table of all definitions (battles.csv), then runs each definition in a process of
its own, hidden, in the deterministic step mode:

    zohar --game x1 --hidden --step --frames <limit> --replay <out>/input.zrec
          --game-arg battle=<id>,quit=1,turns=<turns> --report <run>/report.json
          --capture <run>/f%05d.png --capture-every <n>

The game starts the battle the way the original's battle test does (see --game-arg in
`zohar --help`) and ends the program when the battle is over or when the turn after the turn
limit starts. The input is one recording for all battles, from frame 60 on one button held for
5 frames at a fixed step, after a policy (--policy, see POLICIES). v1: every 20 frames Circle,
Square, Circle, Triangle. v2 (default): every 10 frames Square, Triangle, Circle, Right (the
next target, for an enemy the attacks cannot reach). The policy is deterministic: two sweeps of the same
program give the same results.

A run that outlives the time limit is stopped (hang), with a backtrace taken through gdb. A run
that dies (crash) is run again under gdb for a backtrace. A run that could not create its
graphics device is started again.

Output folder (default: x1-battlesweep in the system temporary folder):
    battles.csv          the table of all battle definitions, with the result of each
    results.jsonl        one record per battle, the source of everything else (restart point)
    results.csv          one row per battle that ran
    summary.txt          outcomes and causes, sorted by how many battles each one blocks
    captures/<id>_mid.jpg, <id>_last.jpg   a frame in the middle of the battle and its last frame
    sheets/sheet_NNN.jpg contact sheets, 10 battles per sheet (middle and last frame side by side)
    logs/<id>.txt        the last lines of the log of each battle that did not end ok

Outcome of a run: ok, fault (the battle met assertion reports, script faults, stand-ins or
errors), crash, hang, not_started (the battle never began), no_device (the program found no graphics
device in four starts, or its uploads were in the slow mode in four starts: the machine's doing,
run the battle again with --redo). End of the battle: won, lost,
escaped, turn_limit, running (still on at the frame limit), none.

Usage:
    x1_battle_sweep.py [--out DIR] [--ids 68.0,0.5 | --ids-file FILE | --think 68] [--redo]
                       [--jobs N] [--frames N] [--turns N] [--timeout S] [--report-only]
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

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import x1_sweep  # noqa: E402  (shared helpers of the scene sweep)

ROOT = x1_sweep.ROOT
MAX_JOBS = 3  # the mappable video memory window holds the upload blocks of about three programs
THINK_FILES = 100
THINK_KEY = "data\\yamamoto\\think\\think{:03d}.bin"
THINK_MAP_SOURCE = os.path.join(ROOT, "games", "x1", "port", "x1_think_map.c")
NO_DEVICE = "no graphics device"
NO_DEVICE_TRIES = 4
SLOW_UPLOAD_TRIES = 4
SLOW_UPLOAD_LIMIT = 512  # MiB/s: below this the program's uploads are in the slow mode and it crawls
# Frames of a program that crawls because its uploads went to the slow memory: the render thread
# copies into a buffer or a texture of the graphics library.
CRAWL_FRAMES = ("wgpuQueueWriteBuffer", "wgpuQueueWriteTexture", "zr_gpu_vertices", "stream_write")
UPLOAD_RATE = re.compile(r"uploads at (\d+) MiB/s")

# The pad bits of the recording (ZiPadState.buttons, the console's order).
PAD_TRIANGLE, PAD_CIRCLE, PAD_SQUARE = 0x1000, 0x2000, 0x8000
PAD_RIGHT = 0x20
POLICY_START, POLICY_PRESS = 60, 5
# The input policies: (frames from one press to the next, the buttons in turn).
POLICIES = {
    # The first policy: one button every 20 frames, Circle, Square, Circle, Triangle.
    "v1": (20, (PAD_CIRCLE, PAD_SQUARE, PAD_CIRCLE, PAD_TRIANGLE)),
    # What scripted battles taught: an attack the
    # target is out of reach of is refused and the turn waits for another key (keyCmdChk,
    # calcAtkChk: a target behind a living ally on a lower line takes only range class 2), so
    # Right moves the target cursor to the next enemy (curTgtProc) before the attacks are tried
    # again. Square and Triangle spend the 4 AP of a turn and an AP below 2 ends it (keyCmdGet),
    # Circle after them completes a Tech Attack when 6 AP were carried over, and presses that
    # land between turns are ignored, so a short step gives more actions per frame. A heal
    # through the battle menu (Cross, then Ether, Medica, the target) was tried as a third
    # policy in the cycle: in a recording that cannot see the HP it cost more attacks than it
    # saved and was dropped.
    "v2": (10, (PAD_SQUARE, PAD_TRIANGLE, PAD_CIRCLE, PAD_RIGHT)),
}
POLICY_DEFAULT = "v2"
RECORDING_RATE = 59940  # millihertz, as the recordings of the program say

TABLE_FIELDS = ["id", "think", "set", "field_map", "stage", "enemies", "enemy_charas", "enemy_positions",
                "init_script", "turn_start_script", "turn_end_script", "damage_scripts"]
RESULT_FIELDS = [
    "outcome", "end", "reason", "seconds", "frames", "final_stage", "begin_frame", "first_turn_frame",
    "end_frame", "turns_party", "turns_enemies", "units_party", "units_enemies", "commands_party",
    "commands_enemies", "effects_started", "effects_distinct", "battle_messages", "settlement",
    "asserts_original_bug", "asserts_limit", "asserts_invariant", "script_faults", "stand_ins",
    "errors", "fault_messages", "crash_signal", "crash_site", "capture_mid", "capture_last",
]


_scene_run_env = x1_sweep.run_env


def run_env():
    env = _scene_run_env()
    # Until the upload guard of the base commit is settled, several processes that start
    # together lose their graphics device with it: off unless the caller set it.
    env.setdefault("ZOHAR_GPU_UPLOAD_GUARD", "0")
    return env


x1_sweep.run_env = run_env  # the gdb helpers of the scene sweep start the program through it


def gdb_backtrace(command, timeout, workdir):
    """A backtrace of the run under gdb, taken again when the run under gdb gave none (no
    graphics device at its start, for one)."""
    gdb = ["gdb", "-q", "-batch", "-ex", "set pagination off", "-ex", "handle SIGPIPE nostop noprint",
           "-ex", "run", "-ex", "bt 25", "--args"] + command
    backtrace = []
    for attempt in range(NO_DEVICE_TRIES):
        try:
            out = subprocess.run(gdb, capture_output=True, text=True, errors="replace", timeout=timeout, cwd=workdir,
                                 env=run_env(), start_new_session=True).stdout
        except subprocess.TimeoutExpired:
            return ["(gdb run timed out)"]
        backtrace = [line for line in out.splitlines() if line.startswith("#")]
        if backtrace or NO_DEVICE not in out:
            return backtrace
        time.sleep(1 + attempt)
    return backtrace


def gdb_attach_backtrace(pid):
    try:
        out = subprocess.run(["gdb", "-q", "-batch", "-p", str(pid), "-ex", "thread apply all bt 25"],
                             capture_output=True, text=True, errors="replace", timeout=60).stdout
    except subprocess.TimeoutExpired:
        return []
    return [line for line in out.splitlines() if line.startswith(("#", "Thread "))]


def upload_rate(log_path):
    """The upload rate the program measured at its start, None before the line is written."""
    try:
        with open(log_path, encoding="utf-8", errors="replace") as handle:
            match = UPLOAD_RATE.search(handle.read(16384))
    except OSError:
        return None
    return int(match.group(1)) if match else None


def run_once(command, work, log_path, timeout, record):
    """One start of the program. Returns the exit status, None after the time limit (with a
    backtrace taken through gdb), or "slow" when the program's uploads are in the slow mode: it
    is then stopped at once, since it would crawl through its whole run."""
    with open(log_path, "w") as log:
        process = subprocess.Popen(["stdbuf", "-oL"] + command, stdout=log, stderr=subprocess.STDOUT, cwd=work,
                                   env=run_env(), start_new_session=True)
        deadline = time.monotonic() + timeout
        rate = None
        while True:
            try:
                return process.wait(timeout=0.25)
            except subprocess.TimeoutExpired:
                pass
            if rate is None:
                rate = upload_rate(log_path)
                if rate is not None and rate < SLOW_UPLOAD_LIMIT:
                    os.killpg(process.pid, signal.SIGKILL)
                    process.wait()
                    return "slow"
            if time.monotonic() > deadline:
                if record is not None:
                    record["backtrace"] = gdb_attach_backtrace(process.pid)
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()
                return None


# ---- The table of battle definitions ----

def think_map_table():
    """Field map number of each think file: the words of thinkMapTbl in x1_think_map.c."""
    try:
        text = open(THINK_MAP_SOURCE, encoding="utf-8").read()
    except OSError:
        return {}
    body = re.search(r"thinkMapTbl\[THINK_MAP_COUNT\]\s*=\s*\{([^}]*)\}", text)
    if not body:
        return {}
    words = [int(w, 0) for w in re.findall(r"0x[0-9A-Fa-f]+|\d+", body.group(1))]
    return {index: word for index, word in enumerate(words)}


def read_entry(zscript, pack, key):
    out = subprocess.run([zscript, "cat", pack, key], capture_output=True)
    return out.stdout if out.returncode == 0 else None


def list_battles(args):
    """All battle definitions of the pack, in think file and monster set order. The layout of a
    think file: s16 offset of the monster set table, then 10-byte entries (spawn list offset,
    stage, init, turn start and turn end script offsets) up to a spawn list offset of 0. A
    spawn list has 8-byte entries (character id, position, attack and damage script offsets)
    up to a character id of 0, five at most (entryPhase35)."""
    zscript = os.path.join(os.path.dirname(args.zohar), "..", "tools", "zscript")
    field_maps = think_map_table()
    battles = []
    for think in range(THINK_FILES):
        data = read_entry(zscript, args.pack, THINK_KEY.format(think))
        if not data:
            print(f"think file {think} cannot be read", file=sys.stderr)
            continue

        def s16(offset):
            offset &= ~1
            return struct.unpack_from("<h", data, offset)[0] if 0 <= offset <= len(data) - 2 else 0

        top = s16(0)
        index = 0
        while s16(top + index * 10) != 0:
            spawn, stage, init, turn_start, turn_end = (s16(top + index * 10 + 2 * k) for k in range(5))
            enemies = []
            for slot in range(5):
                chara, position, attack, damage = (s16(spawn + slot * 8 + 2 * k) for k in range(4))
                if chara == 0:
                    break
                enemies.append((chara, position, attack, damage))
            battles.append({
                "id": f"{think}.{index}", "think": think, "set": index, "field_map": field_maps.get(think, ""),
                "stage": stage, "enemies": len(enemies),
                "enemy_charas": " ".join(str(e[0]) for e in enemies),
                "enemy_positions": " ".join(str(e[1]) for e in enemies),
                "init_script": int(init != 0), "turn_start_script": int(turn_start != 0),
                "turn_end_script": int(turn_end != 0), "damage_scripts": sum(1 for e in enemies if e[3]),
            })
            index += 1
    return battles


def write_recording(path, frames, policy=POLICY_DEFAULT):
    """The battle policy as an input recording (see the module text)."""
    step_frames, policy_buttons = POLICIES[policy]
    header = bytearray(84)
    struct.pack_into("<II", header, 0, 0x3143525A, 1)  # "ZRC1", version 1
    header[8:10] = b"x1"
    struct.pack_into("<I", header, 16, RECORDING_RATE)
    data = bytearray(header)
    for frame in range(frames):
        buttons = 0
        if frame >= POLICY_START:
            step, phase = divmod(frame - POLICY_START, step_frames)
            if phase < POLICY_PRESS:
                buttons = policy_buttons[step % len(policy_buttons)]
        record = bytearray(34)
        struct.pack_into("<H", record, 0, buttons)  # port 1: buttons, sticks at rest, connected
        record[2:6] = b"\x80\x80\x80\x80"
        record[14], record[15] = 1, 1
        record[18:22] = b"\x80\x80\x80\x80"  # port 2: not connected
        data += record
    with open(path, "wb") as handle:
        handle.write(data)


# ---- One battle ----

def keep_picture(source, target):
    try:
        from PIL import Image
        with Image.open(source) as picture:
            picture.convert("RGB").resize((256, 224)).save(target, quality=85)
        return target
    except Exception:
        return ""


def choose_captures(work, battle):
    """The capture nearest the middle of the battle (from its first turn to its end) and the
    last capture of the run."""
    shots = sorted((int(m.group(1)), os.path.join(work, name))
                   for name in os.listdir(work) for m in [re.match(r"f(\d+)\.png$", name)] if m)
    if not shots:
        return None, None
    last = shots[-1][1]
    if not battle:
        return shots[len(shots) // 2][1], last
    start = battle.get("first_turn_frame") or battle.get("begin_frame") or 0
    end = battle.get("end_frame") or shots[-1][0]
    middle = (start + end) // 2
    mid = min(shots, key=lambda shot: abs(shot[0] - middle))[1]
    return mid, last


def run_battle(battle_def, args):
    battle_id = battle_def["id"]
    work = os.path.join(args.out, "runs", battle_id)
    command = [args.zohar, "--game", "x1", "--pack", args.pack, "--data-dir", os.path.join(work, "data"),
               "--hidden", "--step", "--frames", str(args.frames), "--replay", args.recording,
               "--game-arg", f"battle={battle_id},quit=1,turns={args.turns}",
               "--report", os.path.join(work, "report.json"),
               "--capture", os.path.join(work, "f%05d.png"), "--capture-every", str(args.capture_every)]
    record = {"id": battle_id, "think": battle_def["think"], "set": battle_def["set"], "outcome": "ok",
              "end": "none", "reason": "", "crash_signal": "", "crash_site": "", "backtrace": [], "attempts": 0}
    log_path = os.path.join(work, "log.txt")
    report = os.path.join(work, "report.json")
    # A start without a graphics device or with the slow upload mode is the machine's doing and
    # says nothing about the battle: start again, a few times of each.
    no_device = slow = 0
    device_lost = False
    while True:
        shutil.rmtree(work, ignore_errors=True)
        os.makedirs(work)
        record["attempts"] += 1
        start = time.monotonic()
        status = run_once(command, work, log_path, args.timeout, record)
        record["seconds"] = round(time.monotonic() - start, 1)
        if status is None and any(word in line for line in record["backtrace"] for word in CRAWL_FRAMES):
            status = "slow"  # the time limit found it copying into the slow upload memory: a crawl
            record["backtrace"] = []
        if status == "slow":
            slow += 1
            if slow < SLOW_UPLOAD_TRIES:
                time.sleep(3 + slow)
                continue
            device_lost = True  # it would crawl through its whole run: the machine's doing as well
            break
        device_lost = (status is not None and status != "slow" and not os.path.exists(report) and
                       any(NO_DEVICE in line for line in x1_sweep.tail(log_path, 60)))
        if device_lost:
            no_device += 1
            if no_device < NO_DEVICE_TRIES:
                time.sleep(1 + no_device)
                continue
        break
    data = None
    if os.path.exists(report):
        with open(report, encoding="utf-8") as handle:
            try:
                data = json.load(handle)
            except json.JSONDecodeError as error:
                record["reason"] = f"report unreadable: {error}"
    battle = (data or {}).get("battle")
    if device_lost:
        # Not the battle's doing: another program held the graphics device. Run it again later.
        record["outcome"] = "no_device"
        record["reason"] = (f"no graphics device in {NO_DEVICE_TRIES} starts" if no_device >= NO_DEVICE_TRIES else
                            f"slow upload mode in {SLOW_UPLOAD_TRIES} starts")
    elif status is None:
        record["outcome"] = "hang"
        record["reason"] = f"still running after {args.timeout} s"
        record["crash_site"] = x1_sweep.first_game_frame(record["backtrace"]) if record["backtrace"] else ""
    elif status < 0 or data is None:
        record["outcome"] = "crash"
        record["crash_signal"] = signal.Signals(-status).name if status < 0 else f"exit {status}"
        record["reason"] = record["crash_signal"]
        if args.gdb:
            record["backtrace"] = gdb_backtrace(command, args.timeout * 2, work)
            record["crash_site"] = x1_sweep.first_game_frame(record["backtrace"])
    if battle:
        record["end"] = {"won": "won", "lost": "lost", "escaped": "escaped", "turn_limit": "turn_limit",
                         "running": "running"}.get(battle["outcome"], battle["outcome"])
    record["log_tail"] = x1_sweep.tail(log_path, 40)
    record["report"] = data
    mid, last = choose_captures(work, battle)
    os.makedirs(os.path.join(args.out, "captures"), exist_ok=True)
    record["capture_mid"] = keep_picture(mid, os.path.join(args.out, "captures", battle_id + "_mid.jpg")) if mid else ""
    record["capture_last"] = (keep_picture(last, os.path.join(args.out, "captures", battle_id + "_last.jpg"))
                              if last else "")
    if data is not None and record["outcome"] == "ok":
        reasons = []
        if not battle or not battle.get("begin_frame") and not battle.get("units"):
            record["outcome"] = "not_started"
            reasons.append("the battle did not begin")
        else:
            if battle["asserts"]["original_bug"] or battle["asserts"]["invariant"]:
                reasons.append("assertion reports")
            if battle["script_faults"]:
                reasons.append(f"{battle['script_faults']} script faults")
            stand_ins = [s for s in data["stand_ins"] if s.get("battle_calls")]
            if stand_ins:
                reasons.append(f"{len(stand_ins)} stand-ins")
            errors = [m for m in data["messages"] if m.get("battle_count") and m["level"] == "error"]
            if errors:
                reasons.append(f"{len(errors)} errors")
            if data["gpu_errors"]:
                reasons.append(f"{data['gpu_errors']} graphics errors")
            if not battle["units"]:
                reasons.append("no units")
            if reasons:
                record["outcome"] = "fault"
        record["reason"] = ", ".join(reasons)
    if record["outcome"] != "ok":
        os.makedirs(os.path.join(args.out, "logs"), exist_ok=True)
        with open(os.path.join(args.out, "logs", battle_id + ".txt"), "w") as handle:
            handle.write(" ".join(command) + "\n\n" + "\n".join(record["log_tail"]) + "\n")
            if record["backtrace"]:
                handle.write("\nbacktrace:\n" + "\n".join(record["backtrace"]) + "\n")
    shutil.rmtree(work, ignore_errors=True)
    return record


# ---- Causes ----

def causes(record):
    """The causes a battle's record shows, as (category, key) pairs. Only what the battle met
    counts: the start of the session in the field is the scene sweep's business."""
    found = set()
    data = record.get("report")
    if record["outcome"] == "crash":
        found.add(("crash site", record["crash_site"] or record["crash_signal"]))
    if record["outcome"] == "hang":
        found.add(("hang site", record["crash_site"] or "?"))
    if record["outcome"] == "not_started":
        found.add(("not started", "the battle did not begin"))
    if not data:
        return found
    for stand_in in data["stand_ins"]:
        if stand_in.get("battle_calls"):
            found.add(("stand-in", stand_in["name"]))
    for message in data["messages"]:
        if not message.get("battle_count"):
            continue
        channel, text = message["channel"], message["text"]
        if "not ported yet" in text:
            continue
        if channel == "assert":
            found.add(("fault report", x1_sweep.normalize(text)))
        elif channel in x1_sweep.RENDER_CHANNELS or any(word in text for word in x1_sweep.RENDER_WORDS):
            found.add(("renderer notice", f"{channel}: {x1_sweep.normalize(text)}"))
        else:
            found.add((f"{message['level']} message", f"{channel}: {x1_sweep.normalize(text)}"))
    for native in data["missing_natives"]:  # of the whole run: the field start calls none (scene sweep)
        found.add(("missing native", native["name"]))
    return found


def compact(counts):
    return " ".join(f"{name}:{count}" for name, count in sorted(counts.items(), key=lambda item: -item[1]))


def result_row(record):
    data = record.get("report") or {}
    battle = data.get("battle") or {}
    row = {key: "" for key in RESULT_FIELDS}
    row.update({
        "outcome": record["outcome"], "end": record["end"], "reason": record["reason"],
        "seconds": record.get("seconds", ""), "crash_signal": record["crash_signal"],
        "crash_site": record["crash_site"], "capture_mid": record.get("capture_mid", ""),
        "capture_last": record.get("capture_last", ""),
    })
    if data:
        row["frames"] = data["frames"]
        row["stand_ins"] = " ".join(f"{s['name']}:{s['battle_calls']}" for s in data["stand_ins"]
                                    if s.get("battle_calls"))
        row["errors"] = sum(m["battle_count"] for m in data["messages"]
                            if m.get("battle_count") and m["level"] == "error")
        row["fault_messages"] = " | ".join(x1_sweep.normalize(m["text"]) for m in data["messages"]
                                           if m["channel"] == "assert" and m.get("battle_count"))[:400]
    if battle:
        units = battle["units"]
        row.update({
            "final_stage": battle["map"], "begin_frame": battle["begin_frame"],
            "first_turn_frame": battle["first_turn_frame"], "end_frame": battle["end_frame"],
            "turns_party": battle["turns"]["party"], "turns_enemies": battle["turns"]["enemies"],
            "units_party": " ".join(str(u["chara"]) for u in units if u["side"] == 0),
            "units_enemies": " ".join(str(u["chara"]) for u in units if u["side"] == 1),
            "commands_party": compact(battle["commands_party"]),
            "commands_enemies": compact(battle["commands_enemies"]),
            "effects_started": battle["effects_started"], "effects_distinct": len(battle["effects"]),
            "battle_messages": battle["messages"], "settlement": battle["settlement"],
            "asserts_original_bug": battle["asserts"]["original_bug"], "asserts_limit": battle["asserts"]["limit"],
            "asserts_invariant": battle["asserts"]["invariant"], "script_faults": battle["script_faults"],
        })
    return row


def battle_key(battle_id):
    think, monster_set = battle_id.split(".")
    return int(think), int(monster_set)


def write_outputs(args, battles, records):
    by_id = {b["id"]: b for b in battles}
    ordered = sorted(records.values(), key=lambda r: battle_key(r["id"]))
    with open(os.path.join(args.out, "battles.csv"), "w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=TABLE_FIELDS + RESULT_FIELDS)
        writer.writeheader()
        for battle in battles:
            row = dict(battle)
            if battle["id"] in records:
                row.update(result_row(records[battle["id"]]))
            writer.writerow(row)
    with open(os.path.join(args.out, "results.csv"), "w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=TABLE_FIELDS + RESULT_FIELDS)
        writer.writeheader()
        for record in ordered:
            row = dict(by_id.get(record["id"], {"id": record["id"]}))
            row.update(result_row(record))
            writer.writerow(row)

    outcomes = collections.Counter(r["outcome"] for r in ordered)
    ends = collections.Counter(r["end"] for r in ordered)
    by_cause = collections.defaultdict(list)
    for record in ordered:
        for cause in causes(record):
            by_cause[cause].append(record)
    reached = [r for r in ordered if r.get("report") and (r["report"].get("battle") or {}).get("units")]

    def total(field):
        return sum(((r["report"]["battle"] or {}).get(field) or 0) for r in reached)

    stages = collections.Counter((r["report"]["battle"] or {}).get("map") for r in reached)
    settlement = sum(1 for r in reached if r["report"]["battle"].get("settlement"))
    lines = [
        f"Battle sweep of Episode I: {len(ordered)} of {len(battles)} battle definitions, "
        f"at most {args.frames} frames and {args.turns} turns each",
        "outcomes: " + ", ".join(f"{k} {outcomes.get(k, 0)}" for k in ("ok", "fault", "crash", "hang", "not_started",
                                                                      "no_device")),
        "ends: " + ", ".join(f"{k} {ends.get(k, 0)}" for k in ("won", "lost", "escaped", "turn_limit", "running",
                                                                  "none")),
        f"settlement screen reached: {settlement}, stages loaded: {len(stages)}, "
        f"turns: party {sum(r['report']['battle']['turns']['party'] for r in reached)} "
        f"enemies {sum(r['report']['battle']['turns']['enemies'] for r in reached)}, "
        f"effects started {total('effects_started')}, battle messages {total('messages')}",
        "", "Causes, by the number of battles each one blocks: [battles that met it and did not end ok]",
        "then all battles that met it.", ""]

    def not_ok(hit):
        return sum(1 for r in hit if r["outcome"] != "ok")

    order = sorted(by_cause.items(), key=lambda item: (-not_ok(item[1]), -len(item[1]), item[0]))
    lines.append("== All causes ==")
    for (category, key), hit in order:
        lines.append(f"[{not_ok(hit):4d}] {len(hit):4d}  {category}: {key}")
    categories = collections.OrderedDict()
    for (category, key), hit in order:
        categories.setdefault(category, []).append((key, hit))
    for category, items in categories.items():
        lines += ["", f"== {category} =="]
        for key, hit in items:
            sample = " ".join(r["id"] for r in hit[:10]) + (" ..." if len(hit) > 10 else "")
            lines.append(f"[{not_ok(hit):4d}] {len(hit):4d}  {key}\n              {sample}")
    with open(os.path.join(args.out, "summary.txt"), "w") as handle:
        handle.write("\n".join(lines) + "\n")
    contact_sheets(args, ordered)
    return outcomes, ends


def contact_sheets(args, records, per_sheet=10, columns=2):
    """Each battle is a pair of cells, its middle frame and its last frame."""
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        return
    folder = os.path.join(args.out, "sheets")
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    cell_w, cell_h, label = 256, 224, 28
    pair_w = cell_w * 2 + 8
    colours = {"ok": (40, 160, 60), "fault": (220, 170, 0), "crash": (210, 40, 40), "hang": (150, 60, 200),
               "not_started": (120, 120, 120), "no_device": (60, 60, 160)}
    for sheet in range(0, len(records), per_sheet):
        chunk = records[sheet:sheet + per_sheet]
        rows = (len(chunk) + columns - 1) // columns
        image = Image.new("RGB", (columns * pair_w, rows * (cell_h + label)), (24, 24, 24))
        draw = ImageDraw.Draw(image)
        for index, record in enumerate(chunk):
            x, y = (index % columns) * pair_w, (index // columns) * (cell_h + label)
            for offset, key in ((0, "capture_mid"), (cell_w, "capture_last")):
                path = record.get(key)
                if path and os.path.exists(path):
                    with Image.open(path) as picture:
                        image.paste(picture.convert("RGB").resize((cell_w, cell_h)), (x + offset, y + label))
                else:
                    draw.text((x + offset + 10, y + label + 100), "no picture", fill=(200, 200, 200))
            colour = colours.get(record["outcome"], (128, 128, 128))
            draw.rectangle([x, y, x + 2 * cell_w - 1, y + label - 1], fill=colour)
            battle = (record.get("report") or {}).get("battle") or {}
            enemies = " ".join(str(u["chara"]) for u in battle.get("units", []) if u["side"] == 1)
            draw.text((x + 4, y + 2), f"{record['id']} stage {battle.get('map', '?')} enemies {enemies}"[:80],
                      fill=(0, 0, 0))
            turns = battle.get("turns") or {}
            draw.text((x + 4, y + 14),
                      f"{record['outcome']} {record['end']} turns {turns.get('party', 0)}/{turns.get('enemies', 0)} "
                      f"{record['reason']}"[:80], fill=(0, 0, 0))
        image.save(os.path.join(folder, f"sheet_{sheet // per_sheet + 1:03d}.jpg"), quality=80)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--zohar", default=os.path.join(ROOT, "build", "dev", "app", "zohar"))
    parser.add_argument("--pack", default=os.path.join(ROOT, "out", "x1", "main.zpk"))
    parser.add_argument("--out", default=os.path.join(tempfile.gettempdir(), "x1-battlesweep"))
    parser.add_argument("--ids", default="", help="comma separated battle ids (68.0,0.5)")
    parser.add_argument("--ids-file", default="", help="a file with one battle id per line")
    parser.add_argument("--think", default="", help="comma separated think file numbers: all their battles")
    parser.add_argument("--redo", action="store_true", help="run battles that already have a record again")
    parser.add_argument("--jobs", type=int, default=MAX_JOBS)
    parser.add_argument("--frames", type=int, default=3000, help="frames of a run at most (100 s of game)")
    parser.add_argument("--turns", type=int, default=16, help="turns of both sides before the run ends")
    parser.add_argument("--capture-every", type=int, default=50, help="frames between captures of a run")
    parser.add_argument("--timeout", type=int, default=60, help="seconds before a run counts as a hang")
    parser.add_argument("--no-gdb", dest="gdb", action="store_false", help="no backtraces")
    parser.add_argument("--policy", default=POLICY_DEFAULT, choices=sorted(POLICIES), help="the input policy")
    parser.add_argument("--report-only", action="store_true", help="only rebuild the tables, summary and sheets")
    args = parser.parse_args()
    args.jobs = max(1, min(args.jobs, MAX_JOBS))
    args.out = os.path.abspath(args.out)
    args.pack = os.path.abspath(args.pack)
    os.makedirs(os.path.join(args.out, "captures"), exist_ok=True)
    args.recording = os.path.join(args.out, "input.zrec")
    write_recording(args.recording, args.frames + 1, args.policy)

    battles = list_battles(args)
    known = {b["id"]: b for b in battles}
    wanted = battles
    ids = [i.strip() for i in args.ids.split(",") if i.strip()]
    if args.ids_file:
        with open(args.ids_file) as handle:
            ids += [line.strip() for line in handle if line.strip() and not line.startswith("#")]
    thinks = {int(t) for t in args.think.split(",") if t.strip()}
    if ids or thinks:
        unknown = [i for i in ids if i not in known]
        if unknown:
            print("not battle definitions of the pack: " + " ".join(unknown), file=sys.stderr)
        wanted = [b for b in battles if b["id"] in ids or b["think"] in thinks]

    results_path = os.path.join(args.out, "results.jsonl")
    records = {}
    if os.path.exists(results_path):
        with open(results_path, encoding="utf-8") as handle:
            for line in handle:
                if line.strip():
                    record = json.loads(line)
                    records[record["id"]] = record
    todo = [] if args.report_only else [b for b in wanted if args.redo or b["id"] not in records]
    print(f"{len(battles)} battle definitions in the pack, {len(wanted)} asked, {len(todo)} to run, "
          f"{args.jobs} at a time", flush=True)

    lock = threading.Lock()
    started = time.monotonic()
    done = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        futures = {pool.submit(run_battle, battle, args): battle for battle in todo}
        try:
            for future in concurrent.futures.as_completed(futures):
                record = future.result()
                with lock:
                    records[record["id"]] = record
                    with open(results_path, "a", encoding="utf-8") as handle:
                        handle.write(json.dumps(record) + "\n")
                    done += 1
                print(f"[{done}/{len(todo)}] {record['id']}: {record['outcome']} {record['end']} {record['reason']} "
                      f"({record.get('seconds', '?')} s)", flush=True)
        except KeyboardInterrupt:
            for future in futures:
                future.cancel()
            raise
    with open(results_path + ".tmp", "w", encoding="utf-8") as handle:
        for record in records.values():
            handle.write(json.dumps(record) + "\n")
    os.replace(results_path + ".tmp", results_path)
    shutil.rmtree(os.path.join(args.out, "runs"), ignore_errors=True)
    outcomes, ends = write_outputs(args, battles, records)
    print(f"{len(records)} records: " + ", ".join(f"{k} {v}" for k, v in sorted(outcomes.items())) + "; ends: " +
          ", ".join(f"{k} {v}" for k, v in sorted(ends.items())) +
          f", {time.monotonic() - started:.0f} s. Results in {args.out}")


if __name__ == "__main__":
    main()
