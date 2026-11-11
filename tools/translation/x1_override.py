#!/usr/bin/env python3
"""Builds an override folder (and optionally an override pack) from a translation recipe.

    x1_override.py <recipe.txt> --pack <main.zpk> --out <folder> [--zpk <out.zpk>]
                   [--tools <folder of zscript, zconv and zpack>] [--clean]

A recipe is a text file of lines, '#' starts a comment:

    copy <folder>                         every file below the folder (beside the recipe) goes
                                          into the override as it is: text tables, whole files
    script <volume> <class> <number> <hash> "<text>"
                                          a copy of the script volume of the main pack with one
                                          string literal replaced (zscript replace). <hash> is the
                                          one "zscript strings" prints, so that the recipe refuses
                                          other data. Several lines may change one volume.
    glyphs <patch.txt>                    new or redrawn glyphs of a font (zconv glyphs)

The game files a recipe changes (script volumes, fonts) are made from the user's main pack, so
the folder that results holds game data: it is for the user's own machine, never for a
repository or a download. What a translation distributes is its recipe and the files it made
itself. See tests/data/x1_translation_sample/README.txt.

Exit status 77 when the main pack is absent (the tests skip then).
"""
import argparse
import os
import shlex
import shutil
import subprocess
import sys


def game_path_to_folder(out, key):
    parts = [p for p in key.replace(':', '\\').split('\\') if p]
    return os.path.join(out, *parts)


def run(command):
    result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    sys.stdout.write(result.stdout)
    if result.returncode != 0:
        sys.exit("x1_override: failed: " + " ".join(shlex.quote(c) for c in command))


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('recipe')
    parser.add_argument('--pack', required=True, help="the user's converted main pack")
    parser.add_argument('--out', required=True, help='the override folder to write')
    parser.add_argument('--zpk', help='also pack the folder into this override pack')
    parser.add_argument('--tools', default=os.path.join('build', 'dev', 'tools'))
    parser.add_argument('--clean', action='store_true', help='empty the override folder first')
    args = parser.parse_args()

    if not os.path.isfile(args.pack):
        print('x1_override: no main pack at %s' % args.pack)
        return 77
    tool = {name: os.path.join(args.tools, name) for name in ('zscript', 'zconv', 'zpack')}
    for path in tool.values():
        if not os.path.isfile(path):
            sys.exit('x1_override: no tool at %s (give --tools)' % path)
    if os.path.exists(args.out) and os.listdir(args.out):
        if not args.clean:
            sys.exit('x1_override: %s is not empty (give --clean to empty it)' % args.out)
        shutil.rmtree(args.out)
    os.makedirs(args.out, exist_ok=True)
    base = os.path.dirname(os.path.abspath(args.recipe))

    with open(args.recipe, encoding='utf-8') as f:
        lines = f.readlines()
    for number, line in enumerate(lines, 1):
        words = shlex.split(line, comments=True, posix=False)
        if not words:
            continue
        where = '%s line %d' % (args.recipe, number)
        if words[0] == 'copy' and len(words) == 2:
            source = os.path.join(base, words[1])
            for folder, _, files in os.walk(source):
                for name in sorted(files):
                    relative = os.path.relpath(os.path.join(folder, name), source)
                    target = os.path.join(args.out, relative)
                    os.makedirs(os.path.dirname(target), exist_ok=True)
                    shutil.copyfile(os.path.join(folder, name), target)
                    print('copied %s' % relative)
        elif words[0] == 'script' and len(words) == 6:
            volume, class_name, literal, expect, text = words[1:]
            if not (text.startswith('"') and text.endswith('"')):
                sys.exit('%s: the text is written in double quotes' % where)
            target = game_path_to_folder(args.out, volume)
            os.makedirs(os.path.dirname(target), exist_ok=True)
            # A volume this recipe already changed is changed further.
            source = target if os.path.isfile(target) else args.pack
            temporary = target + '.new'
            run([tool['zscript'], 'replace', source, volume, class_name, literal, text, temporary, '--expect', expect])
            os.replace(temporary, target)
        elif words[0] == 'glyphs' and len(words) == 2:
            run([tool['zconv'], 'glyphs', args.pack, os.path.join(base, words[1]), args.out])
        else:
            sys.exit('%s: not a line of a recipe' % where)
    if args.zpk:
        run([tool['zpack'], 'override', args.zpk, args.out])
    print('x1_override: %s is ready' % args.out)
    return 0


if __name__ == '__main__':
    sys.exit(main())
