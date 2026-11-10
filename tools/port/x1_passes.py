#!/usr/bin/env python3
"""Scripted source passes on the copied Episode I tree (games/x1).

  x1_passes.py apply     runs the passes in place on a freshly copied and reformatted tree
  x1_passes.py report    prints what the passes would find, without writing

Passes, in this order:

1. Raw-address calls. A name of the form func_A191C0 or func_00A11108 stands for a
   call from the main unit to an address inside an overlay. It becomes the overlay
   function's own name, taken from the address-to-function lists under
   reference/symbols. A call inside a function body is wrapped so that it asserts
   that the expected overlay is the current one.
2. The type long. It had 64 bits on the console. Every plain, signed or unsigned
   long becomes a fixed 64-bit type. long long is left as it is.
3. The x1_ prefix on every external symbol that the game code defines, so that the
   games can be linked into one program. The sound driver and its remote module
   define names that the main unit also defines (the client copies of the remote
   layer). Those get the unit's name in the prefix.

The passes work on tokens: comments, string literals and include lines are left
alone, and a name is renamed everywhere it appears as an identifier.
"""
import json
import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ROOT = os.path.join(REPO, "games", "x1")
MARK = os.path.join(ROOT, "PASSES_APPLIED.txt")
OVERLAYS = ("ov01", "ov02", "ov10", "ov11", "ov12")
OVERLAY_NUMBER = {"ov01": 1, "ov02": 2, "ov10": 10, "ov11": 11, "ov12": 12}
# Addresses that name different functions in different overlays. The callers are
# the battle entry code of the main unit, which runs with overlay 1 resident.
RAW_CALL_CHOICE = {0x00A0B5F0: "ov01", 0x00A22668: "ov01"}
NEVER_RENAME = {"main"}

TOKEN = re.compile(
    r"""
      (?P<comment>//[^\n]*|/\*.*?\*/)
    | (?P<string>"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*')
    | (?P<include>^[ \t]*\#[ \t]*include[^\n]*)
    | (?P<ident>[A-Za-z_]\w*)
    """,
    re.S | re.M | re.X,
)
RAW_NAME = re.compile(r"^func_(?:00)?([0-9A-Fa-f]{6})$")


def source_files():
    out = []
    for top in ("src", "include"):
        for folder, _, files in os.walk(os.path.join(ROOT, top)):
            for name in sorted(files):
                if name.endswith((".c", ".h", ".inc")):
                    out.append(os.path.join(folder, name))
    return sorted(out)


def unit_of(path):
    parts = os.path.relpath(path, ROOT).replace(os.sep, "/").split("/")
    if parts[0] == "src" and parts[1] == "audio":
        return parts[2]
    return parts[1] if len(parts) > 2 else "shared"


def load_overlay_symbols():
    by_address = {}
    for overlay in OVERLAYS:
        with open(os.path.join(ROOT, "reference", "symbols", f"{overlay}.txt"), encoding="utf-8") as handle:
            for line in handle:
                match = re.match(r"(\w+)\s*=\s*0x([0-9A-Fa-f]+);\s*//\s*type:func", line)
                if match:
                    by_address.setdefault(int(match.group(2), 16), {})[overlay] = match.group(1)
    return by_address


def external_definitions():
    """Names of functions and variables with external linkage that the sources define, per unit."""
    out = subprocess.run(
        ["ctags", "-R", "--languages=C", "--kinds-C=fv", "--output-format=json", "-o", "-", "src"],
        cwd=ROOT, capture_output=True, text=True, check=True,
    ).stdout
    units = {}
    for line in out.splitlines():
        tag = json.loads(line)
        if tag.get("_type") != "tag" or tag.get("file"):
            continue
        units.setdefault(tag["name"], set()).add(unit_of(os.path.join(ROOT, tag["path"])))
    for name in NEVER_RENAME:
        units.pop(name, None)
    return units


def rewrite(text, on_ident):
    """Calls on_ident(name, start, text) for every identifier outside comments, strings and include lines."""
    pieces = []
    last = 0
    for match in TOKEN.finditer(text):
        if match.lastgroup != "ident":
            continue
        replacement = on_ident(match.group(0), match.start(), text)
        if replacement is not None and replacement != match.group(0):
            pieces.append(text[last:match.start()])
            pieces.append(replacement)
            last = match.end()
    pieces.append(text[last:])
    return "".join(pieces)


def pass_raw_calls(text, symbols, stats):
    def on_ident(name, start, whole):
        match = RAW_NAME.match(name)
        if not match:
            return None
        address = int(match.group(1), 16)
        candidates = symbols.get(address, {})
        overlay = RAW_CALL_CHOICE.get(address)
        if overlay is None and len(set(candidates.values())) == 1:
            overlay = next(iter(candidates))
        if overlay is None or overlay not in candidates:
            stats.setdefault("unresolved", set()).add(name)
            return None
        target = candidates[overlay]
        stats["raw"] = stats.get("raw", 0) + 1
        line_start = whole.rfind("\n", 0, start) + 1
        indented = whole[line_start:line_start + 1] in (" ", "\t")
        rest = whole[start + len(name):start + len(name) + 1]
        if indented and rest == "(":
            stats["raw_calls"] = stats.get("raw_calls", 0) + 1
            return f"X1_OVERLAY_CALL({OVERLAY_NUMBER[overlay]}, {target})"
        return target

    return rewrite(text, on_ident)


