# Data tables of Episode I

The records of the data files Episode I reads for its rules and content lie in a mod as data tables, CSV files below `tables/` with a row per record and a column per field ([data tables](../base/table-forms.md)). This page lists the tables of Episode I, the files they come from and what each field means, as the game's code uses it. The hooks are `games/x1/convert/x1_table_forms.cpp` (the battle data, the menus' files, the field's boxes and event items, the segment texts) and `games/x1/convert/x1_terminal_tables.cpp` (the terminal), with the record layouts of `engine/include/engine/zgc_data_table.h`.

The names of items, weapons, ammunition, accessories, ethers, techniques and enemies are no part of these files: the game takes them from the program's text tables, which lie in `text/battle.csv` and `text/menus.csv` ([translations](translations.md)). The tables name records by their numbers; those text tables give the same numbers to the names.

[← Back to Episode I](README.md)

## The tables

`zmod extract --game x1` writes 36 tables of 17 files with 5,081 rows on the English release:

| Table | File | Rows | What a row is |
| --- | --- | --- | --- |
| `battle/units.csv` | `data\yamamoto\batdat.bin` | 186 | A character (1 to 32: the start values of the party members) or an enemy (33 to 186) |
| `battle/enemy-rewards.csv` | the same | 154 | What an enemy (33 to 186) gives when it falls |
| `battle/techniques.csv` | the same | 871 | A technique, an ether's effect or an enemy's action |
| `battle/weapons.csv` | the same | 115 | A weapon of a character or of an A.G.W.S. |
| `battle/ethers.csv` | the same | 178 | An ether |
| `battle/items.csv` | the same | 72 | An item |
| `battle/ammo.csv` | the same | 178 | An ammunition |
| `battle/accessories.csv` | the same | 180 | An accessory, or an A.G.W.S. part |
| `battle/frames.csv` | the same | 41 | An A.G.W.S. frame |
| `battle/engines.csv` | the same | 40 | An A.G.W.S. generator |
| `battle/skills.csv` | the same | 90 | A skill's effect bits |
| `battle/experience.csv` | the same | 99 | The experience a level needs |
| `battle/parameters.csv`, `normal-init.csv`, `special-init.csv`, `ether-init.csv`, `special-table.csv`, `default-equipment.csv` | the same | 16, 186, 16, 186, 16, 32 | The other sections of the battle data, by their fields' offsets |
| `shops/goods.csv` | `data\endou\shop\shopdata.bin` | 180 | One list of a shop: id `<shop>:<list>` |
| `shops/agws.csv` | the same | 20 | The A.G.W.S. a shop sells |
| `menus/skills.csv` | `data\endou\skill\skilldat.bin` | 126 | A skill of the skill menu |
| `menus/skill-levels.csv` | the same | 5 | The points of the next skill level |
| `menus/technique-growth.csv` | `data\endou\tec\tecdata.bin` | 64 | A technique of a character: id `<character>:<technique>` |
| `menus/technique-start.csv` | `data\endou\tec\tecinit.bin` | 64 | The same techniques at a new game |
| `menus/parameter-growth.csv` | `data\endou\para\paraup.bin` | 7 | A character's parameter rates and bases |
| `menus/ether-tree.csv` | `data\endou\ether\etree.bin` | 80 | The ethers an ether evolves into |
| `menus/save-places.csv` | `data\endou\savemap.bin` | 38 | The name of a save point's place |
| `menus/segment-texts.csv` | `data\endou\mapex.bin` | 64 | A text of the segment addresses |
| `field/item-boxes.csv` | `data\karakama\itembox.dat` | 601 | What a box or an item symbol of the field gives |
| `field/event-items.csv` | `data\karakama\evtitem.dat` | 255 | An event item's name and description |
| `terminal/pages.csv` | `data\umn\*.uml` | 326 | The text of a page of the terminal: a mail body or a keyword page |
| `terminal/mails.csv` | `data\umn\header.lst` | 81 | A mail of the mail list |
| `terminal/keywords.csv` | `data\umn\dbheader.lst` | 245 | A keyword of the database |
| `terminal/plugins.csv` | `data\endou\umn\umntxt.bin` | 6 | A plug-in's name and description |
| `terminal/mail-tree.csv` | `data\endou\umn\histree.bin` | 128 | The mails a mail leads to |
| `terminal/guide.csv` | `data\umn\eventNN.txt` | 135 | A line of the terminal's guide: id `<event>:<line>` |

