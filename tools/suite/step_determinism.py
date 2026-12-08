#!/usr/bin/env python3
"""Checks that a step run draws the same pictures and ends in the same game state every time, also
while the machine is busy, and optionally runs high-frame-rate smoothness and step-layer audits.

    step_determinism.py --zohar BIN [--data DIR] [--scenes battle,field] [--copies 2]
                        [--repeat 1] [--rate default|120|240] [--frames N] [--no-load]
                        [--step-scan | --step-scan-blocks] [--check-pose] [--check-freeze]
                        [--compare-default] [--all-checks] [--work DIR] [--keep]

A step run (--step) advances by logic frames and pictures without the clock, so its pictures
(--picture-hashes: one hash of the game picture per frame, alpha included) must not depend on how
fast the machine is, and neither may the game's memory at the end (--state-hash), which holds
what the pictures do not show. Each scene first runs once alone, hidden, as the reference. Then COPIES copies
run at once, REPEAT times over, beside a load: the same program playing in real time, as fast as it
can, at 1440 lines with the dynamic shadows, which keeps the graphics card busy and takes the
mappable window of video memory the way another program on the desktop does. Every hash file is
compared with the reference, picture by picture, and the state at the end with the reference's.
Each copy has a data folder of its own. Three
game processes run at once at most (two copies and the load).

The faults this finds are of the kind that once made single pixels differ by one step when a
hidden run presented its pictures while another program kept the card busy, or that made a frame
depend on when the render thread finished the frame before, or that left the bytes of a cancelled
file read in the game's memory as far as the read had come.

Optional high-frame-rate checks (for rates above the game's logic rate, e.g. --rate 120 or 240):
    --step-scan         Sets ZOHAR_STEP_SCAN=1 on the reference run and fails if any model or
                        camera moves only once per logic frame instead of on every picture
    --step-scan-blocks  Sets ZOHAR_STEP_SCAN=2 (per-block granularity) on the reference run
    --check-pose        Sets X2_STEP_POSE=1 / X3_STEP_POSE=1 on the reference run and fails on
                        any end-of-logic-frame pose mismatch across all tracked step systems
    --check-freeze      Runs an extra pass with X1/X2/X3_STEP_FREEZE=1 (magenta clear, sub-frame
                        time frozen) and verifies every picture of a logic frame hashes identically
    --compare-default   Runs an extra reference at default (30 Hz) rate and verifies that end
                        logic-frames and game memory match the high-frame-rate reference
    --all-checks        Enables --step-scan, --check-pose, --check-freeze, and --compare-default

The scenes (DIR is the folder of the converted packs, out by default, with x1/main.zpk,
x2/main.zpk and x3/main.zpk):
    battle      Episode II, the battle of scene 6313 (battle 6309 with the pilot, quits at its end),
                1500 frames
    shadows     Episode II, scene 1010 with the dynamic shadows and the lighting per pixel, 300 frames
    field       Episode II, the recording x2/first-field-start.zrec (the title, New Game and the first
                scenes), 1200 frames
    x1          Episode I, the recording x1/session-backup/zone1/zone1.zrec, 2000 frames
    outputs     Episode II, the battle of scene 6313 to its end at 240 pictures a second (whatever
                --rate says) with the renderer's extra outputs drawn (--capture-outputs, as the
                temporal anti-aliasing asks for them): the work they add to the render thread must
                change neither the pictures nor the game. About 18000 frames, half a minute a run
    x3-field    Episode III, field scene 1040 (idle player/hair, patrolling enemies, save point,
                effects), 600 frames
    x3-event    Episode III, opening event scene 7000 (event cameras, actors, lighting/fog tracks,
                effects, fades), 1200 frames
    x3-battle   Episode III, the battle of scene 1040 (formation 17 with the pilot, quits at its
                end), 1500 frames
    x3-shadows  Episode III, scene 1040 with the dynamic shadows and the lighting per pixel, 300 frames
    x3-title    Episode III, boot logos, credit slide fades and title screen, 900 frames
    x3-outputs  Episode III, the battle of scene 1040 (formation 17 with the pilot, quits at its
                end) at 240 pictures a second (whatever --rate says) with --capture-outputs

Scene groups accepted by --scenes:
    x2          battle,shadows,field
    x2-all      battle,shadows,field,outputs
    x3          x3-field,x3-event,x3-battle,x3-shadows,x3-title
    x3-all      x3-field,x3-event,x3-battle,x3-shadows,x3-title,x3-outputs

--frames sets the frames of every scene. The defaults take about two minutes on a desktop machine
(battle and field, two copies with the load).

Exit status: 0 when every copy and enabled check of every scene passed, 1 when one differs or a
run or check failed, 2 when the program, data, or arguments are invalid. The hash files and logs
stay in WORK (a temporary folder by default) with --keep, for a closer look at the first differing
picture (--capture-frames of the program).
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import time

# name: (pack, arguments, frames, the frame rate the scene always runs at or None for --rate)
SCENES = {
    "battle": ("x2/main.zpk", ["--game", "x2", "--no-input", "--game-arg", "scene=6313",
                               "--game-arg", "battle=6309,pilot=1,quit=1"], 1500, None),
    "shadows": ("x2/main.zpk", ["--game", "x2", "--game-arg", "scene=1010", "--set", "video.shadows=dynamic",
                                "--set", "video.lighting=pixel"], 300, None),
    "field": ("x2/main.zpk", ["--game", "x2", "--replay", "{data}/x2/first-field-start.zrec"], 1200, None),
    "x1": ("x1/main.zpk", ["--game", "x1", "--replay", "{data}/x1/session-backup/zone1/zone1.zrec"], 2000, None),
    "outputs": ("x2/main.zpk", ["--game", "x2", "--no-input", "--game-arg", "scene=6313",
                                "--game-arg", "battle=6309,pilot=1,quit=1", "--capture-outputs"], 20000, "240"),
    "x3-field": ("x3/main.zpk", ["--game", "x3", "--no-input", "--game-arg", "scene=1040"], 600, None),
    "x3-event": ("x3/main.zpk", ["--game", "x3", "--no-input", "--game-arg", "scene=7000"], 1200, None),
    "x3-battle": ("x3/main.zpk", ["--game", "x3", "--no-input", "--game-arg", "scene=1040",
                                  "--game-arg", "battle=17,pilot=1,quit=1"], 1500, None),
    "x3-shadows": ("x3/main.zpk", ["--game", "x3", "--no-input", "--game-arg", "scene=1040",
                                   "--set", "video.shadows=dynamic", "--set", "video.lighting=pixel"], 300, None),
    "x3-title": ("x3/main.zpk", ["--game", "x3", "--no-input"], 900, None),
    "x3-outputs": ("x3/main.zpk", ["--game", "x3", "--no-input", "--game-arg", "scene=1040",
                                   "--game-arg", "battle=17,pilot=1,quit=1", "--capture-outputs"], 20000, "240"),
}

SCENE_GROUPS = {
    "x2": ["battle", "shadows", "field"],
    "x2-all": ["battle", "shadows", "field", "outputs"],
    "x3": ["x3-field", "x3-event", "x3-battle", "x3-shadows", "x3-title"],
    "x3-all": ["x3-field", "x3-event", "x3-battle", "x3-shadows", "x3-title", "x3-outputs"],
}

POSE_ENV = {
    "x2": "X2_STEP_POSE",
    "x3": "X3_STEP_POSE",
}

FREEZE_ENV = {
    "x1": "X1_STEP_FREEZE",
    "x2": "X2_STEP_FREEZE",
    "x3": "X3_STEP_FREEZE",
}


def expand_scenes(spec):
    """Expands scene names and groups while preserving order and removing duplicates."""
    names = []
    seen = set()
    for token in spec.split(","):
        token = token.strip()
        if not token:
            continue
        items = SCENE_GROUPS.get(token, [token])
        for item in items:
            if item not in seen:
                seen.add(item)
                names.append(item)
    return names


def scene_game(name):
    """The --game identifier (x1, x2, x3) of a scene."""
    scene_args = SCENES[name][1]
    for i, arg in enumerate(scene_args):
        if arg == "--game" and i + 1 < len(scene_args):
            return scene_args[i + 1]
    return None


def load_picture_rows(path):
    """The (picture_frame, logic_frame, hash) tuples written by --picture-hashes."""
    rows = []
    with open(path) as f:
        for line in f:
            fields = line.split()
            if len(fields) >= 3:
                rows.append((int(fields[0]), int(fields[1]), fields[2]))
    return rows


def load_hashes(path):
    """The picture hashes of a run by frame number."""
    return {pic: digest for pic, _, digest in load_picture_rows(path)}


def load_state_fields(path):
    """All key=value fields printed by --state-hash at the end of a log, or None."""
    with open(path) as f:
        for line in f:
            if line.startswith("state-hash "):
                return dict(field.split("=", 1) for field in line.split()[1:] if "=" in field)
    return None


def load_state(path):
    """The frames and the hash of the game memory that --state-hash printed at the end, or None."""
    fields = load_state_fields(path)
    if fields is None:
        return None
    return fields.get("frames"), fields.get("memory")


def parse_step_scan(path):
    """The reported logic-rate count and detail lines from ZOHAR_STEP_SCAN, or (None, []) when absent."""
    count = None
    details = []
    prefix = "[step scan] "
    suffix = " values moved at the logic rate"
    with open(path) as f:
        for raw in f:
            line = raw.strip()
            if not line.startswith(prefix):
                continue
            body = line[len(prefix):]
            if body.endswith(suffix):
                head = body[:-len(suffix)]
                if head.isdigit():
                    count = int(head)
                    continue
            details.append(body)
    return count, details


def parse_step_pose(path):
    """The mismatch lines and periodic check counts printed by X2_STEP_POSE / X3_STEP_POSE."""
    mismatches = []
    checks = {}
    prefix = "step pose: "
    with open(path) as f:
        for raw in f:
            line = raw.strip()
            if not line.startswith(prefix):
                continue
            body = line[len(prefix):]
            if " checks of the " in body:
                count_text, system = body.split(" checks of the ", 1)
                if count_text.isdigit():
                    checks[system] = max(checks.get(system, 0), int(count_text))
            else:
                mismatches.append(body)
    return mismatches, checks


def check_freeze_hashes(rows):
    """Under X*_STEP_FREEZE=1, every picture of a logic frame must match its first picture.
    Returns (multi_picture_logic_frames, differing) where differing lists (logic, first_pic, bad_pic)."""
    by_logic = {}
    for pic, logic, digest in rows:
        if logic > 0:
            by_logic.setdefault(logic, []).append((pic, digest))
    multi = 0
    differing = []
    for logic in sorted(by_logic):
        entries = by_logic[logic]
        if len(entries) <= 1:
            continue
        multi += 1
        first_pic, expected = entries[0]
        for pic, digest in entries[1:]:
            if digest != expected:
                differing.append((logic, first_pic, pic))
                break
    return multi, differing


def scene_rate(args, name):
    return SCENES[name][3] or args.rate


def available_memory_gib():
    try:
        with open("/proc/meminfo") as f:
            for line in f:
                if line.startswith("MemAvailable:"):
                    return int(line.split()[1]) / (1024 * 1024)
    except OSError:
        pass
    return None


LOAD_COMMON_ARGS = ["--hidden", "--set", "video.resolution=1440p", "--set", "video.aspect=32:9",
                    "--set", "video.lighting=pixel", "--set", "video.shadows=dynamic",
                    "--set", "video.shadow_quality=high", "--set", "video.frame_rate=unlimited",
                    "--vsync", "off", "--no-present"]

LOAD_ARGS = ["--game", "x2", "--game-arg", "scene=1010"] + LOAD_COMMON_ARGS

LOAD_SPECS = {
    "x2": ("x2/main.zpk", LOAD_ARGS),
    "x3": ("x3/main.zpk", ["--game", "x3", "--game-arg", "scene=1040"] + LOAD_COMMON_ARGS),
}


def choose_load(args, name):
    """Picks the real-time GPU load matching the scene's game, falling back if its pack is absent."""
    order = ["x3", "x2"] if scene_game(name) == "x3" else ["x2", "x3"]
    for game in order:
        rel_pack, load_args = LOAD_SPECS[game]
        pack = os.path.join(args.data, rel_pack)
        if os.path.isfile(pack):
            return pack, load_args
    return None


