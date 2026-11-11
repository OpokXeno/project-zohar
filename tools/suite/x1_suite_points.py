#!/usr/bin/env python3
"""Writes the capture point list of Episode I as capture sets for x1_suite.py: one set per
category, each point defined by something the port reproduces exactly (a recording and a frame,
or start arguments and a frame). The sets hold no pictures: references from the original are
added later as frames/NNNNNN.png beside set.toml (see README.md), and the port's own pictures
become the regression baseline with `x1_suite.py --write-baseline`.

    x1_suite_points.py [--suite DIR] [--route FILE]

--route is the long route recording of the story (default out/x1/route/route3.zrec): the story
points are frames of that recording. The recordings of the other sets are written here from
short input scripts (see Spec).
"""
import argparse
import os
import shutil
import subprocess
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DEFAULT_SUITE = os.path.join(ROOT, "out", "x1", "suite")
DEFAULT_ROUTE = os.path.join(ROOT, "out", "x1", "route", "route3.zrec")

# Pad bits of a recording (the console's order, as the program's recordings store them).
SELECT, START, UP, RIGHT, DOWN, LEFT = 0x0001, 0x0008, 0x0010, 0x0020, 0x0040, 0x0080
L2, R2, L1, R1 = 0x0100, 0x0200, 0x0400, 0x0800
TRIANGLE, CIRCLE, CROSS, SQUARE = 0x1000, 0x2000, 0x4000, 0x8000
RECORDING_RATE = 59940


class Spec:
    """An input script: presses and stick holds at logic frames."""

    def __init__(self):
        self.items = []

    def press(self, frame, buttons, length=5):
        self.items.append((frame, frame + length, buttons, None))
        return frame + length

    def stick(self, frame, length, lx, ly):
        self.items.append((frame, frame + length, 0, (lx, ly)))
        return frame + length

    def presses(self, frame, buttons, count, every=12, length=5):
        for k in range(count):
            self.press(frame + k * every, buttons, length)
        return frame + count * every

    def write(self, path, frames):
        header = bytearray(84)
        struct.pack_into("<II", header, 0, 0x3143525A, 1)  # "ZRC1", version 1
        header[8:10] = b"x1"
        struct.pack_into("<I", header, 16, RECORDING_RATE)
        data = bytearray(header)
        for frame in range(frames):
            record = bytearray(34)
            buttons, stick = 0, None
            for first, end, pressed, held in self.items:
                if first <= frame < end:
                    buttons |= pressed
                    stick = held or stick
            struct.pack_into("<H", record, 0, buttons)
            record[2:6] = b"\x80\x80\x80\x80"
            record[14], record[15] = 1, 1
            if stick:
                record[4], record[5] = stick
                record[15] = 2
            record[18:22] = b"\x80\x80\x80\x80"
            data += record
        with open(path, "wb") as handle:
            handle.write(data)


def toml_value(value):
    if isinstance(value, str):
        return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, (list, tuple)):
        return "[" + ", ".join(toml_value(v) for v in value) + "]"
    return str(value)


def write_set(suite, name, description, start, points, align=None, recording=None, frames=0, recordings=None):
    """Writes sets/<name>/set.toml (and input.zrec from a Spec, and the per-point recordings
    {file: (Spec, frames)}). Keeps frames/, events.csv and masks/ of an existing set: references
    added by hand survive a rewrite of the list."""
    folder = os.path.join(suite, "sets", name)
    os.makedirs(folder, exist_ok=True)
    for file_name, (spec, length) in (recordings or {}).items():
        spec.write(os.path.join(folder, file_name), length)
    if isinstance(recording, Spec):
        recording.write(os.path.join(folder, "input.zrec"), frames)
        start = dict(start, input="input.zrec")
    elif recording:
        shutil.copyfile(recording, os.path.join(folder, "input.zrec"))
        start = dict(start, input="input.zrec")
    lines = ["# Written by tools/suite/x1_suite_points.py. Pictures of the original go to frames/.", "",
             "[set]", f"name = {toml_value(name)}", f"description = {toml_value(description)}",
             'origin = "none"', "", "[start]"]
    lines += [f"{k} = {toml_value(v)}" for k, v in start.items()]
    # Screenshots of the emulator show the picture one line higher than the port draws it (the
    # original shows it through display circuit 2, one line above circuit 1) and their last line
    # is black: the port picture is moved up one line and that line is left out.
    lines += ["", "[align]"] + [f"{k} = {toml_value(v)}" for k, v in dict({"offset": [0, 1], "search": 0},
                                                                         **(align or {})).items()]
    for point in points:
        lines += ["", "[[point]]"] + [f"{k} = {toml_value(v)}" for k, v in point.items()]
    with open(os.path.join(folder, "set.toml"), "w") as handle:
        handle.write("\n".join(lines) + "\n")
    return len(points)


