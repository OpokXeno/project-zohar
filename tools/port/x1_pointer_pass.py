#!/usr/bin/env python3
"""Widens address arithmetic that the original did in 32-bit integers.

The copied code often turns a pointer into a 32-bit integer, computes with it and turns the
result back into a pointer on the same line, for example to align an address:

    p = (u8 *)(((u32)p + 0xF) & ~0xF);

On a 64-bit host the integer must have the width of a pointer. For every line where the
compiler reports both directions of the conversion, this pass changes the integer type of
the pointer-to-integer casts to uintptr_t and widens unsigned mask literals, then compiles
the file again. A file keeps its change only when the line's errors are gone and no new
error appeared. Lines with only one direction of the conversion are left for hand work:
they store an address in an integer or build a pointer from a number, which needs a decision.
"""
import concurrent.futures
import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ROOT = os.path.join(REPO, "games", "x1")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import x1_backlog  # noqa: E402

TO_INT = re.compile(r"(.*?):(\d+):(\d+): error: cast to smaller integer type")
TO_POINTER = re.compile(r"(.*?):(\d+):(\d+): error: cast to '.*' from smaller integer type")
ANY_ERROR = re.compile(r"(.*?):(\d+):(\d+): error: ")
INT_CAST = re.compile(r"\(\s*(?:u32|s32|unsigned int|unsigned|int|uint|u_int|unsigned long|x1_u64)\s*\)")


def compile_errors(rel):
    command = ["clang"] + x1_backlog.FLAGS + ["-I", os.path.join(ROOT, os.path.dirname(rel)), os.path.join(ROOT, rel)]
    return subprocess.run(command, capture_output=True, text=True).stderr.splitlines()


def process(rel):
    path = os.path.join(ROOT, rel)
    before = compile_errors(rel)
    to_int, to_pointer = {}, set()
    for line in before:
        match = TO_INT.match(line)
        if match and os.path.abspath(match.group(1)) == path:
            to_int.setdefault(int(match.group(2)), []).append(int(match.group(3)))
        match = TO_POINTER.match(line)
        if match and os.path.abspath(match.group(1)) == path:
            to_pointer.add(int(match.group(2)))
    targets = sorted(set(to_int) & to_pointer)
    if not targets:
        return rel, 0, 0
    with open(path, encoding="utf-8", errors="surrogateescape") as handle:
        original = handle.readlines()
    lines = list(original)
    for number in targets:
        text = lines[number - 1]
        # The casts at the reported columns, from the right so that columns stay valid.
        for column in sorted(set(to_int[number]), reverse=True):
            match = INT_CAST.match(text, column - 1)
            if match:
                text = text[:match.start()] + "(uintptr_t)" + text[match.end():]
        # A mask of an unsigned 32-bit type would clear the upper half of the address,
        # whatever way it is spelled, so every mask on the line is widened before it is inverted.
        text = re.sub(r"&\s*~\s*(?!\(uintptr_t\))", "& ~(uintptr_t)", text)
        lines[number - 1] = text
    with open(path, "w", encoding="utf-8", errors="surrogateescape") as handle:
        handle.writelines(lines)
    after = compile_errors(rel)
    count_before = sum(1 for line in before if ANY_ERROR.match(line))
    count_after = sum(1 for line in after if ANY_ERROR.match(line))
    still = set()
    for line in after:
        match = ANY_ERROR.match(line)
        if match and os.path.abspath(match.group(1)) == path and int(match.group(2)) in targets:
            still.add(int(match.group(2)))
    if still:
        # Keep the lines that were fixed, put the others back.
        for number in still:
            lines[number - 1] = original[number - 1]
        with open(path, "w", encoding="utf-8", errors="surrogateescape") as handle:
            handle.writelines(lines)
        after = compile_errors(rel)
        count_after = sum(1 for line in after if ANY_ERROR.match(line))
    if count_after > count_before:
        with open(path, "w", encoding="utf-8", errors="surrogateescape") as handle:
            handle.writelines(original)
        return rel, 0, len(targets)
    return rel, count_before - count_after, len(still)


def main():
    files = []
    for folder, _, names in os.walk(os.path.join(ROOT, "src")):
        for name in sorted(names):
            if name.endswith(".c"):
                files.append(os.path.relpath(os.path.join(folder, name), ROOT).replace(os.sep, "/"))
    with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool:
        results = list(pool.map(process, sorted(files)))
    fixed = sum(r[1] for r in results)
    left = sum(r[2] for r in results)
    print(f"{fixed} errors fixed in {sum(1 for r in results if r[1])} files, {left} lines left as they were")


if __name__ == "__main__":
    main()
