#!/usr/bin/env python3
"""Checks that a step run draws the same pictures and ends in the same game state every time, also
while the machine is busy.

    step_determinism.py --zohar BIN [--data DIR] [--scenes battle,field] [--copies 2]
                        [--repeat 1] [--rate default|120|240] [--frames N] [--no-load]
                        [--work DIR] [--keep]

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

The scenes (DIR is the folder of the converted packs, out by default, with x2/main.zpk and
x1/main.zpk):
    battle   Episode II, the battle of scene 6313 (battle 6309 with the pilot, quits at its end),
             1500 frames
    shadows  Episode II, scene 1010 with the dynamic shadows and the lighting per pixel, 300 frames
    field    Episode II, the recording x2/first-field-start.zrec (the title, New Game and the first
             scenes), 1200 frames
    x1       Episode I, the recording x1/session-backup/zone1/zone1.zrec, 2000 frames
    outputs  Episode II, the battle of scene 6313 to its end at 240 pictures a second (whatever
             --rate says) with the renderer's extra outputs drawn (--capture-outputs, as the
             temporal anti-aliasing asks for them): the work they add to the render thread must
             change neither the pictures nor the game. About 18000 frames, half a minute a run
--frames sets the frames of every scene. The defaults take about two minutes on a desktop machine
(battle and field, two copies with the load).

Exit status: 0 when every copy of every scene drew the same pictures, 1 when one differs or a
run failed, 2 when the program or the data is missing. The hash files and logs stay in WORK
(a temporary folder by default) with --keep, for a closer look at the first differing picture
(--capture-frames of the program).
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
}


def load_hashes(path):
    """The picture hashes of a run by frame number."""
    hashes = {}
    with open(path) as f:
        for line in f:
            fields = line.split()
            if len(fields) >= 3:
                hashes[int(fields[0])] = fields[2]
    return hashes


def load_state(path):
    """The frames and the hash of the game memory that --state-hash printed at the end, or None."""
    with open(path) as f:
        for line in f:
            if line.startswith("state-hash "):
                fields = dict(field.split("=", 1) for field in line.split()[1:] if "=" in field)
                return fields.get("frames"), fields.get("memory")
    return None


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


LOAD_ARGS = ["--game", "x2", "--game-arg", "scene=1010", "--hidden", "--set", "video.resolution=1440p",
             "--set", "video.aspect=32:9", "--set", "video.lighting=pixel", "--set", "video.shadows=dynamic",
             "--set", "video.shadow_quality=high", "--set", "video.frame_rate=unlimited", "--vsync", "off",
             "--frame-limiter", "false", "--no-present"]


def start_load(args, work):
    """Starts the program playing in real time as fast as it can, or nothing with --no-load."""
    if args.no_load:
        return None
    data_dir = os.path.join(work, "load.data")
    os.makedirs(data_dir, exist_ok=True)
    log = open(os.path.join(work, "load.log"), "w")
    process = subprocess.Popen([args.zohar, "--pack", os.path.join(args.data, "x2/main.zpk"), "--data-dir", data_dir]
                               + LOAD_ARGS, stdout=log, stderr=subprocess.STDOUT,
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
    log.close()
    shutil.rmtree(data_dir, ignore_errors=True)


def run_copies(args, name, round_index, work, copies):
    """Starts copies of a scene at once and waits for them. Gives the hash files and the
    failures."""
    pack, scene_args, frames, _ = SCENES[name]
    rate = scene_rate(args, name)
    frames = args.frames or frames
    command = [args.zohar, "--pack", os.path.join(args.data, pack), "--hidden", "--step", "--state-hash",
               "--frames", str(frames)]
    command += [a.replace("{data}", args.data) for a in scene_args]
    if rate != "default":
        command += ["--set", "video.frame_rate=" + rate]
    environment = dict(os.environ, SDL_AUDIODRIVER="dummy")
    runs = []
    for copy in range(copies):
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
    parser.add_argument("--scenes", default="battle,field")
    parser.add_argument("--copies", type=int, default=2)
    parser.add_argument("--no-load", action="store_true", help="run the copies without the load")
    parser.add_argument("--repeat", type=int, default=1)
    parser.add_argument("--rate", default="default", help="default, 120 or 240 (video.frame_rate)")
    parser.add_argument("--frames", type=int, default=0)
    parser.add_argument("--timeout", type=int, default=600, help="seconds a run may take")
    parser.add_argument("--work", help="the folder of the hash files and logs")
    parser.add_argument("--keep", action="store_true", help="keep the hash files and logs")
    args = parser.parse_args()

    names = [n for n in args.scenes.split(",") if n]
    for name in names:
        if name not in SCENES:
            print("unknown scene %s (known: %s)" % (name, ", ".join(SCENES)))
            return 2
    if not os.path.isfile(args.zohar):
        print("no program at %s" % args.zohar)
        return 2
    for name in names:
        pack = os.path.join(args.data, SCENES[name][0])
        if not os.path.isfile(pack):
            print("no game data at %s: the scene %s cannot run" % (pack, name))
            return 2
    memory = available_memory_gib()
    processes = args.copies + (0 if args.no_load else 1)
    if memory is not None and memory < 1.5 * processes:
        print("warning: %.1f GiB of memory available for %d game processes at once" % (memory, processes))

    work = args.work or tempfile.mkdtemp(prefix="step-determinism-")
    os.makedirs(work, exist_ok=True)
    temporary = not args.work
    all_same = True
    for name in names:
        reference = None
        started = time.time()
        compared = 0
        hash_files, failures = run_copies(args, name, 0, work, 1)
        for failure in failures:
            print("%s: the reference run failed: %s" % (name, failure))
            all_same = False
        if hash_files:
            reference = (hash_files[0], load_hashes(hash_files[0]), load_state(hash_files[0][:-len(".hashes")] + ".log"))
            if reference[2] is None:
                print("%s: the reference run printed no state at its end" % name)
                all_same = False
        for round_index in range(args.repeat if reference else 0):
            load = start_load(args, work)
            try:
                hash_files, failures = run_copies(args, name, round_index + 1, work, args.copies)
            finally:
                stop_load(load)
            for failure in failures:
                print("%s: %s" % (name, failure))
                all_same = False
            for path in hash_files:
                hashes = load_hashes(path)
                compared += 1
                differing = sorted(k for k in reference[1] if k in hashes and hashes[k] != reference[1][k])
                if len(hashes) != len(reference[1]) or differing:
                    all_same = False
                    print("%s: %s differs from %s: %d and %d pictures, %d differ, the first %s" %
                          (name, os.path.basename(path), os.path.basename(reference[0]), len(hashes),
                           len(reference[1]), len(differing), differing[:8]))
                state = load_state(path[:-len(".hashes")] + ".log")
                if state != reference[2]:
                    all_same = False
                    print("%s: %s ends in another state than %s: frames and game memory %s, the reference's %s" %
                          (name, os.path.basename(path), os.path.basename(reference[0]), state, reference[2]))
        pictures = len(reference[1]) if reference else 0
        print("%s at rate %s: %d runs of %d pictures and their end states compared with the reference, %.0f s" %
              (name, scene_rate(args, name), compared, pictures, time.time() - started))
    if args.keep or not all_same or not temporary:
        print("hash files and logs in %s" % work)
    else:
        shutil.rmtree(work, ignore_errors=True)
    print("all runs drew the same pictures and ended in the same state" if all_same else "the runs differ")
    return 0 if all_same else 1


if __name__ == "__main__":
    sys.exit(main())
