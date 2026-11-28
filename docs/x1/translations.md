# Translations

A translation of Episode I, or any other change to what the game shows, works by mounting files over the game's data. The program's file system is a stack of mounts, and a game path resolves to the highest mount that holds it. A mod, a folder or a pack mounted above the user's converted data, replaces the game files of the same path, and nothing of the converted data is rewritten. Mods are a mechanism of the program, the same for every game ([mods](../base/mods.md)).

Episode I keeps text in three places: the project's text tables (menus, system messages, names, the battle interface), the script volumes on the disc (dialogue, event messages, script menus) and the font files (the glyphs). A translation can change all three. The tools in `tools/translation` build a mod from a recipe, and the sample in `tests/data/x1_translation_sample` shows each kind of change. Its `README.txt` is the detailed guide for translators: the font layout, the encoding and every control code.

[← Back to the index](README.md)

## The mod mount

From the highest down, a session of Episode I mounts:

1. the generated layer of the mods, when the mods change files with twins
2. the mods, the last of the active list on top and `--mod` ones above it
3. the render pack (`render.zpk`), which holds the twins: counterparts of game files that the converter decoded ahead of time into a form ready to draw, such as the glyph sheets of a font
4. the main pack (`main.zpk`), the files of the user's disc
5. the project data pack beside the program (`x1.project.zpk`), the text tables (see [Text](text.md))

The render pack and the main pack hold different paths, so their order does not matter.

A translation is a mod: a folder or a pack with a manifest `mod.toml` (its id, name, version and the game `x1`). It lives in `mods/x1/` of the user folder, and the setting `files.mods.x1` names the active mods by their ids, separated by `,`, the first lowest; `--mod PATH` mounts one more for one run above them. A mod that does not exist, has no sound manifest, is a mod of the other game or is a damaged pack is logged and left out, and the game runs without it. A mounted mod is logged with its number of files. The launcher passes its own `--mod` arguments on to the game it starts. See [Mods](../base/mods.md) for the whole.

