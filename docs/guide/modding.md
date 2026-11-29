# Modding

A mod changes a game's files without touching the packs the converter made: the player's own converted data stays as it is, and the mod lies above it. The way to make one is to take the files out of the packs, edit those same files, and keep in the mod only what was edited, at the same paths. `zmod` is the command line tool for each of these steps, for both games: it extracts the files with their editable forms, compares an edited copy with the packs and writes the changes into a mod, checks a mod and packs it into one file to share. The game's text (dialogue, names, menus, captions) is extracted as tables that a spreadsheet opens, and a translation is a mod like any other.

How the program reads mods, the layout of a mod and its manifest are described in [Mods](../base/mods.md), the replacement of pictures in [Image replacement](../base/texture-replacement.md), the text tables in [Text tables](../base/text-forms.md).

[← Back to the index](../README.md)

## The steps

The examples use Episode I; for Episode II give `--game x2`. `zmod` is built beside the other tools, in `build/dev/tools/` of a build, and beside the program in a release.

### 1. Extract

```text
zmod extract --game x1 my-tree data/scene/cf2030.a data/font1.tex data/char/pc/shion.lex
```

writes what can be edited of the chosen files of the game's packs into the folder `my-tree`. It has one folder per kind of file, and inside each the game path of the file the things come from, with `/` between the parts (`data\scene\cf2030.a` becomes `data/scene/cf2030.a/`):

```text
my-tree/
├── textures/                                   pictures, as PNG
│   ├── data/font1.tex/00.png                   sheet 0 of the glyphs of a font
│   ├── data/scene/cf2030.a#8/01.png            picture 1 of member 8 of a scene archive
│   └── data/scene/cf2030.a#8/index.txt         what each picture of the folder is
├── models/                                     models, as glTF
│   └── data/char/pc/shion.lex/model.gltf       with its buffer model.bin
├── sounds/                                     sound, as WAV
│   └── data/scene/cf2030.a#0/00.wav            sample 0 of a bank, with index.txt
├── movies/                                     movies, as Matroska
│   └── data/movie/mpeg2/1004_1.pss/movie.mkv
├── text/                                       the game's text, as tables
│   ├── scenes/cf2030.csv                       the dialogue of a scene
│   └── battle.csv                              names and messages of the battle
└── tables/                                     the records of the game's data files, as tables
    ├── battle/items.csv                        the items' prices and flags
    └── shops/goods.csv                         what each shop sells
```

