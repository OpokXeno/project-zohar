# Data tables

Episode II's rules and content lie in a few binary files: the battle data file with the characters, the enemies, the items and every technique, and the files of the map objects and of the field enemies. A mod changes them through data tables ([data tables](../base/table-forms.md)), which `zmod extract --game x2` writes into `tables/` (`games/x2/convert/x2_tables.cpp`). Every field is named from what the game's code does with it; bytes the code does not read are columns named `unknown_<offset>`, written as bytes, so that every byte of a record has a column. The values are written as [data tables](../base/table-forms.md#values) write them; texts are in the form of the text tables, by the font of the data (the English release's or JIS X 0208 for the Japanese release).

[← Back to the index](README.md)

## The files

| Game file | Tables | Read by |
| --- | --- | --- |
| `yamamoto\batdat.us` | `battle/*.csv`, `items/*.csv` | `dataBatDatLoad` (`src/ov01/data_file_load.c`), the getters of `src/ov01/data_record_get.c`, used by the battle, the menus, the result screen and the map objects |
| `matumoto\treasurebox.dat` | `field/treasure_boxes.csv` | `mapObjectResourcesLoad` (`src/main/game_camera.c`), `uwamonoEventTable` (`src/main/runtime.c`) |
| `matumoto\enemyorder.dat` | `field/map_object_keys.csv` | the same, `uwamonoKeyRowTable` |
| `cf\enemy001.ene`, `enemy010.ene`, `enemy_001.ene`, `npc_001.ene` | `field/enemy_behaviour/<file>.csv` | `x2_xglCdLoadEneFile` (`src/main/res_get_path.c`), `enepcParamSets` (`src/main/runtime_enepc.c`) |

On the English release the tables hold 3,021 rows and 45,666 cells.

### The battle data file

`batdat.us` starts with the number of its tables (19) and the size of the file, then the offset of each table. A table is its records, then the texts they point at (the first halfwords of a record are the offsets of its name and its description from the start of its table), each ended by a zero byte, the table padded to four bytes. The game reads the file into a buffer of 0x21D40 bytes. An import writes the whole file again, each table's texts after its records in the order of the records, which gives the game's file byte for byte when nothing changed; an edited text takes the room it needs, the tables after it move, and the header gives their new offsets. A text offset is a signed halfword, so a table's records and texts stay within 32,767 bytes, and the file within the buffer.

| Table | Rows | Ids | What it holds |
| --- | --- | --- | --- |
| `battle/characters.csv` | 15 | 1 to 15, the unit keys of the party: 1 chaos to 7 Jr., 11 to 13 the E.S. units Dinah, Zebulun and Asher, the others empty | A unit record each: the start of the battle block a party slot is loaded from (`battleEntryLoad`) |
| `battle/enemies.csv` | 125 | 16 to 140, the unit keys of the enemies | The enemy's unit record and its reward record (the table at header word 13, joined to the row of the same key) |
| `battle/techniques.csv` | 779 | 1 to 779 | Every action: attacks, ethers, items, double techs, special attacks (`tecRecordGet`) |
| `battle/think_rows.csv` | 140 | unit key | Ten halfwords a unit's think reads by its argument (`tableKeyRowGet`, `thinkDispatch`) |
| `battle/effect_lists.csv` | 15 | 1 to 15 | Three effect ids each (`effectIdListGet`) |
| `battle/character_children.csv` | 15 | party slot | The three child models of a party slot and the joints they hang at (`slotPairRowGet`, `dataPlUnitInit`) |
| `battle/ethers.csv` | 109 | 1 to 109 | The ethers: name, description, technique (`etherRecordGet`) |
| `battle/skills.csv` | 104 | 1 to 104 | The skills and the effects of equipment (`skillRecordGet`, `calcSkillInitSub`) |
| `items/accessories.csv` | 40 | 1 to 40 | The accessories: name, description, the skill they give (`accessoryRecordGet`) |
| `items/items.csv` | 40 | 1 to 40 | The items that are used: name, description, technique (`usableItemRecordGet`) |
| `items/secret_keys.csv` | 31 | 1 to 31 | The secret keys: name and description (data box category 4) |
| `items/key_items.csv` | 107 | 1 to 107 | The key items, decoders and other things of the data box category 3 |
| `battle/double_techs.csv` | 16 | 1 to 16 | The double techs (`pairLinkGet`) |
| `battle/special_attacks.csv` | 21 | 1 to 21 | The special attacks of the characters (`attackLevelRecordGet`) |
| `battle/es_special_attacks.csv` | 10 | 1 to 10 | The special attacks of the E.S. units (`attackTargetRecordGet`) |
| `battle/experience.csv` | 99 | the level, from 0 | The experience each level needs (`dataExpTblGet`) |
| `battle/growth.csv` | 15 | party slot | Eight growth values a slot starts with and eight it grows toward (`growthRecordGet`, `unitGrowthStep`) |
| `battle/messages.csv` | 54 | 1 to 54 | The battle's messages: the words before an acquired or stolen item, the names of the statuses (`tableStringGet`) |

#### Units: characters and enemies

| Column | Meaning |
| --- | --- |
| `name` | The unit's name, which the battle shows (the target's panel, the analysis); 100 bytes at most, since the battle composes messages with it in a buffer of 128 |
| `max_hp`, `max_ep` | The HP and EP caps; a battle starts a unit at its caps |
| `physical_attack`, `physical_defence`, `ether_attack`, `ether_defence` | The four battle stats (`calcAtkPhy`, `calcDefPhy`, `calcAtkMag`, `calcDefMag`) |
| `hit_rate`, `evasion` | The bases of the hit and evasion rates |
| `speed` | Subtracted from the wait weight of the unit's actions (`calcWct`) |
| `level` | The entry of the experience table, 0 to 98: growth divides by 100 minus it |
| `pose`, `move_kind`, `height_zone`, `slide_percent`, `sequence` | How the unit moves and is drawn: the pose state, the kind of move, its normal height zone, the slide when hit, the low half of its effect key |
| `counter_boost_chance` | The chance in percent of a counter's Boost, 0 to 100 |
| `inflict_base` | The base of the chance to inflict a status |
| `unit_flags` | The flag word the command handlers test |
| `break_zone_1` to `_4` | The zone sequence of a Break; a zone of 0 ends it |
| `reaction_<attribute>`, `reaction_chance_<attribute>` | For each attribute (beam, aura, thunder, fire, ice, pierce, slash, strike): how the unit reacts to a hit of it (a negative value ends the damage there, see `calcDmg`) and the chance in percent that it does |
| `skill_1` to `_4` | Skills the unit has from the start, 0 for none |
| `resist_l_01` to `_16`, `resist_h_01` to `_16` | The resistance to each status of the L and the H rows (`calcStatResist`) |
| `protect_mask_1`, `_2` | The status masks a protection sets (`calcStatProtectSet`) |
| `exp`, `skill_points`, `class_points` | Enemies: what the party gets for the enemy |
| `rare_drop_chance`, `rare_drop_kind`, `rare_drop_id` | Enemies: the first pair a steal or a drop takes, with its chance in percent; the kind is `none`, `item`, `accessory`, `key_item` or `secret_key`, and the id a row of that table |
| `drop_chance`, `drop_kind`, `drop_id` | Enemies: the second pair |

