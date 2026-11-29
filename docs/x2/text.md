# Text

Episode II shows text from three places. The story's dialogue and the texts that scripts put in message windows come from the script libraries of each place, which the game reads from the user's converted data like any other game file. The movie captions are text files on the disc. The rest of the visible text (menu labels, system messages, the names of characters, items and techniques, the battle interface, the title's memory card messages) was held by the game's programs themselves. Those strings are not in the `zohar` program. They live in text tables under `games/x2/text`, which the build packs into a data pack beside the program, and the game code reads each one by an identifier.

Two things keep the strings out of the program. The repository holds no game data, so the strings the game shows cannot sit in its C sources or in the program built from them. And a string read by identifier from a table can be replaced, so a translation changes the tables without touching code.

Two other kinds of text exist beside the game text. The program's own interface (the launcher, the settings page, the debug panels shown with F1, which the code calls the overlay, `zdbg_overlay`) uses the base's interface strings. The original's debug text is a font feature that the game masks off and the module can switch on. Both are described at the end of this page.

[← Back to the index](README.md)

## The tables

There is one table file for each unit that has game text, for the language `en`. A unit is one program of the game: the main program or a code overlay (a part of the program that the console loaded on demand).

| File | Unit |
| --- | --- |
| `games/x2/text/main.en.txt` | The main program: menus, the save screen, message windows, names, the result screen |
| `games/x2/text/ov02.en.txt` | Code overlay 2: the logos and the memory card messages of the title |

The reader knows three unit names, `main`, `ov01` and `ov02`, in that order. A unit without a table file has no strings in the pack.

A table is a text file of lines:

```text
# a comment                       a line that starts with # is a comment
<key> "text" ["more text" ...]    an entry
```

The key is made of lower case letters, digits and underscores. One space follows it, then one or more C string literals, which are joined as in C. The literals know the escapes of C (`\n`, `\t`, `\\`, `\"`, octal `\ooo` and the others). The text is a sequence of bytes in the game's own encoding with the control codes of its font, so any byte below 0x20 or above 0x7F is written as an escape. Font tags such as `$zoom12,13;` or `$colc0c0c0;` are plain text inside the string. Empty lines are skipped.

## Identifiers and cells

`games/x2/include/x2_text_ids.h` is generated together with the tables. It declares the enumeration `X2TextId`, one identifier for each entry, named `X2_TEXT_<UNIT>_<KEY>` (for example `X2_TEXT_MAIN_BATTLE_RESULT_TITLE`). For each identifier it also holds an `X2TextKey`: the unit, a 64-bit FNV-1a hash of `<unit>.<key>`, and the `printf` conversions the program passes when the string is a format.

Code reads a string with `x2_text(id)`. The call never returns null. An identifier without a string gives the empty string, and the first such read of each identifier logs a fault. It only reads, so any thread may call it once the tables are mounted.

Much of the game keeps its strings in static arrays of records, and a static initialiser in C cannot call a function, so those records cannot use `x2_text`. Such a record holds a cell instead. `X2_TEXT_CELL(id)` initialises a pointer to null, and `X2_TEXT_ARRAY(id)` initialises a character array to zeros. At the end of the file, a list made with `X2_TEXT_POINTER_CELL` and `X2_TEXT_ARRAY_CELL` names each cell and its identifier, and `X2_TEXT_CELLS(list)` registers that list when the program starts. When the tables are mounted, every registered cell is filled: a pointer cell receives the string, and an array cell receives a copy. Array cells keep the size the game gave the array, and a longer text is cut and counted as a fault.

The shared reader is `engine/support/zgs_text.c` (the header is `engine/include/engine/zgs_text.h`), which every game module uses. `port/x2_text.c` gives it the description of Episode II: the log channel `x2.text`, the unit names, the keys and the reader's state.

Code overlays add one more step. When an overlay is loaded, its data returns to its initial values, and with it the cells inside that data. The reader's `zgs_text_fill_range` (called as `x2_text_fill_range`) fills the cells of one address range again, which the overlay load calls for the overlay's sections ([start-up](start-up-and-code-overlays.md#code-overlays-in-one-program)).

## Mounting and reading

`x2_text_mount(fs, language)` reads the table of every unit (`text\<unit>.<language>.txt`) through the file system, fills every registered cell and returns the number of identifiers left without a string. The module calls it once when a session starts, before the overlays keep the initial values of their data, with `X2_TEXT_LANGUAGE`, which is `en`.

Reading follows these rules:

- An entry is found by the hash of its unit and key. An entry the program does not know is skipped.
- An entry whose `printf` conversions differ from those the program passes is refused with an error. This keeps a replaced table from making a format read arguments that are not there.
- A key repeated in one file is an error, and the later line wins.
- Up to 8 files of the same path are read, the lowest mount first. A file mounted above the project pack replaces the entries it has and keeps every other entry of the table below it. A translation can therefore hold only the entries it changes.
- Errors go to the log channel `x2.text`. `x2_text_fault_count` gives the number of faults: lines that could not be read, strings refused for their conversions, reads of identifiers without a string and texts cut to their array.

## The project data pack

The tables reach the program in the project data pack `x2.project.zpk`. The build writes it into the folder of the program with `zpack` over every `games/x2/text/*.txt` (the target `zohar_x2_project_pack` in `tools/CMakeLists.txt`, a dependency of the program). When a session starts, the program mounts the project pack below the game's packs and the mods above all of them ([mods](../base/mods.md)).

## How strings stay out of the sources

The game's C sources contain no visible text. The tool `tools/port/text_pass.py` sorts every string literal of the game sources into visible text, which goes into the tables under a stable identifier, log text for developers, which stays, and identifiers such as file paths and script owner names, which also stay. Its rules for Episode II are in `tools/port/x2_text_rules.txt`: calls whose strings are drawn on the screen are text, and calls that open files, compare names or register script owners are names. A check, `x2_text_pass_report`, fails when a literal is not decided.

## Text outside the tables

- **Script text.** Dialogue and the texts of message windows are entries of the SBL library that a place links behind its script, in the language of the caption setting ([the script machine](script-machine.md), [files and resources](files-and-resources.md#the-places-script-and-its-library)). A mod changes them through text tables ([text tables](#text-tables)). A script passes the key of an entry to a call of the `talk` group, `x2_vmKeyedEntryGet` finds the string in the library, and `x2_msgWindowSetScriptText` puts it in the message window.
- **Movie captions.** A story movie's captions are a text file in the movie folder under the language code, read when the movie starts ([movies](movies.md)).
- **The original's debug text.** The font has a debug print that the retail build masks off. The setting `game.x2.debug.menus` or the game argument `debug=1` switches it on through `x2_xglFontDebugPrintEnable`, and the developers' test programs write with it ([debug tools](debug-tools.md)). The debug text is not in the tables.
- **Interface strings.** The module's panels, actions and detectors take their text from the base's interface strings, with keys that start with `x2.` (for example `x2.debug.where.sentence`). The English text is in `app/lang/en.toml`, which the build puts into the program, and a language file such as `app/lang/es.toml` translates it ([interface strings](../base/strings.md)).

## Fonts

The tables hold bytes in the game's encoding, and the game draws them with its own font code (`src/main/xgl_font.c`), control codes included. The glyphs come from the font twins in the render pack: sheets of glyph images that the converter decoded from the font files of the user's disc (`port/x2_font.c`, [disc conversion](conversion.md#the-render-pack)). The twin is found by the font file's content key through the entry `twin:<path>`, and the sheets are uploaded as images of the render context, up to four.

### Glyph patches

A translation draws new glyphs into a font with a glyph patch, a text file below `text/glyphs/` of its mod, which the generated layer applies ([text tables](../base/text-forms.md#glyph-patches)), in the same form as Episode I's ([translations of Episode I](../x1/translations.md#fonts-and-glyphs)). The modding hook `glyph_patch` of `games/x2/convert/x2_modding.cpp` applies it with the shared code of `engine/convert/zgc_glyph_patch.cpp` and the layout of this game's font files, `font0.us` and `font1.us` (`kFontLayout`): 384 width entries, the proportional glyphs from cell 576 (cell row 18 of the first sheet).

A proportional glyph is named `glyph proportional <index>`, the index in hexadecimal below 0x180: the number the font code gives the character (`x2_xglFontGetGlyphIndex`), whose width entry the font code reads at that same index (`x2_xglFontGetProportionalSize`) and whose cell is 576 plus the index. `glyph cell <n>` names any cell, without a width entry. The hook writes the font file, its twin under its content key and the entry `twin:<font>` by which the font code finds the twin.


## Text tables

A mod changes the text of Episode II through text tables ([text tables](../base/text-forms.md)), which `zmod extract --game x2` writes into `text/` (`games/x2/convert/x2_text_forms.cpp`). On the English release there are 451 tables of 11,086 rows:

| Table | What it holds | Rows |
| --- | --- | --- |
| `scenes/<place>.csv` | The texts of a place's message library, `cf\en\scNNNN.sbl` (`scenes/sc1010.csv`): dialogue, messages, cut-scene lines, menu items. Id `<place>:<entry>` | 6,660 in 288 tables |
| `battles/<map>.csv` | The texts of a battle's library, `model\map\en\E2_xxx.sbl`: the names and messages a battle's script shows | 1,828 in 113 tables |
| `captions/<movie>.csv` | The captions of a story movie, `movie\en\<movie>.txt`. Id `<movie>:<n>`, the n-th caption line from 1; the context is its time | 1,499 in 45 tables |
| `menus/MainMenu.csv`, `menus/Tutorial.csv`, `menus/Location.csv` | The menus' text files `yosikawa\MainMenu.txd`, `Tutorial.txd` and `Location.txd`: the names of the party and of the techniques in the menus, the menus' titles and help lines, the options, the tutorial, the names of the places on the save screen. Id `<file>:<n>`, the n-th text from 0 | 569, 255 and 79 |
| `menus.csv` | The main program's table (`text\main.en.txt`) | 162 |
| `title.csv` | Code overlay 2's table (`text\ov02.en.txt`) | 34 |

The rows of a library are its entries except the names its script passes to engine calls that take names, found from the image beside the library ([the script machine](script-machine.md#the-texts-of-the-libraries-in-text-tables)). An edited library is written again whole; a caption file keeps every line but the texts the rows change. A menu text file is written again whole, its offsets first and its texts in their order, which is its own layout, and must stay within the buffer the game reads it into (16,384 bytes for `MainMenu.txd`, 8,192 for `Tutorial.txd`, 2,048 for `Location.txd`).

Besides the tags of the fonts' control codes ([text tables](../base/text-forms.md#tags)), the texts of Episode II keep their own markup as it is:

| Written | Meaning |
| --- | --- |
| `[Name]` at the start | The speaker of a message window |
| `$zoom13;`, `$col7AF9FB;`, `$prop1;`, `$han1;`, `$xx1,N;`, `$ay390;`, `$rubys;...$rubye;` | The font's commands: zoom, colour, proportional and half-width letters, settings, position, ruby |
| `[base/ruby]` | Ruby in a caption |
| `\n` | A new line in a cut-scene line (`cfe.setMes`) or a caption |
| `%d`, `%s` | A number, a text the program puts in (the program's tables) |

The English release's fonts draw Latin letters in the rows of the kana: the codes of the hiragana from 0xa4a1 to 0xa4a5 are ä, é, ê, Ä and ®, those from 0xa4e1 on and the katakana are the characters 0x80 to 0xfd of code page 1252 (À to ý, ¡, ¿, ß, ñ and the others), so a table shows "Café" and "PlayStation®2" and a translation writes these letters directly. The other kana codes draw nothing. The program reads the font `font1.us` to tell the English fonts from the Japanese ones, which draw JIS X 0208; a character the font cannot draw is refused.

What is not in the tables:

- The names and descriptions of items, accessories, key items, ethers, skills, techniques and the battle's units: they are columns of the data tables of the battle data file ([data tables](tables.md)).
- The resource scripts of the places (`cf\cfNNNN.txt`) hold commands, not text. The files `iwase\*.txt` (citizen profiles, quest and treasure messages, in English and Japanese) are on the disc but the game never reads them.

## Limits

- The program reads only the language `en` of the game text tables. A translation replaces the English entries.
- A text longer than its array is cut and counted as a fault.

## How it is checked

The text pass report runs as a check on every build, and a scan confirms that the built programs hold none of the strings of the tables ([automated checks](../guide/checks.md)). `test_text_forms` exports and imports every text of the user's packs ([text tables](../base/text-forms.md#how-it-is-checked)). A step run with a mod that edits a cut-scene line of `scenes/sc8001.csv` shows it on the screen of the first place (`out/x2/shots/text-csv/`).
