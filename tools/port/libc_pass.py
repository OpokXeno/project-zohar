#!/usr/bin/env python3
"""Removes the game code's own declarations of C library functions.

The copied code declared the library functions it used by hand, with the
console's types (an unsigned int length for memcpy, for example). On a 64-bit
host those declarations are wrong. After this pass the functions come from the
host's headers, which the game's port header includes. Run once on a tree.
"""
import collections
import glob
import os
import re

import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from port_game import GAME, LABEL, REPO, ROOT  # noqa: E402
NAMES = ("memcpy memset memmove memcmp strlen strcpy strncpy strcmp strncmp strcat strncat strchr strrchr strstr "
         "sprintf vsprintf vprintf vsnprintf printf puts atoi atof rand srand abs qsort malloc free calloc realloc strcasecmp "
         "strncasecmp toupper tolower sin cos tan asin acos atan atan2 sqrt pow fmod floor ceil fabs exp log sinf "
         "cosf tanf asinf acosf atanf atan2f sqrtf powf fmodf floorf ceilf fabsf expf logf strtol strtoul").split()
# The copied code spelled out the console compiler's variable argument mechanics. The host's
# <stdarg.h>, which the port header includes, replaces them.
VARARGS = re.compile(r"^[ \t]*(?:typedef[ \t]+char[ \t]*\*[ \t]*va_list;|#[ \t]*define[ \t]+va_(?:start|end|arg)\b[^\n]*(?:\\\n[^\n]*)*)\n", re.M)
DECLARATION = re.compile(
    r"^[ \t]*(?:extern[ \t]+)?[A-Za-z_][\w \t\*]*?\b(" + "|".join(NAMES) + r")[ \t]*\([^;{}]*\)[ \t]*;[ \t]*\n", re.M)


def main():
    counts = collections.Counter()
    files = 0
    paths = glob.glob(os.path.join(ROOT, "src/**/*.[ch]"), recursive=True)
    paths += glob.glob(os.path.join(ROOT, "include/**/*.h"), recursive=True)
    for path in sorted(paths):
        with open(path, encoding="utf-8", errors="surrogateescape") as handle:
            text = handle.read()

        def replace(match):
            line = match.group(0)
            # An indented line without extern is a statement, not a declaration.
            if re.match(r"^[ \t]+", line) and not line.lstrip().startswith("extern"):
                return line
            head = line.split("(")[0]
            if "=" in head or "return" in head:
                return line
            counts[match.group(1)] += 1
            return ""

        changed = DECLARATION.sub(replace, text)
        changed, n = VARARGS.subn("", changed)
        counts["variable argument definitions"] += n
        if changed != text:
            files += 1
            with open(path, "w", encoding="utf-8", errors="surrogateescape") as handle:
                handle.write(changed)
    print(f"{files} files, {sum(counts.values())} declarations removed")


if __name__ == "__main__":
    main()
