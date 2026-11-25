#!/usr/bin/env python3
"""Runs a game with the float trap and lists the float operations that differ from the console's.

Every run is one process of the program, hidden, in the deterministic step mode, with
--float-trap and a run report. The operations that the processor stopped at (the float_trap
member of the report: a division by zero, or an operation that makes or meets a not-a-number)
are put together over all runs and given their place in the source with addr2line.

The program is one built with the preset float-trap, whose game code computes no float
operation that the code does not ask for. With any other build the list also holds lanes of
packed instructions and branches that nobody reads.

Usage:
    float_sweep.py --game x2 --pack out/x2/main.zpk (--scenes ID,ID | --scenes-file FILE | --runs FILE)...
                   [--zohar build/float-trap/app/zohar] [--frames N] [--jobs N] [--timeout S]
                   [--known FILE] [--out FILE.json] [--conversions]

--scenes and --scenes-file start the game in each place with the pads at rest. Each line of
--runs is a run of its own: a name, then the arguments of the program. --known names a file
with one regular expression a line ("function file:line"), for the places that need no change,
each with its reason behind a #. A conversion to an integer is listed only with --conversions:
the game code's conversions saturate as the console's do, and the instruction inside stops the
processor all the same.

Status 0 when nothing is left, 1 when a place is, 2 when a run failed.
"""
import argparse
import collections
import concurrent.futures
import json
import os
import re
import shlex
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def run(args, name, extra):
    with tempfile.TemporaryDirectory(prefix="float-sweep-") as folder:
        report = os.path.join(folder, "report.json")
        command = [args.zohar, "--game", args.game, "--pack", args.pack, "--data-dir", os.path.join(folder, "data"), "--hidden",
                   "--step", "--float-trap", "--report", report] + extra
        with open(os.path.join(folder, "log.txt"), "wb") as log:
            try:
                status = subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, timeout=args.timeout).returncode
            except subprocess.TimeoutExpired:
                return name, None, "longer than the time limit"
        try:
            with open(report, encoding="utf-8", errors="replace") as handle:
                return name, json.load(handle).get("float_trap"), f"status {status}"
        except (OSError, ValueError):
            return name, None, f"status {status}, no report"


def places(program, addresses):
    """The source place of each address, the innermost inlined function first."""
    ordered = sorted(addresses)
    out = subprocess.run(["addr2line", "-a", "-i", "-f", "-C", "-e", program], input="\n".join(hex(a) for a in ordered), text=True,
                         capture_output=True).stdout.splitlines()
    found, index, i = {}, -1, 0
    while i < len(out):
        if out[i].startswith("0x"):
            index += 1
            found[ordered[index]] = []
            i += 1
        else:
            place = out[i + 1].split(" (")[0]
            found[ordered[index]].append((out[i], os.path.relpath(place, REPO) if place.startswith("/") else place))
            i += 2
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", required=True)
    parser.add_argument("--pack", required=True)
    parser.add_argument("--zohar", default=os.path.join(REPO, "build", "float-trap", "app", "zohar"))
    parser.add_argument("--scenes", default="")
    parser.add_argument("--scenes-file")
    parser.add_argument("--runs")
    parser.add_argument("--frames", type=int, default=400)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--timeout", type=int, default=240)
    parser.add_argument("--known")
    parser.add_argument("--out")
    parser.add_argument("--conversions", action="store_true")
    args = parser.parse_args()
    scenes = [s for s in args.scenes.split(",") if s]
    if args.scenes_file:
        with open(args.scenes_file, encoding="utf-8") as handle:
            scenes += handle.read().split()
    jobs = [(s, ["--no-input", "--frames", str(args.frames), "--game-arg", "scene=" + s]) for s in scenes]
    if args.runs:
        with open(args.runs, encoding="utf-8") as handle:
            for line in handle:
                words = shlex.split(line, comments=True)
                if words:
                    jobs.append((words[0], words[1:]))
    if not jobs:
        parser.error("nothing to run")
    known = []
    if args.known:
        with open(args.known, encoding="utf-8") as handle:
            known = [re.compile(line.split("#")[0].strip()) for line in handle if line.split("#")[0].strip()]

    sites, failed = {}, 0
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for name, found, note in pool.map(lambda job: run(args, *job), jobs):
            if found is None:
                failed += 1
                print(f"{name}: {note}", file=sys.stderr)
                continue
            for site in found:
                key = int(site["address"], 16)
                entry = sites.setdefault(key, {**site, "count": 0, "runs": []})
                entry["count"] += site["count"]
                entry["runs"].append(name)
    if not args.conversions:
        sites = {a: s for a, s in sites.items() if s["operation"] != "convert"}
    callers = {a: [int(c, 16) - 1 for c in s["callers"]] for a, s in sites.items()}
    found = places(args.zohar, set(sites) | {c for cs in callers.values() for c in cs}) if sites else {}

    merged = collections.OrderedDict()
    for address, site in sorted(sites.items()):
        chain = found.get(address) or [("?", hex(address))]
        # An instruction inside a helper of the engine belongs to the line that used the helper.
        game = next((p for p in chain if "/games/" in "/" + p[1] or p[1].startswith("games/")), chain[0])
        key = (site["kind"], site["operation"], bool(site["packed"]), game)
        entry = merged.setdefault(key, {"count": 0, "runs": set(), "inner": chain[0], "callers": []})
        entry["count"] += site["count"]
        entry["runs"].update(site["runs"])
        entry["callers"] = entry["callers"] or [found[c][0] for c in callers[address] if found.get(c)][:4]
    left = []
    for (kind, operation, packed, (function, place)), entry in sorted(merged.items(), key=lambda m: m[0][3][1]):
        if any(k.search(f"{function} {place}") for k in known):
            continue
        left.append({"kind": kind, "operation": operation, "packed": packed, "function": function, "place": place,
                     "inner": list(entry["inner"]), "count": entry["count"], "runs": sorted(entry["runs"]), "callers": entry["callers"]})
        runs = sorted(entry["runs"])
        inner = "" if entry["inner"][1] == place else f" (in {entry['inner'][0]})"
        print(f"{place}: {function}{inner}: {kind} {operation}{' packed' if packed else ''}, {entry['count']} times in {len(runs)} "
              f"runs ({', '.join(runs[:3])}), from {' '.join(c[1].split('/')[-1] for c in entry['callers'][:3])}")
    if args.out:
        with open(args.out, "w", encoding="utf-8") as handle:
            json.dump(left, handle, indent=1)
    print(f"{len(jobs)} runs, {failed} failed, {len(left)} places")
    sys.exit(2 if failed else 1 if left else 0)


if __name__ == "__main__":
    main()
