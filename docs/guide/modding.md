# Modding

A mod changes a game's files without touching the packs the converter made: the player's own converted data stays as it is, and the mod lies above it. The way to make one is to take the files out of the packs, edit those same files, and keep in the mod only what was edited, at the same paths. `zmod` is the command line tool for each of these steps, for both games: it extracts the files with their editable forms, compares an edited copy with the packs and writes the changes into a mod, checks a mod, packs it into one file to share, and builds translations from a recipe.

How the program reads mods, the layout of a mod and its manifest are described in [Mods](../base/mods.md), the replacement of pictures in [Image replacement](../base/texture-replacement.md).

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
└── movies/                                     movies, as Matroska
    └── data/movie/mpeg2/1004_1.pss/movie.mkv
```

Without paths it writes everything of the game that has such a form ([how long that takes](data-packs-and-tools.md#zmod)). A path given to `extract` may hold `*` for any characters inside one folder name, `**` for any characters across folders and `?` for one character, and is compared without case: `data/chara/*`, `**.xtx`. A path chooses the file of that path and everything below a folder of that name.

| Folder | What it holds |
| --- | --- |
| `textures/<path>/NN.png` | Picture NN of the *twin* of a file, the picture the game draws. A twin is the form of a file that the converter decoded for the graphics card ([Data packs and tools](data-packs-and-tools.md#the-render-pack)). `<path>` is a file, a member of a container (`cf2030.a#8`), the set embedded in a model file (`kosmos.lex#set`) or a set of an Episode II texture file (`model/robo/pc_robo/pcr05.txy#0`). `index.txt` in the same folder says what each picture is: its size, its place in the console's texture memory and its palette |
| `models/<path>/model.gltf` | The model of a file as glTF with its buffer `model.bin`, for a 3D program ([Models](#models)) |
| `sounds/<path>/NN.wav`, `sound.wav` | Sample NN of a sound bank, or a stream, as WAV, with `index.txt` ([Sound](#sound)) |
| `movies/<path>/movie.mkv` | A movie with its sound, for a video editor ([Movies](#movies)) |
| `files/<path>` | With `--raw` only: the file as the game reads it, and `<path>#<n>` for member n of a *container*, a file the game reads as a list of members (the scene archives, battle stages and effect files of Episode I, the title, synopsis, intermission, credit and effect files of Episode II) |

`--raw` is for changes that no editable form gives, such as a hex edit of a file or of one member. `--with-mods` writes the files as the active mods make them, the mods' pictures included. `--verify` reads every picture already in the folder back as the program loads it, compares it with the picture of the game's data and writes again those that differ, then prints how many of each it found. At its end `extract` prints, for each kind folder, how many files it wrote, how many were there already, and what the folder holds.

A second run into the same folder keeps every file that is there with the same bytes, so a stopped extraction goes on where it stopped. The folder's file `.zmod-extract` remembers which containers were split and which pictures were written, and from which bytes.

### 2. Edit

Edit the files in the extracted folder with any program: a picture editor for the PNG files, a 3D program for the models, a sound editor for the WAV files, a video editor for the movies, a hex editor for the files of `files/`. Rules for pictures:

- A picture stays an 8-bit RGBA PNG. Alpha 255 is opaque; the game's own scale is converted on loading. A picture whose `index.txt` line says "alpha 0-255 as the console's, 128 opaque" holds alpha beyond opaque, which the game uses to brighten what it blends: its PNG keeps the game's values as they are, 128 opaque, and a value above 128 is stronger than opaque.
- A picture may be larger than the original by a whole factor, the same both ways (2x, 3x, 4x), up to 8192 pixels on a side. The game draws it in the original's place.
- Saving a picture again without changing a pixel is no change: the comparison of the next step looks at the pixels, not at the bytes of the file.

### Scripts

The scripts are listings in text: instructions by name, positions by labels, texts in quotes, and calls by the class and method or the engine call they reach. `extract --raw` writes them below `files/`, beside the forms folder key of their file (`files/data/scene/ST2510.evt.edit/ST2510.txt`, `files/cf/sc1010.sb.edit/script.txt`). Edit them in any text editor:

- change a text where an instruction loads it (Episode I: `ldc "..."`) or where the library holds it (Episode II: the line `N "..."` of `text.txt`);
- change numbers, add or remove instructions, add labels and jumps; in Episode I add methods and fields to a class, in Episode II add texts at the end of a library and show them by the key `0x200000` plus their number;
- leave the `.pool` section of an Episode I class as it is: it keeps the order of the stored constants, and an edit in the code finds or adds the constants it needs.

Nothing in a listing is an offset, so the program lays out the code again when it builds the mod's layer. `zmod check` assembles every listing of a mod and reports each fault with its line: an unknown instruction, a jump to a label that does not exist, a call of a method no class has, a stack that runs short in Episode I. The syntax of both listings is in [Script listings](../base/script-forms.md) and in each game's script machine ([Episode I](../x1/script-machine.md#listings-of-the-classes), [Episode II](../x2/script-machine.md#listings-of-images-and-libraries)).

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

reads the manifest and every file of the mod (a folder or a pack) and says what each is: a whole file of the game, a member of a container that has that member, a picture of a twin that has that picture, another form of a path, a twin path entry or a text table. It reports as errors a file outside the kind folders or at a place its kind does not have (a picture below `models/`), a file that is none of these, a member past a container's last, a picture the twin does not have, a picture the program would refuse (not 8-bit RGBA, not the original's size times a whole factor) and forms the game's hooks refuse. Then it prints the conflicts of the mod with the active mods: the files, members and pictures that both hold, by their places in a mod folder, and whose the game sees ([Mods](../base/mods.md#conflicts)). The exit status is 1 when it found errors.

### 5. Enable it

Put the mod folder (or its pack) into the game's mods folder, `mods/x1/` of the user folder ([Running the program](running.md#files-the-program-keeps)), and enable it on the launcher's Mods page ([Running the program](running.md#the-mods-page)), which also sets the order of the mods and shows their conflicts. For one run, `zohar --mod my-mod` mounts it without enabling it. The first start with a new set of mods builds their generated layer (the containers recomposed from the members the mods replace and the twins of the files they change) and keeps it for the next starts ([Mods](../base/mods.md#the-generated-layer)).

`zmod list --game x1` prints the mods the folder holds and the active order. `zmod info --game x1 <game path>` says what a path is: a file or a member, in which pack, the members of a container, the folders of the pictures of its twins and the places of its other forms in a mod folder, and which mods change it.

### 6. Pack it

```text
zmod pack --game x1 my-mod
```

writes the mod as one file, `better-ground.zpk` beside the folder (or the path given after the folder), its `mod.toml` included. The program mounts the pack exactly as it mounts the folder. A file outside the layout is named and left out of the pack.

## Translations: recipes

A translation changes text the game keeps inside its own files: the strings of script files and the glyphs of fonts. Those files must come from each user's data, so a translation is shared as a *recipe*, and `zmod recipe` builds the mod from it on the user's machine:

```text
zmod recipe --game x1 recipe.txt my-translation [--id <id>] [--name <name>] [--zpk <out.zpk>] [--clean]
```

A recipe is a text file of lines, `#` starting a comment:

| Line | What it does |
| --- | --- |
| `copy <folder>` | Copies every file below the folder (beside the recipe) into the mod as it is, so the folder has the layout of a mod: text tables in `text/`, pictures in `textures/`, whole files the author made in `files/` |
| `script <path> <scope> <number> <hash> "<text>"` | Writes the script file with one string replaced, at `files/<path>`. `zmod strings --game x1 <path> [scope]` lists the strings of a script file with their scope, number and hash; the hash makes a recipe written for other data fail instead of replacing the wrong string. The text takes the escapes of the text tables (`\n`, `\ooo`, `\xhh`). Several lines may change one file |
| `glyphs <patch.txt>` | Draws the glyphs of a glyph patch into the game's font and writes the font file, its twin and the twin's path entry, below `files/` (`files/data/font1.tex`, `files/<content key>`, `files/twin/data/font1.tex`) |

The mod gets a `mod.toml` with the id (`translation` unless `--id` is given) and the name (the recipe's file name unless `--name` is given). The folder must be empty unless `--clean` is given.

| Game | Script strings | Glyph patches |
| --- | --- | --- |
| Episode I | The string literals of the script volumes (`.evt`), by class and constant number ([Translations](../x1/translations.md)) | `data\font0.tex`, `data\font1.tex`, glyphs named `glyph escape <xx>` |
| Episode II | The texts of the message libraries (`.sbl`), by entry number in the scope `library` ([The script machine](../x2/script-machine.md#the-library-listing)) | `font0.us`, `font1.us`, glyphs named `glyph proportional <index>` ([Text](../x2/text.md#glyph-patches)) |

The sample translation in `tests/data/x1_translation_sample/` shows each line.

## Options

| Option | Meaning |
| --- | --- |
| `--game <id>` | `x1` or `x2` |
| `--data-dir <folder>` | The root of the user folders, as the program's `--data-dir`: the settings, the data and the mods are read below it |
| `--pack <main.zpk>` | The game's main pack, `<data folder>/<id>/main.zpk` by default. The disc packs and `render.zpk` are beside it |
| `--mods-folder <folder>` | The game's mods folder, `mods/<id>/` of the user folder by default |
| `--mod <path>` | A mod above the active ones, as the program's `--mod`. May be repeated |
| `--raw` | `extract`: also the files as the game reads them and the members of its containers, in `files/` |
| `--with-mods` | `extract`, `diff`, `strings`: the files as the active mods make them |
| `--verify` | `extract`: every picture already in the folder read back and compared with the game's |
| `--quiet` | No progress line and no list of the files copied |

## How it is checked

`tests/test_zmod_tool.cpp` runs every command on a small game the test makes, with hooks of its own: an extraction into the kind folders with nothing else, one with `--raw` and a second run that keeps the files, `--verify`, a path pattern, a diff of an edited member, an enlarged picture and a changed form, with a picture saved again with the same pixels and a stray file left out, a diff after an edit is undone, the checks of a sound mod and of mods with a missing picture, a member past the last, an unknown file, a file outside the kind folders, a picture of a wrong size and a refused form, the pack, the mod mounted with its generated layer, an extraction with the active mods, a conflict, and a recipe. `tests/test_zmod_data.cpp` does the same on the user's packs of both games: it extracts a container and a file with pictures, edits one member and one picture, makes the mod with `diff`, checks it, mounts it with its layer and reads the edited member inside the recomposed container and the edited picture by its path. It is skipped without the user's data ([Automated checks](checks.md)). The translation sample is built by `zmod recipe` and checked by `test_x1_translation`.
