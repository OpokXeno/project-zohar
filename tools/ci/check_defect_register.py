#!/usr/bin/env python3
"""Checks the game's register of the original's defects against the code that reports them.

Usage: check_defect_register.py ROOT [GAME]   (GAME defaults to x1)

The register games/GAME/ORIGINAL_DEFECTS.txt lists each defect or limit of the original game
under an id (A1, B5, D1...). Each entry has a line "Reported: at run time" or "Reported: no
run-time site". The code reports a defect with X1_ORIGINAL_DEFECT(ID, text) and a limit with
X1_ORIGINAL_LIMIT(ID, text) (the macros take the game's prefix in upper case).

The check fails when:
- the code uses an id that the register does not have;
- an entry says "at run time" and no site of the code reports its id;
- an entry says "no run-time site" and a site reports its id;
- an entry has no "Reported:" line, or an id is listed twice;
- a site still reports a defect or a limit of the original without an id (ZDBG_ORIGINAL_BUG or
  zdbg_assert_fail with ZDBG_KIND_ORIGINAL_BUG or ZDBG_KIND_LIMIT in the game's code).

Prints one line per failure and exits with 1, or prints a summary and exits with 0.
"""
import os
import re
import sys

ENTRY = re.compile(r"^([A-Z]\d{1,3})\s+\S")
REPORTED = re.compile(r"^\s+Reported:\s*(.*)$")
SOURCE_SUFFIXES = (".c", ".h", ".cpp", ".inc")


def read_register(path, failures):
    entries = {}
    current = None
    with open(path, encoding="utf-8") as f:
        for number, line in enumerate(f, 1):
            line = line.rstrip("\n")
            if line.startswith("#"):
                continue
            m = ENTRY.match(line)
            if m:
                current = m.group(1)
                if current in entries:
                    failures.append(f"{path}:{number}: the id {current} is listed twice")
                entries[current] = None
                continue
            m = REPORTED.match(line)
            if m and current and entries.get(current) is None:
                value = m.group(1).strip()
                if value == "at run time":
                    entries[current] = True
                elif value == "no run-time site":
                    entries[current] = False
                else:
                    failures.append(f"{path}:{number}: {current}: 'Reported:' must say 'at run time' or "
                                    f"'no run-time site', not '{value}'")
                    entries[current] = False
    for ident, value in entries.items():
        if value is None:
            failures.append(f"{path}: {ident} has no 'Reported:' line")
    return entries


def scan_code(game_root, prefix, failures):
    call = re.compile(r"\b" + prefix + r"_ORIGINAL_(?:DEFECT|LIMIT)\s*\(\s*([A-Za-z0-9_]+)\s*,")
    unnamed = re.compile(r"\bZDBG_ORIGINAL_BUG\s*\(|\bzdbg_assert_fail\s*\(\s*ZDBG_KIND_(?:ORIGINAL_BUG|LIMIT)\b")
    sites = {}
    for folder, _, names in os.walk(game_root):
        for name in sorted(names):
            if not name.endswith(SOURCE_SUFFIXES):
                continue
            path = os.path.join(folder, name)
            with open(path, encoding="utf-8", errors="replace") as f:
                text = f.read()
            for m in call.finditer(text):
                line = text.count("\n", 0, m.start()) + 1
                # The macro's own definition names its parameter, not an id.
                if text[max(0, m.start() - 8):m.start()].endswith("define "):
                    continue
                sites.setdefault(m.group(1), []).append(f"{path}:{line}")
            for m in unnamed.finditer(text):
                line = text.count("\n", 0, m.start()) + 1
                failures.append(f"{path}:{line}: a report of the original's defects or limits without a register id "
                                f"(use {prefix}_ORIGINAL_DEFECT or {prefix}_ORIGINAL_LIMIT)")
    return sites


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    root = sys.argv[1]
    game = sys.argv[2] if len(sys.argv) > 2 else "x1"
    game_root = os.path.join(root, "games", game)
    register = os.path.join(game_root, "ORIGINAL_DEFECTS.txt")
    failures = []
    entries = read_register(register, failures)
    sites = scan_code(game_root, game.upper(), failures)
    for ident, places in sorted(sites.items()):
        if ident not in entries:
            for place in places:
                failures.append(f"{place}: the id {ident} is not in {register}")
        elif entries[ident] is False:
            failures.append(f"{places[0]}: {ident} is reported here but its entry says 'no run-time site'")
    for ident, runtime in sorted(entries.items()):
        if runtime and ident not in sites:
            failures.append(f"{register}: {ident} says 'at run time' but no site reports it")
    for failure in failures:
        print(failure)
    if failures:
        return 1
    print(f"{len(entries)} register entries, {sum(1 for v in entries.values() if v)} reported at run time "
          f"by {sum(len(p) for p in sites.values())} sites: consistent")
    return 0


if __name__ == "__main__":
    sys.exit(main())
