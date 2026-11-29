# Making your first mod

This page goes through the whole loop once, on one picture: KOS-MOS's texture `data/char/pc/kosmos.xtx` in Episode I. Every other kind of change follows the same steps, only the editing program differs. The commands are typed in a terminal (on Windows a Command Prompt or PowerShell window) in the folder where you want your work to be.

[← Back to Modding](README.md)

## 1. Extract the picture

```text
zmod extract --game x1 my-tree data/char/pc/kosmos.xtx
```

The folder `my-tree/textures/data/char/pc/kosmos.xtx/` now holds `00.png` to `16.png`, the 17 pictures of that file, and `index.txt`, which gives the size of each one:

```text
00.png 128 x 128 base 0x0 width 8 format 0x00 x 256 y 0 palette 0xFFFFFFFF
01.png 8 x 32 base 0x0 width 8 format 0x00 x 480 y 64 palette 0xFFFFFFFF
02.png 256 x 128 base 0x0 width 16 format 0x13 x 0 y 0 palette 0x370
03.png 128 x 128 base 0x0 width 16 format 0x13 x 256 y 0 palette 0x36C
```

Only the name and the size matter to you. The rest says where the console kept the picture.

## 2. Edit it

Open `03.png` in your picture editor, paint on it and save it at the same place under the same name, as PNG with its transparency (alpha channel) kept. You may also make it larger by a whole factor: `03.png` is 128 x 128, so 256 x 256 or 512 x 512 work, and the game shows the extra detail. [Pictures](pictures.md) has all the rules.

Leave the other pictures alone. The next step finds what you changed by itself.

## 3. Make the mod

```text
zmod diff --game x1 my-tree my-mod --id my-first-mod --name "My first mod" --author "Me"
```

`diff` compares every file of `my-tree` with the game's and copies the ones you changed into the new folder `my-mod`, at the same places. Pictures are compared by their pixels, so a picture you only opened and saved again does not count as a change. It also writes `mod.toml`, the mod's description, from the options you gave:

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

After more edits in `my-tree`, run the same command again. It copies the new changes and removes from the mod a file that you changed back to the game's.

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

`check` tests every file of the mod the way the game will read it, and reports what the game would refuse, such as a picture of the wrong size. Fix every line that starts with `error:` and run it again. [Troubleshooting](troubleshooting.md) explains the common messages.

## 5. Turn it on

On the launcher's Mods page, choose the Episode I tab, press **Add mod folder...** and choose `my-mod`. The mod is copied into the mods folder and turned on. Start the game: the first start builds what the mod needs, and KOS-MOS wears your texture.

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

Some mods are easier to write directly, such as a table that changes one price. `zmod new` makes an empty mod folder with its `mod.toml`:

```text
zmod new --game x1 cheaper-kits my-kits
```

Without a folder name it makes the mod directly in the game's mods folder. Then add the files at their places and run `zmod check`.

## More detail

[The zmod commands](zmod.md) lists every option of `diff`, `check` and `pack`.
