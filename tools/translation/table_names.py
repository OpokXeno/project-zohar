#!/usr/bin/env python3
"""Writes games/x1/convert/x1_table_names.inc: the keys of the text table entries that name the
records of Episode I's battle data, in the order of the game's name tables
(games/x1/src/ov01/data_eth_name_get.c), for the reference columns of its data tables.

    table_names.py inc [--check]   writes the file, or with --check says whether it is up to date
"""
import os
import re
import sys

SOURCE = os.path.join('games', 'x1', 'src', 'ov01', 'data_eth_name_get.c')
TARGET = os.path.join('games', 'x1', 'convert', 'x1_table_names.inc')
# The tables, by the name the converter gives them.
TABLES = [('ethNameTbl', 'kEtherNames'), ('itmNameTbl', 'kItemNames'), ('sklNameTbl', 'kSkillNames'),
          ('accNameTbl', 'kAccessoryNames'), ('wepNameTbl', 'kWeaponNames'), ('bltNameTbl', 'kAmmoNames'),
          ('nrmNameTbl', 'kNormalTechniqueNames'), ('spcNameTbl', 'kSpecialTechniqueNames'),
          ('enemyNameTbl', 'kEnemyNames'), ('playerNameTbl', 'kPlayerNames'), ('engNameTbl', 'kEngineNames'),
          ('frmNameTbl', 'kFrameNames')]
TOKEN = re.compile(r'X1_TEXT_CELL\(X1_TEXT_OV01_([A-Z0-9_]+)\)|x1_ethNameJpText|[{}]')


def table_body(text, name):
    m = re.search(r'\b%s\s*\[[^\]]*\]\s*=\s*\{' % name, text)
    if not m:
        sys.exit('%s: no table %s' % (SOURCE, name))
    depth, at = 1, m.end()
    while depth:
        c = text[at]
        depth += c == '{'
        depth -= c == '}'
        at += 1
    return text[m.end():at - 1]


def names(body):
    """The first name of each top-level entry: an entry in braces or a bare name."""
    out, depth, taken = [], 0, False
    for t in TOKEN.finditer(body):
        tok = t.group(0)
        if tok == '{':
            depth += 1
            if depth == 1:
                taken = False
            continue
        if tok == '}':
            depth -= 1
            continue
        key = t.group(1).lower() if t.group(1) else ''
        if depth == 0:
            out.append(key)
        elif depth == 1 and not taken:
            out.append(key)
            taken = True
    return out


def make():
    with open(SOURCE, encoding='utf-8') as f:
        text = f.read()
    lines = ['/* Made by tools/translation/table_names.py inc: the keys of the entries of text\\ov01.en.txt that',
             ' * name the records of the battle data, in the order of the game\'s name tables; "" where the',
             ' * game shows a placeholder. */']
    for source, target in TABLES:
        keys = names(table_body(text, source))
        lines.append('const char *const %s[%d] = {' % (target, len(keys)))
        lines += ['    "%s",' % k for k in keys]
        lines.append('};')
    return '\n'.join(lines) + '\n'


def main():
    args = sys.argv[1:]
    if not args or args[0] != 'inc':
        sys.exit(__doc__)
    made = make()
    if '--check' in args:
        try:
            with open(TARGET, encoding='utf-8') as f:
                same = f.read() == made
        except OSError:
            same = False
        if not same:
            print('%s is not up to date: run tools/translation/table_names.py inc' % TARGET)
            return 1
        return 0
    with open(TARGET, 'w', encoding='utf-8') as f:
        f.write(made)
    return 0


if __name__ == '__main__':
    sys.exit(main())