def point(pid, category, frame, note, **extra):
    entry = {"id": pid, "category": category, "frame": frame, "note": note}
    entry.update(extra)
    return entry


# ---------------------------------------------------------------------------------------------
# The categories


def story(suite, route):
    """Chapter 1 along the long route recording: title, opening, fields, events, battles,
    settlement screens, the mail reader, the ship. Frames from the route's frame tables."""
    p = [
        point("title", "title", 225, "title screen, New Game under the cursor"),
        point("opening-event-1", "chapter-1", 1500, "opening event"),
        point("opening-event-2", "chapter-1", 2600, "SCE01001, Shion and KOS-MOS, subtitles"),
        point("opening-event-3", "chapter-1", 5000, "SCE01001, later"),
        point("defocus-ev1001-a", "screen-effect", 3300, "SCE01001: depth of field preset 2, motion blur preset 4"),
        point("defocus-ev1001-b", "screen-effect", 4200, "SCE01001: depth of field preset 2, motion blur preset 4"),
        point("field-st0210-window", "field", 8000, "field ST0210, window Virtual Tutorial"),
        point("field-st0210-menu", "field", 8430, "talking to KOS-MOS, the menu of the tutorial"),
        point("battle-entry-swirl", "screen-effect", 8665, "the field swirls into the battle (encounter effect)"),
        point("battle-entry-blur", "screen-effect", 8690, "battle start (defocus quick set at battle entry)"),
        point("tutorial-battle-window", "battle", 9000, "tutorial battle, turn window message"),
        point("tutorial-battle-hit", "battle-effect", 10610, "Knuckle hit: hit sparks and damage numbers"),
        point("tutorial-battle-critical", "battle-effect", 10795, "critical hit"),
        point("tutorial-battle-kill", "battle-effect", 10825, "an enemy destroyed"),
        point("settlement-1", "menu", 11915, "settlement screen after the tutorial battle"),
        point("second-battle", "battle", 14200, "second battle, Actual Battle"),
        point("second-battle-later", "battle-effect", 14800, "second battle, attacks"),
        point("lab-event", "chapter-1", 17400, "event in the lab, subtitles"),
        point("field-st0230", "field", 20000, "field ST0230, Shion's first message"),
        point("battle-cf0230", "battle", 22000, "battle against Drone F and two soldiers"),
        point("field-st0240", "field", 24000, "field ST0240"),
        point("settlement-item", "menu", 27000, "settlement, Item acquired: Med Kit x3"),
        point("event-agws", "chapter-1", 28000, "SCE010B01, Shion and the A.G.W.S."),
        point("battle-agws-tutorial", "battle", 29500, "battle 9002, A.G.W.S. tutorial"),
        point("event-lab-1003", "chapter-1", 31200, "SCE01003, status check in the lab"),
        point("field-st0251", "field", 32000, "field ST0251 with the save point"),
        point("field-st0241-key", "field", 33200, "Mission Key obtained"),
        point("battle-drone-g1", "battle", 35000, "battle against three Drone G1"),
        point("event-boss", "chapter-1", 37500, "SCE01003B1, the target robot"),
        point("battle-boss", "battle", 39500, "boss battle inside the event"),
        point("event-hilbert", "chapter-1", 42000, "KOS-MOS, activate Hilbert"),
        point("event-space", "chapter-1", 47000, "space, the asteroid field and the Woglinde"),
        point("event-bridge", "chapter-1", 52000, "the bridge of the Woglinde"),
        point("event-kosmos-lab", "chapter-1", 58000, "the KOS-MOS lab"),
        point("field-st0010", "field", 61500, "field ST0010, Allen's dialogue"),
        point("mail-reader", "menu", 66000, "the mail reader with the U.M.N. tutorial"),
        point("event-bridge-crew", "chapter-1", 70000, "SCE01007B, the bridge crew"),
        point("event-hangar", "chapter-1", 74000, "SCE01008, the hangar"),
        point("event-night-lab", "chapter-1", 78000, "night, Kevin and Shion"),
        point("event-vision", "screen-effect", 82000, "SCE01010, the grey vision (colour screen tint)"),
        point("field-st0030", "field", 84400, "field ST0030"),
        point("event-corridor", "chapter-1", 88000, "SCE01011/12, Allen and Shion in the corridor"),
        point("field-st0050", "field", 91500, "field ST0050, Shion's room"),
    ]
    return write_set(suite, "story", "Chapter 1 along the route recording (route3)",
                     {"state": "new game"}, p, recording=route)


