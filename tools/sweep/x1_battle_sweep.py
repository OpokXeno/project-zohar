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
next target, for an enemy the attacks cannot reach). v3: the battle pilot of the program plays
the party (battle key pilot=1: it reads the battle and presses the buttons a player would, with
heals, revives, guards, attacks and Tech Attacks, see games/x1/include/x1_battle_pilot.h), with
the configuration screen's items and ethers (kit=1) and the party raised to a level (level=N);
the recording only presses Circle every 20 frames for the messages and the settlement screen.
A v3 battle that is lost or reaches the turn limit is played again with the party 15 levels
higher, up to --escalate times: the record says the level it took. The policy is
deterministic: two sweeps of the same program give the same results.

Story mode (--story): the battles the story can reach, read from the game's data and scripts:
every scene file data\\scene\\cfNNNN.txt names its map (loadmap) and its script (script); the
map's number (the map name tables of games/x1/src/main/maptbl.c) gives the think file
(thinkMapTbl); the script's field enemies name their monster sets (xeno.Enepc.setGroup, the
groups Check_Encount picks from) and their battle event flags (Enepc.setBatEvent, cfEvent).
Each (think file, monster set) pair is one battle, with every scene and enemy that starts it,
and the event flags the scripts give it (story.csv). Story battles are run with event=N. The
party of a story battle is the one the story's scripts set last before the first scene that
starts it (Runtime.setPartyData on the three attack slots, party ids 0 for an empty slot), in
story order: the scene numbers, with the Woglinde scenes cf0010 to cf0199 after the Virtual
Tutorial cf02NN. The scripts' party resets come first (see StoryOrder): a scene that every way in
enters only under event flags (getFlags tests around the jumpCF and jumpEvent calls that lead to
it, through the scenes before it) is reached after the events that set them, and when a party
setting of the scripts is itself under one of those flags (resetOutFriend and setPartyData once
the flag is set, as ST1712 does after event SCE03035), the scene has the party set under the
latest of them (events in the order of their script names, SCE0ccnn). A developer jump scene
cf90NN uses its own setting, or else the party and the level of the story's place of the event
that jumps to it (the field its chain of jumps starts from). The level of the first start
follows the story's progress (story_level).

A run that outlives the time limit is stopped (hang), with a backtrace taken through gdb. A run
that dies (crash) is run again under gdb for a backtrace. A run that could not create its
graphics device is started again.

The sweep reads the report's members as x1_sweep.py describes them, and above all the game's
battle section: battle {id, think, set, final_set, map, outcome, result_code, ended,
turn_limit, begin_frame, first_turn_frame, end_frame, settlement, settlement_frame, turns
{party, enemies}, units, units_dropped, commands_party, commands_enemies, commands_unknown,
effects_started, effects_dropped, effects, objects_created, objects_dropped, objects, messages,
texts, log_dropped, log: [[frame, kind, chara, a, b, c]], asserts, script_faults}. A message
or a stand-in counts for the battle by its battle_count or battle_calls (the report's phase
"battle"), and the report's problems and debug_actions sections tell a run that a debug action
changed.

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
    x1_battle_sweep.py [--out DIR] [--ids 68.0,0.5 | --ids-file FILE | --think 68 | --story] [--redo]
                       [--jobs N] [--frames N] [--turns N] [--timeout S] [--report-only]
                       [--policy v3 [--level N | --level story] [--escalate N]] [--set KEY=VALUE]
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
NO_DEVICE = "cannot run on this computer's graphics"  # the program's message when no graphics device is made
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
    # The battle pilot of the program plays the party (pilot=1). The recording only moves the
    # messages and the settlement screen on: the pilot owns the pad while a command is asked for.
    "v3": (20, (PAD_CIRCLE,)),
}
PILOT_POLICIES = ("v3",)
# The party level at places of the story (story_key, level), for the first start of a story
# battle: New Game level 1 at the Virtual Tutorial, then the levels at which the pilot won the
# first battles of each part in a pass that started lower (8 to 23 around cf0680, 25 at cf1751).
STORY_LEVELS = ((210, 1), (300, 3), (400, 10), (680, 20), (1800, 28), (3160, 45))
LEVEL_STEP = 15  # levels added for each new start of a battle the pilot did not win
POLICY_DEFAULT = "v2"
RECORDING_RATE = 59940  # millihertz, as the recordings of the program say