LONG_FORMS = [
    (re.compile(r"\bunsigned\s+long\s+int\b(?!\s+long)"), "x1_u64"),
    (re.compile(r"\bunsigned\s+long\b(?!\s+long)"), "x1_u64"),
    (re.compile(r"\bsigned\s+long\s+int\b(?!\s+long)"), "x1_s64"),
    (re.compile(r"\bsigned\s+long\b(?!\s+long)"), "x1_s64"),
    (re.compile(r"\blong\s+int\b"), "x1_s64"),
]


def pass_long(text, stats):
    """Works on code with comments and strings masked out, so that prose is not touched."""
    masked = list(text)
    for match in TOKEN.finditer(text):
        if match.lastgroup in ("comment", "string", "include"):
            for i in range(match.start(), match.end()):
                if masked[i] != "\n":
                    masked[i] = "\x00"
    code = "".join(masked)
    edits = []
    for pattern, replacement in LONG_FORMS:
        for match in pattern.finditer(code):
            edits.append((match.start(), match.end(), replacement))
    taken = [False] * len(code)
    for start, end, _ in edits:
        for i in range(start, end):
            taken[i] = True
    for match in re.finditer(r"\blong\b", code):
        if taken[match.start()]:
            continue
        before = code[:match.start()].rstrip()
        after = code[match.end():].lstrip()
        if before.endswith("long") or after.startswith("long") or after.startswith("double"):
            continue  # long long and long double keep their meaning
        if re.search(r"\bunsigned$", before) or re.search(r"\bsigned$", before):
            continue  # handled above
        edits.append((match.start(), match.end(), "x1_s64"))
    # Overlapping edits cannot happen: the longer forms were collected first and marked.
    edits = sorted(set(edits))
    result = []
    last = 0
    for start, end, replacement in edits:
        if start < last:
            continue
        result.append(text[last:start])
        result.append(replacement)
        last = end
        stats["long"] = stats.get("long", 0) + 1
    result.append(text[last:])
    return "".join(result)


def pass_prefix(text, unit, definitions, stats):
    def on_ident(name, start, whole):
        units = definitions.get(name)
        if not units:
            return None
        stats["prefix"] = stats.get("prefix", 0) + 1
        if len(units) > 1 and unit in ("ssd", "rssd") and unit in units:
            return f"x1_{unit}_{name}"
        return f"x1_{name}"

    return rewrite(text, on_ident)


def run(write):
    if write and os.path.exists(MARK):
        sys.exit("the passes were already applied to this tree (PASSES_APPLIED.txt exists)")
    symbols = load_overlay_symbols()
    definitions = external_definitions()
    stats = {}
    changed = 0
    for path in source_files():
        with open(path, encoding="utf-8", errors="surrogateescape") as handle:
            original = handle.read()
        text = pass_raw_calls(original, symbols, stats)
        text = pass_long(text, stats)
        # The reference headers under include/ssd and include/rssd belong to those units.
        rel = os.path.relpath(path, ROOT).replace(os.sep, "/").split("/")
        unit = unit_of(path) if rel[0] == "src" else (rel[1] if rel[1] in ("ssd", "rssd") else "shared")
        text = pass_prefix(text, unit, definitions, stats)
        if text != original:
            changed += 1
            if write:
                with open(path, "w", encoding="utf-8", errors="surrogateescape") as handle:
                    handle.write(text)
    duplicates = sorted(name for name, units in definitions.items() if len(units) > 1)
    print(f"external names defined by the sources: {len(definitions)}")
    print(f"names defined by more than one unit:   {len(duplicates)} (all between the main unit and the sound units)")
    print(f"raw-address names replaced:            {stats.get('raw', 0)} ({stats.get('raw_calls', 0)} as checked calls)")
    print(f"raw-address names left unresolved:     {sorted(stats.get('unresolved', []))}")
    print(f"long types replaced:                   {stats.get('long', 0)}")
    print(f"identifier tokens prefixed:            {stats.get('prefix', 0)}")
    print(f"files changed:                         {changed}")
    if write:
        with open(MARK, "w", encoding="utf-8") as handle:
            handle.write("The scripted passes of tools/port/x1_passes.py were applied to this tree once.\n")
            handle.write(f"external names: {len(definitions)}\n")
            handle.write(f"raw-address names replaced: {stats.get('raw', 0)}\n")
            handle.write(f"raw-address names unresolved: {' '.join(sorted(stats.get('unresolved', [])))}\n")
            handle.write(f"long types replaced: {stats.get('long', 0)}\n")
            handle.write(f"identifier tokens prefixed: {stats.get('prefix', 0)}\n")
            handle.write("names defined by the main unit and by a sound unit (the sound unit's carry its name):\n")
            for name in duplicates:
                handle.write(f"  {name}: {' '.join(sorted(definitions[name]))}\n")


if __name__ == "__main__":
    if len(sys.argv) == 2 and sys.argv[1] in ("apply", "report"):
        run(sys.argv[1] == "apply")
    else:
        sys.exit(__doc__)