# The story is in three parts (events SCE01, SCE02, SCE03). A scene start has the New Game state
# with the party of the battle tests and no flags set.
CHAPTER_STARTS = [
    ("ch1-prologue", "chapter-1", "scene=ev1000", "New Game event: the prologue"),
    ("ch1-field-st0210", "chapter-1", "scene=cf0210,1", "chapter 1 field"),
    ("ch1-field-st0010", "chapter-1", "scene=cf0010,5", "chapter 1, the Woglinde"),
    ("ch1-intermission", "chapter-1", "scene=ev1410", "end of chapter 1 (scene command save 2)"),
    ("ch2-start", "chapter-2", "scene=ev2000", "chapter 2 start, SCE02000"),
    ("ch2-field", "chapter-2", "scene=cf0810,1", "chapter 2 field"),
    ("ch2-intermission", "chapter-2", "scene=ev2310", "chapter 2 intermission (save 3)"),
    ("ch3-start", "chapter-3", "scene=ev3000", "chapter 3 start, SCE03000"),
    ("ch3-field", "chapter-3", "scene=cf1760,2", "chapter 3 field"),
]


def chapters(suite):
    """Fields and events by their scene starts. An event that begins with the intermission's save
    question (Circle yes, Cross no) gets Cross at frame 400 and its later frames."""
    p = []
    no = Spec()
    no.press(400, CROSS)
    for pid, category, arg, note in CHAPTER_STARTS:
        if arg.startswith("scene=ev") and pid != "ch1-prologue":
            for frame in (300, 900, 1500):
                p.append(point(f"{pid}-{frame}", category, frame, note + (", the save question" if frame == 300
                                                                         else ", after Cross (no save)"),
                               game_args=[arg], input="no-save.zrec"))
        else:
            for frame in (300, 900):
                p.append(point(f"{pid}-{frame}", category, frame, note, game_args=[arg]))
    return write_set(suite, "chapters", "One start per story part and its fields, by scene starts",
                     {"state": "scene"}, p, recordings={"no-save.zrec": (no, 1600)})


# Main menu rows, the number of Down presses from Items.
MENU_ROWS = ["items", "ether", "tech-attack", "skills", "characters", "agws", "formation", "umn", "options"]


def menus(suite):
    """The main menu and its pages from field cf2130 (control from the start), one recording per
    page, the pause screen, the U.M.N. terminal, and the save, load, shop and settlement screens
    through the developers' screen EndouTest."""
    p, recordings = [], {}
    top = Spec()
    top.press(60, TRIANGLE)
    recordings["menu-top.zrec"] = (top, 400)
    p.append(point("menu-top", "menu", 130, "main menu, top level", input="menu-top.zrec", game_args=["scene=cf2130"]))
    for row, name in enumerate(MENU_ROWS):
        spec = Spec()
        t = spec.press(60, TRIANGLE) + 40
        for _ in range(row):
            t = spec.press(t, DOWN) + 8
        spec.press(t + 10, CIRCLE)
        recordings[f"menu-{name}.zrec"] = (spec, t + 200)
        p.append(point(f"menu-{name}", "menu", t + 90, f"main menu page {name}", input=f"menu-{name}.zrec",
                       game_args=["scene=cf2130"]))
    pause = Spec()
    pause.press(60, START)
    recordings["pause.zrec"] = (pause, 300)
    p.append(point("pause", "menu", 120, "pause screen", input="pause.zrec", game_args=["scene=cf2130"]))
    for frame in (200, 400):
        p.append(point(f"terminal-{frame}", "menu", frame, "the U.M.N. terminal",
                       game_args=["terminal=1", "scene=cf2130"]))
    for name, button in (("save", DOWN), ("load", L2), ("shop", LEFT), ("settlement", TRIANGLE)):
        spec = Spec()
        spec.presses(30, START, 6, every=30)
        spec.press(400, button)
        recordings[f"endou-{name}.zrec"] = (spec, 700)
        p.append(point(f"{name}-screen", "save-load" if name in ("save", "load") else "menu", 520,
                       f"{name} screen through the developers' screen EndouTest", input=f"endou-{name}.zrec",
                       game_args=["test=EndouTest"]))
    return write_set(suite, "menus", "Menu screens, pause, terminal, save, load, shop", {"state": "scene"}, p,
                     recordings=recordings)