TABLE_FIELDS = ["id", "think", "set", "field_map", "stage", "enemies", "enemy_charas", "enemy_positions",
                "init_script", "turn_start_script", "turn_end_script", "damage_scripts"]
STORY_FIELDS = ["story_scenes", "story_event", "story_level", "story_party"]
RESULT_FIELDS = [
    "outcome", "end", "reason", "seconds", "frames", "final_stage", "begin_frame", "first_turn_frame",
    "end_frame", "turns_party", "turns_enemies", "units_party", "units_enemies", "commands_party",
    "commands_enemies", "effects_started", "effects_distinct", "battle_messages", "settlement",
    "asserts_original_bug", "asserts_limit", "asserts_invariant", "script_faults", "stand_ins",
    "errors", "fault_messages", "crash_signal", "crash_site", "capture_mid", "capture_last",
    "level", "attempts_levels", "scripts_fired", "movies", "result_check", "pilot_plans",
]
SCRIPT_KINDS = {1: "init", 2: "turn_start", 3: "turn_end", 4: "attack", 5: "damage", 6: "camera", 7: "movie"}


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


MAPTBL_SOURCE = os.path.join(ROOT, "games", "x1", "src", "main", "maptbl.c")
MAP_NAME_SOURCES = [os.path.join(ROOT, "games", "x1", "src", "main", name) for name in ("map_1.c", "maptbl.c")]
SCENE_KEY = re.compile(r"data\\scene\\(cf\d+)\.txt$")
EVENT_KEY = re.compile(r"data\\scene\\(ev\d+)\.txt$")
INSN = re.compile(r"^\s+(\d+)\s+(\S+)\s*(.*)$")
FLAG_TEST = "Runtime.getFlags(II)"
FLAG_SET = "Runtime.setFlags(III)"
JUMP_CF = "Runtime.jumpCF(II)"
JUMP_EVENT = "Runtime.jumpEvent(I)"
JUMP_TARGET_MASK = 0xFFFF  # the scene number: the bits above it are flags of the jump
INT_PUSH = re.compile(r"^\s*\d+\s+(?:iconst_(m1|\d)|bipush\s+(-?\d+)|sipush\s+(-?\d+)|ldc(?:_w)?\s+#\d+\s+int\s+(-?\d+))\s*$")
ENEPC_CALL = re.compile(r"invoke\w+\s+#\d+ \S+\.(setGroup|setBatEvent)\((I*)\)")
PARTY_CALL = "Runtime.setPartyData(II)"
PARTY_SLOT_OFFSETS = (0, 4, 8)  # the party id of each attack slot in the words setPartyData writes


def map_numbers():
    """Map name to map number: the index in the name tables of maptbl.c, 100 numbers a group."""
    strings = {}
    folder = os.path.dirname(MAPTBL_SOURCE)
    for name in sorted(os.listdir(folder)):
        if name.endswith(".c"):
            text = open(os.path.join(folder, name), encoding="latin-1").read()
            for symbol, value in re.findall(r'const char (x1_\w+)\[\d*\]\s*=\s*"([^"]*)"', text):
                strings.setdefault(symbol, value)
    table = open(MAPTBL_SOURCE, encoding="latin-1").read()
    arrays = {m.group(1): re.findall(r"\(char \*\)(x1_\w+)", m.group(2))
              for m in re.finditer(r"static char \*(maptbl\d+)\[\d+\]\s*=\s*\{(.*?)\};", table, re.S)}
    numbers = {}
    for group, (array, count) in enumerate(re.findall(r"\{(maptbl\d+), (\d+)\}", table)):
        for index, symbol in enumerate(arrays.get(array, [])[:int(count)]):
            if strings.get(symbol) and strings[symbol] not in numbers:
                numbers[strings[symbol]] = group * 100 + index
    return numbers


def int_push(line):
    match = INT_PUSH.match(line)
    if not match:
        return None
    if match.group(1) is not None:
        return -1 if match.group(1) == "m1" else int(match.group(1))
    return int(next(g for g in match.groups()[1:] if g is not None))


def script_lines(zscript, pack, script):
    """The disassembly of a script, one line per instruction or method header."""
    return subprocess.run([zscript, "disasm", pack, "data\\scene\\" + script + ".evt"], capture_output=True,
                          text=True, errors="replace").stdout.splitlines()


