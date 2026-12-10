# How mods combine

You can use many mods at once. They are applied in the order of the enabled list on the launcher's Mods screen, one after the other, and where two of them change the same thing, the one later in the list wins. Most mods change different things, and those all apply whatever their order.

[← Back to Modding](README.md)

## What counts as the same thing

Mods are combined in small pieces, so two mods can change one file without getting in each other's way. A container is a game file made of numbered parts, its members:

| Kind | Two mods combine when they change | They conflict when both change |
| --- | --- | --- |
| Pictures | Different pictures, even of the same file (and separate PBR companion maps `_n`, `_r`, `_m`, `_orm`, `_h` for the same picture) | The same picture or the same companion map |
| Text | Different rows of a table | The same row |
| Game data tables | Different cells, even of the same row | The same cell |
| Containers | Different members of the container | The same member |
| Models, sounds, movies, whole files | Different files | The same file |

So a mod with new ground textures and a mod with new character textures work together, and so do a mod that raises an enemy's HP and one that changes its rewards. A cell or a row of a mod that holds the game's value changes nothing and conflicts with nothing.

When one mod replaces a whole container file and another replaces one member of it, the member applies over the whole file if its mod is later in the list, and is hidden if its mod is earlier.

## Seeing the conflicts

The Mods screen shows the number of conflicts under the enabled mods and lists them beside it, with the winner of each:

```text
Column price, row 1 of table tables/battle/items.csv: cheaper-kits wins over my-first-mod.
```

`zmod check` shows the conflicts of a mod with the enabled ones, for example `zmod check --game x1 cheaper-kits`:

```text
conflict: tables/battle/items.csv row 1 column price: the same cell as the mod my-first-mod; this mod's is used
```

The game also writes each conflict to its log when it starts ([The log](troubleshooting.md#the-log)). A conflict is a notice, not an error: the game runs with the winning change.

## Choosing the winner

Move the mod you want to win later in the list with its arrow buttons.

If you want parts of both mods, make a small third mod and put it last in the list:

1. Make an empty mod with `zmod new` ([Mods written by hand](first-mod.md#mods-written-by-hand)).
2. Copy into it, at the same places, the files of the earlier mod that you want to keep. For a table, a row with `id` and the cells you want is enough.
3. Enable it at the end of the list.

## Building a mod on top of others

To change a picture or a table that another mod already changes, enable that mod and extract ([Getting the game's files](getting-the-files.md)) with `--with-mods`:

```text
zmod extract --game x1 my-tree data/char/pc/kosmos.xtx --with-mods
```

Your copy then starts from the files as the enabled mods make them, so you edit the other mod's picture rather than the game's. Put your mod after the other one in the list, so that your version wins.

## More detail

[Mods](../base/mods.md#conflicts) lists every kind of conflict and how the program decides.
