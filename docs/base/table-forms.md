# Data tables

> A step-by-step guide to editing the game data, in plain words and without the internals, is [Modding: game data tables](../modding/tables.md).

The records of the data files a game reads for its rules and content (items and their prices, characters, enemies and their rewards, techniques, equipment, shops, the texts of the terminal) lie in a mod as data tables: CSV files with a row per record and a column per field. A modder changes a number, a name or a flag in a spreadsheet or a text editor, and the generated layer of the mods writes the changed values back into the binary files the game reads ([mods](mods.md#the-generated-layer)). The form, the merge of several mods and their conflicts are the same for every game; the tables each game has and what their fields mean are described with the game ([Episode I](../x1/data-tables.md), [Episode II](../x2/tables.md)).

Text tables and data tables split the games' words between them: the text a player reads in dialogue, menus and messages lies in the text tables ([text tables](text-forms.md)), and a name or a text kept inside a record of a data file is a column of that record's data table and nowhere else.

The base part is `zmod.h` (the CSV form, `zmod_table_parse` and `zmod_table_format`, implemented in `base/services/mod/zmod_tables.cpp`, the merge and the conflicts in `base/services/mod/zmod.cpp`) and the modding hooks `table_export` and `table_import` of `zgame.h` ([the game module interface](game-module.md#the-modding-hooks)). The layouts of records, the cell of each type and the writing of edited cells back into records are shared code of the engine, `engine/include/engine/zgc_data_table.h`, which every game's hooks use.

[← Back to the index](README.md)

## The tables

A mod holds its tables below `tables/` (the keys `tables\<name>.csv`), a namespace of its own beside the game paths as `text/` is. A table is named by what it holds, not by the file: `tables/battle/items.csv`, `tables/shops/goods.csv`. One file may give several tables, and one table may hold the records of several files (the pages of a game's terminal).

`zmod extract` writes every table of the game ([modding: game data tables](../modding/tables.md)). A table is UTF-8 with the line breaks of RFC 4180 (CRLF between records) and starts with the UTF-8 byte order mark, as the text tables do; a reader skips the mark. Its first line names the columns, the first of them `id`:

```text
id,[name],price,flags,unused_06,target
1,Med Kit,20,usable_in_menu|0x2000|0x4000,0,not_agws|own_side|other_side
2,Med Kit S,60,usable_in_menu|0x2000|0x4000,0,not_agws|own_side|other_side
```

| Part | Meaning |
| --- | --- |
| `id` | Names the record, unique in its table and the same for the same record whatever the version of the data: its number in the game's own numbering where the game has one (the item number, the enemy's character id), or its place |
| a column in square brackets | Information that is no field of the record, such as `[name]`, the name the game shows for the record. It helps a modder find a row; a mod's cell in such a column changes nothing and is never compared or reported as a conflict. A name is changed where the game keeps it, in the text tables (`text/`) |
| the other columns | One field of the record each, named by what the game's code does with it (`price`, `max_hp`, `rare_drop_rate`). Bytes that no code of the game reads are named by their offset in the record (`unused_06`): they can be changed like any other field, to no effect in the game, and their bytes stay the game's when they are not |

A cell that holds a comma, a quote or a line break stands in double quotes, a quote inside it written twice, as every spreadsheet writes it.

## Values

| Field | Written | Example |
| --- | --- | --- |
| A whole number | In decimal; `0x` and hexadecimal digits are read too | `250`, `-3` |
| Flags | The names of the bits that are set, joined by `\|`; a bit without a name as `0x` and its value; no bit set is an empty cell | `no_counter\|0x0001` |
| A value with names | The name of the value; a value without a name in decimal | `accessory` |
| A decimal number | The shortest decimal form that reads back to the same 32-bit float | `1.5` |
| A text | In the readable form of the game's font: UTF-8, the control codes of the font as tags ([text tables](text-forms.md#tags)) | `Med Kit` |
| Bytes | Each byte in two hexadecimal digits, a space between bytes | `00 1a ff` |
| A reference to another record | Its number, followed by the name of that record in parentheses when the game has one; a mod may write the number alone | `16 (Escape Pack)` |

The name in parentheses beside a reference is read by no import: `16`, `16 (Escape Pack)` and `16 (anything)` are the same value, and the merge and the conflicts compare references by their numbers (`zmod_table_cells_equal`, `zmod_table_cell_value`). The name follows the record a number names, so after an edit the cell shows the new record's name at the next extraction.

Two columns may share the bytes of one field when the game reads them as separate bits: a layout gives each column the mask of its bits (`DataField.mask`), and each column reads and writes only its own. Episode II's skills keep an amount in the low seven bits of a halfword and the stats it raises in the bits above them, the columns `amount` and `stats`.

The import checks each cell that changes a value against what the game's code relies on, and refuses it with the table, the id and the column when it is:

- no value of the field's type, or a flag or a name the field does not have;
- outside the range of the field, or outside the values the code takes (a level of 1 to 99, a reference to a record that does not exist, such as a technique or an ammunition number past the last);
- a text the font cannot draw, a text longer than the room the record gives it, or a text with a zero byte;
- in a row or a column the table does not have, or in a table the game does not have.

The other cells still apply. A table holds the same number of rows as the game's file: a mod changes records and adds none.

## A mod's tables and the merge

A mod's table may hold whole tables as `zmod extract` wrote them, only the rows it changes, and only the columns it changes (`id` always). A cell equal to the game's value changes nothing, and the information columns are left out of the comparison. So `zmod diff` keeps of each table only the rows with a cell that differs from the game's, and a mod can be written by hand with a header of two columns:

```text
id,price
1,777
```

The generated layer reads the game's tables with `table_export` over the game's files as the mods below the layer make them (a whole file a mod replaces is the file the cells apply to), and compares every cell of every mod with them. For each table, id and column, the highest mod's cell that differs from the game's value is the one that applies. The cells that apply go to the game's `table_import`, which writes the files whose records they change. Two mods that change different cells of one record therefore combine: one may raise an enemy's hit points and another its rewards. The layer holds the rewritten files; the twin builder builds the twins of those that have twins, and a rewritten member of a container takes the place of the member in the recomposed container. A file that the forms or the text tables of the mods also rewrite is written by the data tables last, over what they made of it, and the layer's log says so.

The data tables of the mods are part of the layer's identity, so the layer is built again when a table changes.

## Conflicts

Two mods conflict on a cell when both change it from the game's value: the higher mod's cell is used, and `zmod_conflicts` reports the cell as a conflict of the kind `ZMOD_CONFLICT_TABLE`, with its table (`path`, `key`), its id (`ZmodConflict.id`) and its column (`ZmodConflict.column`). Two mods that change different cells of a table, or the same cell to the game's own value, do not conflict. The game's values come from the game's files the caller gives `zmod_conflicts`; a session gives the files it mounted, the launcher's Mods screen the game's packs, `zmod check` the packs it reads. Without them, a cell is a conflict when two mods give it different values.

## How it is checked

`tests/test_zmod.cpp` checks the CSV form, the information columns and the values of references: a byte order mark, quoted cells with commas, quotes and line breaks, an empty line, the line each row starts on, the writing of a header and a record, and the faults a reader refuses (a first column that is not `id`, a column named twice, a row of another width, an id empty or repeated, a quote not closed, an empty file, bytes that are no UTF-8). `tests/test_zmod_tool.cpp` checks, on a game of the test's own, the tables of `zmod extract`, `diff` and `check`, the cells of two mods merged in one layer, a cell equal to the game's that changes nothing, and the conflict reported with and without the game's values. `test_x1_table_forms` and `test_x2_table_forms` check each game's tables on the user's data ([Episode I](../x1/data-tables.md#how-it-is-checked), [Episode II](../x2/tables.md#how-it-is-checked)); `test_x2_table_forms` also checks fields that share their bytes by masks.