def script_flow(out):
    """What a script does to the story's order: its party settings ("setters": the flags each one
    needs, and the three party ids), its jumps to field and event scenes ("cf", "ev": the scene
    number and the flags the jump needs) and the flags it sets ("sets").

    The flags a call needs are the getFlags tests of its method that skip it when the flag is
    clear: getFlags(F, 1) followed by ifeq, or by iconst_1 and if_icmpne, with the call between
    the test and the branch target. Tests of a clear flag (the scripts' "only once" flags) are
    not needs."""
    flow = {"setters": [], "cf": [], "ev": [], "sets": set()}
    methods = [[]]
    for line in out:
        match = INSN.match(line)
        if match:
            methods[-1].append((int(match.group(1)), match.group(2), match.group(3), line))
        elif "(" in line:
            methods.append([])
    for code in methods:
        tests = []
        for k, (offset, op, rest, line) in enumerate(code):
            if FLAG_TEST in rest and k >= 2 and k + 1 < len(code):
                flag = int_push(code[k - 2][3])
                after = code[k + 1]
                if flag is None:
                    continue
                if after[1] == "ifeq":
                    tests.append((after[0], int(after[2].split()[0]), flag))
                elif after[1] == "iconst_1" and k + 2 < len(code) and code[k + 2][1] == "if_icmpne":
                    tests.append((code[k + 2][0], int(code[k + 2][2].split()[0]), flag))

        def needs(at):
            return frozenset(flag for start, end, flag in tests if start < at < end)

        party = None
        for k, (offset, op, rest, line) in enumerate(code):
            if PARTY_CALL in rest and k >= 2:
                where, value = int_push(code[k - 2][3]), int_push(code[k - 1][3])
                if where is not None and value is not None and (where & 0xFFFF) in PARTY_SLOT_OFFSETS:
                    slot = PARTY_SLOT_OFFSETS.index(where & 0xFFFF)
                    if slot == 0:
                        party = [needs(offset), None, None, None]
                        flow["setters"].append(party)
                    if party:
                        party[slot + 1] = value
            elif JUMP_CF in rest and k >= 2:
                target = int_push(code[k - 2][3])
                if target is not None:
                    flow["cf"].append((target & JUMP_TARGET_MASK, needs(offset)))
            elif JUMP_EVENT in rest and k >= 1:
                target = int_push(code[k - 1][3])
                if target is not None:
                    flow["ev"].append((target & JUMP_TARGET_MASK, needs(offset)))
            elif FLAG_SET in rest and k >= 3:
                if int_push(code[k - 2][3]) == 1 and int_push(code[k - 1][3]) == 1:
                    flag = int_push(code[k - 3][3])
                    if flag is not None:
                        flow["sets"].add(flag)
    flow["setters"] = [(setter[0], tuple(setter[1:])) for setter in flow["setters"]
                       if all(v is not None for v in setter[1:])]
    return flow


def script_enemies(out):
    """The field enemies of a script: per enemy field, the monster sets of its setGroup calls and
    the event flags of its setBatEvent calls, when they are constants."""
    enemies = collections.defaultdict(lambda: {"sets": set(), "event": set()})
    for index, line in enumerate(out):
        match = ENEPC_CALL.search(line)
        if not match:
            continue
        count = len(match.group(2))
        values = [int_push(out[index - k]) for k in range(count, 0, -1)]
        receiver = re.search(r"getfield\s+#\d+ \S+\.(\w+)", out[index - count - 1]) if index > count else None
        enemy = receiver.group(1) if receiver else "?"
        if match.group(1) == "setGroup":
            enemies[enemy]["sets"].update(v for v in values if v is not None and v >= 0)
        elif values[0] is not None:
            enemies[enemy]["event"].add(values[0])
    return enemies


