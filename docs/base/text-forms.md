# Text tables

> A step-by-step guide to editing the text, in plain words and without the internals, is [Modding: text](../modding/text.md).

The text a player reads in the games (dialogue, names, menus, system messages, captions) lies in a mod as text tables: CSV files that hold, for each text, the game's own text and the text the mod gives it. A translator edits the last column in a spreadsheet or a text editor and leaves everything else to the program: the generated layer of the mods writes the texts back into the game's scripts, libraries, plain-text files and the program's text tables ([mods](mods.md#the-generated-layer)). The form is the same for every game; what each game holds is described with it ([Episode I](../x1/translations.md), [Episode II](../x2/text.md#text-tables)).

The base part is `zmod.h` (the CSV form, `zmod_text_parse` and `zmod_text_format`, implemented in `base/services/mod/zmod_text.cpp`) and the modding hooks `text_export` and `text_import` of `zgame.h` ([the game module interface](game-module.md#the-modding-hooks)). The readable form of the games' bytes is shared code of the engine, `engine/include/engine/zgc_game_text.h`, and the program's text tables are read and written by `engine/include/engine/zgc_text_table.h`.

[← Back to the index](README.md)

## The tables

A mod holds its tables below `text/` (the keys `text\<file>.csv`):

| File | What it holds |
| --- | --- |
| `text/scenes/<scene>.csv` | The texts one scene shows: its dialogue, its messages and the menus its script opens. The scene has the name the game gives it (`ST0210` in Episode I, `sc1010` in Episode II) |
| `text/<group>.csv` | A group of the game's other text: `menus.csv`, `battle.csv` and the others of each game |
| `text/battles/<map>.csv`, `text/captions/<movie>.csv`, `text/scripts/<volume>.csv` | Other sources of a game: the libraries of Episode II's battles, its movie captions, Episode I's library scripts |

`zmod extract` writes every table of the game ([modding: text](../modding/text.md)). A table is UTF-8 with the line breaks of RFC 4180 (CRLF between records), a byte order mark at its start is skipped, and its first line is the header:

```text
id,context,original,text
ST0210:40,speaker's name,/[label(Allen)],/[label(Allen)]
ST0210:60,Allen,"You want to move on to real combat? All right then, I'll transport you to your original location after the battle is over. Are you ready?","Real combat, then? Fine: once the battle is over, I'll send you back where you were. Ready?"
```

| Column | Meaning |
| --- | --- |
| `id` | Names the text, unique in its table and the same for the same text whatever the version of the data: `<scene>:<number>` for a text of a scene (Episode I: `<class>:<constant>`), the key of an entry of a table of the program |
| `context` | Who says it when the game makes it knowable (the name of the speaker's label, the name in brackets, the name a cut-scene gives the line), otherwise where it comes from (a class and method, an engine call, a source file of the program, the time of a caption) |
| `original` | The game's text, as the extraction found it |
| `text` | The text the mod gives it |

A field that holds a comma, a quote or a line break stands in double quotes, a quote inside it written twice, as every spreadsheet writes it. A line break inside a field is a line break of the text.

A row whose `text` equals its `original` changes nothing. A mod may hold whole tables as `zmod extract` wrote them or only the rows it changes (`zmod diff` keeps only those), and the rows of several mods merge: for each table and id the highest mod's row that changes the text is used, and two mods that change the same row are a conflict ([mods](mods.md#conflicts)). The `context` of a mod's row is not read.

## Tags

The games' texts hold bytes that are no letters: the control codes of the fonts and their operands, and characters the fonts draw in their own way. A table writes them so that every text reads back to the same bytes:

| Written | Bytes | Meaning |
| --- | --- | --- |
| a letter, a digit, a sign | the character in the font's encoding | Printable ASCII as it is. Any other character is the two bytes of the font's character for it (EUC-JP, JIS X 0208 by default, with what each game's font draws in its own way) |
| a line break | `0a` | A new line |
| a tab | `09` | A tab |
| `{0c 80 80 80}` | the bytes, in hexadecimal | A control code of the font with its operand bytes: here colour 0x80, 0x80, 0x80. A code whose operands are all printable characters is written alone, `{01}`, and the characters after it as they are |
| `{a4 a6}`, `{ad}` | the bytes | Bytes that are no character the font draws |
| `{{`, `}}` | `{`, `}` | The braces themselves |
| `{#b0}` | `#b0` | Episode I: a glyph escape the table does not write as a character ([Episode I](../x1/translations.md#tags-of-episode-i)) |
| `{jis}` at the start of a text | nothing | A text written in Japanese that the game's font does not draw: every two-byte character of it is the JIS X 0208 character it was written as. Episode II's English font holds Latin letters in some kana rows and draws nothing at others, so a Japanese text the developers left in the English data (the messages of the hard disk installation, for one) is read as Japanese and marked so. A text keeps its mark when edited; the game shows such a text as its font draws those bytes |

The control codes of both games' fonts (the first byte of a tag below 0x20):

| Code | Operands | Meaning |
| --- | --- | --- |
| `01`, `02`, `03` | 1 | Position x: the high byte of an x coordinate |
| `04`, `05` | 1 | Position y: the high byte of a y coordinate |
| `06` | 3 | Depth |
| `07` | 0 | Nothing |
| `08` | 1 + the parts its flag byte names (2, 2, 3, 2, 2 bytes for bits 0 to 4) | A position, a size and a colour at once |
| `0b` | 0 | Reset the style |
| `0c` | 3 | Colour red, green, blue; `80` is neutral |
| `0d` | 1 | Effect: 1 plain, 2 shadow, 3 outline, 4 bold |
| `0e` | 5 | Effect parameters |
| `0f` | 3 | Blending |
| `10` | 5 | Hexadecimal digits of a number |
| `11` | 6 | A number drawn by the font |
| `12` | 2 | Scale x and y, 16 is 1.0 |
| `13` | 2 | An effect packet |
| `15` | 1 + its first operand | Configuration: 1 line height, 2 default width, 3 wrap width, 4 proportional mode, 5 horizontal shift |
| `16` | Episode II: 4 | A command of Episode II's font |
| `17` | 7 | A drawing callback |
| `18` | 1 | Compact kana |
| `19` | 1 | Style: bit 0 proportional, bit 1 wide ASCII |
| `1b` | 1 | One small glyph |

Besides the fonts' codes, each game's text has markup of its own that a table keeps as it is, because it is already readable: the tags `/[label(Name)]`, `/[waitkey(64)]`, `/[close()]` and the others of Episode I's message windows, the commands `$zoom13;`, `$col7AF9FB;` and the others of Episode II's font, a speaker in brackets at the start of a text of Episode II, the line breaks `\n` of Episode II's cut-scene lines and captions, and the conversions `%d`, `%s` of the texts the program formats. Each game's page lists them.

## What an import checks

The game's `text_import` takes the rows that change a text and refuses a row, with its table and line, when:

- its id is no text of the table: an id the game does not have, or a string of a script that the game does not show;
- its text holds a character the game's font cannot draw (`the font of the game cannot draw the character ☃ (U+2603)`), a `{` that is not closed or a tag that is no bytes;
- the game keeps the text in a place of a fixed size and the text is longer (the character arrays of the program's text tables, `tools/translation/text_cells.py`);
- a text the program formats has other conversions than the game's (`%d`, `%s`, in their order);
- the text has no byte, or a zero byte, where the game's file cannot hold one.

The other rows still apply. In the generated layer each refused row is a line of the session's log, and `zmod check` reports it as an error. A row whose original differs from the game's text (a table made from another version of the data) is applied by its id as any other.

The window of a message wraps its lines by itself in both games, so the length of a dialogue line is not checked.

## Glyph patches

A translation may need letters the fonts lack. It draws them with a glyph patch, a text file below `text/glyphs/` (the key `text\glyphs\<name>.txt`) with the pictures it names beside it, in the form `engine/include/engine/zgc_glyph_patch.h` describes. The generated layer applies every patch of the mods, the highest mod's of each name, in the order of their names, to the font as the patches before it left it, and the layer holds the font file, its twin and the twin's path entry. Each game's page says which fonts and glyphs a patch names.

## The generated layer

`zmod_layer_prepare` reads the tables of the mods after their editable forms ([mods](mods.md#the-generated-layer)): it merges their rows, gives those that change a text to the game's `text_import` over the game's files as the mods make them, and puts what the import writes into the layer: the game files it rewrote whole (a script volume, a library, a caption file) and the tables of the program with only the entries the rows change, which the game reads above the project's tables entry by entry. A file a mod replaces whole is the file the rows apply to, so a mod's script and another mod's text combine. Then it applies the glyph patches. The text tables and the glyph patches are part of the layer's identity.

## How it is checked

`tests/test_text_forms.cpp` checks the readable form on texts made for it, each decoded and encoded back byte for byte, and on the user's packs of both games: every row of every table imported back unedited changes no file and is refused nowhere (12,268 rows in 491 tables of Episode I, 11,086 rows in 451 tables of Episode II), a row of each kind of table edited reads back from a new export with every other row as before, and an id the game does not have, a character the font cannot draw and a brace not closed are refused. `tests/test_zmod_tool.cpp` checks the tables of `zmod extract`, `diff` and `check`, the rows of two mods merged in one layer and their conflict, and a glyph patch, on a game of the test's own. `test_x1_translation` mounts the translation sample, a mod of two tables and a glyph patch, with its layer ([Episode I](../x1/translations.md#the-sample)).
