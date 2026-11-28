# Text

Episode I shows text from three places. Dialogue, event messages and the menus that scripts open are string constants inside the script volumes on the disc, and the game reads them from the user's converted data like any other game file. The rest of the visible text (menu labels, system messages, the names of characters, enemies, items, ethers and techniques, the battle interface) was held by the game's programs themselves. Those strings are not in the `zohar` program. They live in text tables under `games/x1/text`, which the build packs into a data pack beside the program, and the game code reads each one by an identifier.

The reason is twofold. The repository holds no game data, so the strings the game shows cannot sit in its C sources or in the program built from them. And a string read by identifier from a table can be replaced: a translation changes the tables without touching code (see [Translations](translations.md)).

Two other kinds of text exist beside the game text. The developer tools inside the game print Japanese labels, for which the module keeps a compiled-in table of English labels. The program's own interface (the launcher, the settings page, the debug panels shown with F1, which the code calls the overlay, `zdbg_overlay`) uses the base's interface strings. Both are described at the end of this page.

[← Back to the index](README.md)

## The tables

There is one table per unit of the game, for the language `en`. A unit is one program of the game: the main program, each code overlay (a part of the program that the console loaded on demand) or the sound driver.

| File | Unit |
| --- | --- |
| `games/x1/text/main.en.txt` | The main program: menus, the save screen, field messages, names |
| `games/x1/text/ov01.en.txt` | Code overlay 1, the battle: ether, technique and enemy names, battle messages |
| `games/x1/text/ov02.en.txt` | Code overlay 2: the title and the terminal |
| `games/x1/text/ov10.en.txt` | Code overlay 10: the card game |
| `games/x1/text/ov11.en.txt` | Code overlay 11: the casino |
| `games/x1/text/ov12.en.txt` | Code overlay 12: the A.G.W.S. battle minigame |
| `games/x1/text/ssd.en.txt` | The sound driver |

A table is a text file of lines:

```text
# a comment                       a line that starts with # is a comment
<key> "text" ["more text" ...]    an entry
```

The key is made of lower case letters, digits and underscores. One space follows it, then one or more C string literals, which are joined as in C. The literals know the escapes of C (`\n`, `\t`, `\\`, `\"`, octal `\ooo`, hexadecimal `\xhh` and the others listed at the head of `games/x1/port/x1_text.c`). The text is a sequence of bytes in the game's own encoding, with the control codes of its font, so any byte below 0x20 or above 0x7F is written as an escape. A zero byte may be part of a text, because some font control codes take the next byte as a value. Empty lines are skipped.

## Identifiers and cells

`games/x1/include/x1_text_ids.h` is generated together with the tables. It declares the enumeration `X1TextId`, one identifier per entry, named `X1_TEXT_<UNIT>_<KEY>` (for example `X1_TEXT_MAIN_CANCEL_TEXT`). For each identifier it also holds an `X1TextKey`: the unit, a 64-bit FNV-1a hash of `<unit>.<key>`, and the printf conversions the program passes when the string is a format (`"ds"` for a format with `%d` then `%s`).

Code reads a string with `x1_text(id)`. The call never returns null: an identifier without a string gives the empty string, and the first such read of each identifier logs an error. It only reads, so any thread may call it once the tables are mounted.

Much of the game keeps its strings in static arrays of records, and a static initialiser in C cannot call a function, so those records cannot use `x1_text`. Such a record holds a cell instead: `X1_TEXT_CELL(id)` initialises a pointer to null, `X1_TEXT_ARRAY(id)` a character array to zeros. At the end of the file, a list made with `X1_TEXT_POINTER_CELL` and `X1_TEXT_ARRAY_CELL` names each cell and its identifier, and `X1_TEXT_CELLS(list)` registers that list when the program starts. When the tables are mounted, every registered cell is filled: a pointer cell receives the string, an array cell receives a copy.

Array cells keep the size the game gave the array. Some texts fill their array to the last byte without a terminator, and those are copied whole. A longer text is cut to the array's size minus one and counted as a fault. The [Translations](translations.md) page has the tool that lists these cells.

Code overlays add one more step. When an overlay is loaded, its data returns to its initial values, and with it the cells inside that data. `games/x1/port/x1_overlay.c` calls `x1_text_fill_range` after each load to fill those cells again.

## Mounting and reading

`x1_text_mount(fs, language)` reads the table of every unit (`text\<unit>.<language>.txt`) through the file system, fills every registered cell and returns the number of identifiers left without a string. The game module calls it once when a session starts (`games/x1/port/x1_module.c`), before the code overlays keep the initial values of their data, with `X1_TEXT_LANGUAGE`, which is `en`.

Reading follows a few rules:

- An entry is found by the hash of its unit and key. An entry the program does not know is skipped.
- An entry whose printf conversions differ from those the program passes is refused with an error. This keeps a replaced table from making a format read arguments that are not there.
- A key repeated in one file is an error, and the later line wins.
- Up to 8 files of the same path are read, the lowest mount first. When more are mounted, the lowest are left out with a warning. A file mounted above the project pack replaces the entries it has and keeps every other entry of the table below it. A translation can therefore hold only the entries it changes.
- Errors go to the log channel `x1.text`. `x1_text_fault_count` gives the number of faults: lines that could not be read, strings refused for their conversions, reads of identifiers without a string, and texts cut to their array.

