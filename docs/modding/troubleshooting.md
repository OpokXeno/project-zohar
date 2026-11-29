# Troubleshooting

Most problems with a mod show up in `zmod check` before you play, so run it after every change. This page explains its common messages, what to look at when a mod seems to do nothing, and answers frequent questions.

[← Back to Modding](README.md)

## Messages of zmod check

Each problem is a line that starts with `error:` and names the file, and for tables the line, the id and the column. Lines that start with `note:` only say what a file does. In the table below, `...` stands for the part of a message that changes from case to case.

| Message | What it means | What to do |
| --- | --- | --- |
| `the folder has no mod.toml` | The folder is not a mod yet | Run `zmod diff` with `--id` and `--name`, or `zmod new`, or write a `mod.toml` ([Sharing a mod](sharing.md#modtoml)) |
| `not in a kind folder of the layout of a mod ...` | The kind folders are the folders a mod may have at its top. This is a file outside them (`textures/`, `models/`, `sounds/`, `movies/`, `text/`, `tables/`, `files/`), or a file in the wrong one, such as a PNG below `models/` | Move it to its place or delete it. Backups and notes do not belong in a mod |
| `it is 150 x 64, not 128 x 64 times one whole factor on both sides` | A picture of the wrong size | Resize it to the original size times 2, 3, 4... on both sides ([Pictures](pictures.md#the-rules)) |
| `it has 3 channels, not the 4 of RGBA` | A PNG saved without transparency | Export it again with its alpha channel |
| `the twin of data\char\pc\kosmos.xtx has 17 pictures, 00.png to the last` | A picture number the file does not have: this file has 17 pictures, `00.png` to `16.png`. "The twin of" a file means its pictures | Check the name against the extracted folder |
| `the font of the game cannot draw the character ¿ (U+00BF)` | A letter the game's font lacks | Use another character, or add it with a glyph patch ([Text](text.md#letters-the-font-lacks)) |
| `the script data\scene\ST0210.evt shows no text ST0210:99999` | An id the game does not have. The script is the scene's file of dialogue | Copy the row from an extracted table, and never change the `id` column |
| `a { is not closed (write {{ for the character {)` | A broken tag | Restore the tag from the `original` column |
| `the table has no column colour`, `the table has no row 999` | A column or a row the game's table does not have | Check the header and the ids against an extracted table |
| `the value 0 is outside 1 to 99` | A number the field cannot hold or the game does not take | Use a value in the range given |
| `'abc' is no whole number`, `'flying' is no flag of the field (...)` | A value of the wrong kind | The message lists the names the field takes |
| `the samples of the bank take 115456 bytes of sound memory, more than the 64704 bytes ...` | Edited sounds that do not fit the bank | Shorten them or lower their rate ([Sounds](sounds.md#sound-memory)) |
| `movie.mkv: its first picture does not decode` | A movie in a format the game does not read | Encode it again as AV1 or VP9, with `-pix_fmt yuv420p` when you use FFmpeg ([Movies](movies.md#upscaling-a-movie)) |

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
2. **Did the game start again?** Changes apply the next time a game starts.
3. **Does another mod win?** A mod later in the list hides the same change of an earlier one. The conflicts on the Mods page show it.
4. **Does `zmod check` refuse something?** A refused picture, row or cell is left out, and the game uses its original.
5. **Did you edit a column that does nothing?** Columns in square brackets such as `[name]`, the `context` and `original` columns of text tables, and the `unused_` columns of data tables are not read.
6. **Is it the right picture?** The same picture can be in several files. Find the one the game really draws with `--dump-textures` ([Pictures](pictures.md#finding-a-picture)).
7. **Is it stored in your save?** A saved game keeps some values, which a mod then changes only in a new game ([Game data tables](tables.md#episode-i-a-price-a-shop-and-an-enemy)).
8. **Is the picture larger but looks the same?** Its extra detail shows only at a higher internal resolution, in the Display settings of the launcher's Settings page (`video.resolution`, [Pictures](pictures.md#larger-pictures)).

## The generated files

Some mods need files that the program builds when the game starts, kept in `data/x1/modcache/` or `data/x2/modcache/` of the user folder for the four sets of mods used last. They are built again whenever the mods, their order or their files change, or the game data is converted again, so you never need to delete them.

## The log

Each run writes its log to `data/logs/zohar.log` in the user folder. For mods it holds a line for each mod that was mounted, each conflict, and each picture, row or cell the game refused, with the reason:

```text
[info] session: mod my-first-mod 1 mounted from .../mods/x1/my-first-mod: a folder with 1 files
[warn] session: mods cheaper-kits and my-first-mod both change the column price of the row 1 of tables/battle/items.csv: the one of cheaper-kits is used
[info] mods: the generated layer .../data/x1/modcache/4bb077d5132b2d6405530f2330688b58.zpk was built in 0.02 s: ...
```

## Questions

### Does a mod change my converted game data?

No. The game's packs stay as the converter made them. The program applies a mod over them while the game runs, so removing it gives the game back as it was.

### Does a mod work with every release of the game?

Say which release you used when you share a mod: a mod is made against the data you converted, from the release on your disc. The launcher names it under the Play button, such as "Data of SLUS-20469 (Undub v1.0b).", and `zconv identify <disc>` tells it too. Episode I plays the North American and the Japanese release. Their files have the same names and the tables the same columns, so pictures, models and data tables usually carry over. Their text differs: a text row of a mod is applied by its id even when its `original` column does not match, so a text mod made with one release replaces the other release's line at the same place.

### Episode II has two discs. Do I need both?

Only for the files of that disc. The game plays as soon as one disc is converted, but to extract or check a file of a disc, such as a movie, that disc must be converted. `zmod` and the program read the disc packs `disc1.zpk` and `disc2.zpk` beside the main pack.

### zmod says a movie "cannot be read"

```text
note: data\movie\mpeg2\1004_1.pss: its forms cannot be written: the movie cannot be read
```

This `zmod` cannot find the movie decoding library, so it cannot read or check movies. Usually it is a build of your own made without the library: [Building](../guide/building.md#the-movie-decoding-library) describes how to add it. The release archive comes with the library (in `lib/` on Linux and macOS, beside the programs on Windows), so with a release this means `zmod` was moved away from those files: run it from the folder where the archive put it.

### Can I use a mod for one run only?

Yes: `zohar --game x1 --mod my-mod` ([Installing and using mods](installing-mods.md#trying-a-mod-for-one-run)).

## More detail

[Mods](../base/mods.md) describes the generated files and every step of their build. [Reporting a problem](../guide/reporting-problems.md) says what to send when the game itself misbehaves.
