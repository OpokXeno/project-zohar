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

Some pictures belong to a part of a file. The end of the folder name then says which part. You never need to build these names yourself: `zmod extract` and the texture dump write them.

| Folder | Pictures of |
| --- | --- |
| `data/char/pc/kosmos.xtx/` | A whole file |
| `data/scene/cf2030.a#8/` | Member 8 of a container, a file made of numbered parts (Episode I's scene archives and battle stages) |
| `data/map/MC_GUN08.lex#set/` | The set of textures kept inside a model file |
| `model/robo/pc_robo/pcr05.txy#0/` | The first set of textures of an Episode II texture file, which can hold several |
| `<file>@<number>/` | Pictures that sit further inside a file, that many bytes from its start (inside some effect files, for example) |

### index.txt

Each folder has an `index.txt` with one line per picture: its name, its size, and where the console (the PlayStation 2) kept it in memory. Only the size matters for a replacement. The file is never copied into a mod and the game does not read it.

## The rules

- **Format.** A PNG with 8 bits per channel and four channels: red, green, blue and alpha (RGBA). A PNG saved without an alpha channel, or with 16 bits per channel, is refused. In most editors this means exporting as PNG with transparency kept.
- **Size.** The original size, or that size times a whole number, the same number for width and height, up to 8192 pixels a side. For a 128 x 64 picture: 256 x 128, 384 x 192 and 512 x 256 work. 200 x 100 and 256 x 64 do not.
- **Unchanged pictures.** Saving a picture again without touching its pixels changes nothing. `zmod diff` compares pixels, not files.

A refused picture is left out with a warning in the game's log ([The log](troubleshooting.md#the-log)), and the game draws its original picture there. `zmod check` shows the same refusal before you play.

## Larger pictures

A larger picture is drawn in the place of the original. Its extra detail shows only when the game is drawn with more pixels than the console's: choose a higher internal resolution in the Display settings of the launcher's Settings page (the setting `video.resolution`). A picture enlarged by repeating each pixel looks the same as the original, so an upscaler or careful painting decides what the extra pixels add.

## Transparency

In most pictures the alpha works as in any editor: 0 is fully transparent and 255 is fully opaque.

A few pictures use the console's scale, where 128 means opaque. Their line in `index.txt` ends with:

```text
alpha 0-255 as the console's, 128 opaque
```

In those pictures, values above 128 make the picture brighter than opaque where the game blends it, which the games use for glows and light. Keep the alpha of such a picture as you found it, or change it on the same scale.

## Finding a picture

Opening the PNG files of `textures/` one by one works for a character or a place you know. To find the picture of something you see on screen, let the game write every picture it draws:

```text
zohar --game x1 --dump-textures my-dump
```

Play through the part you want to change and quit. `my-dump/textures/` holds every picture the game drew, at the place a mod needs it, each folder with its `index.txt`. The same picture can exist in more than one file, and the dump tells you which file the game took it from. When you run the game again with the same folder, it adds only the pictures that are not there yet. To dump on every run, set the folder in the setting `files.dump_textures`, in the files tab of the launcher's Settings page.

The dump folder already has the layout of a mod: keep the pictures you want to change, edit them, delete the others, add a `mod.toml` ([Sharing a mod](sharing.md#modtoml)) and it is a mod.

## Pictures that are not in textures/

- The frames of movies. They change with the movie ([Movies](movies.md)).
- The pictures inside the pages of Episode I's terminal, its in-game computer. They are JPEG files inside each page file, so a mod replaces the page file below `files/` ([Getting the game's files](getting-the-files.md#raw-files)).
- Pictures the game decodes or computes while it runs, which change through the files they come from.

## Letters of the font

The font sheets are pictures like any other (`textures/data/font1.tex/00.png` in Episode I), so their letters can be repainted. To add letters the font lacks, a translation uses a glyph patch, a text file that draws new letters into the font ([Text](text.md#letters-the-font-lacks)).

## More detail

[Image replacement](../base/texture-replacement.md) describes how the program finds and loads a replacement, the exact alpha conversion and how larger pictures are sampled.
