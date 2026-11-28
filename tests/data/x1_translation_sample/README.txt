Translations and other mods of the first game
=============================================

This folder is a sample translation made entirely by the project: a text table of a mod,
a new dialogue line and a new glyph, all of them test data. This page explains how a
translation of the first game is built, what it can change, the formats it uses and the
limits it meets. Paths are from the root of the repository.

1. The mod mount
----------------

The game reads every file by its game path, such as data\scene\ST0210.evt, through the
port's file system (base/include/zohar/zfs.h). The file system is a stack of mounts. A path
resolves to the highest mount that holds it. From the highest down:

  1. the layer the program generates from the mods (recomposed containers, twins)
  2. the mods, the last of the active list on top, those of --mod above them
  3. the render pack (render.zpk: font, texture and model twins the converter made)
  4. the main pack (main.zpk: the files of the user's disc)
  5. the project data pack beside the program (x1.project.zpk: the text tables of
     games/x1/text)

The render pack and the main pack hold different paths, so their order does not matter.
A translation is a mod: a folder or a pack with a manifest mod.toml at its top, for example

  id = "x1-de"
  name = "German translation"
  version = "1.0"
  game = "x1"

A file it holds replaces the file of the same game path in every mount below it, and every
other path resolves as before. Nothing else changes, and the main pack is never rebuilt or
touched. docs/base/mods.md describes mods in full.

A mod is enabled in two ways:

  - for every run: put the folder or the pack into mods/x1/ of the user folder and name its
    id in the setting files.mods.x1 in settings.toml (the folder "config" of the user
    folders), ids separated by ',', the first lowest:
        files.mods.x1 = "x1-de,x1-de-fixes"
    --set files.mods.x1=... sets it for one run.
  - for one run, with the program's option --mod PATH. It may be given several times, and
    these come above the active ones.

Each mounted mod gets a line on the log:

  [info] session: mod x1-de 1.0 mounted from /home/me/mods/x1/x1-de: a folder with 5 files

A mod that does not exist, has no sound mod.toml, is a mod of another game, or is a pack
that cannot be opened or whose entries do not match their content hashes, is left out
whole, with a line that gives the reason, and the game runs without it. The file system
only reads a mod. It never writes into a folder or a pack.

A folder holds one folder per kind of file, with the game path inside it, '\' of a game
path being a folder on disk (docs/base/mods.md, "The layout of a mod"): the text table
text\ov01.en.txt is the file text/ov01.en.txt of the folder, the whole file
data\scene\ST0210.evt is files/data/scene/ST0210.evt, and the twin path entry
twin:data\font1.tex is files/twin/data/font1.tex. Names compare with their exact case.

A folder is packed into one file with

  build/dev/tools/zmod pack --game x1 <folder> [<out.zpk>]

which stores every file of the folder under the game path or entry it stands for, and
mod.toml as the entry mod.toml. The pack mounts like the folder.

2. Text tables: menus, system messages, battle names
----------------------------------------------------

The texts that the original kept in its programs (menus, system messages, the names of
characters, enemies, items and Ethers, the battle interface) are in the project's text
tables, one per unit of the game: games/x1/text/main.en.txt, ov01 (battle), ov02 (title
and terminal), ov10 (card game), ov11, ov12 (shooting game) and ssd (sound). The game path
of a table is text\<unit>.<language>.txt, for example text\ov01.en.txt.

A mod's table is a file of the same path and form, edited with a text editor. It
holds only the entries it changes: each entry replaces the entry of the same key, and every
key it lacks keeps the text of the table below it. The tables of several mods stack the
same way. The sample's override/text/ov01.en.txt changes one entry.

The form of a table:

  # a comment                        a line that starts with # is a comment
  <key> "text" ["more text" ...]     an entry: the key, one space, C string literals

The literals are joined. They know the escapes of C: \n \t \r \\ \" \? , octal \ooo with
one to three digits and hexadecimal \xhh. The text is a sequence of bytes in the game's own
encoding (section 5), so a byte below 0x20 or above 0x7e is written as an escape. The file
itself is ASCII.

Rules the program applies when it reads a table (the log channel is x1.text):

  - A key the program does not know is skipped.
  - An entry whose format conversions (%d, %s and the others) differ from those of the
    original entry is refused with an error line, and the entry below it stays. A text that
    the program formats must keep its conversions in the same order.
  - A key repeated in one file is an error. The later line wins.
  - Most texts reach the program as pointers and may have any length. 429 entries are
    copied into character arrays of the original's size. A text may fill such an array to
    its last byte. A longer one is cut, with the error line
        text N is L bytes long and its array holds S: it is cut
    tools/translation/x1_text_cells.py list prints these entries with their sizes, and
    tools/translation/x1_text_cells.py check <table>... finds the entries of a table that do
    not fit. Run it from the root of the repository.

Many menu texts begin with font control codes such as \013\015\003\031\003 (reset, plain,
proportional wide letters). Keep them in front of the translated words.

3. Script text: dialogue, event messages, script menus
------------------------------------------------------

The dialogue of the story, the event messages and the menus that scripts open are string
literals in the class files of the script volumes: data\scene\STnnnn.evt for the fields,
data\scene\SCEnnnnn.evt for the story events, data\system.evt and data\base.evt for the
library. A volume is a container of Java class files (version 45.3). A literal is a text
constant of its class, stored with a zero byte at its end that its length counts.

A translation replaces a whole volume through the mod, as the file of the same path.
The volume is made from the user's own data by a recipe's script line (section 6):

  build/dev/tools/zmod strings --game x1 <volume> [class]
      lists the literals of a volume: class, literal number, the FNV-1a hash of its bytes and
      the text with the escapes of the tables (zscript strings <main.zpk> <volume> prints the
      same)
  script <volume> <class> <number> <hash> "<text>"
      the recipe's line: a copy of the volume with one literal replaced. The hash refuses a
      literal whose bytes have another, so that a recipe made for one version of the data does
      not replace the wrong text. A volume that a line of the recipe changed is changed further
      by the next. zscript replace does the same for one literal.

The new text becomes a new constant at the end of the class's constant pool, and the
literal points to it. The old text stays, because a name or another literal may share it.
The lengths of the class file and of the container's entries, the entry offsets, the name
table and the container's size are written anew, and the copy is read back before it is
written. zscript relayout <main.zpk> checks that every volume of the disc rewrites byte for
byte. A text has 1 to 65,534 bytes and no zero byte. The console kept a field or event
volume in a class image of 184,320 bytes, the port has no such limit, and the recipe prints a
note when a volume grows past it.

What the literals are: those that go to Window.print are speeches and messages, those of
Menu.addItem and Menu.addQuery are menu items separated by \n, and those of System.println
are debug output that the retail game never shows.

The message windows convert the text as it is printed (section 5): plain ASCII, the escape
#xx for the extra Latin glyphs, \n for a new line, and tags written /[name(arguments)]:

  /[label(Name)]     the speaker's name above the window
  /[waitkey(64)]     wait for a button
  /[clear()]         clear the window
  /[close()]         close the window
  /[wait(n)]         wait n frames
  /[color(0xRRGGBB)] the color of the text that follows, 0x808080 is neutral
  /[code(n)]         the raw byte n, for font control codes

A speech is usually several literals in a row (a label, the text, a waitkey and a close),
each its own literal. A message window wraps a line at its width by itself and scrolls when
it is full: the line of the sample takes two lines of the tutorial field's window. How it
breaks a word longer than the window is not checked.

The other text files of the game (the terminal's mails and pages data\umn\*.uml, its
dialogues data\umn\eventNN.txt, its lists *.lst) are replaced whole through the mod in
the same way (unverified: no sample changes them). Their formats are described in the
reference documentation of the game's formats, not here.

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
writes it in its dialogue line as #b0.

The tools:

  build/dev/tools/zconv glyphcells <main.zpk> data\font1.tex escape <xx> [count]
  build/dev/tools/zconv glyphcells <main.zpk> data\font1.tex cell <n> [count]
      print cells of the user's font in the form of a glyph patch, a start for a redrawn glyph
  glyphs <patch.txt>
      the recipe's line (section 6): draws the glyphs of a patch into the user's font and
      writes the font file, its twin and the path entry into the mod folder
  build/dev/tools/zconv fontpng <main.zpk> data\font1.tex <out.png> [--cell <n> --count <k> --zoom <z>]
      a picture of the sheets or of some cells, to look at the result

A glyph patch (the sample's glyphs.txt) is a text file:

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

6. Building and testing a translation
-------------------------------------

The game files a translation changes (script volumes, fonts) contain the game's own data and
are made on the user's machine from the user's own converted disc. A translation
distributes only what it made itself: its text tables, its glyph patches and a recipe. The
folder and the pack that result are for the user's machine, never for a repository or a
download.

A recipe (the sample's recipe.txt) lists the steps, and zmod recipe runs them:

  copy <folder>                                      files copied into the mod as they are
  script <volume> <class> <number> <hash> "<text>"   a literal replaced
  glyphs <patch.txt>                                 glyphs drawn into a font

  build/dev/tools/zmod recipe --game x1 tests/data/x1_translation_sample/recipe.txt \
      <mod folder> [--pack <main.zpk>] [--zpk <mod.zpk>] [--id <id>] [--name <name>]
      [--version <version>] [--author <author>] [--clean]

The folder gets its mod.toml from the options (the id translation and the recipe's name
unless they are given).

A hidden run of the program shows the result without a window, and captures the frames to
look at. With a recording of the input that reaches the screen to check:

  build/dev/app/zohar --game x1 --pack <main.zpk> --data-dir <empty folder> --hidden --step \
      --frames 9000 --replay <recording.zrec> --mod <mod folder> \
      --capture <folder>/f%05d.png --capture-frames 8100,8750

The log names every mod it mounted, and the table entries each one gave:

  [info] x1.text: text\ov01.en.txt: 1 entries from an override (layer 2 of 2)

The test of this sample is tests/test_x1_translation.c (ctest: x1_translation_sample_build
builds the mod from the user's data into the build folder, test_x1_translation mounts
it). It checks that the menu text, the dialogue line and the glyph come out replaced and
that every other text, literal and glyph pixel is the original. With the project's route
recording, the replaced dialogue line is on screen in the tutorial field at frame 8100 and
the replaced battle command at frame 8750.

7. The sample
-------------

  override/text/ov01.en.txt   the name of the first battle command becomes "Test Punch"
  recipe.txt                  one dialogue line of the tutorial field (class ST0210, literal
                              49) becomes a test line that ends with three test glyphs
  glyphs.txt                  the test glyph, a box with a cross, on the escape #b0 of
                              data\font1.tex
