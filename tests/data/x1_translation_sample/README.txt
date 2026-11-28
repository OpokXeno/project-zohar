Translations and other mods of the first game
=============================================

This folder is a sample translation made entirely by the project: two rows of text tables, one
a battle command's name and one a dialogue line, and a new glyph, all of them test data. Its
folder mod/ is the mod. This page explains how a translation of the first game is built, what
it can change, the formats it uses and the limits it meets. Paths are from the root of the
repository.

1. A translation is a mod
-------------------------

A translation is a mod: a folder or a pack with a manifest mod.toml at its top, for example

  id = "x1-de"
  name = "German translation"
  version = "1.0"
  game = "x1"

and the text tables it changes below text/, with the glyph patches it needs below
text/glyphs/. It holds no file of the game. When a session starts with the mod, the program
builds the mod's generated layer: it writes the new texts into the user's own script volumes
and the program's text tables, and draws the glyphs into the user's own font
(docs/base/text-forms.md). The layer is kept in a cache folder, so later starts do not wait.

A mod is enabled in two ways:

  - for every run: put the folder or the pack into mods/x1/ of the user folder and enable it
    on the launcher's Mods page (or name its id in the setting files.mods.x1 of settings.toml,
    ids separated by ',', the first lowest)
  - for one run, with the program's option --mod PATH, which may be given several times

Each mounted mod gets a line on the log, the layer one more:

  [info] session: mod x1-de 1.0 mounted from /home/me/mods/x1/x1-de: a folder with 5 files
  [info] mods: the generated layer ... was built in 0.31 s: ... 1200 rows of text tables
         rewriting 140 files, 1 glyph patches

A row the game refuses is a warning on the log with its table and line, and the other rows
still apply. docs/base/mods.md describes mods in full.

2. The text tables
------------------

  build/dev/tools/zmod extract --game x1 my-tree

writes every text the game shows into my-tree/text/, as CSV files that any spreadsheet or text
editor opens (docs/x1/translations.md lists them all):

  text/scenes/ST0210.csv     the dialogue of the tutorial field, one table per script volume
                             (data\scene\STnnnn.evt of the fields, SCEnnnnn.evt of the events)
  text/menus.csv             menus, the save screen, field messages
  text/battle.csv            ether, technique and enemy names, battle messages
  text/title-and-terminal.csv, card-game.csv, casino.csv, agws-game.csv, sound.csv

A table has four columns:

  id,context,original,text
  ST0210:57,KOS-MOS,Target input complete.,Target input complete.

Change only the last one, text. id names the text, context says who speaks it (the name of the
label the script printed before it) or where it comes from, original is the game's text. A row
whose text is its original changes nothing. Then

  build/dev/tools/zmod diff --game x1 my-tree my-mod --id x1-de --name "German translation"
  build/dev/tools/zmod check --game x1 my-mod

copy into the mod only the rows that changed, and check them as the game will: a row whose id
the game does not have, a letter the font cannot draw, a text too long for the array the game
keeps it in, or a format whose conversions (%d, %s) differ from the game's is reported with its
table and line.

The texts of the script volumes keep the markup of the message windows:

  /[label(Name)]     the speaker's name above the window
  /[waitkey(64)]     wait for a button
  /[clear()]         clear the window
  /[close()]         close the window
  /[wait(n)]         wait n frames
  /[color(0xRRGGBB)] the color of the text that follows, 0x808080 is neutral
  /[code(n)]         the raw byte n, for font control codes

A speech is usually several rows in a row (a label, the text; the waitkey and close tags alone
are no rows). The label is a row of its own and serves every speech of that speaker in the
scene. A message window wraps a line at its width by itself and scrolls when it is full.

The tables write the font's control codes (section 5) as tags in braces, the bytes in
hexadecimal: {0c 80 80 80} is the color code with its three operands, {19 03} proportional
letters, {0b} the reset. Keep them where they are. {{ and }} are the braces themselves. The
characters of the font are written as UTF-8: the Japanese characters by JIS X 0208, the
accented letters of the escapes #00 to #3f as é, ç, ä and the others, and the long dash #86 as
—. Any other escape #xx is written {#xx}, and # itself is #.

