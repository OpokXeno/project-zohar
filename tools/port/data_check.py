#!/usr/bin/env python3
"""Compares, across the files of a game, what each file believes a global object looks like.

C checks a use of an object against the declaration its own file sees and nothing else. A file that
declares another file's object by hand with a type of its own (a private view) compiles and links.
On the console both types had the same layout. Here a pointer is eight bytes, so the members after
a pointer lie further on in one type than in the other, and the view reads other members' bytes.
This script compiles every file listed in PORT_STATUS.txt to the compiler's intermediate form,
lays out each object as its definition and as each declaration give it, and reports

  - a declaration larger than the object,
  - a declaration and a definition that are arrays of records of different sizes,
  - a pointer in one layout where the other has plain numbers (unless that side is a plain
    buffer of bytes or words, which says nothing about its content).

    python3 tools/port/data_check.py --game x3 [--build build/dev] [--jobs 6]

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

GLOBAL = re.compile(r"^@([A-Za-z_][\w.]*) = (.*?)\b(global|constant) (.*)$")
TYPE_DEF = re.compile(r"^(%[\w.\"]+) = type (.*)$")


def take_type(text):
    """The type at the start of text and what follows it."""
    text = text.lstrip()
    if text[0] in "[{<":
        depth = 0
        for at, char in enumerate(text):
            if char in "[{<":
                depth += 1
            elif char in "]}>":
                depth -= 1
                if depth == 0:
                    return text[:at + 1], text[at + 1:]
    match = re.match(r"[%\w.\"]+", text)
    return match.group(0), text[match.end():]


def split_members(text):
    parts, depth, start = [], 0, 0
    for at, char in enumerate(text):
        if char in "[{<":
            depth += 1
        elif char in "]}>":
            depth -= 1
        elif char == "," and depth == 0:
            parts.append(text[start:at].strip())
            start = at + 1
    last = text[start:].strip()
    if last:
        parts.append(last)
    return parts


class Layouts:
    """The layouts of the types of one file."""

    def __init__(self, types):
        self.types = types
        self.cache = {}

    def of(self, text):
        """(size, alignment, [(offset, size, kind)]) with kind p (pointer), i (integer) or f (float)."""
        text = text.strip()
        if text in self.cache:
            return self.cache[text]
        result = self.compute(text)
        self.cache[text] = result
        return result

    def compute(self, text):
        if text == "ptr" or text.endswith("*"):
            return 8, 8, [(0, 8, "p")]
        match = re.fullmatch(r"i(\d+)", text)
        if match:
            size = max(1, (int(match.group(1)) + 7) // 8)
            return size, min(size, 16), [(0, size, "i")]
        if text == "float":
            return 4, 4, [(0, 4, "f")]
        if text == "double":
            return 8, 8, [(0, 8, "f")]
        if text.startswith("%"):
            body = self.types.get(text)
            if body is None or body == "opaque":
                return 0, 1, []
            return self.of(body)
        if text.startswith("["):
            match = re.match(r"\[(\d+) x (.*)\]$", text)
            count, element = int(match.group(1)), match.group(2)
            size, align, fields = self.of(element)
            out = []
            if len(fields) * count <= 200000:
                for index in range(count):
                    out += [(index * size + offset, width, kind) for offset, width, kind in fields]
            return size * count, align, out
        if text.startswith("<{") or text.startswith("{"):
            packed = text.startswith("<{")
            inner = text[2:-2] if packed else text[1:-1]
            offset, biggest, out = 0, 1, []
            for member in split_members(inner):
                size, align, fields = self.of(member)
                if not packed:
                    offset = (offset + align - 1) // align * align
                    biggest = max(biggest, align)
                out += [(offset + at, width, kind) for at, width, kind in fields]
                offset += size
            if not packed:
                offset = (offset + biggest - 1) // biggest * biggest
            return offset, biggest, out
        if text.startswith("<"):
            match = re.match(r"<(\d+) x (.*)>$", text)
            count, element = int(match.group(1)), match.group(2)
            size, _, fields = self.of(element)
            total = size * count
            out = []
            for index in range(count):
                out += [(index * size + offset, width, kind) for offset, width, kind in fields]
            return total, min(16, total) or 1, out
        return 0, 1, []

    def element(self, text):
        """The size of one element of an array of records, or 0."""
        text = text.strip()
        match = re.match(r"\[(\d+) x (.*)\]$", text)
        if not match:
            return 0
        inner = match.group(2).strip()
        while True:
            again = re.match(r"\[(\d+) x (.*)\]$", inner)
            if not again:
                break
            inner = again.group(2).strip()
        if not inner.startswith(("%", "{", "<{")):
            return 0
        return self.of(inner)[0]


def read_file(entry):
    words = shlex.split(entry["command"])
    command, skip = [], 0
    for word in words:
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
    types, lines = {}, []
    for line in done.stdout.splitlines():
        match = TYPE_DEF.match(line)
        if match:
            types[match.group(1)] = match.group(2).strip()
        elif line.startswith("@"):
            lines.append(line)
    layouts = Layouts(types)
    defined, declared = {}, {}
    for line in lines:
        match = GLOBAL.match(line)
        if not match:
            continue
        name, words_before, _, rest = match.groups()
        before = words_before.split()
        if "internal" in before or "private" in before or name.startswith(("llvm.", ".str", "__")):
            continue
        type_text, _ = take_type(rest)
        size, _, fields = layouts.of(type_text)
        record = (type_text, size, fields, layouts.element(type_text))
        if "external" in before or "extern_weak" in before:
            declared[name] = record
        else:
            defined[name] = record
    return rel, defined, declared, None


def plain_buffer(fields):
    """True for bytes or words with nothing else: storage whose content the type does not say."""
    return bool(fields) and len({(width, kind) for _, width, kind in fields}) == 1 and fields[0][2] == "i"


def pointer_conflict(first, second, limit):
    """The first offset below limit where first has a pointer and second has plain numbers there."""
    numbers = sorted((offset, offset + width) for offset, width, kind in second if kind != "p")
    pointers = {offset for offset, _, kind in second if kind == "p"}
    for offset, width, kind in first:
        if kind != "p" or offset + width > limit or offset in pointers:
            continue
        for start, end in numbers:
            if start < offset + width and offset < end:
                return offset
            if start >= offset + width:
                break
    return None


def short(text):
    return text if len(text) <= 70 else text[:67] + "..."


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
    definitions, declarations, failed = {}, collections.defaultdict(dict), []
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        for rel, defined, declared, error in pool.map(read_file, entries):
            if error is not None:
                failed.append((rel, error))
            for name, record in defined.items():
                definitions.setdefault(name, (rel, record))
            for name, record in declared.items():
                declarations[name][rel] = record
    findings = 0
    for name in sorted(declarations):
        if name not in definitions:
            continue
        home, (type_text, size, fields, element) = definitions[name]
        notes = collections.defaultdict(list)
        for rel, (seen_text, seen_size, seen_fields, seen_element) in sorted(declarations[name].items()):
            if seen_size > size:
                notes[f"seen as {short(seen_text)}, {seen_size} bytes: larger than the object"].append(rel)
                continue
            if element and seen_element and element != seen_element:
                notes[f"seen as {short(seen_text)}: records of {seen_element} bytes, the object's are {element}"].append(rel)
                continue
            if plain_buffer(fields) or plain_buffer(seen_fields) or not seen_fields:
                continue
            limit = min(size, seen_size)
            at = pointer_conflict(fields, seen_fields, limit)
            if at is None:
                at = pointer_conflict(seen_fields, fields, limit)
            if at is not None:
                notes[f"seen as {short(seen_text)}: a pointer at +0x{at:X} in one layout, numbers in the other"].append(rel)
        if notes:
            findings += 1
            print(f"{name}: {short(type_text)}, {size} bytes   [{home}]")
            for text, files in sorted(notes.items()):
                print(f"    {text}")
                for rel in files:
                    print(f"        {rel}")
    for rel, error in sorted(failed):
        print(f"not read (it does not compile): {rel}: {' '.join(error)}")
    print(f"{len(entries)} files, {len(definitions)} objects defined, {findings} findings, {len(failed)} files not read")
    return 1 if findings or failed else 0


if __name__ == "__main__":
    sys.exit(main())