def title_save(suite, card):
    """The title with a save on the card (Continue under the cursor) and the load screen it opens."""
    data = os.path.join(suite, "sets", "title-save", "data")
    if card and not os.path.isdir(data):
        subprocess.run([os.path.join(ROOT, "build", "dev", "tools", "zconv"), "saves", "import", card, "--game", "x1",
                        "--data-dir", data], check=True, capture_output=True)
    spec = Spec()
    spec.presses(20, START, 2, every=25)
    spec.press(300, CIRCLE)
    p = [point("title-continue", "title", 200, "title with a save: Continue under the cursor"),
         point("load-from-title", "save-load", 420, "the load screen opened by Continue"),
         point("load-from-title-late", "save-load", 560, "the load screen after the card is read")]
    return write_set(suite, "title-save", "Title and load screen with a save on the card",
                     {"state": "save", "data": "data"}, p, recording=spec, frames=700)


def minigames(suite):
    p, recordings = [], {}
    for number, name in ((12, "agws-battle"), (13, "xeno-card"), (14, "casino")):
        spec = Spec()
        spec.presses(200, CIRCLE, 6, every=60)
        recordings[f"{name}.zrec"] = (spec, 800)
        for frame in (150, 600):
            p.append(point(f"{name}-{frame}", "minigame", frame, f"minigame {number}: {name}",
                           game_args=[f"minigame={number}"], input=f"{name}.zrec"))
    return write_set(suite, "minigames", "The minigames started directly", {"state": "new game"}, p,
                     recordings=recordings)


# Battle effect files started by a battle of the battle sweep (its report lists the effect ids a
# battle started): the enemy weapon effects whose numbers match the motion names of the weapon
# effect creators (msp, eac, bp, amp, ead, ecm, smp, sol). The match of number and creator is by
# name only.
EFFECT_BATTLES = [
    (284, "26.0", "weapon effect 284"),
    (286, "26.0", "weapon effect 286 (eac0)"),
    (287, "26.1", "weapon effect 287 (bp0)"),
    (289, "53.7", "weapon effect 289 (amp2)"),
    (294, "0.0", "weapon effect 294 (ead0)"),
    (295, "31.1", "weapon effect 295 (ecm1)"),
    (296, "33.0", "weapon effect 296 (ecm2)"),
    (297, "33.0", "weapon effect 297 (smp1)"),
    (299, "92.50", "weapon effect 299 (sol0)"),
]