Without paths it writes everything of the game that has such a form ([how long that takes](data-packs-and-tools.md#zmod)). A path given to `extract` may hold `*` for any characters inside one folder name, `**` for any characters across folders and `?` for one character, and is compared without case: `data/chara/*`, `**.xtx`. A path chooses the file of that path and everything below a folder of that name.

| Folder | What it holds |
| --- | --- |
| `textures/<path>/NN.png` | Picture NN of the *twin* of a file, the picture the game draws. A twin is the form of a file that the converter decoded for the graphics card ([Data packs and tools](data-packs-and-tools.md#the-render-pack)). `<path>` is a file, a member of a container (`cf2030.a#8`), the set embedded in a model file (`kosmos.lex#set`) or a set of an Episode II texture file (`model/robo/pc_robo/pcr05.txy#0`). `index.txt` in the same folder says what each picture is: its size, its place in the console's texture memory and its palette |
| `models/<path>/model.gltf` | The model of a file as glTF with its buffer `model.bin`, for a 3D program ([Models](#models)) |
| `sounds/<path>/NN.wav`, `sound.wav` | Sample NN of a sound bank, or a stream, as WAV, with `index.txt` ([Sound](#sound)) |
| `movies/<path>/movie.mkv` | A movie with its sound, for a video editor ([Movies](#movies)) |
| `text/scenes/<scene>.csv`, `text/<group>.csv` | The text of the game as tables, one for each scene's dialogue and one for each group of names, menus and messages ([Text](#text)). They are written whatever paths are given, with the rows of the files the paths choose |
| `tables/<table>.csv` | The records of the game's data files as tables, one row per record and one column per field: items, weapons, enemies, techniques, shops, the terminal's mails and pages ([Tables](#tables)). They are written for the files the paths choose, all of them without paths; a table already in the folder is kept as it is, since it may hold edits |
| `files/<path>` | With `--raw` only: the file as the game reads it, and `<path>#<n>` for member n of a *container*, a file the game reads as a list of members (the scene archives, battle stages and effect files of Episode I, the title, synopsis, intermission, credit and effect files of Episode II) |

`--raw` is for changes that no editable form gives, such as a hex edit of a file or of one member. `--with-mods` writes the files as the active mods make them, the mods' pictures included. `--verify` reads every picture already in the folder back as the program loads it, compares it with the picture of the game's data and writes again those that differ, then prints how many of each it found. At its end `extract` prints, for each kind folder, how many files it wrote, how many were there already, and what the folder holds.

A second run into the same folder keeps every file that is there with the same bytes, so a stopped extraction goes on where it stopped. The folder's file `.zmod-extract` remembers which containers were split and which pictures were written, and from which bytes.

### 2. Edit

Edit the files in the extracted folder with any program: a picture editor for the PNG files, a 3D program for the models, a sound editor for the WAV files, a video editor for the movies, a hex editor for the files of `files/`. Rules for pictures:

- A picture stays an 8-bit RGBA PNG. Alpha 255 is opaque; the game's own scale is converted on loading. A picture whose `index.txt` line says "alpha 0-255 as the console's, 128 opaque" holds alpha beyond opaque, which the game uses to brighten what it blends: its PNG keeps the game's values as they are, 128 opaque, and a value above 128 is stronger than opaque.
- A picture may be larger than the original by a whole factor, the same both ways (2x, 3x, 4x), up to 8192 pixels on a side. The game draws it in the original's place.
- Saving a picture again without changing a pixel is no change: the comparison of the next step looks at the pixels, not at the bytes of the file.

### Text

The text of the game is in `text/`: one table for the dialogue of each scene (`text/scenes/ST0210.csv`, `text/scenes/sc1010.csv`) and one for each group of the game's other text (`text/menus.csv`, `text/battle.csv` and the others; each game's list is in [Episode I](../x1/translations.md) and [Episode II](../x2/text.md#text-tables)). A table is a CSV file that any spreadsheet or text editor opens, with four columns:

```text
id,context,original,text
ST0210:40,speaker's name,/[label(Allen)],/[label(Allen)]
ST0210:57,KOS-MOS,Target input complete.,Target input complete.
ST0210:47,KOS-MOS,Changing targets.,Changing targets.
```

Change only the last column, `text`. `id` names the text for the program, `context` says who speaks it or where it comes from, `original` is the game's own text. A row whose `text` is its `original` changes nothing. To translate the line of KOS-MOS:

```text
ST0210:57,KOS-MOS,Target input complete.,Objetivo introducido.
```

Rules for text:

- Write the text in any language the game's font can draw. A letter the font lacks is refused with the table and the line (`the font of the game cannot draw the character ...`); a glyph patch adds it ([Glyphs](#glyphs)).
- Keep the tags: `{0c 80 80 80}` and the other brace tags are control codes of the game's font (a colour, a style), `{{` and `}}` are the braces themselves. Keep the markup of the game too: `/[label(Name)]` and `/[waitkey(64)]` in Episode I's dialogue, `[Name]` at the start of a text and `$zoom13;` in Episode II's, `%d` and `%s` where a number or a name is put in. [Text tables](../base/text-forms.md#tags) lists every tag.
- A line break in a cell is a line break of the text. The message windows wrap long lines by themselves.
- Some texts of the menus have a fixed room in the game; a longer text is refused with its size.
- Save the file as CSV, UTF-8. A spreadsheet that adds a byte order mark or ends lines with LF only is fine.

`zmod diff` puts into the mod only the rows whose text changed, so a mod stays small and two mods that change different rows of one table work together. When two enabled mods change the same row, the one later in the list wins and the Mods page shows the conflict by its id. A second `zmod extract` into the same folder keeps the rows edited there.

### Tables

The numbers and names the game keeps in its data files are in `tables/`: one CSV file per kind of record, a row per record and a column per field. Each game's tables, their files and what every column means are in [Data tables of Episode I](../x1/data-tables.md) and [Data tables of Episode II](../x2/tables.md). An extracted table looks like this:

```text
id,[name],price,flags,unused_06,target,use,power,clear_group,effects,value,sound,unused_12
1,Med Kit,20,usable_in_menu|0x2000|0x4000,0,not_agws|own_side|other_side,double_use|0x02,1,all,recover_hp,0,2150,0
2,Med Kit S,60,usable_in_menu|0x2000|0x4000,0,not_agws|own_side|other_side,double_use|0x02,3,all,recover_hp,0,2151,0
```

`[name]` and the other columns in square brackets are there to tell the rows apart: the program never reads them. A number that refers to another record shows that record's name beside it, as in a shop's list:

```text
id,slot_01,slot_02,slot_03,slot_04,slot_05
1:items,1 (Med Kit),5 (Ether Pack),16 (Escape Pack),36 (Bio Sphere),10 (Revive)
```

Change the cells you want and leave the rest. To make the Med Kit cost 777 and unsellable, sell the Med Kit S in the first shop and make an enemy weaker, the mod needs only these files, written by `zmod diff` or by hand with the columns they change:

```text
tables/battle/items.csv                      tables/shops/goods.csv     tables/battle/units.csv
id,[name],price,flags                        id,slot_03                 id,max_hp
1,Med Kit,777,usable_in_menu|cannot_sell     1:items,2                  34,90
```

Rules for tables:

- `id` names the record; keep it. A row or a column the game does not have is refused with the table, the line and the column.
- A column in square brackets is information: editing it does nothing. Names are changed in the text tables (`text/battle.csv` for the names of items, weapons, techniques and enemies), and the tables show the new names at the next extraction.
- A reference may be written with or without the name beside it: `2`, `2 (Med Kit S)` and `2 (anything)` are the same value.
- A number stays in its range: the game refuses a value its field cannot hold or its code does not take (a level of 0 or 100, a technique past the last one), with the range it takes.
- Flags are the names of the bits that are set, joined by `|` (`takes_ammo`, `character_1|character_3`); a bit whose meaning is not known is written `0x` and its value. A value with names is written by its name (`accessory`, `fixed_ap`).
- Texts follow the rules of the text tables ([Text](#text)) and keep within the room the record gives them; a longer text is refused with the number of bytes.
- Columns named `unused_` and an offset are bytes that no code of the game reads: changing them has no effect.

`zmod diff` puts into the mod only the rows with a cell that differs from the game's. The program merges the tables of the enabled mods cell by cell: one mod may change an enemy's HP and another its rewards, and both apply. When two mods change the same cell, the one later in the list wins and the Mods page shows the conflict by its table, row and column ([Data tables](../base/table-forms.md)).

In Episode II, to make the guard P.S.S. - P tougher, richer and named otherwise, and to rename the item it drops, a mod holds:

```text
tables/battle/enemies.csv
id,name,max_hp,exp,rare_drop_chance,rare_drop_kind,rare_drop_id
83,Modded Guard,999,1234,100,item,1

tables/items/items.csv
id,name,description
1,Mod Kit S,"Recover 25% of MAX HP, from a mod table."
```

The battle then names the guard Modded Guard with 999 HP, and its result screen gives the experience and lists Mod Kit S among the items acquired. A reference may be written with the name the table shows beside it or without: `item,1` and `item,1 (Med Kit S)` are the same cell. The K-2 robot's debt quest is a table too: `tables/quests/k2-debt.csv` with `item:1,123456` makes each Med Kit S sold take 123,456 off the debt.

### Glyphs

A translation that needs letters the font lacks draws them with a glyph patch, a text file below `text/glyphs/` of the mod with the pictures it names beside it. The program draws the glyphs into the user's own font when it builds the mod's layer, so a translation shares no file of the game. The form of a patch and the glyphs each game's fonts leave free are in [Translations of Episode I](../x1/translations.md#fonts-and-glyphs) and [Text of Episode II](../x2/text.md#glyph-patches).

### Sound

Sound is edited as WAV files ([Sound as WAV files](../base/sound-forms.md)): `sounds/<bank>/NN.wav` is sample NN of a sound bank and `sounds/<stream>/sound.wav` a stream, with `index.txt` beside them saying what each sample is and what plays it. Rules for sound:

- Any rate works for the samples of banks and Episode II's streams: the game plays the sound at the speed it has in the editor. Episode I's voice streams play at 48000 Hz, and a file at another rate is resampled to it.
- A sample of a bank is mono; a stream keeps its channels (Episode II's streams take one or two).
- The loop is the WAV file's `smpl` chunk. A file saved without one keeps the original's loop. A loop of a bank's sample ends at the end of the sample and must be a multiple of 28 samples long.
- A bank may not need more sound memory than the game gives it; `zmod check` names the file and the sizes when one does.
- Saving a file again without changing its samples is no change: the game gets its original bytes.

### Models

Every model is extracted as `model.gltf` with its buffer `model.bin` in its file's folder of `models/` (`models/data/char/pc/shion.lex/`; `model@<offset>.gltf` for a model that lies further inside its file, such as a model chunk of an effect file). Open it in a 3D program that reads glTF 2.0, such as Blender, edit it, and export it again as glTF 2.0 into the same folder under the same name, as `model.gltf` with its `.bin` or as one `model.glb` (then delete the old `model.gltf` and `model.bin`). The textures it shows are the extracted pictures of the model's texture set in `textures/`, so editing a picture in a picture editor changes what the 3D program shows.

- Vertices, triangles, texture coordinates, normals and vertex colours can change, and triangles can be added or deleted. Keep each object's name, which starts with its block's number (`003 jimen_up`): the game finds the blocks by their numbers. A deleted object leaves its block empty.
- A skinned vertex may be weighted to the joints its block already uses; the import names them when it refuses a weight.
- Joints cannot be added, renamed or reordered, and their poses are not taken: the game's animations drive them.
- A triangle may use another material of the model, and the colour values of a material (`color`, `specular`, `specular_exponent`, `alpha_scale` in its custom properties) can change; new materials cannot be added. The pictures change through their PNG files.
- Animations are not part of the file.
- A vertex colour of 0.5 (128) is the console's full intensity.

`zmod check` imports each model of a mod and reports what it refuses. [Models as glTF](../base/model-forms.md) has the whole list.

### Movies

Every movie is extracted as `movie.mkv` in its file's folder of `movies/` (`movies/data/movie/mpeg2/1004_1.pss/movie.mkv` for an Episode I cutscene, `movies/movie/s020100.sfd/movie.mkv` for an Episode II story movie): a Matroska file that video editors and players open. The game's pictures are in it as the game holds them (the MPEG-2 or MPEG-1 video copied, the picture streams of monitors, logos and scenes as FFV1, a lossless codec), and the sound as FLAC. Edit it, or make a new movie, and save it under the same name, `movie.mkv`, in the same folder of the mod. The game plays that file in the movie's place, with its own sound; nothing is converted back.

- Any size and any rate of pictures work: a 1920 x 1080 or 4K movie at 60 pictures a second plays at its own pace and is drawn at the size of the picture the program shows. A full-screen movie is shown as large as it fits by its shape, with black around it, so a 16:9 movie fills a wide picture and lies between black bands in a 4:3 one.
- Video: AV1, VP9, FFV1, MPEG-1 or MPEG-2. Sound: Opus, Vorbis, FLAC or PCM, any rate, mono or stereo (more channels are mixed to two). AAC and H.264 are not read: save as AV1 or VP9 with Opus, the usual choice for WebM.
- The movie ends when its pictures end (and, in Episode II, its sound); its sound starts with its first picture.
- The captions of the game's movies keep their times, which count from the movie's start.
- A movie file placed at the movie's own path in `files/`, in place of `movie.mkv`, also plays; when one mod holds both, `movie.mkv` plays.

`zmod check` opens each `movie.mkv` of a mod and reports one whose pictures or sound the program cannot decode. Movies and how they play are described in [Movies](../base/video.md#replacement-movies).

### 3. Make the mod

```text
zmod diff --game x1 my-tree my-mod --id better-ground --name "Better ground" --author "Me"
```

compares every file of `my-tree` with the game's and copies the ones that differ into `my-mod`, at the same places: single pictures, single forms, whole files and single members of containers. Files that are the game's are left out, `index.txt` is never copied, and a file outside the kind folders or that is no game file, member or form (a backup an editor left, say) is named and left out. A mod made from the tree above, with one picture, the model and one member changed, is:

```text
my-mod/
├── mod.toml
├── textures/data/scene/cf2030.a#8/01.png
├── models/data/char/pc/shion.lex/model.gltf
├── models/data/char/pc/shion.lex/model.bin
└── files/data/scene/cf2030.a#3
```

 When the mod folder has no `mod.toml`, `diff` writes one from `--id`, `--name`, `--version`, `--author` and `--description` (the id is the folder's name when none is given). Run it again after more edits: it copies the new changes, and removes from the mod a file that was edited back to the game's. With `--with-mods` it compares with the files as the active mods make them, so that the new mod holds only what differs from them.

`zmod new <id> [folder]` makes an empty mod folder with its `mod.toml`, in the game's mods folder unless a folder is given, for a mod written by hand.

### 4. Check

```text
zmod check --game x1 my-mod
```

reads the manifest and every file of the mod (a folder or a pack) and says what each is: a whole file of the game, a member of a container that has that member, a picture of a twin that has that picture, another form of a path, a twin path entry, a text table (with how many of its rows change a text), a data table (with how many of its cells change a value) or a glyph patch. It reports as errors a file outside the kind folders or at a place its kind does not have (a picture below `models/`), a file that is none of these, a member past a container's last, a picture the twin does not have, a picture the program would refuse (not 8-bit RGBA, not the original's size times a whole factor) forms the game's hooks refuse, a text table that is no CSV of the four columns, each row the game refuses with its table, line and id (an id the game does not have, a character the font cannot draw, a text too long for its room), each cell of a data table the game refuses with its table, line, id and column (a value out of its field's range, a row or a column the game does not have) and a glyph patch the game refuses. Then it prints the conflicts of the mod with the active mods: the files, members, pictures, rows of text tables and cells of data tables that both change, by their places in a mod folder, and whose the game sees ([Mods](../base/mods.md#conflicts)). The exit status is 1 when it found errors.

### 5. Enable it

Press **Add mod folder...** (for the mod folder) or **Add mod pack (.zpk)...** (for its pack) on the launcher's Mods page ([Running the program](running.md#the-mods-page)) and choose it. The launcher checks the `mod.toml`, copies the mod into the game's mods folder and enables it at the end of the list, so the original can be deleted. A mod made for the other game, or a folder or pack without a sound `mod.toml`, is refused with the reason, and a mod whose id is installed asks whether to replace it, showing both versions. The Mods page also sets the order of the mods, removes one from the folder and shows the conflicts. The same result comes from putting the mod folder (or its pack) by hand into the game's mods folder, `mods/x1/` of the user folder ([Running the program](running.md#files-the-program-keeps)), pressing Rescan and enabling it. For one run, `zohar --mod my-mod` mounts it without enabling it. The first start with a new set of mods builds their generated layer (the containers recomposed from the members the mods replace and the twins of the files they change) and keeps it for the next starts ([Mods](../base/mods.md#the-generated-layer)).

`zmod list --game x1` prints the mods the folder holds and the active order. `zmod info --game x1 <game path>` says what a path is: a file or a member, in which pack, the members of a container, the folders of the pictures of its twins and the places of its other forms in a mod folder, and which mods change it.

### 6. Pack it

```text
zmod pack --game x1 my-mod
```

writes the mod as one file, `better-ground.zpk` beside the folder (or the path given after the folder), its `mod.toml` included. The program mounts the pack exactly as it mounts the folder. A file outside the layout is named and left out of the pack.

## Translations

A translation is a mod of text tables and, when it needs letters the font lacks, glyph patches. It holds no file of the game: the program writes the texts into the user's own scripts, libraries and fonts when it builds the mod's layer. To make one, extract the text (`zmod extract --game x1 my-tree text/** data/scene/**` or the whole game), translate the `text` column of the tables, add the glyph patches, and run `zmod diff` and `zmod check`. The sample translation in `tests/data/x1_translation_sample/` is such a mod, with a README that explains the fonts and the encoding of Episode I.

## Options

| Option | Meaning |
| --- | --- |
| `--game <id>` | `x1` or `x2` |
| `--data-dir <folder>` | The root of the user folders, as the program's `--data-dir`: the settings, the data and the mods are read below it |
| `--pack <main.zpk>` | The game's main pack, `<data folder>/<id>/main.zpk` by default. The disc packs and `render.zpk` are beside it |
| `--mods-folder <folder>` | The game's mods folder, `mods/<id>/` of the user folder by default |
| `--mod <path>` | A mod above the active ones, as the program's `--mod`. May be repeated |
| `--raw` | `extract`: also the files as the game reads them and the members of its containers, in `files/` |
| `--with-mods` | `extract`, `diff`: the files as the active mods make them |
| `--project-pack <file>` | The program's data pack of the game, `<id>.project.zpk` (its text tables): by default the one beside `zmod`, or beside the program of the build `zmod` belongs to |
| `--verify` | `extract`: every picture already in the folder read back and compared with the game's |
| `--quiet` | No progress line and no list of the files copied |

## How it is checked

`tests/test_zmod_tool.cpp` runs every command on a small game the test makes, with hooks of its own: an extraction into the kind folders with nothing else, one with `--raw` and a second run that keeps the files, `--verify`, a path pattern, a diff of an edited member, an enlarged picture and a changed form, with a picture saved again with the same pixels and a stray file left out, a diff after an edit is undone, the checks of a sound mod and of mods with a missing picture, a member past the last, an unknown file, a file outside the kind folders, a picture of a wrong size and a refused form, the pack, the mod mounted with its generated layer, an extraction with the active mods, a conflict, the text table of the extraction, an edit kept by a second extraction, the diff of one row, the checks of refused rows and of a table without the header, the rows of two mods merged in one layer with their conflict, a glyph patch, the data table of the extraction kept by a second extraction, the diff of one changed row, the checks of refused cells and of a table without `id`, and the cells of two mods merged in one layer with their conflict. `tests/test_x1_table_forms.cpp` exports and imports every data table of Episode I on the user's pack ([Data tables of Episode I](../x1/data-tables.md#how-it-is-checked)). `tests/test_zmod_data.cpp` does the same on the user's packs of both games: it extracts a container and a file with pictures, edits one member and one picture, makes the mod with `diff`, checks it, mounts it with its layer and reads the edited member inside the recomposed container and the edited picture by its path. It is skipped without the user's data ([Automated checks](checks.md)). `tests/test_text_forms.cpp` exports and imports every text of the user's packs of both games ([Text tables](../base/text-forms.md#how-it-is-checked)). The translation sample is packed by `zmod pack` and checked by `test_x1_translation`.