class StoryOrder:
    """What the scripts tell about the story's order beyond the scene numbers: the event flags
    each scene needs (gates), the event that sets each flag (flag_time: the script name of the
    first event scene that sets it, SCE0ccnn, the story's order of events), the party settings
    made under a flag test (resets), and the field an event scene or a developer jump scene is
    reached from (place)."""

    def __init__(self, scene_scripts, flows):
        self.scene_scripts = scene_scripts
        self.flows = flows
        self.script_scenes = collections.defaultdict(list)
        for scene, script in scene_scripts.items():
            self.script_scenes[script].append(scene)
        self.entries = collections.defaultdict(list)
        for script, flow in flows.items():
            for target, needs in flow["cf"]:
                self.entries[f"cf{target:04d}"].append((script, needs))
            for target, needs in flow["ev"]:
                self.entries[f"ev{target:04d}"].append((script, needs))
        self.flag_time = {}
        for scene, script in sorted(scene_scripts.items(), key=lambda item: item[1]):
            if scene.startswith("ev") and script.startswith("SCE"):
                for flag in flows.get(script, {}).get("sets", ()):
                    self.flag_time.setdefault(flag, script)
        self.resets = collections.defaultdict(list)
        for script, flow in sorted(flows.items()):
            if script.startswith("ST"):
                for needs, party in flow["setters"]:
                    for flag in needs:
                        self.resets[flag].append(party)
        self.gates = self._gates()
        self._places = {}

    def _gates(self):
        """The flags each scene needs: the flags all its ways in need, a way in needing the flags
        of its own test and those of the scene it leaves. Scenes with no way in need none."""
        gates = {scene: None for scene in self.scene_scripts}
        for _ in range(64):
            changed = False
            for scene in self.scene_scripts:
                ways = self.entries.get(scene, [])
                if not ways:
                    new = frozenset()
                else:
                    new = None
                    for script, needs in ways:
                        known = [gates[other] for other in self.script_scenes.get(script, [])
                                 if gates[other] is not None]
                        if not known:
                            continue
                        need = needs | frozenset.intersection(*known)
                        new = need if new is None else new & need
                if new is not None and new != gates[scene]:
                    gates[scene] = new
                    changed = True
            if not changed:
                break
        return {scene: gate or frozenset() for scene, gate in gates.items()}

    def reset_party(self, scene):
        """The party a scene is reached with when a flag it needs also guards a party setting of
        the scripts: the setting under the flag the latest event sets (the last of them in that
        script). None when no needed flag guards one."""
        flags = [flag for flag in self.gates.get(scene, ()) if self.resets.get(flag) and flag in self.flag_time]
        if not flags:
            return None
        latest = max(flags, key=lambda flag: (self.flag_time[flag], flag))
        return self.resets[latest][-1]

    def place(self, scene, seen=()):
        """The field scene a scene's story place is: a field scene itself, an event scene or a
        developer jump scene the earliest field its chain of jumps starts from (None if none)."""
        if scene.startswith("cf") and not scene.startswith("cf90"):
            return scene
        if scene in self._places:
            return self._places[scene]
        found = []
        for script, _ in self.entries.get(scene, []):
            for source in self.script_scenes.get(script, []):
                if source not in seen and source != scene:
                    origin = self.place(source, seen + (scene,))
                    if origin:
                        found.append(origin)
        result = min(found, key=story_key) if found else None
        if not seen:
            self._places[scene] = result
        return result


def story_battles(args, known):
    """The battles the story reaches (see the module text), {id: {"scenes": [...], "event": N}}."""
    zscript = os.path.join(os.path.dirname(args.zohar), "..", "tools", "zscript")
    numbers = map_numbers()
    think_map = {word: index for index, word in sorted(think_map_table().items(), reverse=True) if word}
    keys = subprocess.run([zscript, "list", args.pack], capture_output=True, text=True).stdout.split()
    lines = {}
    scene_scripts = {}
    scene_maps = {}
    story = collections.OrderedDict()
    for key in sorted(k for k in keys if SCENE_KEY.match(k) or EVENT_KEY.match(k)):
        scene = (SCENE_KEY.match(key) or EVENT_KEY.match(key)).group(1)
        text = (read_entry(zscript, args.pack, key) or b"").decode("latin-1")
        loadmap = re.search(r"^\s*\d+\s+loadmap\s+(\S+)", text, re.M)
        script = re.search(r"^script\s+(\S+)", text, re.M)
        if not script or (scene.startswith("cf") and not loadmap):
            continue
        scene_scripts[scene] = script.group(1)
        if loadmap and scene.startswith("cf"):
            scene_maps[scene] = loadmap.group(1)
        if script.group(1) not in lines:
            lines[script.group(1)] = script_lines(zscript, args.pack, script.group(1))
    flows = {name: script_flow(out) for name, out in lines.items()}
    args.order = StoryOrder(scene_scripts, flows)
    args.party_setters = []
    enemies = {}
    for scene, loadmap in scene_maps.items():
        script = scene_scripts[scene]
        # A script that sets the party on several paths: the fullest party (the last of equals).
        complete = [party for _, party in flows[script]["setters"]]
        if complete:
            party = max(reversed(complete), key=lambda party: sum(1 for v in party if v))
            args.party_setters.append((story_key(scene), scene, party))
        if script not in enemies:
            enemies[script] = script_enemies(lines[script])
        think = think_map.get(numbers.get(loadmap, -1))
        if think is None:
            continue
        for enemy, found in sorted(enemies[script].items()):
            for monster_set in sorted(found["sets"]):
                battle_id = f"{think}.{monster_set}"
                if battle_id not in known:
                    continue
                entry = story.setdefault(battle_id, {"scenes": [], "event": set()})
                place = f"{scene}:{enemy}"
                if place not in entry["scenes"]:
                    entry["scenes"].append(place)
                entry["event"].update(found["event"])
    for entry in story.values():
        # The low byte goes to cfEvent (Check_Encount); an enemy without setBatEvent leaves 0.
        entry["event"] = max(entry["event"]) & 0xFF if entry["event"] else 0
    return story