#### Techniques

| Column | Meaning |
| --- | --- |
| `target` | Flags: `allies`, `enemies` (both for either side), `self`, `all`, `flagged` (the units a script flagged), `script_event` (the technique reports itself to the script and the unit does not move to its target) |
| `range_code`, `range_scale` | The kind of area and its percent scale (`MMathActorsInRangeByKind`) |
| `evade_threshold`, `guard_threshold` | The two rolls of a hit: below the first goes on to the second, below the second misses |
| `type` | `physical`, `ether` or `item` |
| `kind` | The kind of hit (`calcHit`, `calcHitItem`) |
| `hit_flags` | The bits the hit tests |
| `ep_cost` | The EP the technique takes, before the unit's skills scale it |
| `wait_weight` | How long the unit waits after it |
| `attributes` | The elements and kinds of the hit (beam, aura, thunder, fire, ice, pierce, slash, strike) and `down`, `air`, the states the hit puts the target in |
| `power` | The power of the hit |
| `mode_guard_1` to `_3` | Bit 0 blocks the hit in that battle mode |
| `strike_zone_1` to `_4` | The zones the technique strikes, matched with a unit's Break zones |
| `inflict_rate`, `status_row`, `status_bits` | The chance, the row and the statuses the technique inflicts or cures |
| `effect_record` | The effect it shows |
| `class` | `single`, `pair` (the partner acts too), `slot_mark`, `combined_ether`, `show_child`, `target_model`, `current_drain` |
| `phase`, `motion` | The phase the unit takes and the motion it plays |

