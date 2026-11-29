# The zmod commands

`zmod` is the modding tool of both games. This page lists its commands and options in one place. The other pages show them in use.

[← Back to Modding](README.md)

Every command is written as `zmod <command> --game <x1 or x2> ...`. `zmod` alone prints the same list.

## Commands

| Command | What it does | Page |
| --- | --- | --- |
| `extract <folder> [path...]` | Writes what can be edited of the game's files into the folder, one folder per kind: `textures/`, `models/`, `sounds/`, `movies/`, `text/`, `tables/`. Without paths, everything. Files already there with the same content and tables already there are kept | [Getting the game's files](getting-the-files.md) |
| `diff <edited folder> <mod folder>` | Copies what differs from the game into the mod folder at the same places: single pictures, models, sounds, movies, whole files, members, and of the tables only the rows that change something. Writes `mod.toml` when the mod folder has none | [Making your first mod](first-mod.md) |
| `check <mod>` | Tests a mod folder or `.zpk` the way the game reads it and prints its conflicts with the enabled mods. Ends with status 1 when it finds errors | [Troubleshooting](troubleshooting.md) |
| `new <id> [folder]` | Makes an empty mod folder with its `mod.toml`, in the game's mods folder when no folder is given | [Making your first mod](first-mod.md#mods-written-by-hand) |
| `pack <mod folder> [file.zpk]` | Writes the mod as one `.zpk` file, `<id>.zpk` beside the folder by default | [Sharing a mod](sharing.md) |
| `list` | Lists the mods of the game's mods folder and the enabled order | |
| `info <game path>` | Says what a game path is: a file or a container, its members, the folders of its pictures and other forms, the mods that change it | [Getting the game's files](getting-the-files.md#finding-the-file-you-want) |

## Options

| Option | Meaning |
| --- | --- |
| `--game <id>` | `x1` or `x2`. Every command needs it |
| `--data-dir <folder>` | The user folder to use, as the program's `--data-dir`. Settings, game data and mods are read below it |
| `--pack <main.zpk>` | The game's main pack, `data/<id>/main.zpk` of the user folder by default. The disc packs and `render.zpk` are read beside it |
| `--mods-folder <folder>` | The game's mods folder, `mods/<id>/` of the user folder by default |
| `--mod <path>` | A mod above the enabled ones, as the program's `--mod`. May be given more than once |
| `--with-mods` | `extract`: the files as the enabled mods make them |
| `--raw` | `extract`: also the game's files as they are, and the members of containers, in `files/` |
| `--verify` | `extract`: reads every picture already in the folder back and writes again those that differ from the game's |
| `--id`, `--name`, `--version`, `--author`, `--description` | The `mod.toml` that `new` and `diff` write |
| `--project-pack <file>` | The program's own data pack of the game (`x1.project.zpk`, `x2.project.zpk`), which holds the text tables of the program's menus and messages. By default the one beside `zmod` or beside the program of its build |
| `--quiet` | No progress line and no list of the files copied |

## More detail

[Data packs and tools](../guide/data-packs-and-tools.md#zmod) describes how the tool works inside.