## The project data pack

The tables reach the program in the project data pack `x1.project.zpk`. The build writes it into the folder of the program with `zpack` over every `games/x1/text/*.txt` (the target `zohar_x1_project_pack` in `tools/CMakeLists.txt`, a dependency of the program). When a session starts, `app/session.cpp` mounts `<game id>.project.zpk` from the program's folder below the game's main and render packs, and the mods above all of them. A missing or damaged project pack ends the start with an error in the log and the message that a file that comes with the program is missing. Packs and mounts are explained in [Packs and the file system](../base/files.md).

## How strings moved into the tables

The game's C sources contain no visible text. The tool `tools/port/text_pass.py` sorts every string literal of the game sources into visible text, which goes into the tables under a stable identifier, log text for developers, which stays, and identifiers such as file paths and class names, which also stay. Its rules are in `tools/port/x1_text_rules.txt`, and its `report` command runs as a check that every literal is decided and that no text ends inside a font control code.

A second check, `legal_scan_binary`, confirms that the built programs hold none of the strings of the tables (`tools/ci/legal_scan.py binary --text games/x1/text`).

## Fonts

The tables hold bytes in the game's encoding, and the game draws them with its own font code (`games/x1/src/main/xgl_font.c`), control codes included. The glyphs come from the font twins in the render pack: sheets of glyph images that the converter decoded from the font files of the user's disc (`games/x1/port/x1_font.c`). The font, its control codes and its encoding are described in [Rendering](rendering.md), and how a translation adds glyphs in [Translations](translations.md).

With the data of the Japanese release, the dialogue and the other text of the disc's files is Japanese, and the tables stay English: the program reads the same tables for every release. The Japanese release's fonts hold the Latin letters and digits only as full-width and proportional glyphs, so the font code maps each ASCII character of a table onto them; [Releases](releases.md#the-fonts) describes the mapping, and that of the battle's picture font.

## English labels of the developer tools

The developer tools inside the game (the field debug menu, the script debug menu with its event tools and editors, the pause debug pages and the test programs) print their labels in Japanese, in the game's encoding. Those labels are developer text, not game text: the game's players never saw them. They stay in the code as they are, and the module adds an English label for each.

The pairs are compiled into the program from `games/x1/port/x1_debug_text_table.inc`. The tool `tools/port/x1_debug_text_gen.py` writes that file from the English comments that stand beside each Japanese literal in the game sources, with corrections from `tools/port/x1_debug_text_overrides.txt`. It checks that each English label keeps the printf conversions, line breaks and font control codes of the Japanese in the same order, so a call's arguments still fit. A check (`x1_debug_text_check`) fails when the table is out of date.

At run time, the font's print functions, the debug cursor, the menu windows and the message windows pass each text through `x1_debug_text` (`games/x1/port/x1_debug_text.c`). With the setting `game.x1.debug.english` on, a known label comes back in English. Otherwise, and for any other text, the text comes back unchanged. Labels are found by their exact bytes in a hash table. A few test programs write values into the operand bytes of a label before printing it, so a second lookup ignores those operand bytes and matches the label by its shape. The setting is described in [Options and the defect register](options-and-defects.md), the tools themselves in [Debug tools of Episode I](debug-tools.md).

The English labels are compiled in. A translation cannot override them through the file system.

## Interface strings

The launcher, the settings page and the debug panels, including the game module's panels, take their text from the base's interface strings. Their keys start with `x1.` for what the game module adds (for example `x1.debug.where.title`), their English text is in `app/lang/en.toml`, which the build puts into the program, and a language file such as `app/lang/es.toml` translates them. See [Interface strings (zstr)](../base/strings.md).

## Limits

- The program reads only the language `en` of the game text tables, with the data of every release. No setting selects another language for them. A translation replaces the English entries instead.
- A text longer than its array is cut. See [Translations](translations.md) for the list of such cells.

## How it is checked

A test reads the project pack the build writes, overrides a table entry by entry from a folder mounted above it and checks the conversion rule and the cells, with no game data. The text pass report and the binary scan run as checks on every build. See [Automated checks](../guide/checks.md).

## Where the code is

| Path | What it holds |
| --- | --- |
| `games/x1/text/` | The text tables |
| `games/x1/include/x1_text.h`, `games/x1/port/x1_text.c` | The accessor, cells and mounting |
| `games/x1/include/x1_text_ids.h` | The identifiers, generated with the tables |
| `games/x1/port/x1_debug_text.c`, `x1_debug_text_table.inc` | The English labels of the developer tools |
| `tools/port/text_pass.py`, `x1_text_rules.txt` | The pass that keeps visible text out of the sources |
| `tools/port/x1_debug_text_gen.py` | The generator of the English label table |