A folder holds one folder per kind of file ([the layout of a mod](../base/mods.md#the-layout-of-a-mod)), and each `\` of a game path is a folder on disk. The text table `text\ov01.en.txt` is the file `text/ov01.en.txt` of the folder, the script volume `data\scene\ST0210.evt` the file `files/data/scene/ST0210.evt`, and the twin path entry `twin:data\font1.tex`, the name under which the render pack finds the twin of a font, the file `files/twin/data/font1.tex`. Names compare with their exact case. `zpack override <out.zpk> <folder>` packs a folder into one pack, which mounts like the folder.

## What a mod can change

| Kind | How it is made | How the game reads it |
| --- | --- | --- |
| Text tables | A file `text\<unit>.en.txt` in the table's form, holding only the entries it changes | `x1_text_mount` reads every mounted file of that path, lowest first, and each entry replaces the entry of the same key. Entries whose printf conversions differ from the program's are refused. See [Text](text.md) |
| Script text | A whole script volume (`data\scene\STnnnn.evt` and the others), made by a recipe's `script` line from the user's own pack | The game's file layer reads the mod's volume in place of the disc's |
| Glyphs | The font file, its twin and the twin path entry, made by a recipe's `glyphs` line from the user's own font | The font code takes the width table from the font file and the glyphs from the twin (`games/x1/port/x1_font.c`) |
| Any other file | A file of the same game path | Read in place of the disc's file |

Text tables are written by the translator. Script volumes and fonts contain the game's own data, so they are made on the user's machine from the user's own converted disc and are never distributed. A translation distributes its tables, its glyph patches and a recipe, and each user builds the rest.

## The recipe tool

`zmod recipe` builds a mod folder, and optionally a pack, from a recipe ([modding](../guide/modding.md#translations-recipes)):

```text
zmod recipe --game x1 <recipe.txt> <folder> [--pack <main.zpk>] [--zpk <out.zpk>] [--id <id>] [--name <name>]
            [--version <version>] [--author <author>] [--clean]
```

The folder gets a manifest `mod.toml` with the id (`translation` unless `--id` is given), the name (the recipe's file name unless `--name` is given), the version, the author and the game `x1`.

A recipe is a text file of lines, with `#` starting a comment.

| Line | What it does |
| --- | --- |
| `copy <folder>` | Copies every file below the folder (beside the recipe) into the mod as it is: text tables, whole files |
| `script <volume> <class> <number> <hash> "<text>"` | Writes a copy of the volume with one string literal of a class replaced. The hash is the one `zmod strings` (or `zscript strings`) prints for the literal's bytes, so a recipe made for other data is refused. Several lines may change one volume |
| `glyphs <patch.txt>` | Draws the glyphs of a patch into the user's font and writes the font file, its twin and the path entry |

The lines go through the game's modding hooks (`games/x1/convert/x1_modding.cpp`): `script_strings` and `script_replace` read and rewrite the volume with `games/x1/convert/x1_script_volume.cpp`, which `zscript` uses too, and `glyph_patch` applies the patch with `engine/convert/zgc_glyph_patch.cpp`, its `glyph escape <xx>` glyphs placed by the escape rule of this game's fonts. The tool refuses an output folder that is not empty unless `--clean` is given, and exits with 77 when the main pack is absent. `zscript` and `zconv glyphcells` are described in [Data packs and tools](../guide/data-packs-and-tools.md).

## The interface of the program

The game text is only half of what a player reads. The launcher, the settings page and the debug panels (the windows shown with F1, which the code calls the overlay, `zdbg_overlay`) take their text from the program's interface strings, which a language file translates. `zohar --strings` prints every interface string with its English text, in the form of a language file to start from. `zohar --check-language FILE` lists the keys a language file lacks, the keys the program does not have and the texts it cannot use, and exits with status 1 when it finds any. `app/lang/es.toml` is the Spanish file the project ships. See [Interface strings (zstr)](../base/strings.md).

## The text cell check

Most texts reach the program as pointers and may have any length. Some go into character arrays of the size the game gave them (`X1_TEXT_ARRAY_CELL` in `games/x1/src`). A text may fill such an array to its last byte, and a longer one is cut at mount time with an error on the log channel `x1.text`. A translator needs to know which entries those are before writing longer texts. `tools/translation/x1_text_cells.py` finds them by scanning the game sources:

| Command | What it prints |
| --- | --- |
| `x1_text_cells.py list` | Every table entry the program copies into an array, with the unit, the key, the array's size, the file and the variable |
| `x1_text_cells.py check <table.en.txt>...` | The entries of the given tables that do not fit. Exit status 1 when one does not |

The unit of a table is the start of its file name (`ov01.en.txt` is the unit `ov01`). The tool runs from the root of the repository.

## The sample

`tests/data/x1_translation_sample` is a translation made entirely by the project, small enough to read in full:

| File | What it changes |
| --- | --- |
| `override/text/ov01.en.txt` | One entry: the name of the first battle command |
| `recipe.txt` | Copies the folder `override`, replaces one dialogue line of the tutorial field (class `ST0210`, string literal 49) with a test line that ends with three test glyphs, and draws the glyph patch |
| `glyphs.txt` | A test glyph on the escape `#b0` of `data\font1.tex`, a glyph the game's font leaves empty. An escape `#xx` in a text selects a glyph by its number in the font's wide mode. The sample's `README.txt` explains the form |

## Limits

- Table overrides apply to the language `en` only, the one the program reads.
- The battle's command names and status values are drawn with another font, which the glyph tools do not cover. An escape such as `#b0` there draws another glyph.
- Other text files of the game (the terminal's mails, pages, dialogues and lists) can be replaced whole like any file. The sample does not change them.
- Up to 8 files of one table path are read. When more are mounted, the lowest are not read, and a warning says so.
- The English labels of the developer tools are compiled into the program. A translation cannot change them.

## How it is checked

Two checks use the sample and the user's converted main pack. The first builds the sample's mod folder and pack. The second mounts each over the user's data and checks that exactly the changed text, dialogue line and glyph differ from the data below, and that the main pack is untouched. Both skip without the user's data. See [Automated checks](../guide/checks.md).
