#!/usr/bin/env python3
"""The one-time copy of the Episode I decompilation into games/x1, and its check.

  x1_copy.py copy <decompilation root>   copies by the boundary and writes the manifest
  x1_copy.py check                       proves that games/x1 holds no file outside the boundary

The boundary: the C files and headers of src/ and include/, the one C data file
with another extension, and the address-to-function lists as a reference table.
Left out: the vector unit program source, the build scaffolding headers and
every other file of the decompilation.
"""
import hashlib
import os
import shutil
import subprocess
import sys

COMMIT = "6e222e2f669465ae7bebf4df99999125cfb9f990"
REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DEST = os.path.join(REPO, "games", "x1")
MANIFEST = os.path.join(DEST, "COPY_MANIFEST.txt")

EXTRA_DATA = {"src/ov01/data_unit_org_get_data.inc"}
SCAFFOLDING = {"include/include_asm.h", "include/labels.inc", "include/macro.inc", "include/README.md"}
SYMBOL_LISTS = ["main.txt", "ov01.txt", "ov02.txt", "ov10.txt", "ov11.txt", "ov12.txt"]
# 489 headers exist. One of them is the scaffolding header that stays out.
EXPECTED = {"c": 373, "h": 488, "inc": 1}


def inside_boundary(rel):
    """True for a path of the decompilation (relative, with forward slashes) that the copy takes."""
    if rel in SCAFFOLDING:
        return False
    if rel in EXTRA_DATA:
        return True
    if not rel.startswith(("src/", "include/")):
        return False
    return rel.endswith((".c", ".h"))


def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def copy(source):
    head = subprocess.run(["git", "-C", source, "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
    if head != COMMIT:
        sys.exit(f"the decompilation is at {head}, the copy is defined at {COMMIT}")
    tracked = subprocess.run(["git", "-C", source, "ls-files", "src", "include"], capture_output=True, text=True).stdout.split("\n")
    entries = []
    counts = {}
    for rel in sorted(filter(None, tracked)):
        if not inside_boundary(rel):
            continue
        target = os.path.join(DEST, rel)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        shutil.copyfile(os.path.join(source, rel), target)
        entries.append((rel, sha256(target)))
        ext = rel.rsplit(".", 1)[1]
        counts[ext] = counts.get(ext, 0) + 1
    if counts != EXPECTED:
        sys.exit(f"file counts {counts} differ from the expected {EXPECTED}")
    for name in SYMBOL_LISTS:
        rel = f"reference/symbols/{name}"
        target = os.path.join(DEST, rel)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        shutil.copyfile(os.path.join(source, "config", "symbols", name), target)
        entries.append((rel, sha256(target)))
    with open(MANIFEST, "w", encoding="utf-8") as handle:
        handle.write(f"# One-time copy of the Episode I decompilation at commit {COMMIT}.\n")
        handle.write("# Each line: SHA-256 of the file as copied, then its path under games/x1.\n")
        handle.write("# Paths under src/ and include/ are the decompilation's own paths.\n")
        for rel, digest in entries:
            handle.write(f"{digest}  {rel}\n")
    print(f"copied {len(entries)} files: {counts}, {len(SYMBOL_LISTS)} symbol lists")


def check():
    listed = set()
    with open(MANIFEST, encoding="utf-8") as handle:
        for line in handle:
            if not line.startswith("#") and line.strip():
                listed.add(line.split("  ", 1)[1].strip())
    problems = []
    for rel in listed:
        if rel.startswith("reference/symbols/"):
            if os.path.basename(rel) not in SYMBOL_LISTS:
                problems.append(f"{rel}: listed but not a symbol list of the boundary")
        elif not inside_boundary(rel):
            problems.append(f"{rel}: listed but outside the boundary")
    # Files of the copied trees that the manifest does not list were added by the port.
    # They must not look like something taken from outside the boundary.
    for top in ("src", "include"):
        for folder, _, files in os.walk(os.path.join(DEST, top)):
            for name in files:
                rel = os.path.relpath(os.path.join(folder, name), DEST).replace(os.sep, "/")
                if name.endswith((".dvp", ".s", ".S", ".ld", ".vsm", ".dsm")) or rel in SCAFFOLDING:
                    problems.append(f"{rel}: a kind of file the boundary leaves out")
    for problem in problems:
        print(problem)
    print(f"copy boundary: {len(listed)} listed files, {len(problems)} problem(s)")
    return 1 if problems else 0


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "copy":
        copy(sys.argv[2])
    elif len(sys.argv) == 2 and sys.argv[1] == "check":
        sys.exit(check())
    else:
        sys.exit(__doc__)