def story_key(scene):
    """The place of a scene in the story: its number, with the Woglinde scenes cf0010 to cf0199
    after the Virtual Tutorial (cf0210 to cf0269) and before the Woglinde's Gnosis attack."""
    number = int(scene[2:6])
    return number if number >= 200 else 270 + number / 1000


def story_party(battle_id, args):
    """The party ids of the attack slots the story's scripts set last before the battle's first
    scene, as A.B.C, or "" for the battle entry's own party."""
    places = (args.story or {}).get(battle_id, {}).get("scenes", [])
    scenes = sorted(place.split(":")[0] for place in places)
    if not scenes:
        return ""
    order = getattr(args, "order", None)
    first = min(scenes, key=story_key)
    if first.startswith("cf90"):
        own = [party for _, scene, party in args.party_setters if scene == first]
        if own:
            return ".".join(str(v) for v in own[0])
    # A party reset of the scripts under a flag the scene needs.
    reset = order.reset_party(first) if order else None
    if reset:
        return ".".join(str(v) for v in reset)
    if first.startswith("cf90"):
        # A developer jump without its own setting: the party at the story's place of the event
        # that jumps to it.
        first = order.place(first) if order else None
        if not first:
            return ""
    before = [(key, party) for key, scene, party in args.party_setters
              if key <= story_key(first) and not scene.startswith("cf90")]
    if not before:
        return ""
    return ".".join(str(v) for v in max(before)[1])


def story_level(battle_id, story, order=None):
    """The party level of the first start of a story battle: the story's progress, read from the
    place of the first scene that starts it (story_key), between the points of STORY_LEVELS. A
    developer jump scene takes the place of the event that jumps to it."""
    places = [place.split(":")[0] for place in story.get(battle_id, {}).get("scenes", [])]
    keys = [story_key(scene) for scene in places if not scene.startswith("cf90")]
    if not keys and order:
        keys = [story_key(order.place(scene)) for scene in places if order.place(scene)]
    if not keys:
        # A developer jump: the story's place of the other battles of the same think file.
        think = battle_id.split(".")[0]
        keys = [story_key(place.split(":")[0]) for other, entry in story.items() if other.split(".")[0] == think
                for place in entry["scenes"] if not place.startswith("cf90")]
    if not keys:
        return 1  # the developer jumps cf90NN start story bosses: no progress known
    place = min(keys)
    for (place0, level0), (place1, level1) in zip(STORY_LEVELS, STORY_LEVELS[1:]):
        if place <= place1:
            return max(1, round(level0 + (level1 - level0) * max(0, place - place0) / (place1 - place0)))
    return STORY_LEVELS[-1][1]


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


def battle_level(battle_def, args):
    if args.policy not in PILOT_POLICIES:
        return 0
    if args.level == "story":
        return story_level(battle_def["id"], args.story, getattr(args, "order", None))
    return int(args.level) if args.level else 0


def run_battle(battle_def, args):
    """One battle; under the pilot, again with a higher party level while it is not won, and
    for a story party of fewer than three members once more with the last full party the
    story's scripts set before (a player brings the members the story gave back)."""
    level = battle_level(battle_def, args)
    party = story_party(battle_def["id"], args) if args.story else ""
    levels = []
    while True:
        record = run_battle_once(battle_def, args, level, party)
        levels.append(f"{level}:{record['end']}" + (f"({party})" if party else ""))
        if (args.policy not in PILOT_POLICIES or record["end"] not in ("lost", "turn_limit", "running") or
                level >= 99 or record["outcome"] in ("crash", "hang", "no_device")):
            break
        if len(levels) > args.escalate:
            full = story_full_party(battle_def["id"], args) if args.story else ""
            if not full or full == party:
                break
            party = full  # the same level, the full party
            continue
        level = min(99, max(level, 1) + LEVEL_STEP)
    record["level"] = level
    record["attempts_levels"] = " ".join(levels)
    return record


