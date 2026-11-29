# Data tables

> A step-by-step guide to editing the game data, in plain words and without the internals, is [Modding: game data tables](../modding/tables.md).

Episode II's rules and content lie in a few binary files: the battle data file with the characters, the enemies, the items and every technique, the files of the map objects and of the field enemies, and the debt quest of the K-2 robot in the script of place 1610. A mod changes them through data tables ([data tables](../base/table-forms.md)), which `zmod extract --game x2` writes into `tables/` (`games/x2/convert/x2_tables.cpp`). Every field is named from what the game's code does with it. Bytes that no code of the game reads are columns named `unused_<offset>` (a flag bit no code tests is named `unused_<bit>`), so that every byte of a record has a column. The values are written as [data tables](../base/table-forms.md#values) write them: flags by the names of their bits, values with names by their names, and a number that names a record of another table with that record's name beside it, `3 (Med Kit L)`, which an import does not read. Texts are in the form of the text tables, by the font of the data (the English release's, or JIS X 0208 for the Japanese release).

[← Back to the index](README.md)

## The files

| Game file | Tables | Read by |
| --- | --- | --- |
| `yamamoto\batdat.us` | `battle/*.csv`, `items/*.csv` | `dataBatDatLoad` (`src/ov01/data_file_load.c`), the getters of `src/ov01/data_record_get.c`, used by the battle, the menus, the result screen and the map objects |
| `matumoto\treasurebox.dat` | `field/treasure_boxes.csv` | `mapObjectResourcesLoad` (`src/main/game_camera.c`), `uwamonoEventTable` (`src/main/runtime.c`, `uwamono_record.c`) |
| `matumoto\enemyorder.dat` | `field/enemy_order.csv` | the same, `uwamonoKeyRowTable` (`runtime.c`), its encounter groups by `set_motion.c` |
| `cf\enemy001.ene`, `enemy010.ene`, `enemy_001.ene`, `npc_001.ene` | `field/enemy_behaviour/<file>.csv` | `x2_xglCdLoadEneFile` (`src/main/res_get_path.c`), `enepcParamSets` (`src/main/runtime_enepc.c`) |
| `cf\sc1610.sb` | `quests/k2-debt.csv` | `x2_menuDeptQuest` (`src/main/talk_natives.c`), `x2_msgSaleUpdate` (`src/main/msg_window_bind.c`) |

On the English release the tables hold 3,101 rows and 50,714 cells.

### The battle data file

`batdat.us` starts with the number of its tables (19) and the size of the file, then the offset of each table. A table is its records, then the texts they point at (the first halfwords of a record are the offsets of its name and its description from the start of its table), each ended by a zero byte, the table padded to four bytes. The game reads the file into a buffer of 0x21D40 bytes. An import writes the whole file again, each table's texts after its records in the order of the records, which gives the game's file byte for byte when nothing changed; an edited text takes the room it needs, the tables after it move, and the header gives their new offsets. A text offset is a signed halfword, so a table's records and texts stay within 32,767 bytes, and the file within the buffer.

| Table | Rows | Ids | What it holds |
| --- | --- | --- | --- |
| `battle/characters.csv` | 15 | 1 to 15, the unit keys of the party: 1 chaos to 7 Jr., 11 to 13 the E.S. units Dinah, Zebulun and Asher, the others empty | A unit record each: the start of the battle block a party slot is loaded from (`battleEntryLoad`) |
| `battle/enemies.csv` | 125 | 16 to 140, the unit keys of the enemies | The enemy's unit record and its reward record (the table at header word 13, joined to the row of the same key) |
| `battle/techniques.csv` | 779 | 1 to 779 | Every action: attacks, ethers, items, double techs, E.S. attacks (`tecRecordGet`). `[name]`: the name of the first ether, item, double tech or E.S. attack that uses the technique, which has no name of its own |
| `battle/think_rows.csv` | 140 | unit key, `[name]` the unit | Ten commands a unit's battle menu and think read by position (`tableKeyEntryGet`): a technique above 0, a code of the command handlers at 0 and below |
| `battle/effect_lists.csv` | 15 | 1 to 15 | Three effect ids each (`effectIdListGet`) |
| `battle/character_children.csv` | 15 | party slot, `[name]` the character | The three child models of a party slot and the joints they hang at (`slotPairRowGet`, `dataPlUnitInit`) |
| `battle/ethers.csv` | 109 | 1 to 109 | The ethers |
| `battle/skills.csv` | 104 | 1 to 104 | The skills and the effects of equipment (`skillRecordGet`, `calcSkill`, `calcSkillInitSub`) |
| `items/accessories.csv` | 40 | 1 to 40 | The accessories (`accessoryRecordGet`) |
| `items/items.csv` | 40 | 1 to 40 | The items that are used (`usableItemRecordGet`) |
| `items/secret_keys.csv` | 31 | 1 to 31 | The secret keys: name and description (data box category 4) |
| `items/key_items.csv` | 107 | 1 to 107 | The key items, decoders and other things of the data box category 3 |
| `battle/double_techs.csv` | 16 | 1 to 16 | The double techs (`pairLinkGet`) |
| `battle/es_attacks.csv` | 21 | 1 to 21: 1 to 7 E.S. Dinah's, 8 to 14 Zebulun's, 15 to 21 Asher's | The attacks of the E.S. units by pilot (`attackLevelRecordGet`) |
| `battle/es_special_attacks.csv` | 10 | 1 to 10 | The attacks of the E.S. units that hang a weapon model (`attackTargetRecordGet`) |
| `battle/experience.csv` | 99 | the level, from 0 | The experience each level needs (`dataExpTblGet`) |
| `battle/growth.csv` | 15 | party slot, `[name]` the character | Eight growth values a slot starts with and eight it grows toward (`growthRecordGet`, `unitGrowthStep`) |
| `battle/messages.csv` | 54 | 1 to 54 | The battle's messages: the words before an acquired or stolen item, the names of the statuses (`tableStringGet`, `statBitValues`) |

#### Statuses

A unit has four rows of sixteen status bits (`StatBlock.activeMask`, `calcStatGet` rows 1 to 4). Every column that holds statuses names them by row, as the battle's status line names them through `statBitValues` and the messages: row 1 the L statuses (`l_stop`, `l_poison`, `l_blind`, `l_heavy`, `l_weak`, `l_slow`, `l_ether_pd`, `l_ether_dd`, `l_poison_ep`, `l_resistance_down`, `l_junk`, `l_charge_down`), row 2 the H statuses (the same with `h_`, and `h_bind`, `h_lost`, `h_boost_lock`, `curse`), row 3 the supports (`beam_sword` to `ice_sword`, `vaccine`, `speed_25`, `speed_50`, `charge_time`, `curse_reflect`, `safety_level`, `best_ally`, `ep_auto_recover`, `auto_reflect`), row 4 the veils and stances (`beam_veil` to `ice_veil`, `burst_veil`, `ether_shield`, `ether_spear`, `defender`, `attacker`, `d_field`). The English data's message for bit 0 of row 1 reads "L Slow" like bit 5; the column calls it `l_stop` after its place beside `h_stop`.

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
| `unused_19` | A byte no code reads |
| `mode` | The low two bits of the unit's flags: the mode that picks `mode_guard_N` of a technique that hits the unit |
| `unit_flags` | `break_from_behind_only` (a Break only from a back attack), `guards_every_hit`, `cannot_evade`, `stays_when_defeated` (a defeated enemy does not fade out), `analysis_weak_physical` and `analysis_weak_ether` (the line the analysis shows), `counter_gauge` (the panel shows the counter gauge and the status roll uses it), `no_move_effect`, `untargetable`; bits 0x0100, 0x1000 and 0x8000 are read by no code |
| `break_zone_1` to `_4` | The zone sequence of a Break; a zone of 0 ends it |
| `reaction_<attribute>`, `reaction_chance_<attribute>` | For each attribute (beam, aura, thunder, fire, ice, pierce, slash, strike): how the unit reacts to a hit of it (a negative value ends the damage there, `calcDmg`) and the chance in percent that it does |
| `skill_1` to `_4` | Skills the unit has from the start, rows of `skills.csv`, 0 for none |
| `resist_<status>` | The resistance to each status of rows 1 and 2 (`calcStatResist`); a bit no status uses is `resist_l_bitN` or `resist_h_bitN` |
| `always_supports`, `always_veils` | The statuses of rows 3 and 4 the unit always has (`StatBlock.altMask`, which `calcStatGet` adds to the row) |
| `exp`, `skill_points`, `class_points` | Enemies: what the party gets for the enemy |
| `rare_drop_chance`, `rare_drop_kind`, `rare_drop_id` | Enemies: the first pair a steal or a drop takes, with its chance in percent; the kind is `none`, `item`, `accessory`, `key_item` or `secret_key`, and the id a row of that table, its name beside it |
| `drop_chance`, `drop_kind`, `drop_id` | Enemies: the second pair |
| `unused_0e` | Enemies: two bytes of the reward record no code reads |

#### Techniques

| Column | Meaning |
| --- | --- |
| `target` | `allies`, `enemies` (both for either side), `self`, `all`, `flagged` (the units a script flagged), `script_event` (the technique reports itself to the script and the unit does not move to its target) |
| `range_code`, `range_scale` | The kind of area and its percent scale (`MMathActorsInRangeByKind`) |
| `evade_threshold`, `guard_threshold` | The two rolls of a hit: below the first goes on to the second, below the second misses |
| `type` | `physical`, `ether` or `item` |
| `kind` | The kind of hit `calcHit` maps to a hit mode (1 rolls the hit and deals damage, 6 and 7 roll it too, 5 cures statuses of the row); for a technique of the type `item` the effects of `calcUseItem` by name: `hp`, `ep`, `cure_status`, `hp_again`, `skill_points`, `class_points`, `boost` |
| `hit_flags` | `special_flow` (the attack runs through `flowSpecProc`), `no_status_roll`, `cannot_be_evaded`, `no_hit_roll`, `second_hit_mode`, `holds_phase` (the unit's flag 0x2000), `reaches_stand_off`, `damage_from_target_hp` (power / 20 of the target's max HP) |
| `ep_cost` | The EP the technique takes, before the unit's skills scale it |
| `wait_weight` | How long the unit waits after it |
| `attributes` | The elements and kinds of the hit (beam, aura, thunder, fire, ice, pierce, slash, strike) and `down`, `air` |
| `power` | The power of the hit |
| `mode_guard_0` to `_2` | Against a unit of that mode: `blocked`, `half_damage`, `critical_up` (50 more on the critical chance) |
| `strike_zone_1` to `_4` | The zones the technique strikes, matched with a unit's Break zones |
| `inflict_rate`, `status_row`, `statuses` | The chance, the row (1 to 4) and the statuses of that row the technique inflicts or cures, by name |
| `effect_record` | The effect it shows |
| `class` | `single`, `pair` (the partner acts too), `slot_mark`, `combined_ether`, `show_child`, `target_model`, `current_drain`; 6 to 9 are taken as `single` by the hit code |
| `phase`, `motion` | The phase the unit takes and the motion it plays |

#### Ethers, skills, items and attacks

| Table | Columns |
| --- | --- |
| `ethers.csv` | `name`, `description`, `unused_04`, `ether_flags` (`shared_with_es`: the E.S. its pilot rides has it too; `unused_8000`), `technique`, `first_ether`, `second_ether` (the two ethers a combined ether of ids 60 to 89 is made of, `calcPairedRecords`) |
| `skills.csv` | `name`, `description`, `unused_04`, `slot_flags` (`slot`: the skill acts from the slot table; `shared_with_es`), `group` (`turn_start`, `rewards` and `battle`: the groups `calcSkill` asks for; `resistance`, `protection`, `stat_bonus`: what `calcSkillInitSub` applies), `status_row` and `resist_step` (the low byte of the flags: the row of a resistance or a protection, 15 for both rows 1 and 2, and the resistance in steps of 5), `amount` (the low seven bits of the code) and `effect` (the bits above them, named by the group: the stats of a stat bonus, `scale` and `max_hp_ep_percent` among them; `hp_recovery`, `ep_recovery`, `stock_chance`, `es_energy` at a turn's start; `drop_rate`, `exp`, `skill_points` for the rewards; `critical_rate`, `status_turns`, `guard_reduction`, `stock_on_break`, `status_inflict`, `hp_effect` in battle). The code of a resistance or a protection is a status mask of the row: `effect` shows all sixteen bits by status, and `amount` the low seven of the same bits |
| `accessories.csv` | `name`, `description`, `unused_04`, `skill` (the skill the accessory gives, 0 for none), `map_model_1`, `_2` (the model a treasure box shows for it, by the box's form), `unused_0e` |
| `items.csv` | `name`, `description`, `item_flags` (`battle`: the battle's item menu offers it; bits 0x1000, 0x2000 and 0x8000 are read by no code), `unused_06`, `technique`, `map_model_1`, `_2`, `amount` (what the item's effects use: the points it gives, the row 2 of its cure, its boost), `unused_0e` |
| `key_items.csv`, `secret_keys.csv` | `name`, `description`; key items also `map_model_1`, `_2`, `unused_06` |
| `double_techs.csv` | `name`, `description`, `unused_04`, `technique`, `required_stock` (the stock it takes, 0 to 3), `first_character`, `second_character` (the two party slots, their names beside them) |
| `es_attacks.csv` | `name`, `description`, `unused_04`, `technique`, `required_es_energy` (the E.S. energy it needs and takes), `pilots` (the sub pilots that give the attack: `chaos`, `kos_mos`, `shion`, `jin`, `ziggy`, `momo`, `jr`, by `calcTables.entryMasks`), `unused_0e` |
| `es_special_attacks.csv` | `name`, `description`, `unused_04`, `technique`, `model`, `model_joint` (the weapon model and the joint it hangs at), `required_stock` |
| `growth.csv` | `start_<stat>` and `target_<stat>` for `physical_attack`, `physical_defence`, `ether_attack`, `ether_defence`, `hit_rate`, `evasion`, `max_hp` and `max_ep`: each step of a level adds a share of the gap to the stat |

A `technique` must name a row of `techniques.csv` (0 where the game has none), a skill a row of `skills.csv`, an ether a row of `ethers.csv`, a character a party slot, the id of a drop a row of the table its kind names.

### Treasure boxes

`field/treasure_boxes.csv` has 513 rows, id from 0, the row a treasure box of the map objects names. `kind` is `item`, `accessory`, `secret_key` or `key_item` (`none` for a row no box hands out anything from), `item_id` a row of that table with its name beside it, `count` how many, 0 to 99. `unused_00` holds 0 or 1 in the data and is read by no code.

### The enemy order

`field/enemy_order.csv` has 513 rows, the field's enemies of the map objects: `key` (the key a place's script passes to `uwamonoCreateRecord`), `returns_when_beaten` and `returns_when_beaten_bit11` (whether the enemy appears again once the row's flag says it was beaten, read while bit 11 of the control word is clear or set), `record_key` (the record the enemy makes) and `encounter_1` to `_8`: the enemy groups the encounter picks one of at random (`setNumbers`, `set_motion.c`), the groups a battle started with `battle=SET` names.

### Field enemies' behaviour

Each `.ene` file holds 65 presets of 48 bytes, id from 0, the preset a place's script hands to `setParams`: `height`, `extent`, `wander_step`, `leash_range`, `move_speed`, `pursuit_speed`, `fan_angle` (in degrees), `fan_length` and `notice_range` (the cone in which the enemy notices the party), `unused_24`, `wander_time`, `pick_count_a`, `wait_time` and `pick_count_b`. The four files are those the discs hold; the table hook names them, since a hook gets no list of the game's files.

### The K-2 debt quest

In place 1610 the robot K-2 takes items and accessories off Captain Matthews' debt. The place's script opens the sale window with `talk.menuDeptQuest(names, values, balance, mode)` twice, mode 0 for the items and mode 1 for the accessories. The names and the values are globals of the image that hold the index of a list of 40 words in the image's globals (`x2_menuDeptQuest` reads them with `vmEntryGet`); word i of a list is item or accessory i + 1, and the value is what selling one takes off the debt (`x2_msgSaleUpdate`). `quests/k2-debt.csv` has a row for each of the 80 words, ids `item:1` to `item:40` and `accessory:1` to `accessory:40`, with `[name]` (the name of the item or the accessory in `batdat.us`) and `debt_value` (0 to 2,147,483,647). The names the window shows are texts of the place's library, rows of the text table `text/scenes/sc1610.csv`.

The import finds the two calls in the image's code and the lists through their globals, refuses an image where it does not find each call once with the arguments in the game's form, a list that is no list of 40 words, and rewrites only the value words of the image; an unedited table gives the image byte for byte.

The debt the window starts from, 10,000,000, is no data: the program sets it when a new game starts (`x2_msgBalanceReset`, `src/main/msg_balance.c`). The script passes a global holding the same number to `menuDeptQuest`, which the program does not read. A table could only change it through a value the program reads from the generated layer at New Game, a second kind of import beside the data files, so the starting debt is no table.

## What the tables leave out

- The enemy groups of a battle and their positions: the battle's script picks a group and places its units (`monsTblSet`, `posDataSet`, [battle](battle.md#the-think-machine)), so they are in the scripts `model\map\E2_*.bin`. Which groups a field enemy leads to is in `field/enemy_order.csv`.
- `matumoto\kowaremono.dat` (the breakable map objects: a model name and four floats per row) and `matumoto\spline.dat` (curves of moving map objects): the project does not describe their fields from the code that reads them, so they have no tables; a mod replaces them whole below `files/`.
- `carddata.bin` is the icon of the memory card save, and the `.id` files of the battle maps their collision, neither rules nor content.

The names of the menus, the help lines, the party's labels, the tutorial and the place names of the save screen are text, in `yosikawa\MainMenu.txd`, `Tutorial.txd` and `Location.txd`; they are rows of the text tables `text/menus/<file>.csv` ([text](text.md#text-tables)).

## How it is checked

`test_x2_table_forms` exports every table of the user's packs (25 tables, 3,101 rows, 50,714 cells from 8 files), imports every cell back unedited without a change, changes one cell of each of the eight files and back over the changed file, which gives the game's file byte for byte, reads back edited names and numbers with every other cell as before (the names beside references and the information columns following the records they name), and checks that a table, a row and a column the game does not have, values out of range, ids that name no record and a character the font cannot draw are refused, and that a reference written with any name beside its number and a cell of an information column are taken as the table says. A step run with a mod that renames the item Med Kit S and the enemy P.S.S. - P, raises the enemy's HP, experience and drop and the E.S. units' HP shows the changes in the battle and on its result screen, and a step run of the K-2 sale with the values of Med Kit S and Med Kit M changed shows them and takes the new value off the debt (`out/x2/shots/tables/`).
