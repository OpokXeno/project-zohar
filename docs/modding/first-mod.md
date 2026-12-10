# Making your first mod

This page goes through the whole loop once, on one picture: KOS-MOS's texture `data/char/pc/kosmos.xtx` in Episode I. Models, sounds, movies, text and tables go through the same extract, diff, check and enable steps. What differs is how you edit them, and tables can also be written by hand ([Mods written by hand](#mods-written-by-hand)).

You type the commands in a terminal (on Windows a Command Prompt or PowerShell window), in the folder where you want your work to be. `zmod` reads your converted game data from your user folder, and `zohar` is the program that plays the game.

[← Back to Modding](README.md)

## 1. Extract the picture

```text
zmod extract --game x1 my-tree data/char/pc/kosmos.xtx
```

The folder `my-tree/textures/data/char/pc/kosmos.xtx/` now holds `00.png` to `16.png`, the 17 pictures of that file, and `index.txt`, which gives the size of each one. Look at it when you want to make a picture larger, because the size of a replacement depends on the original's:

```text
00.png 128 x 128 base 0x0 width 8 format 0x00 x 256 y 0 palette 0xFFFFFFFF
01.png 8 x 32 base 0x0 width 8 format 0x00 x 480 y 64 palette 0xFFFFFFFF
02.png 256 x 128 base 0x0 width 16 format 0x13 x 0 y 0 palette 0x370
03.png 128 x 128 base 0x0 width 16 format 0x13 x 256 y 0 palette 0x36C
```

Only the name and the size matter to you. The rest says where the console, the PlayStation 2, kept the picture in its memory.

## 2. Edit it

Open `03.png` in your picture editor, paint on it and save it at the same place under the same name, as PNG with its transparency (alpha channel) kept. You may also make it larger by a whole factor: `03.png` is 128 x 128, so 256 x 256 or 512 x 512 work, and the game shows the extra detail. [Pictures](pictures.md) has all the rules.

Leave the other pictures alone. You do not need to note what you changed: the next step finds it.

## 3. Make the mod

```text
zmod diff --game x1 my-tree my-mod --id my-first-mod --name "My first mod" --author "Me"
```

`--id` and `--name` fill in the mod's description when the mod folder has none yet. Without them, the id and the name are the folder's name, here `my-mod`.

`diff` compares every file of `my-tree` with the original in your converted game data and copies the ones you changed into the new folder `my-mod`, at the same places. Pictures are compared by their pixels, so a picture you opened and saved again without painting on it is not copied. `diff` also writes `mod.toml`, the mod's description, from the options you gave:

```text
my-mod/
├── mod.toml
└── textures/data/char/pc/kosmos.xtx/03.png
```

```text
id = "my-first-mod"
name = "My first mod"
version = "1"
game = "x1"
author = "Me"
```

When you edit more pictures in `my-tree` later, run the same `diff` command again to bring the mod up to date. It copies the new changes, and it removes from the mod a file that you changed back to the game's.

## 4. Check it

```text
zmod check --game x1 my-mod
```

```text
mod my-first-mod 1 (My first mod) for x1
1 files: 0 not in the layout, 0 whole files, 0 members, 1 pictures, 0 other forms, 0 twin entries, 0 text files, 0 data tables
note: textures/data/char/pc/kosmos.xtx/03.png: 2 times the picture's size
0 errors, 0 conflicts with the 0 active mods
```

`check` tests every file of the mod the way the game will read it, and reports what the game would refuse, such as a picture of the wrong size. The second line counts the mod's files by kind. For this mod only `1 pictures` matters, and `0 not in the layout` means that no file is in a wrong place. Fix every line that starts with `error:` and run it again. [Troubleshooting](troubleshooting.md) explains the common messages.

## 5. Turn it on

Start `zohar` without options to open the launcher. On its Mods screen, choose the Episode I tab, choose **Add a mod**, then **Add mod folder...**, and choose `my-mod`. The mod is copied into the game's mods folder ([Where mods live](installing-mods.md#where-mods-live)) and turned on. Start the game: on the first start the launcher prepares the files the mod needs, and KOS-MOS wears your texture.

To try it without installing it, start the game with the folder for one run:

```text
zohar --game x1 --mod my-mod
```

## 6. Share it

```text
zmod pack --game x1 my-mod
```

writes `my-first-mod.zpk` beside the folder: the whole mod in one file, named by its id. Anyone can add that file with **Add mod pack (.zpk)...**. [Sharing a mod](sharing.md) says what to put in `mod.toml` before you share.

## Mods written by hand

You do not always need `extract` and `diff`. Some mods are easier to write directly, such as a table that changes one price ([Game data tables](tables.md#changing-values)). For those, `zmod new` makes an empty mod folder with its `mod.toml`:

```text
zmod new --game x1 cheaper-kits my-kits
```

Without a folder name it makes the mod directly in the game's mods folder. Then add the files at their places and run `zmod check`.

## More detail

[The zmod commands](zmod.md) lists every option of `diff`, `check` and `pack`.
