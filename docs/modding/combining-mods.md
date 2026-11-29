# How mods combine

You can use many mods at once. They are applied in the order of the enabled list on the Mods page, one over the other, and where two of them change the same thing, the one later in the list wins. Most mods never meet: mods that change different things all apply, whatever their order.

[← Back to Modding](README.md)

## What counts as the same thing

Mods are combined in small pieces, so two mods can change one file without getting in each other's way:

| Kind | Two mods combine when they change | They conflict when both change |
| --- | --- | --- |
| Pictures | Different pictures, even of the same file | The same picture |
| Text | Different rows of a table | The same row |
| Game data tables | Different cells, even of the same row | The same cell |
| Containers | Different members of the container | The same member |
| Models, sounds, movies, whole files | Different files | The same file |

So a mod with new ground textures and a mod with new character textures work together, and so do a mod that raises an enemy's HP and one that changes its rewards. A cell or a row that a mod sets to the game's own value changes nothing and conflicts with nothing.

One more case: when one mod replaces a whole container file and another replaces one member of it, the member applies over the whole file if its mod is later in the list, and is hidden if its mod is earlier.

## Seeing the conflicts

The Mods page lists the conflicts of the enabled mods under the list, with the winner of each:

```text
Column price of the row 1 of the data table tables/battle/items.csv: cheaper-kits wins over my-first-mod.
```

`zmod check` shows the conflicts of a mod with the enabled ones:

```text
conflict: tables/battle/items.csv row 1 column price: the same cell as the mod my-first-mod; this mod's is used
```

and the game writes each conflict to its log when it starts. A conflict is a notice, not an error: the game runs with the winning change.

## Choosing the winner

Move the mod you want to win later in the list with its arrow buttons. If you want parts of both mods, the simplest way is a small third mod, last in the list, that holds the pieces you want from the earlier one.

## Building a mod on top of others

To change a picture or a table that another mod already changes, enable that mod and extract with `--with-mods`:

```text
zmod extract --game x1 my-tree data/char/pc/kosmos.xtx --with-mods
```

Your copy then starts from the files as the enabled mods make them, so you edit the other mod's picture rather than the game's. Put your mod after the other one in the list, so that your version wins.

## More detail

[Mods](../base/mods.md#conflicts) lists every kind of conflict and how the program decides.
