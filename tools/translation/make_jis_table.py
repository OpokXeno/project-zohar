#!/usr/bin/env python3
"""Writes engine/convert/zgc_jis_table.inc: the characters of JIS X 0208 by their two-byte EUC-JP
codes, as Python's codec maps them to Unicode. The games' fonts draw text in EUC-JP; the text
tables of mods show it as UTF-8 (docs/base/text-forms.md).

Run from the root of the repository: python3 tools/translation/make_jis_table.py
"""
import sys

def main():
    pairs = []
    for high in range(0xA1, 0xFF):
        for low in range(0xA1, 0xFF):
            try:
                text = bytes([high, low]).decode("euc_jp")
            except UnicodeDecodeError:
                continue
            if len(text) != 1:
                continue
            pairs.append((high << 8 | low, ord(text)))
    out = ["/* Made by tools/translation/make_jis_table.py: the JIS X 0208 characters by their EUC-JP codes. */"]
    line = ""
    for code, char in pairs:
        item = "{0x%04x, 0x%04x}," % (code, char)
        if len(line) + len(item) + 1 > 118:
            out.append(line.rstrip())
            line = ""
        line += item + " "
    if line:
        out.append(line.rstrip())
    with open("engine/convert/zgc_jis_table.inc", "w", encoding="ascii") as f:
        f.write("\n".join(out) + "\n")
    print("%d characters" % len(pairs))

if __name__ == "__main__":
    sys.exit(main())