Many menu texts begin with font control codes such as {0b}{0d 03}{19 03} (reset, plain,
proportional letters). Keep them in front of the translated words.

What the tables do not hold: the terminal's mails and pages (data\umn\*.uml) and the guide's
dialogues (data\umn\eventNN.txt), whose text lies between the pictures of a page in a layout
not described here; and the names the game reads from its data files (data\endou\mapex.bin
and others). A mod may replace such a file whole below files/.

3. The text cells
-----------------

Most texts of the program's tables reach the program as pointers and may have any length. 429
entries are copied into character arrays of the original's size. A text may fill such an array
to its last byte; a longer one is refused by zmod check and by the layer.
tools/translation/text_cells.py list prints these entries with their sizes.

4. Fonts and glyphs
-------------------

The game has two fonts of the same layout: data\font0.tex draws the story events, and
data\font1.tex the fields, the menus, the title and the terminal. The converter turned each
into a twin, the glyph sheets ready for drawing, which the render pack holds under the
content key of the font file, with the path entry twin:data\font1.tex leading to it. The
game reads the width table from the font file itself. A mod of a font therefore holds
three files: the font file, its twin, and the path entry.

Layout. A font has four sheets of 640 x 768 pixels with four grey levels (0 transparent, 1
to 3 ever lighter). A sheet is a grid of 32 x 32 cells of 20 x 24 pixels. Cell n (0 to 4095)
lies on sheet n / 1024, at column n % 32 and row (n / 32) % 32 of that sheet, so its top left
pixel is (20 * column, 24 * row). Capital letters stand on row 19 of their cell and are 15
rows high.

From a character to a glyph:

  - A byte 0x01 to 0x1f is a control code (section 5).
  - An ASCII byte 0x20 to 0x7f is turned into a two-byte code of the Japanese character set:
    digits and letters into row 0xa3, the space into 0xa1a1, punctuation into the rows 0xd1
    and 0xd2.
  - The escape #xx (two hexadecimal digits, ## for # itself) gives the code that lies
    0x20 + xx places after 0xd0a1, counting 94 codes per row: #00 is 0xd0c1, #b0 is 0xd2b5.
  - A two-byte code 0xRRCC (both bytes 0xa1 or more) is a cell: its index
    (RR - 0xa1) * 94 + (CC - 0xa1), less 0 for the rows 0xa1 to 0xa6, 36 for 0xa7 to 0xac,
    470 for 0xad to 0xaf, 658 for 0xb0 to 0xcf and 674 from 0xd0 on.
  - Text drawn in the proportional style (all English text) takes the Latin letters, digits,
    punctuation and the escapes #00 to #ff from the proportional block: escape #xx is cell
    3776 + xx, and its slot in the width table is
        row = (~(xx >> 5)) & 7, with the rows 0 and 1 swapped, slot = row * 32 + (xx & 31).
    The letters of row 0xa3 share the glyphs of #c0 to #ff (the digits #c0 to #c9, the
    capitals from #cb, the small letters from #e6).

The width table. 256 entries of two bytes, one per slot, at offset 0x78040 of the font file:
the first and the last inked column of the glyph in its cell. A proportional glyph is drawn
from one column left of the first to one right of the last, and the cursor moves on by
last - first + 3 pixels. A first column of 0 marks a glyph without metrics: it is drawn 5
pixels wide whatever its ink. So a glyph must leave column 0 empty.

