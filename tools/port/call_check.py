#!/usr/bin/env python3
"""Finds calls that a ported function lost.

  call_check.py --game x1|x2|x3 REFERENCE [--all]

REFERENCE is the source folder the game's files were copied from (its src folder). For every
function that both trees define, the script compares the functions it calls. It reports a
function of the reference whose calls include one that the ported function no longer makes,
when the function that was called still exists in the ported tree: a call to something that
is still there and that the original made is the mark of a line lost in a rewrite.

A call that moved into a static helper of the same file, into a static function of a header
or into a macro is followed, so splitting a function is not reported. A wrapper replaced by
the calls it wrapped is not reported either. A call whose target the port removed or replaced is not reported either
(--all lists those too). The script reads the text of the files and needs no build.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from port_game import GAME, ROOT  # noqa: E402

KEYWORDS = {
    "if", "while", "for", "switch", "return", "sizeof", "do", "else", "case", "defined", "typeof", "__typeof__",
    "_Alignof", "__attribute__", "__builtin_offsetof", "offsetof", "_Static_assert", "__builtin_expect", "alignof",
}
STRIP = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
DEFINITION = re.compile(r"^(?!typedef\b)[A-Za-z_][^\n;{}()=]*?\b([A-Za-z_]\w*)\s*\(([^;{}]*?)\)\s*\{", re.M)
CALL = re.compile(r"\b([A-Za-z_]\w*)\s*\(")
MACRO = re.compile(r"^[ \t]*#[ \t]*define[ \t]+([A-Za-z_]\w*)((?:[^\n\\]|\\.|\\\n)*)", re.M)


def functions(text, loose):
    """name -> (calls, is static) for every function a file defines. loose also counts the names
    a body uses without calling them, which is right for the side that must not be missed."""
    text = STRIP.sub(lambda m: " " if not m.group().startswith(('"', "'")) else '""', text)
    out = {}
    # A macro counts as a helper: what its body calls is called by whoever uses it.
    for m in MACRO.finditer(text):
        calls = {c for c in CALL.findall(m.group(2)) if c not in KEYWORDS}
        idents = set(re.findall(r"\b[A-Za-z_]\w*\b", m.group(2)))
        if loose:
            out[m.group(1)] = (calls | idents, True)
    for m in DEFINITION.finditer(text):
        name = m.group(1)
        if name in KEYWORDS:
            continue
        depth, at = 1, m.end()
        while depth and at < len(text):
            c = text[at]
            depth += (c == "{") - (c == "}")
            at += 1
        body = text[m.end():at]
        calls = {c for c in CALL.findall(body) if c not in KEYWORDS}
        # Names used without a call count too: a macro without arguments, a function given as a pointer.
        if loose:
            calls |= set(re.findall(r"\b[A-Za-z_]\w*\b", body)) - KEYWORDS
        out[name] = (calls, text[m.start():m.end()].lstrip().startswith("static"))
    return out


def read_tree(folder, loose):
    tree = {}
    for base, _, names in os.walk(folder):
        for name in sorted(names):
            if name.endswith((".c", ".h")):
                path = os.path.join(base, name)
                with open(path, encoding="utf-8", errors="replace") as handle:
                    tree[os.path.relpath(path, folder)] = functions(handle.read(), loose)
    return tree


def main():
    args = [a for a in sys.argv[1:] if a != "--all"]
    show_all = "--all" in sys.argv[1:]
    if len(args) != 1 or not os.path.isdir(args[0]):
        sys.exit(__doc__)
    prefix = GAME + "_"
    plain = lambda name: name[len(prefix):] if name.startswith(prefix) else name  # noqa: E731
    reference = read_tree(args[0], False)
    ported = read_tree(os.path.join(ROOT, "src"), True)
    for rel, table in read_tree(os.path.join(ROOT, "include"), True).items():
        ported.setdefault("include/" + rel, {}).update(table)
    # Every function the port defines, by its name without the game's prefix.
    port_functions = {}
    for rel, table in ported.items():
        for name, (calls, static) in table.items():
            port_functions.setdefault(plain(name), []).append((rel, {plain(c) for c in calls}, static))
    reference_functions = {name: calls for table in reference.values() for name, (calls, _) in table.items()}
    found = 0
    for rel in sorted(reference):
        for name, (calls, _) in sorted(reference[rel].items()):
            homes = port_functions.get(name)
            if not homes:
                continue
            # The ported function of the same file, or the only one of that name.
            home = next((h for h in homes if h[0] == rel), homes[0] if len(homes) == 1 else None)
            if home is None:
                continue
            port_rel, port_calls, _ = home
            # Calls reached through the static helpers of the ported file count as made.
            reach, queue = set(port_calls), list(port_calls)
            while queue:
                callee = queue.pop()
                for h in port_functions.get(callee, ()):
                    if h[2] and (h[0] == port_rel or h[0].endswith(".h")):
                        new = h[1] - reach
                        reach |= new
                        queue.extend(new)
            lost = sorted(c for c in calls - reach if c != name and c in reference_functions)
            # A wrapper replaced by what it wraps: everything the lost function called is still called.
            lost = [c for c in lost if not (reference_functions[c] and reference_functions[c] <= reach)]
            kept = [c for c in lost if c in port_functions]
            gone = [c for c in lost if c not in port_functions]
            if kept or (show_all and gone):
                found += 1
                print(f"{port_rel}: {name}")
                for c in kept:
                    print(f"    no longer calls {c}")
                if show_all:
                    for c in gone:
                        print(f"    called {c}, which the port does not define")
    print(f"{found} functions with a lost call")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