Every byte of the record files is a field of a table, except two rows of `paraup.bin` that belong to no character (16 bytes). A column named by a type and an offset (`u16_06`, `u8_0f`) is a field whose use the code does not show: it is written and read back as the number it holds.

### The battle data

`data\yamamoto\batdat.bin` starts with a header of 20 words: the number of sections, the file's size and the byte offset of each section in the order of the table above. The battle reads it whole and finds each record by its section's offset and its number; the shop and the menus read the same records. A section runs to the next one, so the rows of each table are those of the file, and a mod changes records but adds none.

`units.csv`, records of 0x34 bytes:

| Column | Meaning |
| --- | --- |
| `max_hp`, `max_ep` | The highest HP and EP; an enemy starts the battle with them |
| `attack`, `physical_defense`, `ether_attack`, `ether_defense` | The four parameters a level raises (capped at 999 for the party) |
| `accuracy`, `evasion` | The two parameters a level raises by bytes (capped at 99) |
| `attack_range`, `defense_range` | The reach of the unit's attack and of its guard, in hundredths, for the battle camera |
| `level` | The level, 1 to 99 |
| `flags` | Bits the battle tests; the battle's sound code tests 0x2000, and the A.G.W.S. equipment code another bit |

Rows 1 to 32 are the values a new game gives the characters; the party carries its own values in the save from then on, so they change a new game, not a saved one.

`enemy-rewards.csv`, records of 0x14 bytes, id the enemy's character id:

