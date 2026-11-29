# Pictures

Almost every picture the games draw can be replaced: the textures of places, characters and objects, the pictures of menus and 2D screens, the battle interface, effects and the font sheets. Each picture is one PNG file, and a replacement may be larger than the original for more detail.

[← Back to Modding](README.md)

## Where a picture goes

A picture lives in `textures/`, in the folder of the game path of the file it comes from, named by its number in that file:

```text
textures/data/char/pc/kosmos.xtx/03.png        picture 3 of data/char/pc/kosmos.xtx
```

The numbers have at least two digits: `00.png`, `01.png` ... `99.png`, then `100.png`. A mod holds only the pictures it changes, at the same place as in the extracted folder.

### Folder names

Some pictures belong to a part of a file. The folder name then says which part:

| Folder | Pictures of |
| --- | --- |
| `data/char/pc/kosmos.xtx/` | A whole file |
| `data/scene/cf2030.a#8/` | Member 8 of a container (Episode I's scene archives and battle stages) |
| `data/map/MC_GUN08.lex#set/` | The texture set kept inside a model file |
| `model/robo/pc_robo/pcr05.txy#0/` | Set 0 of an Episode II texture file |
| `<file>@<number>/` | Pictures that lie further inside a file, that many bytes from its start (inside some effect files, for one) |

You never need to build these names yourself: `zmod extract` and the texture dump write them.

### index.txt

Each folder has an `index.txt` with one line per picture: its name, its size, and where the console kept it. Only the size matters for a replacement. The file is never copied into a mod and the game does not read it.

## The rules

- **Format.** A PNG with 8 bits per channel and four channels: red, green, blue and alpha (RGBA). A PNG saved without an alpha channel, or with 16 bits per channel, is refused. In most editors this means exporting as PNG with transparency kept.
- **Size.** The original size, or that size times a whole number, the same number for width and height, up to 8192 pixels a side. For a 128 x 64 picture: 256 x 128, 384 x 192 and 512 x 256 work. 200 x 100 and 256 x 64 do not.
- **No change is no change.** Saving a picture again without touching its pixels changes nothing. `zmod diff` compares pixels, not files.

A refused picture is left out with a warning in the log, and the game draws its own picture there. `zmod check` shows the same refusal before you play.

## Larger pictures

A larger picture is drawn in exactly the place of the original. Its extra detail shows when the program draws at a higher internal resolution (the setting `video.resolution`, on the launcher's Display settings). A picture enlarged by repeating each pixel looks the same as the original, so an upscaler or careful painting decides what the extra pixels add.

## Transparency in plain words

In most pictures the alpha works as in any editor: 0 is fully transparent and 255 is fully opaque.

A few pictures use the console's own scale instead. Their line in `index.txt` ends with:

```text
alpha 0-255 as the console's, 128 opaque
```

In those pictures 128 means opaque, and values above 128 make the picture brighter than opaque where the game blends it, which the games use for glows and light. Keep the alpha of such a picture as you found it, or change it on the same scale.

## Finding a picture

Opening the PNG files of `textures/` one by one works for a character or a place you know. To find the picture of something you see on screen, let the game write every picture it draws:

```text
zohar --game x1 --dump-textures my-dump
```

Play through the part you want to change and quit. `my-dump/textures/` holds every picture the game drew, at the place a mod needs it, each folder with its `index.txt`. The same picture can exist in more than one file, and the dump tells you which file the game actually took it from. Runs into the same folder add the pictures it does not have yet. The setting `files.dump_textures` does the same for every run.

The dump folder already has the layout of a mod: keep the pictures you want to change, edit them, delete the others, add a `mod.toml` and it is a mod.

## What is not a picture here

- The pictures of movies. They change with the movie ([Movies](movies.md)).
- The pictures inside the pages of Episode I's terminal. They are JPEG files inside each page file, so a mod replaces the page file below `files/` ([Getting the game's files](getting-the-files.md#raw-files)).
- Pictures the game computes while it runs.

## Letters of the font

The font sheets are pictures like any other (`textures/data/font1.tex/00.png` in Episode I), so their glyphs can be repainted. A translation that needs letters the font lacks adds them with a glyph patch instead ([Text](text.md#letters-the-font-lacks)).

## More detail

[Image replacement](../base/texture-replacement.md) describes how the program finds and loads a replacement, the exact alpha conversion and how larger pictures are sampled.
