#!/usr/bin/env python3
"""Compares, across the files of a game, what each file believes a function looks like.

C checks a call against the declaration its own file sees and nothing else. A file that declares
another file's function by hand, with a result or an argument of another kind, compiles and links
and then passes a pointer through 32 bits or reads a float as an integer. This script compiles
every file listed in PORT_STATUS.txt to the compiler's intermediate form, where a function is
reduced to the kinds that matter for a call (pointer, integer of a width, float, how many), and
reports every function whose callers and definition disagree, every function declared without
its arguments and every one that two files define.

    python3 tools/port/proto_check.py --game x3 [--build build/dev] [--jobs 6]

It needs the compile commands of a configured build (compile_commands.json).
"""
import collections
import concurrent.futures
import json
import os
import re
import shlex
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from port_game import GAME, REPO, ROOT  # noqa: E402

# Words of a parameter or a result that say nothing about how it is passed.
NOISE = re.compile(
    r"\b(noundef|signext|zeroext|nonnull|noalias|nocapture|readonly|writeonly|readnone|returned|immarg|nofree"
    r"|dso_local|hidden|local_unnamed_addr|unnamed_addr|inreg|nest|swiftself|range\([^)]*\)|nofpclass\([^)]*\)"
    r"|captures\([^)]*\)|initializes\([^)]*\)|dead_on_unwind|dead_on_return|writable|align \d+"
    r"|dereferenceable(?:_or_null)?\(\d+\))\b")
LINE = re.compile(r"^(define|declare)\s+(.*?)@([A-Za-z_][\w.]*)\((.*)\)[^()]*$")


def split_arguments(text):
    parts, depth, start = [], 0, 0
    for at, char in enumerate(text):
        if char in "([{<":
            depth += 1
        elif char in ")]}>":
            depth -= 1
        elif char == "," and depth == 0:
            parts.append(text[start:at])
            start = at + 1
    last = text[start:].strip()
    if last:
        parts.append(last)
    return parts


def clean(text):
    text = NOISE.sub(" ", text)
    text = re.sub(r"\s%[\w.]+\s*$", " ", " " + text + " ")  # the name of a parameter in a definition
    return " ".join(text.split())


def signature(result, arguments):
    return clean(result) + " (" + ", ".join(clean(part) for part in split_arguments(arguments)) + ")"


def read_file(entry):
    """The functions one file defines and declares: (file, {name: signature}, {name: signature}, error)."""
    words = shlex.split(entry["command"])
    command, skip = [], 0
    for at, word in enumerate(words):
        if skip:
            skip -= 1
            continue
        if word in ("-o", "-MF", "-MT", "-MQ"):
            skip = 1
            continue
        if word in ("-c", "-MD", "-MMD", "-g") or re.fullmatch(r"-O\w*", word):
            continue
        command.append(word)
    command += ["-O0", "-S", "-emit-llvm", "-o", "-"]
    done = subprocess.run(command, cwd=entry["directory"], capture_output=True, text=True)
    rel = os.path.relpath(entry["file"], ROOT)
    if done.returncode != 0:
        return rel, {}, {}, done.stderr.strip().splitlines()[:1]
    defined, declared = {}, {}
    for line in done.stdout.splitlines():
        if not line.startswith(("define", "declare")):
            continue
        match = LINE.match(line.rstrip(" {"))
        if not match:
            continue
        kind, result, name, arguments = match.groups()
        if "internal" in result.split() or "private" in result.split() or name.startswith("llvm."):
            continue
        result = re.sub(r"\b(weak|linkonce_odr|available_externally|extern_weak|external)\b", " ", result)
        (defined if kind == "define" else declared)[name] = signature(result, arguments)
    return rel, defined, declared, None


def main():
    build, jobs = os.path.join(REPO, "build", "dev"), 6
    arguments = sys.argv[1:]
    while arguments:
        word = arguments.pop(0)
        if word == "--build" and arguments:
            build = os.path.abspath(arguments.pop(0))
        elif word == "--jobs" and arguments:
            jobs = int(arguments.pop(0))
        else:
            sys.exit(__doc__)
    with open(os.path.join(build, "compile_commands.json"), encoding="utf-8") as handle:
        entries = [entry for entry in json.load(handle)
                   if entry["file"].startswith(ROOT + os.sep) and entry["file"].endswith(".c")]
    if not entries:
        sys.exit(f"no file of games/{GAME} in the compile commands of {build}")
    definitions = collections.defaultdict(dict)   # name -> {file: signature}
    declarations = collections.defaultdict(dict)
    failed = []
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        for rel, defined, declared, error in pool.map(read_file, entries):
            if error is not None:
                failed.append((rel, error))
            for name, text in defined.items():
                definitions[name][rel] = text
            for name, text in declared.items():
                declarations[name][rel] = text
    findings = 0
    for name in sorted(definitions):
        places = definitions[name]
        if len(places) > 1 and len(set(places.values())) > 1:
            findings += 1
            print(f"{name}: defined differently in {len(places)} files")
            for rel, text in sorted(places.items()):
                print(f"    {rel}: {text}")
    for name in sorted(declarations):
        if name not in definitions:
            continue
        truth = sorted(definitions[name].items())[0]
        wrong = {rel: text for rel, text in declarations[name].items() if text != truth[1]}
        if not wrong:
            continue
        findings += 1
        print(f"{name}: {truth[1]}   [{truth[0]}]")
        groups = collections.defaultdict(list)
        for rel, text in wrong.items():
            groups[text].append(rel)
        for text, files in sorted(groups.items()):
            note = "   (declared without its arguments)" if text.endswith("(...)") else ""
            print(f"    seen as {text}{note}")
            for rel in sorted(files):
                print(f"        {rel}")
    undefined = collections.defaultdict(set)
    for name in declarations:
        if name not in definitions and len(set(declarations[name].values())) > 1:
            undefined[name] = set(declarations[name].values())
    for name in sorted(undefined):
        if not (name.startswith(GAME + "_") or name[0].islower()):
            continue
        findings += 1
        print(f"{name}: no file of the build defines it, and its users disagree")
        groups = collections.defaultdict(list)
        for rel, text in declarations[name].items():
            groups[text].append(rel)
        for text, files in sorted(groups.items()):
            print(f"    seen as {text}: {', '.join(sorted(files))}")
    for rel, error in sorted(failed):
        print(f"not read (it does not compile): {rel}: {' '.join(error)}")
    print(f"{len(entries)} files, {len(definitions)} functions defined, {findings} findings, {len(failed)} files not read")
    return 1 if findings or failed else 0


if __name__ == "__main__":
    sys.exit(main())
