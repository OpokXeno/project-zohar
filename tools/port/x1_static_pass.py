#!/usr/bin/env python3
"""Removes external declarations of names that their file defines as static.

The original compiler accepted `extern int x;` followed by `static int x;`. The
host compiler does not. For every such error this pass turns the earlier
external declaration into a static one when it is a one-line declaration in the
file itself or in the file's own header. Rerun until it reports nothing new.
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

ERROR = re.compile(r"(.*?):(\d+):\d+: error: static declaration of '(\w+)' follows non-static declaration")
NOTE = re.compile(r"(.*?):(\d+):\d+: note: previous declaration is here")


def find(rel):
    command = ["clang"] + x1_backlog.FLAGS + ["-I", os.path.join(ROOT, os.path.dirname(rel)), os.path.join(ROOT, rel)]
    lines = subprocess.run(command, capture_output=True, text=True).stderr.splitlines()
    found = []
    for i, line in enumerate(lines):
        match = ERROR.match(line)
        if not match:
            continue
        for later in lines[i + 1:i + 8]:
            note = NOTE.match(later)
            if note:
                found.append((rel, match.group(3), os.path.abspath(note.group(1)), int(note.group(2))))
                break
    return found


def definition_size(source_path, name):
    """The first dimension of the static array definition of name in the file, as written."""
    with open(source_path, encoding="utf-8", errors="surrogateescape") as handle:
        text = handle.read()
    match = re.search(rf"^static\b[^;=\n(]*\b{name}\s*\[([^\]\n]+)\]", text, re.M)
    return match.group(1).strip() if match else None


def main():
    files = []
    for folder, _, names in os.walk(os.path.join(ROOT, "src")):
        for name in sorted(names):
            if name.endswith(".c"):
                files.append(os.path.relpath(os.path.join(folder, name), ROOT).replace(os.sep, "/"))
    with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool:
        results = [item for found in pool.map(find, sorted(files)) for item in found]
    edits = {}
    owner_of = {}
    skipped = 0
    for rel, name, path, line in results:
        own = {os.path.join(ROOT, rel), os.path.join(ROOT, rel[:-2] + ".h")}
        if path not in own:
            skipped += 1
            print(f"not removed: {name} is declared in {os.path.relpath(path, ROOT)}:{line}, which {rel} does not own")
            continue
        edits.setdefault(path, set()).add((line, name))
        owner_of[path] = rel
    removed = 0
    for path, items in edits.items():
        with open(path, encoding="utf-8", errors="surrogateescape") as handle:
            lines = handle.readlines()
        for line, name in sorted(items, reverse=True):
            text = lines[line - 1]
            if re.search(rf"\b{name}\b", text) and text.rstrip().endswith(";") and "{" not in text:
                # A prototype or an extern data declaration on one line. It becomes a static
                # declaration, so that uses before the definition still see it. An array
                # without a size cannot be declared static: those are left for hand work.
                if re.search(rf"\b{name}\s*\[\s*\]", text):
                    # An array declared without a size cannot be static as it stands. It takes
                    # the size from the static definition of the same name in the source file.
                    size = definition_size(os.path.join(ROOT, owner_of[path]), name)
                    if size is None:
                        skipped += 1
                        print(f"not changed: {os.path.relpath(path, ROOT)}:{line} declares the array {name} "
                              "without a size and its definition gives none")
                        continue
                    text = re.sub(rf"\b{name}\s*\[\s*\]", f"{name}[{size}]", text, count=1)
                    lines[line - 1] = re.sub(r"^(\s*)(extern\b)?\s*", r"\1static ", text, count=1)
                elif re.match(r"\s*extern\b", text):
                    lines[line - 1] = re.sub(r"^(\s*)extern\b", r"\1static", text, count=1)
                else:
                    lines[line - 1] = re.sub(r"^(\s*)", r"\1static ", text, count=1)
                removed += 1
            else:
                skipped += 1
                print(f"not removed: {os.path.relpath(path, ROOT)}:{line} is not a one-line declaration of {name}")
        with open(path, "w", encoding="utf-8", errors="surrogateescape") as handle:
            handle.writelines(lines)
    print(f"{removed} declarations made static, {skipped} left for hand work")


if __name__ == "__main__":
    main()
