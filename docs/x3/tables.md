# Data tables

Episode III's rules and content lie mostly in one binary file, the battle data file, with the characters, the enemies, every command, ether, tech and special attack, the items, the equipment and the E.S. parts, and in the 25 shop tables. A mod changes them through data tables ([data tables](../base/table-forms.md)), which `zmod extract --game x3` writes into `tables/` (`games/x3/convert/x3_tables.cpp`). Every field is named from what the game's code does with it. A field whose meaning no code establishes is a column named `unknown_<offset>` that holds its bytes as they are, and a flag bit without a known meaning is written as its hexadecimal value. The values are written as [data tables](../base/table-forms.md#values) write them: flags by the names of their bits, values with names by their names, and a number that names a record of another table with that record's name beside it, `2 (Med Kit M)`, which an import does not read. Texts are in the form of the text tables.

[← Back to the index](README.md)

## The files

| Game file | Tables | Read by |
| --- | --- | --- |
| `bat\us\batdat.bin` | `units/*.csv`, `battle/*.csv`, `items/*.csv` | `battleDataSectionGet` and the getters of `src/ov02/battle_data_records.c` and `battle_text.c`, used by the battle, the menus, the shops and the field pickups |
| `mnu\shop\01.shp` to `25.shp` | `shops/shops.csv` | the shop screen (`src/main/shopScreen.c`, `ShopTable`) |

On the English release the tables hold 2,878 rows and 51,958 cells.

### The battle data file

`batdat.bin` starts with the number of its sections (28) and the size of the file, then the offset of each section. A section is records of one size. In a section with texts the records name them by signed halfword offsets from the start of the section, and the texts follow the records in the order the records name them, each ended by a zero byte, the section padded to four bytes. The game reads the file into a buffer of 0x20000 bytes (`BATTLE_DATA_BYTES`). An import writes the whole file again, which gives the game's file byte for byte when nothing changed. An edited text takes the room it needs, the sections after it move, and the header gives their new offsets. A section's records and texts stay within 32,767 bytes, and the file within the buffer.

| Table | Rows | Ids | What it holds |
| --- | --- | --- | --- |
| `units/characters.csv` | 17 | 1 to 17, the unit keys of the party (1 Shion to 10 Allen, 13 to 16 the E.S. units, the others empty) | A unit record each (`BattleStats`) |
| `units/enemies.csv` | 177 | 18 to 194, the unit keys of the enemies | The enemy's unit record, its reward record and its think flags (the sections at header words 0x58 and 0x6C, joined to the row of the same key for the keys 18 to 186 the battle reads) |
| `units/start_equipment.csv` | 17 | unit key, `[name]` the unit | The equipment a character starts with |
| `units/command_lists.csv` | 194 | unit key, `[name]` the unit | Seven commands of each unit |
| `units/growth.csv` | 17 | unit key, `[name]` the unit | Eleven growth values a character starts with and eleven it grows toward |
| `units/experience.csv` | 99 | the level | The experience each level needs |
| `units/learning.csv` | 99 | the level | What each character learns at the level |
| `battle/commands.csv` | 98 | 1 to 98 | The party's commands (attacks) |
| `battle/enemy_commands.csv` | 612 | 99 to 710 | The enemies' commands |
| `battle/ethers.csv` | 88 | 1 to 88 | The ethers |
| `battle/tech_attacks.csv` | 88 | 1 to 88 | The tech attacks |
| `battle/special_attacks.csv` | 54 | 1 to 54 | The special attacks |
| `battle/skills.csv` | 120 | 1 to 120 | The skills of characters, enemies, accessories and disks |
| `battle/bad_statuses.csv`, `good_statuses.csv` | 16, 32 | from 0, the bit of the status | The names, the help and the turns of the statuses |
| `battle/formations.csv` | 400 | 1 to 400 | The enemies of a battle |
| `battle/messages.csv` | 110 | 1 to 110 | The battle's messages (unit types, the steal message, the labels of the panels) |
| `items/items.csv` | 64 | 1 to 64 | The items that are used |
| `items/weapons.csv`, `armour.csv`, `accessories.csv` | 174, 80, 128 | from 1 | The equipment |
| `items/es_frames.csv`, `es_generators.csv`, `es_cpus.csv`, `es_disks.csv` | 32, 16, 16, 46 | from 1 | The parts of the E.S. units |
| `items/key_items.csv` | 59 | 1 to 59 | The key items |

#### Texts

A name has room for 100 bytes: the steal message is message 36, the item's name and message 37 composed in a buffer of 128 bytes (`battleUnitTrySteal`), so messages 36 and 37 together keep 27 bytes. Every other text has room for 253 bytes, since the menus measure a text behind a style code of two bytes in a buffer of 255 (`gFontEscapeBuffer`). The texts are ASCII with a few Greek letters, which the font draws as two-byte characters. Any other byte from 0x80 is a single character of the font's Windows-1252 block, written as a tag such as `{c9}`. The commands of `battle/commands.csv` and `enemy_commands.csv` have no help text: their help offset is 0 in every record and stays as it is.

#### Units: characters and enemies

| Column | Meaning |
| --- | --- |
| `name` | The unit's name (`batUnitNameGet`) |
| `max_hp`, `max_ep` | The HP and EP caps |
| `physical_attack`, `physical_defence`, `ether_attack`, `ether_defence` | The four battle stats |
| `break_limit` | The cap of the Break gauge |
| `dexterity`, `evasion` | The hit and evasion rates |
| `agility` | The turn order takes 100 minus it (`battle_turn_order.c`) |
| `luck` | Added to the roll of a critical hit |
| `level` | The entry of the experience table, 1 to 99 (`calc.c`) |
| `heat_resistance` | Subtracted from the chance of the status heat (`calcStatAtk`) |
| `placement_percent` | The unit's place in hundredths (`combatSessionPlaceAndStart`, `battle_unit_slots.c`, `robo_pos.c`) |
| `unit_type` | `bio`, `gnosis` or `machine`: the type the target panel names (`battleHudWidgets.c`) and that picks a tech's damage type (`calcTypeFlags`) |
| `unit_flags` | `human` (the panel shows "HUMAN"). The other bits are written as numbers: the battle code reads 0x0080, 0x0300, 0x0400 and 0x0800 without a clear meaning |
| `effect_key` | The key of the unit's effects (`battle_sef.c`) |
| `resist_physical` to `resist_beam` | The resistance to each element, indexed by the command's first element bit |
| `unknown_23` | The sixth resistance byte, which no code reads |
| `immune_statuses`, `resisted_statuses` | The bad statuses that do not take hold, and those whose chance is halved (`calcStatAtk`) |
| `skill_1` to `_3` | An enemy's skills, rows of `battle/skills.csv` (`unitPoolBonusGet`) |
| `ether_1` to `_5` | The ethers a character knows at the start (`expRecordsInit`) and an enemy uses (`etherIsLearned`) |
| `special_attack` | The special attack learned at the start, or an enemy's |
| `unknown_35` | Three bytes of unknown meaning |
| `exp`, `skill_points`, `money` | Enemies: what the party gets (`battle_drops.c`) |
| `drop_chance`, `drop_kind`, `drop_id` | Enemies: the first drop with its chance in percent. The kind is `item`, `weapon`, `armour`, `accessory`, `es_frame`, `es_generator`, `es_cpu`, `es_disk` or `key_item` (`battleRecordNameByKind`), the id a row of that table |
| `second_drop_chance`, `second_drop_kind`, `second_drop_id` | Enemies: the second drop |
| `steal_kind`, `steal_id` | Enemies: what a steal takes (`battleUnitTrySteal`) |
| `unknown_0a`, `unknown_11` | Bytes of the reward record of unknown meaning |
| `action_order` | Enemies: the order of its actions, 1 descending, 3 by the list state, else ascending (`unitThinkEnemy`) |
| `target_rule` | Enemies: the rule for its target |
| `boost` | Enemies: 1 to 3 roll a Boost of 10, 20 or 30 percent in the think code, 4 and 5 roll 20 and 50 (`battle_boost_roll.c`) |
| `unknown_think_f000` | The high four bits of the think flags |

#### Commands, ethers, tech and special attacks, items

Every one of these records starts with the same 0x20 bytes (`CombatCommand`, `include/ov02/calc_hit.h`).

| Column | Meaning |
| --- | --- |
| `name`, `description` | The name and the help (`battleNameOrHelpGet`) |
| `ready_flags` | `not_sellable` keeps an item out of the shop's sell list. The other bits are tested by the battle menu (`battle_menu.c`, `battle_slot_ready.c`) without a clear meaning |
| `command_flags` | `owner_voice`, `whole_party` (the command takes every unit of the side), `single_reaction`. The bits 0x02 and 0x20 are read as the target and the shot without a settled meaning |
| `record_kind` | `command`, `tech_attack`, `ether`, `item` or `special_attack`, the same in every record of a table |
| `handler_kind` | 0 and 1 take the attack paths of `calc_hit.c`, 2 an item or slot action |
| `action_kind` | The kind of action. For an item it is `restores`: `hp`, `ep`, `stats`, `experience`, `always_usable` |
| `move_flags` | `no_short_step`: the command neither sets up nor runs its short move |
| `element` | `physical`, `fire`, `lightning`, `ice`, `beam` |
| `power` | The power of the hit |
| `wait_weight` | Added to the user's wait (`battle_action_state.c`) |
| `extra_hits` | The damage is divided by it plus one (`calc_hit.c`) |
| `accuracy` | A hit roll above it misses |
| `break_power` | What a hit adds to the target's Break gauge |
| `cost` | The EP, the tech points or the Boost the command takes |
| `status_chance`, `status_row`, `statuses` | The chance, the row (`bad` or `good`) and the statuses the command gives, named by the row |
| `effect` | The effect it shows (`battle_sef.c`) |
| `sound` | The voice of the unit's sound slot |
| `motion_code`, `motion_slot` | The motion phase and the slot mode of the motion |
| `chain_entry` | The entry of the user's command list a chain goes on with |
| `placement` | The layout of the units while the command runs |
| `unknown_13` | A byte of unknown meaning |
| `damage_type_bio`, `_gnosis`, `_machine`, `damage_type_3_voice` | Tech and special attacks: the damage type against each unit type (`calcTypeFlags`). The fourth is also the voice `unitSoundPlayNamed` plays |
| `characters` | Tech and special attacks: the characters who learn it |
| `weapon_model` | Special attacks: the weapon model it shows (`battle_model_load.c`) |
| `unknown_26` | Tech attacks: two bytes of unknown meaning |
| `price`, `raises`, `pickup_model` | Items: the price, the stats a stat item raises (`ITEM_RAISES_*`), the model of the item lying on the field |

#### Equipment and E.S. parts

| Column | Meaning |
| --- | --- |
| `item_flags` | `not_sellable` |
| `accessory_type` | Accessories: the slot that takes it, 4, 2 or 1 (`equipSkill.c`, `shopScreen.c`) |
| `price` | The price (`itemPriceGet`) |
| `characters` | Who may equip it (`itemCharacterCanEquip`) |
| `pickup_model` | The model of the item lying on the field |
| `stat_1` to `_4`, `amount_1` to `_4` | Weapons and armour: four stats with what they add (`battleUnitApplyStatDeltas`) |
| `joint`, `tech_number` | Weapons: the joint the weapon hangs at, and the entry of the E.S.'s command list its tech is |
| `skill_1` to `_4` | Accessories and disks: their skills |
| `max_hp` | E.S. frames |
| `max_ep` | E.S. generators |
| `slot_capacity` | E.S. CPUs: the slots the disks may use |
| `slot_cost` | E.S. disks: the slots the disk uses |

#### Other tables

| Table | Columns |
| --- | --- |
| `battle/skills.csv` | `effect_kind`, the kind of effect the battle asks for (`poolItemMatch`), `effect_bits`, named as stats for the kind 1, and `value`, the amount |
| `battle/*_statuses.csv` | `turns`, the turns the status lasts (`calcStatSetBit`) |
| `units/start_equipment.csv` | `weapon_1` to `_3`, `armour`, `accessory_1` to `_3`, `es_frame`, `es_generator`, `es_cpu` |
| `units/command_lists.csv` | `command_1` to `_7`, commands 1 to 98 of `battle/commands.csv` or from 99 of `enemy_commands.csv` |
| `units/growth.csv` | `start_<stat>` and `target_<stat>` for the eleven stats (`exp_record.c`) |
| `units/learning.csv` | `<character>_kind` (`ether`, `tech_attack`, `special_attack`, `skill`) and `<character>_id` for each of the characters 1 to 10 (`groupEntryApply`) |
| `battle/formations.csv` | `enemy_1` to `_5` (enemy keys 18 to 186, 0 for none), `reinforcements`, `rank` (the rank it needs, 0 for any) |
| `items/key_items.csv` | `pickup_model` |

### The shops

Each `.shp` file holds eight lists of item numbers, one for each category (items, weapons, armour, accessories, E.S. frames, generators, CPUs and disks), and two bytes that offer the equipment and the E.S. parts in the shop's menu. A row of `shops/shops.csv` is a shop, a list cell its item numbers separated by spaces. An import packs the lists again in their order, which gives every file of the discs byte for byte. A list's start is a byte, so the lists before the last must end within the first 255 numbers. An item number names a row of its table. Shops 23 to 25 list E.S. disks 47 to 64, past the end of the disk table, and an import keeps those numbers when the game's own list has them.

## Glyph patches

A glyph patch draws new glyphs into `mnu\us\font0.bin` or `font1.bin` (`games/x3/convert/x3_glyph_patch.cpp`). It has the text form of the other games' patches, with the words of Episode III's font: `glyph byte <80..ff>` draws the glyph a single byte of a text shows (glyph byte + 128) in the fixed and the proportional picture with its width entry, `glyph proportional <0..17f>` a proportional glyph by number, `glyph cell <n>` any picture by glyph number. The cells 960 to 1023 stay empty, since they hold the marks of the font's twin. The patch gives the font file, since the program builds the font's sheets from the file the game loads.
