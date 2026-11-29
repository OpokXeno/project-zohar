# Modding

A mod is a folder, or a single `.zpk` file, that holds your own versions of some of the game's files: a repainted texture, a reworked model, a new sound, a translated line, a cheaper item. When the game starts, the program lays your mod over the game's data. Your converted game data is never changed, so turning a mod off gives you the game exactly as it was.

These pages explain how to install mods, how to make your own and how to share them. They work the same way for Episode I and Episode II. You do not need to know programming. You need the tool `zmod`, the programs you already use for pictures, sound, video, 3D or spreadsheets, and the game data you converted from your own disc.

[← Back to the documentation index](../README.md)

## What a mod can change

| Kind | Edited as | With programs such as | Page |
| --- | --- | --- | --- |
| Pictures (textures of places, characters, objects, menus, effects, fonts) | PNG files | GIMP, Krita, Photoshop, an upscaler | [Pictures](pictures.md) |
| 3D models | glTF files | Blender | [Models](models.md) |
| Sound effects, music samples, voices | WAV files | Audacity | [Sounds](sounds.md) |
| Movies | MKV video files | A video editor, FFmpeg | [Movies](movies.md) |
| Text: dialogue, names, menus, messages | CSV tables | LibreOffice Calc, Excel, a text editor | [Text](text.md) |
| Game data: prices, shops, items, enemies, techniques | CSV tables | The same | [Game data tables](tables.md) |

Advanced modders can also replace a whole game file byte for byte. [Getting the game's files](getting-the-files.md#raw-files) shows how.

## How making a mod works

Making a mod is always the same four steps:

```text
 1. extract              2. edit                  3. make the mod          4. enable
 ─────────────           ─────────────            ─────────────            ─────────────
 zmod extract     ──►    your own programs  ──►   zmod diff         ──►    the launcher's
 copies the game's       change the files         copies only what         Mods page
 files out as PNG,       you want, at the         you changed into a       (zmod pack makes
 glTF, WAV, MKV, CSV     same place               mod folder, and          one file to share)
                                                  zmod check tests it
```

The extracted folder and a mod have the same layout. A file keeps the same place in both, so a mod is simply the part of the extracted folder that you changed, plus a small description file, `mod.toml`.

## Getting zmod

`zmod` is a command line tool. It is built together with the program: after a build it is `build/dev/tools/zmod` ([Building](../guide/building.md)). It reads your converted game data from the same user folder the program uses, so it needs no setup once the game runs. The release archive holds the program and the converter, not `zmod`.

Every command names the game with `--game x1` (Episode I) or `--game x2` (Episode II). Run `zmod` without anything after it to see every command. [The zmod commands](zmod.md) lists them all.

## The pages

| Page | What it covers |
| --- | --- |
| [Installing and using mods](installing-mods.md) | The launcher's Mods page: adding, enabling, ordering and removing mods |
| [Getting the game's files](getting-the-files.md) | `zmod extract`, the folders it writes and how to find the file you want |
| [Making your first mod](first-mod.md) | The whole loop on one picture of KOS-MOS, from extracting to sharing |
| [Pictures](pictures.md) | PNG rules, larger pictures, transparency |
| [Models](models.md) | glTF, what a model edit may change, notes for Blender |
| [Sounds](sounds.md) | WAV rules, loops, rates, sound memory |
| [Movies](movies.md) | Replacing a movie with a new or upscaled video |
| [Text](text.md) | Dialogue and names in a spreadsheet, tags, translations |
| [Game data tables](tables.md) | Prices, shops, items, enemies, the K-2 debt quest |
| [How mods combine](combining-mods.md) | Load order and conflicts |
| [Sharing a mod](sharing.md) | `mod.toml`, folder or `.zpk` |
| [Troubleshooting](troubleshooting.md) | Error messages, a mod that seems to do nothing, questions |
| [The zmod commands](zmod.md) | Every command and option of `zmod` |

## Words used on these pages

| Word | Meaning |
| --- | --- |
| Game path | The name of a file inside the game's data, such as `data/char/pc/kosmos.xtx`. The game writes it with `\`, these pages and the folders use `/` |
| User folder | The folder where the program keeps your converted data, saves, settings and mods. [Installing and using mods](installing-mods.md#where-mods-live) gives its place on each system |
| Container | A game file made of numbered parts, called members. A scene archive of Episode I (`data/scene/cf2030.a`) is one. Member 8 of it is written `data/scene/cf2030.a#8` |
| Generated files | Files the program builds from your mods when the game starts, such as a container put back together. They are kept, so later starts do not wait |

## More detail

[Mods](../base/mods.md) describes how the program reads mods, their exact layout and how the generated files are built.
