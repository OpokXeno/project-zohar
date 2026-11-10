#!/usr/bin/env python3
"""Checks the dependency rules of the source tree by scanning include lines.

1. Game code includes only the base's public headers, engine headers and its own
   headers. It never includes a third-party header. The converter part of a game
   (games/<game>/convert) is tool code and may use the hashing library.
2. The base never includes a header of a game module or of the engine.
3. One game module never includes a header of another game module.
4. The graphics library's headers are included only under base/render/gpu.

Usage: check_includes.py [repository root]. Exit status 1 when a rule is broken.
"""
import os
import re
import sys

INCLUDE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]')
SOURCE_EXT = (".c", ".h", ".cpp", ".hpp", ".cc", ".inc")

# Standard headers that game code (C17) may include.
C_STANDARD = {
    "assert.h", "ctype.h", "errno.h", "float.h", "inttypes.h", "limits.h", "math.h", "setjmp.h",
    "stdarg.h", "stdbool.h", "stddef.h", "stdint.h", "stdio.h", "stdlib.h", "string.h", "stdalign.h",
    "stdnoreturn.h", "time.h",
}
GPU_HEADERS = ("webgpu/", "webgpu.h", "wgpu.h")
CONVERTER_EXTRA = {"xxhash.h", "zstd.h"}


def is_cxx_standard(name):
    return "/" not in name and "." not in name


def load_ported(root):
    """Files of copied game code that have been ported. The rules bind those. The
    rest of the copied tree is backlog: its findings are counted, not failed."""
    ported = set()
    for game in ("x1", "x2", "x3"):
        path = os.path.join(root, "games", game, "PORT_STATUS.txt")
        if os.path.exists(path):
            with open(path, encoding="utf-8") as handle:
                for line in handle:
                    line = line.strip()
                    if line and not line.startswith("#"):
                        ported.add(f"games/{game}/{line}")
    return ported


def is_backlog(rel, ported):
    parts = rel.split("/")
    return len(parts) > 3 and parts[0] == "games" and parts[2] in ("src", "include") and rel not in ported


SCAN_ROOT = "."


def scan(root):
    global SCAN_ROOT
    SCAN_ROOT = root
    problems = []
    backlog = 0
    ported = load_ported(root)
    for top in ("base", "engine", "games", "app", "tools"):
        for folder, _, files in os.walk(os.path.join(root, top)):
            for file in files:
                if not file.endswith(SOURCE_EXT):
                    continue
                path = os.path.join(folder, file)
                rel = os.path.relpath(path, root).replace(os.sep, "/")
                with open(path, encoding="utf-8", errors="replace") as handle:
                    for number, line in enumerate(handle, 1):
                        match = INCLUDE.match(line)
                        if match:
                            problem = check(rel, match.group(2))
                            if problem and is_backlog(rel, ported):
                                backlog += 1
                            elif problem:
                                problems.append(f"{rel}:{number}: {problem}")
    return problems, backlog


def check(rel, name):
    parts = rel.split("/")
    is_gpu_header = name.startswith(GPU_HEADERS[0]) or name in GPU_HEADERS[1:]
    if is_gpu_header and not rel.startswith("base/render/gpu/"):
        return f"rule 4: '{name}' may only be included under base/render/gpu"
    if parts[0] == "base":
        if name.startswith(("games/", "engine/", "x1_", "x2_", "x3_")):
            return f"rule 2: the base includes a game or engine header '{name}'"
        return None
    if parts[0] == "games" and len(parts) > 2:
        game = parts[1]
        converter = parts[2] == "convert"
        other_games = {"x1", "x2", "x3"} - {game}
        for other in other_games:
            if name.startswith((f"{other}_", f"{other}/", f"games/{other}/")):
                return f"rule 3: game '{game}' includes a header of game '{other}': '{name}'"
        if name.startswith(("zohar/", "engine/", f"{game}_", f"{game}/")):
            return None
        # The copied tree's own headers, by their paths under games/<game>/include and src.
        for base in ("include", "src"):
            if os.path.exists(os.path.join(SCAN_ROOT, "games", game, base, name)):
                return None
        # A header that sits beside the sources of another unit of the same game (the overlays
        # use the main unit's local headers).
        source_root = os.path.join(SCAN_ROOT, "games", game, "src")
        if "/" not in name and os.path.isdir(source_root):
            for unit in os.listdir(source_root):
                if os.path.exists(os.path.join(source_root, unit, name)):
                    return None
        if name in C_STANDARD:
            return None
        if converter and (name in CONVERTER_EXTRA or is_cxx_standard(name)):
            return None
        # A header that sits next to the including file.
        if os.path.exists(os.path.join(SCAN_ROOT, os.path.dirname(rel), name)):
            return None
        return f"rule 1: game code includes '{name}', which is neither a base, engine, own nor standard C header"
    return None


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.getcwd()
    problems, backlog = scan(root)
    for problem in problems:
        print(problem)
    print(f"include rules: {len(problems)} problem(s), {backlog} in game files not ported yet")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