Free cells. The escapes #ae to #bf hold no glyph in either font. They are the place for the
letters a language needs that the font lacks. The sample draws its test glyph on #b0 and
writes it in its dialogue line as {#b0}.

The tools:

  build/dev/tools/zconv glyphcells <main.zpk> data\font1.tex escape <xx> [count]
  build/dev/tools/zconv glyphcells <main.zpk> data\font1.tex cell <n> [count]
      print cells of the user's font in the form of a glyph patch, a start for a redrawn glyph
  text/glyphs/<name>.txt of a mod
      a glyph patch: the program draws its glyphs into the user's font when it builds the
      mod's layer, and writes the font file, its twin and the path entry into the layer
  build/dev/tools/zconv fontpng <main.zpk> data\font1.tex <out.png> [--cell <n> --count <k> --zoom <z>]
      a picture of the sheets or of some cells, to look at the result

A glyph patch (the sample's mod/text/glyphs/font1.txt) is a text file:

  font data\font1.tex      the font, once
  glyph escape b0          a glyph of the proportional block, or: glyph cell <n>
  width auto               the width entry: auto (the inked columns), none, or <first> <last>
  |                    |   24 rows of 20 pixels between bars: ' ' transparent, '.' '+' '#'
  ...                      the grey levels 1 to 3
  image a.png              in place of the rows: a 20 x 24 picture beside the patch, its grey
                           rounded to the four levels

A patch holds only the glyphs a translation draws, never the game's own glyphs. To change
both fonts, write a patch for each.

The battle's command names and status values are drawn with another font that this page
does not cover: there #xx is not the escape above (measured: a #b0 in a battle command name
drew another glyph than the patched cell).

5. Encoding and control codes
-----------------------------

Every text of the game is a sequence of bytes in EUC-JP, the encoding of the Japanese
release, with font control codes inside. A byte below 0x80 is ASCII, a character of the
Japanese set is two bytes of 0xa1 or more. Examples of symbols the English text uses:
0xa1fb a circle and 0xa1df a cross (the controller's buttons), 0xa1bd a long bar.

The control codes take a fixed number of operand bytes after them, and an operand may be a
zero byte, so a text does not end at the first zero but at the first zero found while stepping
over whole codes:

  0x01-0x03 x  position x      0x0b        reset the style
  0x04-0x05 y  position y      0x0c r g b  color, 0x80 neutral
  0x06 d d d   depth           0x0d m      effect: 0, 1 plain, 2 shadow, 3 outline, 4 bold
  0x08 flags.. position        0x0e 5 bytes effect parameters
  0x09         tab (64 px)     0x0f 3 bytes blending
  0x0a         new line        0x12 x y    scale, 16 is 1.0
  0x15 n ...   configuration: 1 line height, 2 default width, 3 wrap width, 4 proportional mode
  0x18 n       compact kana    0x19 n      style: bit 0 proportional, bit 1 wide ASCII
  0x1b n       one small glyph 0x10, 0x11  numbers drawn by the font

The codes 0x14, 0x16, 0x1a and 0x1c to 0x1f must not appear in a text the font draws: the
original's drawing loop never steps past them. In the terminal's paged text 0x1e n draws an
icon and 0x1f ends a page.

6. Testing a translation
------------------------

A hidden run of the program shows the result without a window, and captures the frames to
look at:

  build/dev/app/zohar --game x1 --pack <main.zpk> --data-dir <empty folder> --hidden --step \
      --no-input --frames 450 --game-arg scene=cf0210 --mod <mod folder> \
      --capture <folder>/f%05d.png --capture-frames 400

shows the first message of the tutorial field at frame 400, and --game-arg battle=0.0 the
command window of a battle at frame 1000. The log names every mod it mounted and the layer it
built.

The test of this sample is tests/test_x1_translation.c (ctest: x1_translation_sample_pack
packs the mod into the build folder, test_x1_translation mounts the folder and the pack with
their layers). It checks that the menu text, the dialogue line and the glyph come out replaced
and that every other text, literal and glyph pixel is the original.

7. The sample
-------------

  mod/mod.toml                  the manifest
  mod/text/battle.csv           the name of the first battle command becomes "Test Punch"
  mod/text/scenes/ST0210.csv    one dialogue line of the tutorial field (ST0210:49) becomes a
                                test line that ends with three test glyphs {#b0}
  mod/text/glyphs/font1.txt     the test glyph, a box with a cross, on the escape #b0 of
                                data\font1.tex
