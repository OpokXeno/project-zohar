#!/usr/bin/env python3
"""The fixed-size text cells of the first game, and a check of a text table against them.

    x1_text_cells.py list                       every table entry that the program copies into a
                                                character array, with the array's size
    x1_text_cells.py check <table.en.txt>...    the entries of the tables that do not fit

Most texts reach the program as pointers and may have any length. Some go into character
arrays of the original's size (X1_TEXT_ARRAY_CELL in games/x1/src): a text may fill such an
array to its last byte, and a longer one is cut to the size minus one at mount time, with an
error line on the log channel x1.text. The unit of a table is the start of its file name
(ov01.en.txt is the unit ov01). Run from the root of the repository.
"""
import os
import re
import sys

CELL = re.compile(r'X1_TEXT_ARRAY_CELL\(\s*([A-Za-z_][\w.\[\]>-]*)\s*,\s*X1_TEXT_([A-Z0-9]+)_(\w+)\s*\)')
UNITS = ('MAIN', 'OV01', 'OV02', 'OV10', 'OV11', 'OV12', 'SSD')


def array_size(source, name):
    match = re.search(r'\b(?:char|u8|s8)\s+' + re.escape(name) + r'\s*\[\s*(0x[0-9a-fA-F]+|\d+)\s*\]', source)
    return int(match.group(1), 0) if match else None


def cells(root):
    found = {}
    for folder, _, files in os.walk(os.path.join(root, 'games', 'x1', 'src')):
        for name in sorted(files):
            if not name.endswith('.c'):
                continue
            path = os.path.join(folder, name)
            with open(path, encoding='utf-8', errors='replace') as f:
                source = f.read()
            for match in CELL.finditer(source):
                variable, unit, key = match.groups()
                if unit not in UNITS:
                    continue
                size = array_size(source, variable)
                entry = (unit.lower(), key.lower())
                # One text may fill several arrays: the smallest one counts.
                if entry not in found or (size is not None and (found[entry][0] is None or size < found[entry][0])):
                    found[entry] = (size, os.path.relpath(path, root), variable)
    return found


def decode(literals):
    """The bytes of the C string literals of a table entry, joined."""
    out = bytearray()
    i = 0
    while i < len(literals):
        if literals[i] != '"':
            i += 1
            continue
        i += 1
        while i < len(literals) and literals[i] != '"':
            c = literals[i]
            i += 1
            if c != '\\':
                out += c.encode('latin-1', errors='replace')
                continue
            c = literals[i]
            i += 1
            simple = {'n': 10, 't': 9, 'r': 13, 'a': 7, 'b': 8, 'f': 12, 'v': 11, 'e': 27}
            if c in simple:
                out.append(simple[c])
            elif c == 'x':
                digits = re.match(r'[0-9a-fA-F]+', literals[i:]).group(0)
                out.append(int(digits, 16) & 0xFF)
                i += len(digits)
            elif c in '01234567':
                digits = re.match(r'[0-7]{1,3}', literals[i - 1:]).group(0)
                out.append(int(digits, 8) & 0xFF)
                i += len(digits) - 1
            else:
                out += c.encode('latin-1', errors='replace')
        i += 1
    return bytes(out)


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ('list', 'check'):
        print(__doc__)
        return 2
    found = cells('.')
    if sys.argv[1] == 'list':
        for (unit, key), (size, path, variable) in sorted(found.items()):
            print('%-5s %-60s %5s  %s %s' % (unit, key, size if size is not None else '?', path, variable))
        return 0
    problems = 0
    for table in sys.argv[2:]:
        unit = os.path.basename(table).split('.')[0]
        with open(table, encoding='latin-1') as f:
            for number, line in enumerate(f, 1):
                line = line.rstrip('\r\n')
                if not line or line.startswith('#') or ' ' not in line:
                    continue
                key, literals = line.split(' ', 1)
                size = found.get((unit, key), (None,))[0]
                if size is None:
                    continue
                length = len(decode(literals))
                if length > size:
                    print('%s line %d: %s has %d bytes, its array holds %d' % (table, number, key, length, size))
                    problems += 1
    print('%d text(s) too long for their arrays' % problems)
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
