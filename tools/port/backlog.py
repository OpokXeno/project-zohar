#!/usr/bin/env python3
"""Compiles every file of a game's code as far as its errors allow and reports what is left
to do, per file and by class.

  backlog.py --game x1 [--jobs n] [--file src/main/x.c] [--verbose]

Writes games/<game>/BACKLOG.txt: a summary by class, the per-file table and the list
of external data that is declared but defined nowhere.
"""
import concurrent.futures
import json
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from port_game import GAME, LABEL, REPO, ROOT  # noqa: E402

# The compiler policy for game code.
FLAGS = [
    "-std=gnu17", "-c", "-o", os.devnull, "-ferror-limit=0", "-fno-strict-aliasing", "-fwrapv", "-fsigned-char",
    "-ftrivial-auto-var-init=zero", "-fno-builtin", "-Wno-everything",
    "-Werror=int-to-pointer-cast", "-Werror=pointer-to-int-cast", "-Werror=void-pointer-to-int-cast",
    "-Werror=int-conversion",
    "-Werror=incompatible-pointer-types", "-Werror=implicit-function-declaration", "-Werror=implicit-int",
    "-Werror=return-type", "-Werror=excess-initializers", "-Werror=many-braces-around-scalar-init",
    "-I", os.path.join(ROOT, "include"), "-I", os.path.join(REPO, "base", "include"),
    "-I", os.path.join(REPO, "engine", "include"),
    "-include", os.path.join(ROOT, "include", f"{GAME}_port.h"),
]

CLASSES = [
    ("assembly", re.compile(r"invalid instruction|unknown register|invalid (output|input) constraint|unknown token in expression"
                            r"|invalid operand|unrecognized instruction|asm|unexpected token|invalid register")),
    ("pointer size", re.compile(r"cast to smaller integer type|from smaller integer type|incompatible integer to pointer"
                                r"|incompatible pointer to integer|int-to-pointer|pointer-to-int")),
    ("static after extern", re.compile(r"static declaration of '.*' follows non-static declaration")),
    ("missing header", re.compile(r"file not found")),
    ("undeclared name", re.compile(r"undeclared (function|identifier)|unknown type name|implicit declaration|has no member named"
                                   r"|incomplete type|undeclared")),
    ("conflicting declaration", re.compile(r"conflicting types|redefinition|redeclared|different kind of symbol")),
    ("incompatible pointer", re.compile(r"incompatible (function )?pointer types")),
]
SDK = re.compile(r"'((?:sce|Sce|SCE_)\w+|\w*(?:Thread|Sema|Intc|Dmac|Sif|Alarm|Cache)\w*)'")


def classify(message):
    for name, pattern in CLASSES:
        if pattern.search(message):
            return name
    return "other"


def compile_file(rel):
    # As the build compiles them: a file sees its own folder, and an overlay's file also the
    # private headers of the main unit (games/CMakeLists.txt).
    command = ["clang"] + FLAGS + ["-I", os.path.join(ROOT, os.path.dirname(rel)),
                                   "-I", os.path.join(ROOT, "src", "main"), os.path.join(ROOT, rel)]
    result = subprocess.run(command, capture_output=True, text=True)
    counts = {}
    samples = []
    sdk = set()
    for line in result.stderr.splitlines():
        match = re.match(r"(.*?):(\d+):(\d+): (fatal error|error): (.*)", line)
        if not match:
            continue
        kind = classify(match.group(5))
        counts[kind] = counts.get(kind, 0) + 1
        for name in SDK.findall(match.group(5)):
            if re.match(r"(sce|Sce|SCE_)", name):
                sdk.add(name)
        if len(samples) < 400:
            samples.append(f"{os.path.relpath(match.group(1), ROOT)}:{match.group(2)}: [{kind}] {match.group(5)}")
    return rel, counts, samples, sorted(sdk)


def undefined_external_data():
    out = subprocess.run(
        ["ctags", "-R", "--languages=C", "--kinds-C=vx", "--output-format=json", "-o", "-", "src", "include"],
        cwd=ROOT, capture_output=True, text=True, check=True,
    ).stdout
    defined, declared = set(), {}
    for line in out.splitlines():
        tag = json.loads(line)
        if tag.get("_type") != "tag":
            continue
        if tag["kind"] == "variable":
            defined.add(tag["name"])
        elif tag["kind"] == "externvar":
            declared.setdefault(tag["name"], tag["path"])
    return sorted((name, path) for name, path in declared.items() if name not in defined)


def main():
    jobs = os.cpu_count() or 4
    only = None
    verbose = "--verbose" in sys.argv
    for i, arg in enumerate(sys.argv):
        if arg == "--jobs":
            jobs = int(sys.argv[i + 1])
        if arg == "--file":
            only = sys.argv[i + 1]
    files = []
    for folder, _, names in os.walk(os.path.join(ROOT, "src")):
        for name in sorted(names):
            if name.endswith(".c"):
                files.append(os.path.relpath(os.path.join(folder, name), ROOT).replace(os.sep, "/"))
    files.sort()
    if only:
        files = [only]
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        results = list(pool.map(compile_file, files))
    if only:
        for line in results[0][2]:
            print(line)
        print(results[0][1])
        return 0

    totals = {}
    clean = []
    sdk_names = set()
    for rel, counts, _, sdk in results:
        sdk_names.update(sdk)
        if not counts:
            clean.append(rel)
        for kind, n in counts.items():
            totals[kind] = totals.get(kind, 0) + n
    undefined = undefined_external_data()
    kinds = [name for name, _ in CLASSES] + ["other"]
    lines = []
    lines.append(f"Backlog of the {LABEL} game code, written by tools/port/backlog.py.")
    lines.append("Each file is compiled for the host with the compiler policy for game code.")
    lines.append("")
    lines.append(f"files: {len(results)}, without errors: {len(clean)}")
    for kind in kinds:
        lines.append(f"  {kind:26s} {totals.get(kind, 0):7d} errors in {sum(1 for r in results if r[1].get(kind)):4d} files")
    lines.append("")
    lines.append(f"development kit names that errors mention: {len(sdk_names)}")
    lines.append("")
    lines.append("Per file (errors by class: " + ", ".join(kinds) + "):")
    for rel, counts, _, _ in results:
        row = " ".join(f"{counts.get(kind, 0):5d}" for kind in kinds)
        lines.append(f"  {rel:52s} {row}")
    lines.append("")
    lines.append(f"External data declared but defined in no source file: {len(undefined)}")
    for name, path in undefined:
        lines.append(f"  {name}  (declared in {path})")
    with open(os.path.join(ROOT, "BACKLOG.txt"), "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")
    print("\n".join(lines[:14]))
    if verbose:
        for _, _, samples, _ in results:
            for line in samples[:5]:
                print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
