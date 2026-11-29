# Getting the game's files

Before you can change something, you need a copy of it in a form your programs open. `zmod extract` writes that copy: pictures as PNG, models as glTF, sounds as WAV, movies as MKV, text and game data as CSV tables. It reads your converted game data and never changes it.

[← Back to Modding](README.md)

## Extracting a few files

Give `extract` a folder to write into and the game paths of the files you want:

```text
zmod extract --game x1 my-tree data/char/pc/kosmos.xtx data/char/pc/kosmos.lex
```

This writes KOS-MOS's textures and her model into the folder `my-tree`:

```text
extracted 2 game files into my-tree in 1.0 s, 497956 bytes written:
  textures  17 files written, 0 already there; the folder holds 18 files, 336142 bytes
  models    2 files written, 0 already there; the folder holds 2 files, 497956 bytes
```

```text
my-tree/
├── textures/data/char/pc/kosmos.xtx/
│   ├── 00.png ... 16.png        her 17 pictures
│   └── index.txt                the size of each picture
└── models/data/char/pc/kosmos.lex/
    ├── model.gltf               her model, for a 3D program
    └── model.bin
```

Run it again into the same folder at any time. Files that are already there with the same content are kept, and so are the tables you edited, so a stopped extraction goes on where it stopped and nothing you changed is overwritten.

## Choosing files with patterns

A path may hold wildcards, and capital letters do not matter:

| Pattern | Chooses |
| --- | --- |
| `data/char/pc/*` | Every file in that folder. `*` stays inside one folder name |
| `**.xtx` | Every file whose name ends in `.xtx`, in any folder. `**` crosses folders |
| `data/scene/ST02?0.evt` | `?` is one character |
| `data/char` | A folder name chooses everything below it |

Some useful sets:

| To get | Episode I | Episode II |
| --- | --- | --- |
| All the text | `text/** data/scene/*.evt` | `text/** cf/en/*.sbl model/map/en/*.sbl movie/en/*.txt yosikawa/*.txd` |
| All the game data tables | `data/yamamoto/batdat.bin data/endou/** data/karakama/*.dat data/umn/**` | `yamamoto/batdat.us matumoto/*.dat cf/*.ene cf/sc1610.sb` |

Without any path, `extract` writes everything the game has. That takes a few minutes and about 11 GB for Episode I and 9 GB for Episode II, most of it movies and sound.

## The folders it writes

The folder has one folder per kind of file. Inside each lies the game path of the file the things come from.

| Folder | What it holds | Page |
| --- | --- | --- |
| `textures/<path>/NN.png` | Picture NN of a file, with `index.txt` | [Pictures](pictures.md) |
| `models/<path>/model.gltf` | The 3D model of a file, with `model.bin` | [Models](models.md) |
| `sounds/<path>/NN.wav`, `sound.wav` | Sample NN of a sound bank, or a whole sound stream, with `index.txt` | [Sounds](sounds.md) |
| `movies/<path>/movie.mkv` | A movie with its sound | [Movies](movies.md) |
| `text/scenes/<scene>.csv`, `text/<group>.csv` | The dialogue of each scene, and the names, menus and messages | [Text](text.md) |
| `tables/<table>.csv` | The game's data: items, shops, enemies, techniques... | [Game data tables](tables.md) |
| `files/<path>` | Only with `--raw`: the game's files as they are | [Raw files](#raw-files) |

The text and data tables are named by what they hold, not by the file they come from: `data/endou/shop/shopdata.bin` gives `tables/shops/goods.csv` and `tables/shops/agws.csv`.

A path can also name a part of a file. `textures/data/scene/cf2030.a#8/` holds the pictures of member 8 of the container `data/scene/cf2030.a`. [Pictures](pictures.md#folder-names) lists the forms such a name takes.

The hidden file `.zmod-extract` remembers what was written. Leave it there.

## Finding the file you want

- **Pictures.** Start the game with `--dump-textures DIR` and play through the part you want to change. Every picture the game draws is written below `DIR` at the place a mod needs it. [Pictures](pictures.md#finding-a-picture) explains it.
- **One path.** `zmod info` tells what a game path is and where its pictures and other forms go:

```text
zmod info --game x1 data/char/pc/kosmos.xtx
data\char\pc\kosmos.xtx: a file of 262224 bytes, at files/data/char/pc/kosmos.xtx with --raw
  in main.zpk
  pictures: 17 in textures/data/char/pc/kosmos.xtx/ (00.png to 16.png)
```

- **Text.** Search the CSV files of `text/` for a line you saw in the game.
- **Lists of files.** [Data tables of Episode I](../x1/data-tables.md) and [Data tables of Episode II](../x2/tables.md) say which file holds which data. [Files and resources of Episode I](../x1/files-and-resources.md) and [of Episode II](../x2/files-and-resources.md) describe the folders of each game.

## Raw files

`--raw` also writes the files exactly as the game reads them, below `files/`, and every member of a container as a file of its own:

```text
zmod extract --game x1 my-tree data/scene/cf2030.a --raw
```

writes `files/data/scene/cf2030.a` and `files/data/scene/cf2030.a#0` to `#51` beside the usual pictures, models and sounds. Use this only for changes no other form gives, such as a hex edit, or to replace a file the other folders do not cover, like a page picture of Episode I's terminal. A file in `files/` of a mod replaces the game's file whole.

## Other options

| Option | Effect |
| --- | --- |
| `--with-mods` | Extracts the files as your enabled mods make them, to build a mod on top of other mods |
| `--verify` | Reads every picture already in the folder back and rewrites the ones that differ from the game's |
| `--pack <main.zpk>` | Reads another copy of the converted data instead of the one in your user folder |
| `--quiet` | No progress line |

## More detail

[The zmod commands](zmod.md) lists every option. [Mods](../base/mods.md#the-layout-of-a-mod) gives the exact layout, and [Data packs and tools](../guide/data-packs-and-tools.md#zmod) describes the tool itself.
