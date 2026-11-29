# Game data tables

The numbers behind the games' rules are in data tables: what an item costs and does, what each shop sells, how strong an enemy is and what it gives when it falls, what a technique costs. Each table is a CSV file with one row per record and one column per value, which you edit in a spreadsheet. A mod needs only the cells it changes.

[← Back to Modding](README.md)

## Getting the tables

```text
zmod extract --game x1 my-tree data/yamamoto/batdat.bin data/endou/** data/karakama/*.dat data/umn/**
zmod extract --game x2 my-tree yamamoto/batdat.us matumoto/*.dat cf/*.ene cf/sc1610.sb
```

These write every table of the game into `tables/` (with some pictures and models of the same files beside them, which you can ignore). Some of the tables:

| Episode I | Episode II | What they hold |
| --- | --- | --- |
| `tables/battle/items.csv` | `tables/items/items.csv` | Items: price, effect, power |
| `tables/battle/units.csv`, `enemy-rewards.csv` | `tables/battle/enemies.csv`, `characters.csv` | Enemies and party members: HP, stats, rewards, drops |
| `tables/battle/techniques.csv` | `tables/battle/techniques.csv` | Techniques: cost, power, target |
| `tables/shops/goods.csv` | | What each shop sells |
| `tables/field/item-boxes.csv` | `tables/field/treasure_boxes.csv` | What the boxes of the field give |
| `tables/terminal/mails.csv`, `pages.csv` | | The terminal's mails and pages |
| | `tables/quests/k2-debt.csv` | The K-2 robot's debt quest |

[Data tables of Episode I](../x1/data-tables.md) and [Data tables of Episode II](../x2/tables.md) list every table and explain every column.

## Reading a table

```text
id,[name],price,flags,unused_06,target,use,power,clear_group,effects,value,sound,unused_12
1,Med Kit,20,usable_in_menu|0x2000|0x4000,0,not_agws|own_side|other_side,double_use|0x02,1,all,recover_hp,0,2150,0
2,Med Kit S,60,usable_in_menu|0x2000|0x4000,0,not_agws|own_side|other_side,double_use|0x02,3,all,recover_hp,0,2151,0
```

| Part | What it means |
| --- | --- |
| `id` | Which record the row is. Never change it |
| A column in square brackets, such as `[name]` | Information to help you find the row. Editing it does nothing |
| `16 (Escape Pack)` | A reference to another record: number 16, whose name is Escape Pack. Only the number counts: `16`, `16 (Escape Pack)` and `16 (anything)` are the same |
| `usable_in_menu\|0x2000` | Flags: the names of the switches that are on, joined by `\|`. A switch without a known name is written as a number starting with `0x`. An empty cell means none is on |
| `recover_hp`, `accessory` | A value with a name. Write the name |
| `unused_06` | A value the game never reads. Changing it has no effect |

## Changing values

Change the cells you want and leave the rest. `zmod diff` keeps only the rows that differ from the game's. You can also write a table by hand with just `id` and the columns you change.

### Episode I: a price, a shop and an enemy

This mod makes the Med Kit cost 777 and unsellable, puts the Med Kit S into the first shop in place of the Escape Pack, and gives the Goblin (enemy 34) a single HP:

```text
tables/battle/items.csv
id,[name],price,flags
1,Med Kit,777,usable_in_menu|cannot_sell

tables/shops/goods.csv
id,slot_03
1:items,2 (Med Kit S)

tables/battle/units.csv
id,max_hp
34,1
```

The first shop's list was `1:items,1 (Med Kit),5 (Ether Pack),16 (Escape Pack),36 (Bio Sphere),10 (Revive)`, so `slot_03` is the third item.

Rows 1 to 32 of `units.csv` are the party members' values at the start of a new game. A saved game keeps its own values, so a change there shows in a new game only.

### Episode II: a tougher guard and a renamed item

This mod renames the guard P.S.S. - P (enemy 83), gives it 999 HP, 1234 experience and a sure drop of item 1, and renames that item:

```text
tables/battle/enemies.csv
id,name,max_hp,exp,rare_drop_chance,rare_drop_kind,rare_drop_id
83,Modded Guard,999,1234,100,item,1

tables/items/items.csv
id,name,description
1,Mod Kit S,"Recover 25% of MAX HP, from a mod table."
```

In Episode II the names and descriptions of items, enemies, techniques and the like are columns of these tables, so they are changed here. In Episode I they are text, in `text/battle.csv` and `text/menus.csv` ([Text](text.md)).

### Episode II: the K-2 debt quest

In place 1610 the robot K-2 takes items and accessories off Captain Matthews' debt. `tables/quests/k2-debt.csv` says how much each one is worth:

```text
id,[name],debt_value
item:1,Med Kit S,100
item:2,Med Kit M,400
```

To make every Med Kit S sold take 123,456 off the debt:

```text
id,debt_value
item:1,123456
```

The starting debt of 10,000,000 is not in the table: the program sets it when a new game starts.

## Limits

- A table keeps the rows the game has. A mod changes records, it cannot add new ones.
- A value must fit its field and make sense to the game: `zmod check` refuses a level of 0, a number too large for its field, a reference to a record that does not exist, a flag the field does not have and a text too long for its room:

```text
error: tables/battle/units.csv line 2 (34, level): the value 0 is outside 1 to 99
error: tables/battle/units.csv line 2 (34, max_hp): the value 99999999 is outside 0 to 65535
error: tables/battle/units.csv line 2 (34, flags): 'flying' is no flag of the field (no_hit_result_2, no_hit_result_1, agws, no_near_attack, reversed_recovery, blocks_back_line)
```

- Texts in tables follow the rules of the text tables ([Text](text.md)).
- Some files have no table, such as the enemy groups of battles. A mod replaces such a file whole below `files/` ([Getting the game's files](getting-the-files.md#raw-files)).

## Tables of several mods

Mods are combined cell by cell. One mod may raise an enemy's HP and another its rewards, and both apply. When two mods change the same cell, the later one in the list wins and the launcher shows the conflict by table, row and column ([How mods combine](combining-mods.md)).

## More detail

[Data tables](../base/table-forms.md) describes the form of every value and how the cells are merged. [Data tables of Episode I](../x1/data-tables.md) and [Data tables of Episode II](../x2/tables.md) explain each column.