| Column | Meaning |
| --- | --- |
| `experience`, `money` | The experience and the gold the party gains |
| `tech_points`, `ether_points`, `skill_points` | The T.Pts, E.Pts and S.Pts gained (multiplied by the event timer's factor while it runs) |
| `normal_drop_rate`, `rare_drop_rate` | The chance of the normal and the rare drop, 0 to 100; skills raise the rare one |
| `normal_drop_kind`, `rare_drop_kind`, `change_kind` | `item`, `weapon`, `ammo` or `accessory`: which list the drop's number names |
| `normal_drop`, `rare_drop`, `change_item` | The number of the drop in that list, 0 for none. `change_item` is what the enemy turns into when a technique changes it into an item |

`techniques.csv`, records of 0x18 bytes:

| Column | Meaning |
| --- | --- |
| `target` | Target and range bits; the low two bits are the attribute the key guide names |
| `ep_cost` | The EP the technique costs, before the skills' reductions |
| `flags` | `no_counter` (0x800) rules out a counter; 0x100 to 0x400 the knockback and the hit rolls |
| `job_type` | Which of the eight kinds of action the technique is |
| `extra_row` | Not 0: the key guide's second row; 1 doubles the damage on a status |
| `power_level`, `agility` | The base terms of the power level and of the speed bonus |
| `status_kind_1` to `status_kind_3`, `status_category`, `status_rate`, `status_mask` | The statuses the technique inflicts: their kinds, category, chance and bits |
| `kind` | The timeline's selector; the kind of fixed AP fixes the AP cost |
| `attribute` | The key guide's names and the attribute of a critical hit |
| `motion`, `effect` | The motion played and the battle effect started |

`weapons.csv`, records of 0x20 bytes:

| Column | Meaning |
| --- | --- |
| `attack` | The weapon's attack |
| `price` | The shop's price; the sale price is half of it |
| `flags` | `takes_ammo` (0x100): the weapon is loaded with ammunition |
| `characters` | Who may equip it: `character_1` (0x8000) to `character_16` |
| `motion_type` | 1 when the weapon loads its own motion for its technique |
| `category` | `character_weapon` (0x4000) or `agws_weapon` (0x2000) |
| `mounts` | The mount places of an A.G.W.S. the weapon fits |
| `ap_cost`, `equipped`, `weight`, `wagl` | The AP cost, a flag the battle checks, the weight an A.G.W.S. carries and the WAGL the shop shows |
| `technique` | The weapon's technique, 0 to 871 |
| `double_action` | The double action value |
| `ammo` | The ammunition a newly equipped weapon is loaded with, 0 to 178 |
| `physical_defense`, `physical_armor` | The defence it adds, and the P.Arm the shop shows for an A.G.W.S. weapon |

`items.csv` (records of 0x14 bytes), `ammo.csv` (0x0e), `accessories.csv` (0x10), `frames.csv` (0x10) and `engines.csv` (0x0c) all have a `price`, the price the shops ask. `flags` of items, ammunition and accessories holds `cannot_sell` (0x1000) beside the item's class bits. Ammunition has `attack`, used in place of its weapon's, and `weapon`, the weapon it belongs to (0 to 115). Accessories have `characters` as weapons do, `category`, `physical_defense` and `ether_defense` (the P.Arm and E.Arm of an A.G.W.S. part) and `associated`. Frames have `agws`, the A.G.W.S. that fit them, `frame_hp`, `physical_armor`, `ether_armor` and `agility`; generators `agws` and `drive_power`. `ethers.csv` (0x0c bytes) has `flags` (`no_transfer`, 0x4000), `weight` (the Wt the ether takes when set), `technique` and `point_cost` (the E.Pts of an evolution, half of it for a transfer). `skills.csv` (8 bytes) has `type_flags` and `level_flags`, the bits the skill code tests. `experience.csv` gives for each level the experience the next level needs.

### The menus' files

- `shops/goods.csv`: each of the 20 shops has nine lists of up to 20 numbers, `items`, `weapons`, `accessories`, `ammo`, `agws-weapons`, `agws-accessories`, `agws-ammo`, `frames` and `engines`. A list ends at its first 0; the numbers are those of the battle data's tables. `shops/agws.csv` gives the four A.G.W.S. a shop sells.
- `menus/skills.csv`: `level_cap` and `point_cost` of each skill; `menus/skill-levels.csv`: the points each skill level needs.
- `menus/technique-growth.csv`: for each technique of each character, `base_power`, `level_point_increment`, `level_point_base`, `speed_point_cost` and `wait_point_cost`, the costs of the technique menu. `menus/technique-start.csv`: `level`, `speed`, `wait` and `level_limit` at a new game.
- `menus/parameter-growth.csv`: for characters 1 to 7, the rate and the base of each parameter that the parameter menu raises.
- `menus/ether-tree.csv`: the ethers (1 to 80) an ether evolves into, 0 for none.
- `menus/save-places.csv`: `area` and `place`, the two lines the save screen shows for the save point of map `map`; each holds 32 bytes. The save screen looks through the first 37 rows.
- `menus/segment-texts.csv`: the texts of the segment addresses in three groups, `description:N`, `item:N` and `place:N`; segment N + 1 shows text N of each group. The groups share the file's room: the descriptions 960 bytes, the item names 384, the places the rest of the 8 KiB the menu reads.

### The field's files

- `field/item-boxes.csv`: what box or item symbol number N gives: `kind` (`item`, `weapon`, `ammo`, `accessory` or `event_item`) and `item`, the number in that list, `count`, and `money`, which when not 0 is given in place of the item; `chance` is the box's weight in the Driller game.
- `field/event-items.csv`: the name and the description of each event item; both share the record's 128 bytes.

### The terminal

- `terminal/pages.csv`: the text of each page file `data\umn\NNNN.uml` (id `NNNN`). A page file is a 96-byte header, the text up to a zero byte, then the JPEG pictures that its header's table places. A text longer than the room before the pictures moves them behind it and the table follows; a page holds at most 512 KiB. The text keeps the page's marks: `@*` places a mark, `@(` `@)` and `@<` `@>` hide the text between them until the plug-ins that reveal it are installed, as the font's control codes do with tags.
- `terminal/mails.csv`: the mail list. `subject` and `sender` are the two lines the list shows; the list leaves out their first 9 and 8 bytes, the labels `Subject: ` and `Sender: ` (6 and 8 bytes in the Japanese release), so a subject keeps its label. `reply_1` to `reply_3`, `attachment`, `scenario_limit`, `plugin` and `cost` are the mail's replies, attachment, the story point it waits for, the plug-in it needs and its cost. The page of the mail shows its own copy of the subject in `terminal/pages.csv`.
- `terminal/keywords.csv`: each keyword's `title` in the database and `flag`, the game flag that unlocks it.
- `terminal/plugins.csv`: the six plug-ins' `name` (31 bytes) and `description` (95 bytes). The Japanese release's records are one byte shorter, its names one byte longer.
- `terminal/mail-tree.csv`: the four mails each mail's history leads to, 255 for none.
- `terminal/guide.csv`: the lines of the guide's dialogues, `data\umn\eventNN.txt`: `speaker` (`UKUN` or `SHION`) and `text`. In the file a message is text with `\` and octal digits for its control bytes; the table shows those bytes as tags and writes them back as octal escapes, `{1f}`, the wait for a button, followed by a line break.

The pictures of the pages are JPEG files inside the page files, which the terminal decodes when it shows a page; they have no twin, so they are no pictures of `textures/`. A mod changes them by replacing the page file below `files/`.

## The Japanese release

The texts of the Japanese release are EUC-JP, the encoding the font draws in both releases, so its tables read and write the same way, with Japanese characters in place of English ones. The tables, the files and the fields are the same; the plug-in texts differ as said above.

## Files that are not in the tables

| Files | What they are |
| --- | --- |
| `data\yamamoto\think\thinkNNN.bin` | The monster sets of the battles: the enemies, their places and their AI scripts as bytecode. A mod replaces a file whole |
| `data\yamamoto\map\mapNNN.bin` | The battle stages: geometry, camera and lights (containers of three members) |
| `data\yamamoto\pc\*.bin`, `data\yamamoto\wpn\*.bin` | The battle models' motion and weapon data of the characters |
| `data\matumoto\enemy.dat`, `spline.dat`, `MC_*.dat` | The field enemies' placement, paths and motion data |
| `data\carddata\...` | The card game: its card bases, card information, decks and pictures |
| `data\nisimori\...`, `data\robo\...` | The A.G.W.S. battle game's actors and data |
| `data\tanaka\CASINO.res` | The casino's resources |
| `data\umn\db_fileno.txt`, `data\umn\header.lst`'s page headers | The database's order of keywords, a plain list; the copies of the pages' headers in the lists |
| `data\yajima\hddi.bin`, `scenario.txt`, `nisui.euc`, `data\endou\test00.txt` | The console's hard disk installation and texts of the developers' test programs |

A mod changes any of them by replacing the file, or a member of a container, below `files/` ([modding](../guide/modding.md)).

## How it is checked

`test_x1_table_forms` runs on the user's main pack. It exports every table (36 tables, 5,081 rows, 46,813 cells) and imports every cell back: no file changes and no cell is refused. It builds each record file again from zero bytes (the battle data keeps its header) by importing every cell of its tables: `batdat.bin`, `shopdata.bin`, `skilldat.bin`, `tecdata.bin`, `tecinit.bin`, `etree.bin`, `savemap.bin`, `itembox.dat`, `umntxt.bin` and `histree.bin` come back byte for byte and `paraup.bin` but for its 16 bytes of no character, and a new export of every rebuilt file gives every cell of the game again. It edits a price, an enemy's HP, a technique's flags, an enemy's drop, a save point's name, a segment item's name, a box's money, an event item's name, a page, a mail's subject and cost, a keyword, a plug-in, the mail tree and a line of the guide, and a new export of the files the import wrote has those cells and every other cell as before. A page whose text grows past its picture moves the picture behind it with its table. Cells the game must refuse are refused with the reason. The test skips without the user's data ([automated checks](../guide/checks.md)).

Step runs with a mod of tables show the changes in the game: an item's price in a shop of the developers' shop test (`test=6`), enemies with 1 HP that fall to the party's first attacks in a battle (`battle=0.0,pilot=1`), whose rewards the battle notes in the run report, and a mail's subject in the mail list and its page's text in the terminal (`terminal=1`).
