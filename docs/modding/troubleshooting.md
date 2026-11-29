# Troubleshooting

Most problems with a mod show up in `zmod check` before you play, so run it after every change. This page explains its common messages, what to look at when a mod seems to do nothing, and answers frequent questions.

[← Back to Modding](README.md)

## Messages of zmod check

Each problem is a line that starts with `error:` and names the file, and for tables the line, the id and the column. Lines that start with `note:` only say what a file does.

| Message | What it means | What to do |
| --- | --- | --- |
| `the folder has no mod.toml` | The folder is not a mod yet | Run `zmod diff` with `--id` and `--name`, or `zmod new`, or write a `mod.toml` ([Sharing a mod](sharing.md#modtoml)) |
| `not in a kind folder of the layout of a mod ...` | A file outside `textures/`, `models/`, `sounds/`, `movies/`, `text/`, `tables/`, `files/`, or a file in the wrong one, such as a PNG below `models/` | Move it to its place or delete it. Backups and notes do not belong in a mod |
| `it is 150 x 64, not 128 x 64 times one whole factor on both sides` | A picture of the wrong size | Resize it to the original size times 2, 3, 4... on both sides ([Pictures](pictures.md#the-rules)) |
| `it has 3 channels, not the 4 of RGBA` | A PNG saved without transparency | Export it again with its alpha channel |
| `the twin of data\char\pc\kosmos.xtx has 17 pictures, 00.png to the last` | A picture number the file does not have | Check the name against the extracted folder |
| `the font of the game cannot draw the character ¿ (U+00BF)` | A letter the game's font lacks | Use another character, or add it with a glyph patch ([Text](text.md#letters-the-font-lacks)) |
| `the script data\scene\ST0210.evt shows no text ST0210:99999` | An id the game does not have | Copy the row from an extracted table, and never change the `id` column |
| `a { is not closed (write {{ for the character {)` | A broken tag | Restore the tag from the `original` column |
| `the table has no column colour`, `the table has no row 999` | A column or a row the game's table does not have | Check the header and the ids against an extracted table |
| `the value 0 is outside 1 to 99` | A number the field cannot hold or the game does not take | Use a value in the range given |
| `'abc' is no whole number`, `'flying' is no flag of the field (...)` | A value of the wrong kind | The message lists the names the field takes |
| `the samples of the bank take 115456 bytes of sound memory, more than the 64704 bytes ...` | Edited sounds that do not fit the bank | Shorten them or lower their rate ([Sounds](sounds.md#sound-memory)) |
| `movie.mkv: its first picture does not decode` | A movie in a format the game does not read | Encode it again as AV1 or VP9 with `-pix_fmt yuv420p` ([Movies](movies.md)) |

Lines that start with `conflict:` are no error: another enabled mod changes the same thing ([How mods combine](combining-mods.md)).

## Messages of the launcher

| Message | What to do |
| --- | --- |
| `... is not a mod: ...` | The folder or file has no valid `mod.toml`. The rest of the line says what is wrong with it |
| `... is a mod for ... It cannot be added to ...` | The mod is for the other game. Add it on that game's tab |
| `The mods folder already holds something named ... that is not the mod ...` | A folder or file of that name is in the way. Remove or rename it in the mods folder |
| `Cannot be used: ...` under a greyed mod | The installed mod's `mod.toml` has an error, given after the colon |
| `The files generated from the mods cannot be built, and the game starts without them.` | Look in the log for the reason ([The log](#the-log)) and run `zmod check` on each enabled mod |

## A mod that seems to do nothing

Go through these in order:

1. **Is it enabled?** It has to be in **Enabled mods** on the Mods page of the right game, not under **Other mods**.
2. **Did the game start again?** Changes apply when a game starts.
3. **Does another mod win?** A mod later in the list hides the same change of an earlier one. The conflicts on the Mods page show it.
4. **Does `zmod check` refuse something?** A refused picture, row or cell is left out, and the game keeps its own.
5. **Did you edit a column that does nothing?** Columns in square brackets such as `[name]`, the `context` and `original` columns of text tables, and the `unused_` columns of data tables are not read.
6. **Is it the right picture?** The same picture can be in several files. Find the one the game really draws with `--dump-textures` ([Pictures](pictures.md#finding-a-picture)).
7. **Is it stored in your save?** The party's values at the start (rows 1 to 32 of Episode I's `units.csv`) only change a new game. A saved game keeps its own.
8. **Is the picture larger but looks the same?** Its extra detail shows at a higher internal resolution (`video.resolution`).

## The generated files

Some changes need files that the program builds when the game starts: a container put back together from the members mods replace, a model or a sound turned back into the game's format, the game files that the text and table mods rewrite. They are kept in `data/x1/modcache/` or `data/x2/modcache/` of the user folder, one file for each set of mods, and the four used last are kept.

They are built again by themselves whenever the set of mods, their order, their versions or any of their files change, or when the game data is converted again. You never need to delete them. Deleting the folder is safe too: the next start builds what it needs.

## The log

Each run writes its log to `data/logs/zohar.log` in the user folder. For mods it holds a line for each mod that was mounted, each conflict, and each picture, row or cell the game refused, with the reason:

```text
[info] session: mod my-first-mod 1 mounted from .../mods/x1/my-first-mod: a folder with 4 files
[warn] session: mods cheaper-kits and my-first-mod both change the column price of the row 1 of tables/battle/items.csv: the one of cheaper-kits is used
[info] mods: the generated layer .../data/x1/modcache/4bb077d5132b2d6405530f2330688b58.zpk was built in 0.02 s: ...
```

## Questions

### Does a mod change my converted game data?

No. The game's packs stay as the converter made them. A mod only lies above them while the game runs, so removing it gives the game back as it was.

### Does a mod work with every release of the game?

A mod is made against the data you converted. Episode I plays the North American and the Japanese release. Their files have the same names and the tables the same columns, so pictures, models and data tables usually carry over. Their text differs: a text row of a mod is applied by its id even when its `original` column does not match, so a text mod made with one release replaces the other release's line at the same place. Say which release you used when you share a mod.

### Episode II has two discs. Do I need both?

`zmod` and the program read the disc packs that lie beside the main pack, `disc1.zpk` and `disc2.zpk`. To extract or check a file of a disc, such as a movie, that disc must be converted.

### zmod says a movie "cannot be read"

```text
note: data\movie\mpeg2\1004_1.pss: its forms cannot be written: the movie cannot be read
```

This `zmod` was built without the movie decoding library, so it cannot read or check movies. [Building](../guide/building.md) describes how to add it.

### Can I use a mod for one run only?

Yes: `zohar --game x1 --mod my-mod` ([Installing and using mods](installing-mods.md#trying-a-mod-for-one-run)).

## More detail

[Mods](../base/mods.md) describes the generated files and every step of their build. [Reporting a problem](../guide/reporting-problems.md) says what to send when the game itself misbehaves.
