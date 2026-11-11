#!/usr/bin/env python3
"""One battle per battle stage: captures of the entry camera script and of the standing view.

    x1_stage_sweep.py --zohar BIN --pack MAIN.ZPK --out DIR --list FILE [--runner SCRIPT]

FILE has one line per stage: the stage number, a battle definition THINK.SET and optional
extra keys of the battle argument (map=N for a stage that no definition names). Each battle
runs in its own hidden step run without input, so the party waits at its command menu after
the entry camera script; the captures at fixed frames from the battle's start go to
DIR/STAGE/ and a contact sheet to DIR/sheets/stageNN.jpg. The report of each run is kept,
and summary.json lists for each stage the stage the battle loaded (the report's map), the
outcome and the assertion counts. RUNNER is a wrapper that restarts a run which starts in
the machine's slow upload mode (its arguments: LOG SECONDS -- COMMAND...)."""
import argparse
import json
import os
import subprocess

from PIL import Image, ImageDraw

OFFSETS = (5, 20, 40, 60, 80, 100, 130, 160, 220, 300, 400, 500)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--zohar", required=True)
    parser.add_argument("--pack", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--list", required=True)
    parser.add_argument("--runner")
    parser.add_argument("--start", type=int, default=30, help="frame of the battle start in a run from cf2130")
    args = parser.parse_args()
    os.makedirs(os.path.join(args.out, "sheets"), exist_ok=True)
    summary = []
    for line in open(args.list):
        parts = line.split()
        if len(parts) < 2:
            continue
        stage, battle = int(parts[0]), parts[1]
        extra = ("," + parts[2]) if len(parts) > 2 else ""
        work = os.path.join(args.out, f"{stage:02d}")
        os.makedirs(os.path.join(work, "data"), exist_ok=True)
        frames = [args.start + o for o in OFFSETS]
        command = [args.zohar, "--game", "x1", "--pack", args.pack, "--data-dir", os.path.join(work, "data"), "--hidden",
                   "--step", "--no-input", "--frames", str(frames[-1] + 1), "--game-arg", f"battle={battle}{extra}",
                   "--capture", os.path.join(work, "f%05d.png"), "--capture-frames", ",".join(map(str, frames)),
                   "--report", os.path.join(work, "report.json")]
        log = os.path.join(work, "log.txt")
        if args.runner:
            subprocess.run([args.runner, log, "300", "--"] + command, env=dict(os.environ, SDL_AUDIODRIVER="dummy"))
        else:
            with open(log, "w") as handle:
                subprocess.run(["timeout", "-k", "5", "300"] + command, stdout=handle, stderr=subprocess.STDOUT,
                               env=dict(os.environ, SDL_AUDIODRIVER="dummy"))
        report = {}
        try:
            report = json.load(open(os.path.join(work, "report.json")))
        except (OSError, ValueError):
            pass
        battle_section = report.get("battle") or {}
        summary.append({"stage": stage, "battle": battle + extra, "map": battle_section.get("map"),
                        "outcome": battle_section.get("outcome"), "asserts": report.get("asserts"),
                        "gpu_errors": report.get("gpu_errors"), "begin_frame": battle_section.get("begin_frame"),
                        "first_turn_frame": battle_section.get("first_turn_frame"),
                        "untextured_runs": (report.get("draw") or {}).get("untextured_runs")})
        pictures = [os.path.join(work, f"f{f:05d}.png") for f in frames]
        pictures = [p for p in pictures if os.path.exists(p)]
        if pictures:
            images = [Image.open(p).convert("RGB") for p in pictures]
            width, height = images[0].width // 2, images[0].height // 2
            sheet = Image.new("RGB", (4 * width, 3 * height + 20), (40, 40, 40))
            draw = ImageDraw.Draw(sheet)
            draw.text((4, 4), f"stage {stage} battle {battle}{extra} map {battle_section.get('map')}", fill=(255, 255, 0))
            for index, image in enumerate(images[:12]):
                x, y = (index % 4) * width, 20 + (index // 4) * height
                sheet.paste(image.resize((width, height)), (x, y))
                draw.text((x + 3, y + 3), f"+{OFFSETS[index]}", fill=(255, 255, 255))
            sheet.save(os.path.join(args.out, "sheets", f"stage{stage:02d}.jpg"), quality=80)
        print(json.dumps(summary[-1]), flush=True)
    with open(os.path.join(args.out, "summary.json"), "w") as handle:
        json.dump(summary, handle, indent=1)


if __name__ == "__main__":
    main()