#### Ethers, skills, items and attacks

| Table | Columns |
| --- | --- |
| `ethers.csv` | `name`, `description`, `ether_flags`, `technique` (a row of `techniques.csv`), `first_code`, `second_code` (the two ethers a combined ether is made of) |
| `skills.csv` | `name`, `description`, `slot_flags` (`slot`: the skill acts from the slot table), `skill_flags` (`stat_bonus`, `protection`, `resistance`), `amount` and `stats`, which share a halfword: with `stat_bonus` the amount in the low seven bits is added to the stats named (`physical_attack`, `physical_defence`, `hit_rate`, `evasion`, `ether_attack`, `ether_defence`, `speed`, `max_hp_ep_percent`) |
| `accessories.csv` | `name`, `description`, `skill` (the row of `skills.csv` the accessory gives, 0 for none), `map_model_1`, `_2` (the model a treasure box shows for it, by the box's form) |
| `items.csv` | `name`, `description`, `item_flags` (`battle`: the battle's item menu offers it), `technique`, `map_model_1`, `_2`, `amount` |
| `key_items.csv`, `secret_keys.csv` | `name`, `description`; key items also `map_model_1`, `_2` |
| `double_techs.csv` | `name`, `description`, `technique`, `required_stock` (the stock it takes, 0 to 3), `first_character`, `second_character` (the two party slots) |
| `special_attacks.csv` | `name`, `description`, `technique`, `required_level`, `characters` (the slots that have it, as bits) |
| `es_special_attacks.csv` | `name`, `description`, `technique`, `model`, `model_joint` (the weapon model and the joint it hangs at), `required_stock` |

A `technique` must name a row of `techniques.csv` (0 where the game has none), a skill a row of `skills.csv`, the id of a drop a row of the table its kind names.

### Treasure boxes

`field/treasure_boxes.csv` has 513 rows, id from 0, the row a treasure box of the map objects names. `kind` is `item`, `accessory`, `secret_key` or `key_item` (`none` for a row no box hands out anything from), `item_id` a row of that table, `count` how many, 0 to 99.

### Map object keys

`field/map_object_keys.csv` has 513 rows: `key` (the key `uwamonoCreateRecord` looks for), `gate_clear` and `gate_set` (the bytes read while bit 11 of the control word is clear or set), `value` and eight bytes the code does not read.

### Field enemies' behaviour

Each `.ene` file holds 65 presets of 48 bytes, id from 0, the preset a place's script hands to `setParams`: `height`, `extent`, `wander_step`, `leash_range`, `move_speed`, `pursuit_speed`, `fan_angle` (in degrees), `fan_length` and `notice_range` (the cone in which the enemy notices the party), `wander_time`, `pick_count_a`, `wait_time` and `pick_count_b`.

## What the tables leave out

- The prices of the K-2 shop: the place's script passes them to the sale window one by one (`x2_msgSetItemCost`), so they are constants of the script `cf\sc1610.sb`, not data; a mod changes them by replacing the script.
- The enemy groups of encounters and their positions: the battle's script picks a group and places its units (`monsTblSet`, `posDataSet`, [battle](battle.md#the-think-machine)), so they are in the scripts `model\map\E2_*.bin` too.
- `matumoto\kowaremono.dat` (the breakable map objects: a model name and four floats per row) and `matumoto\spline.dat` (curves of moving map objects): the project does not describe their fields from the code that reads them, so they have no tables; a mod replaces them whole below `files/`.
- `carddata.bin` is the icon of the memory card save, and the `.id` files of the battle maps their collision, neither rules nor content.

The names of the menus, the help lines, the party's labels, the tutorial and the place names of the save screen are text, in `yosikawa\MainMenu.txd`, `Tutorial.txd` and `Location.txd`; they are rows of the text tables `text/menus/<file>.csv` ([text](text.md#text-tables)).

## How it is checked

`test_x2_table_forms` exports every table of the user's packs (24 tables, 3,021 rows, 45,666 cells from 7 files), imports every cell back unedited without a change, changes one cell of each of the seven files and back over the changed file, which gives the game's file byte for byte, reads back edited names and numbers with every other cell as before, and checks that a table, a row and a column the game does not have, values out of range, ids that name no record and a character the font cannot draw are refused. A step run with a mod that renames the item Med Kit S and the enemy P.S.S. - P, raises the enemy's HP, experience and drop and the E.S. units' HP shows the changes in the battle and on its result screen (`out/x2/shots/tables/`).