def story_full_party(battle_id, args):
    """The last party of three members the story's scripts set before the battle's first scene,
    or "" when the battle's own party has three or none is known."""
    own = story_party(battle_id, args)
    if not own or own.count(".0") == 0 and not own.startswith("0."):
        return ""
    places = (args.story or {}).get(battle_id, {}).get("scenes", [])
    keys = [story_key(p.split(":")[0]) for p in places if not p.startswith("cf90")]
    order = getattr(args, "order", None)
    if not keys and order:
        # A developer jump scene: the story's place of the event that jumps to it.
        keys = [story_key(order.place(p.split(":")[0])) for p in places if order.place(p.split(":")[0])]
    if not keys:
        return ""
    full = [(key, party) for key, scene, party in args.party_setters
            if key <= min(keys) and not scene.startswith("cf90") and all(v != 0 for v in party)]
    return ".".join(str(v) for v in max(full)[1]) if full else ""


def run_battle_once(battle_def, args, level, party=""):
    battle_id = battle_def["id"]
    work = os.path.join(args.out, "runs", battle_id)
    game_arg = f"battle={battle_id},quit=1,turns={args.turns}"
    if args.policy in PILOT_POLICIES:
        game_arg += ",pilot=1,kit=1" + (f",level={level}" if level else "")
        event = args.story.get(battle_id, {}).get("event", 0) if args.story else 0
        if event:
            game_arg += f",event={event}"
        if party:
            game_arg += f",party={party}"
    command = [args.zohar, "--game", "x1", "--pack", args.pack, "--data-dir", os.path.join(work, "data"),
               "--hidden", "--step", "--frames", str(args.frames), "--replay", args.recording,
               "--game-arg", game_arg,
               "--report", os.path.join(work, "report.json"),
               "--capture", os.path.join(work, "f%05d.png"), "--capture-every", str(args.capture_every)]
    for setting in args.set:
        command += ["--set", setting]
    record = {"id": battle_id, "think": battle_def["think"], "set": battle_def["set"], "outcome": "ok",
              "end": "none", "reason": "", "crash_signal": "", "crash_site": "", "backtrace": [], "attempts": 0,
              "game_arg": game_arg}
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
    if args.policy in PILOT_POLICIES:
        record["event_captures"] = keep_event_captures(work, battle, args, battle_id)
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


def battle_events(battle):
    """The scripted events of a battle from its log: the first time each script of the monster
    set and of the enemies' damage scripts was queued, and each movie. (frame, label) pairs."""
    events, seen = [], set()
    for frame, kind, chara, a, b, c in battle.get("log", []):
        if kind != "script" or a in (4, 6):  # attack and camera scripts run every turn
            continue
        key = (a, b)
        if a != 7 and key in seen:
            continue
        seen.add(key)
        label = SCRIPT_KINDS.get(a, str(a)) + (f" {b}" if a != 7 else (" started" if c else " failed"))
        events.append((frame, label))
    return events