def battle_effects(suite):
    """Battles started directly with the battle sweep's input policy (Square, Triangle, Circle,
    Right every 10 frames): attacks, Tech Attacks, hits, enemy weapon effects; and with the kit
    of the configuration screen: Ether, item, A.G.W.S., Boost."""
    sys.path.insert(0, os.path.join(ROOT, "tools", "sweep"))
    import x1_battle_sweep
    folder = os.path.join(suite, "sets", "battle-effects")
    os.makedirs(folder, exist_ok=True)
    x1_battle_sweep.write_recording(os.path.join(folder, "policy.zrec"), 2401)
    p, recordings = [], {}
    for frame in (300, 600, 900):
        p.append(point(f"attacks-{frame}", "battle-effect", frame, "party attacks and Tech Attacks, hits (battle 68.0)",
                       game_args=["battle=68.0,switches=1.0.0"], input="policy.zrec"))
    seen = set()
    for effect, battle, note in EFFECT_BATTLES:
        for frame in (900, 1500, 2100):
            pid = f"effect-{effect}-{frame}"
            p.append(point(pid, "battle-effect", frame, f"{note}, battle {battle}",
                           game_args=[f"battle={battle}"], input="policy.zrec"))
        seen.add(battle)
    # The battle menu: Cross opens it, rows Ether, Item, Move, A.G.W.S., Guard.
    menus_ = {"ether": [CROSS, CIRCLE, CIRCLE, CIRCLE], "item": [CROSS, DOWN, CIRCLE, CIRCLE, CIRCLE],
              "agws": [CROSS, DOWN, DOWN, DOWN, CIRCLE, CIRCLE]}
    for name, buttons in menus_.items():
        spec = Spec()
        t = 100
        for button in buttons:
            t = spec.press(t, button) + 15
        recordings[f"{name}.zrec"] = (spec, 800)
        for frame in (t + 30, t + 90, t + 180):
            p.append(point(f"{name}-{frame}", "battle-effect", frame, f"{name} through the battle menu (kit=1)",
                           game_args=["battle=68.0,kit=1,switches=1.0.0"], input=f"{name}.zrec"))
    boost = Spec()
    for k in range(6):
        boost.press(100 + k * 40, R1 | SQUARE, 8)
    recordings["boost.zrec"] = (boost, 800)
    for frame in (200, 400):
        p.append(point(f"boost-{frame}", "battle-effect", frame, "Boost (R1 with a face button), encount=2",
                       game_args=["battle=68.0,encount=2,switches=1.0.0"], input="boost.zrec"))
    p.append(point("event-slot", "battle-effect", 150, "Event Slot set at the start (encount=1)",
                   game_args=["battle=68.0,encount=1"], input="policy.zrec"))
    return write_set(suite, "battle-effects", "Battle effect families by direct battle starts", {"state": "scene"}, p,
                     recordings=recordings)


# Screen effects and the scenes that use them (script natives setDefocusQuick, setDefocus,
# setEventFade, Effect.call, setFilter, the battle entry): starts of the scenes.
SCREEN_EFFECTS = [
    ("fade-scene-change", "scene=cf0210", (2, 10, 20), "the fade-in of a scene start"),
    ("defocus-cf0210", "scene=cf0210", (120,), "depth of field preset 1 (ST0210)"),
    ("event-fade-black", "scene=ev1080", (200, 600), "event fade to black (SCE01008)"),
    ("event-fade-white", "scene=ev1190", (200, 600), "white fade-in (SCE01019)"),
    ("colour-tint", "scene=ev1030", (300, 900), "colour screen tint (SCE01003)"),
    ("freeze-afterimage", "scene=ev1430", (300, 900), "fading freeze-frame afterimage, defocus type 10 (SCE01043)"),
    ("scanline-trail", "scene=ev2450", (300, 900), "scanline trail, defocus type 9 (SCE02045)"),
    ("gnosis-filter", "scene=ev1031", (300, 900), "Gnosis distortion and stealth filters (SCE01003B1)"),
    ("movie-crossfade", "scene=ev2010", (300, 900), "movie end crossfade (SCE02001A)"),
    ("effect-call-flash", "scene=ev1040", (300, 900), "delayed colour fade or flash, Effect.call (SCE01004)"),
]


def screen_effects(suite):
    p = []
    for pid, arg, frames, note in SCREEN_EFFECTS:
        for frame in frames:
            p.append(point(f"{pid}-{frame}", "screen-effect", frame, note, game_args=[arg]))
    return write_set(suite, "screen-effects", "Screen effects by scene starts", {"state": "scene"}, p)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--suite", default=DEFAULT_SUITE)
    parser.add_argument("--route", default=DEFAULT_ROUTE)
    parser.add_argument("--card", default=os.path.join(ROOT, "out", "x1", "oracle", "cards", "x1_export_check.psu"),
                        help="a save to put on the card of the title-save set (.psu, card image or folder)")
    args = parser.parse_args(argv)
    counts = {
        "story": story(args.suite, args.route),
        "chapters": chapters(args.suite),
        "menus": menus(args.suite),
        "title-save": title_save(args.suite, args.card if os.path.exists(args.card) else None),
        "minigames": minigames(args.suite),
        "battle-effects": battle_effects(args.suite),
        "screen-effects": screen_effects(args.suite),
    }
    for name, count in counts.items():
        print(f"{name}: {count} points")
    print(f"total: {sum(counts.values())} points in {args.suite}/sets")
    return 0


if __name__ == "__main__":
    sys.exit(main())