def start_load(args, name, work):
    """Starts the program playing in real time as fast as it can, or nothing with --no-load."""
    if args.no_load:
        return None
    spec = choose_load(args, name)
    if spec is None:
        return None
    pack, load_args = spec
    data_dir = os.path.join(work, "load.data")
    os.makedirs(data_dir, exist_ok=True)
    log = open(os.path.join(work, "load.log"), "w")
    process = subprocess.Popen([args.zohar, "--pack", pack, "--data-dir", data_dir] + load_args,
                               stdout=log, stderr=subprocess.STDOUT,
                               env=dict(os.environ, SDL_AUDIODRIVER="dummy"))
    time.sleep(8)  # its start, so that the copies run while it draws
    return process, log, data_dir


def stop_load(load):
    if not load:
        return
    process, log, data_dir = load
    process.terminate()
    try:
        process.wait(timeout=30)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()
    log.close()
    shutil.rmtree(data_dir, ignore_errors=True)


def run_copies(args, name, round_index, work, copies, rate_override=None, extra_env=None, tag=None):
    """Starts copies of a scene at once and waits for them. Gives the hash files and the
    failures."""
    pack, scene_args, frames, _ = SCENES[name]
    rate = rate_override if rate_override is not None else scene_rate(args, name)
    frames = args.frames or frames
    command = [args.zohar, "--pack", os.path.join(args.data, pack), "--hidden", "--step", "--state-hash",
               "--frames", str(frames)]
    command += [a.replace("{data}", args.data) for a in scene_args]
    if rate != "default":
        command += ["--set", "video.frame_rate=" + rate]
    environment = dict(os.environ, SDL_AUDIODRIVER="dummy")
    if extra_env:
        for key, value in extra_env.items():
            if value is None:
                environment.pop(key, None)
            else:
                environment[key] = value
    runs = []
    for copy in range(copies):
        if tag is not None:
            suffix = tag if copies == 1 else "%s-c%d" % (tag, copy + 1)
            stem = os.path.join(work, "%s-%s-%s" % (name, rate, suffix))
        else:
            stem = os.path.join(work, "%s-%s-r%d-c%d" % (name, rate, round_index, copy + 1))
        data_dir = stem + ".data"
        os.makedirs(data_dir, exist_ok=True)
        log = open(stem + ".log", "w")
        process = subprocess.Popen(command + ["--data-dir", data_dir, "--picture-hashes", stem + ".hashes"],
                                   stdout=log, stderr=subprocess.STDOUT, env=environment)
        runs.append((process, log, stem, data_dir))
    hash_files, failures = [], []
    for process, log, stem, data_dir in runs:
        try:
            status = process.wait(timeout=args.timeout)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
            status = "timeout"
        log.close()
        shutil.rmtree(data_dir, ignore_errors=True)
        # A battle that quits at its end ends the run with status 2 before the frames: the
        # pictures drawn until then are compared all the same.
        if status not in (0, 2) or not os.path.exists(stem + ".hashes"):
            failures.append("%s: exit %s (log %s.log)" % (os.path.basename(stem), status, stem))
        else:
            hash_files.append(stem + ".hashes")
    return hash_files, failures


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--zohar", required=True, help="the program")
    parser.add_argument("--data", default="out", help="the folder of the converted packs and recordings")
    parser.add_argument("--scenes", default="battle,field",
                        help="comma-separated scenes or groups (groups: %s)" % ", ".join(SCENE_GROUPS))
    parser.add_argument("--copies", type=int, default=2)
    parser.add_argument("--no-load", action="store_true", help="run the copies without the load")
    parser.add_argument("--repeat", type=int, default=1)
    parser.add_argument("--rate", default="default", help="default, 60, 120, 144, 165 or 240 (video.frame_rate)")
    parser.add_argument("--frames", type=int, default=0)
    parser.add_argument("--timeout", type=int, default=600, help="seconds a run may take")
    parser.add_argument("--step-scan", action="store_true",
                        help="run ZOHAR_STEP_SCAN=1 on the reference and fail if values move at the logic rate")
    parser.add_argument("--step-scan-blocks", action="store_true",
                        help="run ZOHAR_STEP_SCAN=2 (per block) on the reference and fail on logic-rate motion")
    parser.add_argument("--check-pose", action="store_true",
                        help="run X2_STEP_POSE=1 / X3_STEP_POSE=1 on the reference and fail on pose mismatches")
    parser.add_argument("--check-freeze", action="store_true",
                        help="run X1/X2/X3_STEP_FREEZE=1 and verify every sub-frame of a logic frame matches")
    parser.add_argument("--compare-default", action="store_true",
                        help="compare end logic-frames and game memory against a default (30 Hz) run")
    parser.add_argument("--all-checks", action="store_true",
                        help="enable --step-scan, --check-pose, --check-freeze, and --compare-default")
    parser.add_argument("--work", help="the folder of the hash files and logs")
    parser.add_argument("--keep", action="store_true", help="keep the hash files and logs")
    args = parser.parse_args()

    if args.all_checks:
        if not args.step_scan_blocks:
            args.step_scan = True
        args.check_pose = True
        args.check_freeze = True
        args.compare_default = True
    step_scan_level = 2 if args.step_scan_blocks else (1 if args.step_scan else 0)
    hfr_checks = step_scan_level > 0 or args.check_pose or args.check_freeze or args.compare_default

    names = expand_scenes(args.scenes)
    if not names:
        print("no scenes selected")
        return 2
    for name in names:
        if name not in SCENES:
            print("unknown scene %s (known: %s; groups: %s)" %
                  (name, ", ".join(SCENES), ", ".join(SCENE_GROUPS)))
            return 2
    if not os.path.isfile(args.zohar):
        print("no program at %s" % args.zohar)
        return 2
    for name in names:
        pack = os.path.join(args.data, SCENES[name][0])
        if not os.path.isfile(pack):
            print("no game data at %s: the scene %s cannot run" % (pack, name))
            return 2
        if not args.no_load and args.copies > 0 and args.repeat > 0 and choose_load(args, name) is None:
            print("no game data for the real-time load (x2/main.zpk or x3/main.zpk); pass --no-load")
            return 2
    if hfr_checks and all(scene_rate(args, name) == "default" for name in names):
        print("high-frame-rate checks require --rate above default (e.g. --rate 120 or 240)")
        return 2

    memory = available_memory_gib()
    processes = max(args.copies, 1) + (0 if args.no_load or args.copies <= 0 else 1)
    if memory is not None and memory < 1.5 * processes:
        print("warning: %.1f GiB of memory available for %d game processes at once" % (memory, processes))

    work = args.work or tempfile.mkdtemp(prefix="step-determinism-")
    os.makedirs(work, exist_ok=True)
    temporary = not args.work
    all_same = True
    for name in names:
        reference = None
        reference_fields = None
        started = time.time()
        compared = 0
        rate = scene_rate(args, name)
        game = scene_game(name)
        ref_env = {}
        if step_scan_level > 0 and rate != "default":
            ref_env["ZOHAR_STEP_SCAN"] = str(step_scan_level)
        if args.check_pose and rate != "default" and game in POSE_ENV:
            ref_env[POSE_ENV[game]] = "1"
        if args.check_freeze and game in FREEZE_ENV:
            ref_env[FREEZE_ENV[game]] = None

        hash_files, failures = run_copies(args, name, 0, work, 1, extra_env=ref_env or None)
        for failure in failures:
            print("%s: the reference run failed: %s" % (name, failure))
            all_same = False
        if hash_files:
            ref_log = hash_files[0][:-len(".hashes")] + ".log"
            reference_fields = load_state_fields(ref_log)
            ref_state = (reference_fields.get("frames"), reference_fields.get("memory")) if reference_fields else None
            reference = (hash_files[0], load_hashes(hash_files[0]), ref_state)
            if reference[2] is None:
                print("%s: the reference run printed no state at its end" % name)
                all_same = False
            if step_scan_level > 0 and rate != "default":
                scan_count, scan_details = parse_step_scan(ref_log)
                if scan_count is None:
                    all_same = False
                    print("%s: ZOHAR_STEP_SCAN=%d printed no report in %s" %
                          (name, step_scan_level, os.path.basename(ref_log)))
                elif scan_count > 0:
                    all_same = False
                    print("%s: step scan found %d values moving at the logic rate:" % (name, scan_count))
                    for detail in scan_details[:20]:
                        print("  [step scan] %s" % detail)
                    if len(scan_details) > 20:
                        print("  ... and %d more (see %s)" % (len(scan_details) - 20, ref_log))
                else:
                    print("%s: step scan OK (0 values moved at the logic rate)" % name)
            if args.check_pose and rate != "default" and game in POSE_ENV:
                mismatches, pose_checks = parse_step_pose(ref_log)
                if mismatches:
                    all_same = False
                    print("%s: pose check found %d mismatches:" % (name, len(mismatches)))
                    for mismatch in mismatches[:10]:
                        print("  step pose: %s" % mismatch)
                    if len(mismatches) > 10:
                        print("  ... and %d more (see %s)" % (len(mismatches) - 10, ref_log))
                elif not pose_checks:
                    all_same = False
                    print("%s: pose check printed no check counts in %s" % (name, os.path.basename(ref_log)))
                else:
                    summary = ", ".join("%s>=%d" % (sys_name, count) for sys_name, count in sorted(pose_checks.items()))
                    print("%s: pose check OK (0 mismatches, %s)" % (name, summary))

        copy_env = {}
        if step_scan_level > 0:
            copy_env["ZOHAR_STEP_SCAN"] = None
        if args.check_pose and game in POSE_ENV:
            copy_env[POSE_ENV[game]] = None
        if args.check_freeze and game in FREEZE_ENV:
            copy_env[FREEZE_ENV[game]] = None

        for round_index in range(args.repeat if reference and args.copies > 0 else 0):
            load = start_load(args, name, work)
            try:
                hash_files, failures = run_copies(args, name, round_index + 1, work, args.copies,
                                                  extra_env=copy_env or None)
            finally:
                stop_load(load)
            for failure in failures:
                print("%s: %s" % (name, failure))
                all_same = False
            for path in hash_files:
                hashes = load_hashes(path)
                compared += 1
                differing = sorted(k for k in reference[1] if k in hashes and hashes[k] != reference[1][k])
                if hashes.keys() != reference[1].keys() or differing:
                    all_same = False
                    print("%s: %s differs from %s: %d and %d pictures, %d differ, the first %s" %
                          (name, os.path.basename(path), os.path.basename(reference[0]), len(hashes),
                           len(reference[1]), len(differing), differing[:8]))
                state = load_state(path[:-len(".hashes")] + ".log")
                if state != reference[2]:
                    all_same = False
                    print("%s: %s ends in another state than %s: frames and game memory %s, the reference's %s" %
                          (name, os.path.basename(path), os.path.basename(reference[0]), state, reference[2]))

        if args.check_freeze and rate != "default" and game in FREEZE_ENV:
            freeze_env = {"ZOHAR_STEP_SCAN": None, FREEZE_ENV[game]: "1"}
            if game in POSE_ENV:
                freeze_env[POSE_ENV[game]] = None
            freeze_hashes, freeze_failures = run_copies(args, name, 0, work, 1, extra_env=freeze_env, tag="freeze")
            for failure in freeze_failures:
                print("%s: freeze check failed: %s" % (name, failure))
                all_same = False
            if freeze_hashes:
                multi, differing = check_freeze_hashes(load_picture_rows(freeze_hashes[0]))
                if multi == 0:
                    all_same = False
                    print("%s: freeze check saw no multi-picture logic frames at rate %s" % (name, rate))
                elif differing:
                    all_same = False
                    print("%s: freeze check failed: %d of %d multi-picture logic frames differed, first %s" %
                          (name, len(differing), multi, differing[:8]))
                else:
                    print("%s: freeze check OK (%d multi-picture logic frames identical)" % (name, multi))

        if args.compare_default and rate != "default" and reference_fields:
            default_env = {"ZOHAR_STEP_SCAN": None}
            if game in POSE_ENV:
                default_env[POSE_ENV[game]] = None
            if game in FREEZE_ENV:
                default_env[FREEZE_ENV[game]] = None
            compare_fields = reference_fields
            if game == "x1":
                default_env["X1_STEP_PLAYER_WHOLE"] = "1"
                hfr_hashes, hfr_failures = run_copies(args, name, 0, work, 1, extra_env=default_env, tag="hfr-whole")
                for failure in hfr_failures:
                    print("%s: high-frame-rate whole-player run failed: %s" % (name, failure))
                    all_same = False
                compare_fields = None
                if hfr_hashes:
                    compare_fields = load_state_fields(hfr_hashes[0][:-len(".hashes")] + ".log")
                    if not compare_fields:
                        all_same = False
                        print("%s: high-frame-rate whole-player run printed no state at its end" % name)
            default_hashes, default_failures = run_copies(args, name, 0, work, 1, rate_override="default",
                                                          extra_env=default_env, tag="default")
            for failure in default_failures:
                print("%s: default-rate comparison run failed: %s" % (name, failure))
                all_same = False
            if default_hashes and compare_fields:
                default_log = default_hashes[0][:-len(".hashes")] + ".log"
                default_fields = load_state_fields(default_log)
                if not default_fields:
                    all_same = False
                    print("%s: default-rate run printed no state at its end" % name)
                else:
                    hfr_logic = (compare_fields.get("logic-frames"), compare_fields.get("memory"))
                    def_logic = (default_fields.get("logic-frames"), default_fields.get("memory"))
                    if hfr_logic != def_logic:
                        all_same = False
                        print("%s: rate %s diverges from default rate: logic-frames and game memory %s, default's %s" %
                              (name, rate, hfr_logic, def_logic))
                    else:
                        print("%s: cross-rate state OK (logic-frames=%s, memory=%s matches default)" %
                              (name, hfr_logic[0], hfr_logic[1]))

        pictures = len(reference[1]) if reference else 0
        print("%s at rate %s: %d runs of %d pictures and their end states compared with the reference, %.0f s" %
              (name, rate, compared, pictures, time.time() - started))
    if args.keep or not all_same or not temporary:
        print("hash files and logs in %s" % work)
    else:
        shutil.rmtree(work, ignore_errors=True)
    if hfr_checks:
        print("all runs and high-frame-rate checks passed" if all_same else "determinism or high-frame-rate checks failed")
    else:
        print("all runs drew the same pictures and ended in the same state" if all_same else "the runs differ")
    return 0 if all_same else 1


if __name__ == "__main__":
    sys.exit(main())