def keep_event_captures(work, battle, args, battle_id):
    """Pictures of the start, of each scripted event and of the end, and a sheet of them."""
    shots = sorted((int(m.group(1)), os.path.join(work, name))
                   for name in os.listdir(work) for m in [re.match(r"f(\d+)\.png$", name)] if m)
    if not shots or not battle:
        return []
    wanted = [((battle.get("first_turn_frame") or battle.get("begin_frame") or 0), "start")]
    wanted += battle_events(battle)[:22]
    if battle.get("end_frame"):
        wanted.append((battle["end_frame"], "end"))
    wanted.append((shots[-1][0], "last"))
    folder = os.path.join(args.out, "events", battle_id)
    shutil.rmtree(folder, ignore_errors=True)  # the pictures of an earlier start of the battle
    os.makedirs(folder)
    kept = []
    for frame, label in wanted:
        # The capture after the event: its effect is on the screen by then.
        after = [shot for shot in shots if shot[0] >= frame]
        shot = after[0] if after else shots[-1]
        target = os.path.join(folder, f"f{shot[0]:05d}.jpg")
        if not os.path.exists(target):
            keep_picture(shot[1], target)
        kept.append((shot[0], label, target))
    try:
        from PIL import Image, ImageDraw
        columns, cell_w, cell_h, label_h = 4, 256, 224, 14
        rows = (len(kept) + columns - 1) // columns
        sheet = Image.new("RGB", (columns * cell_w, rows * (cell_h + label_h)), (24, 24, 24))
        draw = ImageDraw.Draw(sheet)
        for index, (frame, label, path) in enumerate(kept):
            x, y = (index % columns) * cell_w, (index // columns) * (cell_h + label_h)
            if os.path.exists(path):
                with Image.open(path) as picture:
                    sheet.paste(picture.convert("RGB").resize((cell_w, cell_h)), (x, y + label_h))
            draw.text((x + 2, y + 1), f"{frame} {label}"[:40], fill=(255, 255, 0))
        sheet.save(os.path.join(args.out, "events", battle_id + "_sheet.jpg"), quality=80)
    except ImportError:
        pass
    return [[frame, label] for frame, label, _ in kept]


BATDAT_KEY = "data\\yamamoto\\batdat.bin"
GAIN_TABLE = 0xC6CC - 33 * 0x14  # the gain section, indexed by the enemy's unit id from 33 on
GAIN_RECORD = 0x14
_batdat = {}


def gain_record(args, chara):
    """The gain record of an enemy unit read from batdat.bin of the pack (an independent read):
    experience, money, T, E and S points, and the normal and rare drop items."""
    if "data" not in _batdat:
        zscript = os.path.join(os.path.dirname(args.zohar), "..", "tools", "zscript")
        _batdat["data"] = read_entry(zscript, args.pack, BATDAT_KEY) or b""
    data = _batdat["data"]
    offset = GAIN_TABLE + chara * GAIN_RECORD
    if chara < 33 or offset + GAIN_RECORD > len(data):
        return None
    exp, money, tp, ep, sp = struct.unpack_from("<iHBBB", data, offset)
    return {"exp": exp, "money": money, "points": (tp, ep, sp), "items": (data[offset + 0x10], data[offset + 0x11])}


def result_check(battle, args=None):
    """The settlement values against the data. calcResult's MonsGain (the settlement screen's
    experience, money, points and drops) must equal what the gain records of batdat.bin give for
    the defeated enemies: the sums of experience and money, the sums of the points, each
    multiplied by the Event Slot's multiplier when the slot showed 3 at the enemy's death
    (monsGainSet), and at most one drop per enemy, its normal or rare item."""
    log = battle.get("log", [])
    results = [n for n in log if n[1] == "result"]
    if not results:
        return "no settlement" if battle.get("outcome") == "won" else ""
    exp, money, drops = results[-1][3], results[-1][4], results[-1][5]
    points = [n for n in log if n[1] == "points"]
    problems = []
    want = {"exp": 0, "money": 0, "points": [0, 0, 0], "drops": 0}
    slot = (0, 1)
    independent = args is not None
    for note in log:
        if note[1] == "slot":
            slot = (note[3], note[4])
        if note[1] != "gain":
            continue
        record = gain_record(args, note[2]) if independent else None
        if record is None:
            independent = False
            want["exp"] += note[3]
            want["money"] += note[4]
        else:
            want["exp"] += record["exp"]
            want["money"] += record["money"]
            factor = slot[1] if slot[0] == 3 else 1
            for k in range(3):
                want["points"][k] += record["points"][k] * factor
            if note[5] and note[5] not in record["items"]:
                problems.append(f"drop {note[5]} of {note[2]} not in its record")
        want["drops"] += 1 if note[5] else 0
    if exp != want["exp"]:
        problems.append(f"exp {exp} != {want['exp']}")
    if money != want["money"]:
        problems.append(f"money {money} != {want['money']}")
    if drops > want["drops"]:
        problems.append(f"drops {drops} > {want['drops']}")
    text = f"exp {exp} money {money} drops {drops}"
    if independent and points:
        got = list(points[-1][3:6])
        text += " points " + "/".join(str(v) for v in got)
        if got != want["points"]:
            problems.append(f"points {got} != {want['points']}")
    return ("ok " if not problems else "MISMATCH ") + text + (" (" + ", ".join(problems) + ")" if problems else "")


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


ARGS = None  # the options of the run, for the reads of the pack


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
        scripts = collections.Counter(SCRIPT_KINDS.get(n[3], str(n[3])) for n in battle.get("log", [])
                                      if n[1] == "script")
        row["scripts_fired"] = compact(scripts)
        row["movies"] = sum(1 for n in battle.get("log", []) if n[1] == "script" and n[3] == 7)
        row["result_check"] = result_check(battle, ARGS)
        plans = collections.Counter({1: "attack", 2: "ether", 3: "item", 4: "guard", 5: "give_up"}.get(n[3], "?")
                                    for n in battle.get("log", []) if n[1] == "pilot")
        row["pilot_plans"] = compact(plans)
    row["level"] = record.get("level", "")
    row["attempts_levels"] = record.get("attempts_levels", "")
    return row


def battle_key(battle_id):
    think, monster_set = battle_id.split(".")
    return int(think), int(monster_set)


def story_columns(battle_id, args):
    entry = (args.story or {}).get(battle_id)
    if not entry:
        return {}
    return {"story_scenes": " ".join(entry["scenes"]), "story_event": entry["event"],
            "story_level": story_level(battle_id, args.story, getattr(args, "order", None)),
            "story_party": story_party(battle_id, args)}


def write_outputs(args, battles, records):
    by_id = {b["id"]: b for b in battles}
    ordered = sorted(records.values(), key=lambda r: battle_key(r["id"]))
    with open(os.path.join(args.out, "battles.csv"), "w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=TABLE_FIELDS + STORY_FIELDS + RESULT_FIELDS)
        writer.writeheader()
        for battle in battles:
            row = dict(battle)
            row.update(story_columns(battle["id"], args))
            if battle["id"] in records:
                row.update(result_row(records[battle["id"]]))
            writer.writerow(row)
    with open(os.path.join(args.out, "results.csv"), "w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=TABLE_FIELDS + STORY_FIELDS + RESULT_FIELDS)
        writer.writeheader()
        for record in ordered:
            row = dict(by_id.get(record["id"], {"id": record["id"]}))
            row.update(story_columns(record["id"], args))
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
    parser.add_argument("--story", dest="story_mode", action="store_true", help="the battles the story reaches (see the module text)")
    parser.add_argument("--level", default="", help="v3: the party level, a number or 'story' (the story's progress)")
    parser.add_argument("--escalate", type=int, default=3, help="v3: new starts 15 levels higher for a battle not won")
    parser.add_argument("--set", action="append", default=[], help="a program option for every run (KEY=VALUE)")
    args = parser.parse_args()
    global ARGS
    ARGS = args
    args.jobs = max(1, min(args.jobs, MAX_JOBS))
    args.out = os.path.abspath(args.out)
    args.pack = os.path.abspath(args.pack)
    os.makedirs(os.path.join(args.out, "captures"), exist_ok=True)
    args.recording = os.path.join(args.out, "input.zrec")
    write_recording(args.recording, args.frames + 1, args.policy)

    battles = list_battles(args)
    known = {b["id"]: b for b in battles}
    wanted = battles
    args.story = {}
    args.party_setters = []
    args.order = None
    if args.story_mode:
        args.story = story_battles(args, known)
        with open(os.path.join(args.out, "story.csv"), "w", newline="") as handle:
            writer = csv.writer(handle)
            writer.writerow(["id", "stage", "enemies", "scenes", "event", "level", "party", "init_script",
                             "turn_start_script", "turn_end_script", "damage_scripts"])
            for battle_id, entry in args.story.items():
                battle = known[battle_id]
                writer.writerow([battle_id, battle["stage"], battle["enemy_charas"], " ".join(entry["scenes"]),
                                 entry["event"], story_level(battle_id, args.story, args.order),
                                 story_party(battle_id, args),
                                 battle["init_script"],
                                 battle["turn_start_script"], battle["turn_end_script"], battle["damage_scripts"]])
        print(f"{len(args.story)} battles the story reaches (story.csv)", flush=True)
    ids = [i.strip() for i in args.ids.split(",") if i.strip()]
    if args.ids_file:
        with open(args.ids_file) as handle:
            ids += [line.strip() for line in handle if line.strip() and not line.startswith("#")]
    thinks = {int(t) for t in args.think.split(",") if t.strip()}
    if args.story_mode and not ids and not thinks:
        wanted = [b for b in battles if b["id"] in args.story]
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
    if args.story:
        # Story battles in story order: the place of the first scene that starts each.
        def first_place(battle):
            places = [p.split(":")[0] for p in args.story.get(battle["id"], {}).get("scenes", [])]
            return min((story_key(p) for p in places), default=99999)
        todo.sort(key=lambda battle: (first_place(battle), battle_key(battle["id"])))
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
