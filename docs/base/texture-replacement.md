# Image replacement

The pictures that the games draw from their twins (the textures of the places, the characters and the objects, the pictures of the 2D screens, the battle interface, the effects and the font sheets) can be replaced one by one by PNG files, the way texture packs of console emulators work. A replacement is named by the content key of the picture it replaces, so it does not depend on the file, the set or the place the picture came from: the same picture used by two sets is replaced by one file. Replacements may be larger than the picture, by a whole factor, and the game draws them where it drew the picture.

A replacement is the file `textures\<key>.png` of the game's file system, so it comes from a folder or a pack mounted above the game's packs, a mod. Two mods that replace different pictures work together: one may hold the ground's textures and another the characters'. When two mods hold the same key, the one mounted higher wins, as for any other file. The header is `base/include/zohar/zr.h`, the code `base/render/services/zr_replace.cpp` with the image work in `zr_frame.cpp`.

[← Back to the index](README.md)

## The content key

`zr_image_key(width, height, rgba, key)` gives the key of a picture as 32 lowercase hexadecimal digits: XXH3-128 in its canonical form, as `zfs_content_key` computes it, of a head of 13 bytes followed by the pixels. The head is the width and the height as little-endian 32-bit words and the five characters `RGBA8`. The pixels are the twin's, 4 bytes per pixel in the order red, green, blue, alpha, row by row from the top, with alpha on the console's scale (128 opaque), exactly as the twin stores them. A picture with smaller levels of its own is keyed by its level 0. The run time, the dump and the tools call this one function, so a key is the same wherever it is computed.

## Where a replacement is looked up

The session gives the render context its file system with `zr_context_set_image_files` once the mods are mounted. The call asks the file system once whether any mount holds a key below the folder `textures` (`zfs_has_folder`, which looks through the entries of every pack and the folder of every folder mount). Without one, nothing is hashed: an update of a twin's picture costs what `zr_image_update` costs, and the session's start takes no measurable time more.

Every place that makes an image from a twin's pixels updates it with `zr_image_update_twin(image, rgba, origin)` in place of `zr_image_update`:

| Where | Pictures |
| --- | --- |
| `zr_texture_set_image` (`base/render/services/zr_scene.cpp`) | The texture sets the scene renderer draws models with (both games), the effect images of both games (`x1_effect_image.c`, `x2_effect.c`), Episode I's picture sets (`x1_bxx_pictures.c`) and Episode II's texture files (`x2_models.c`) |
| `zgs_texture_set_image` (`engine/support/zgs_texture_set.c`) | The texture sets of the 2D screens, Episode II's font objects among them |
| `x1_battle_ui.c` | Episode I's battle interface and print module |
| `x1_font.c`, `x2_font.c` | The sheets of the font, after their coverage is turned into grey with the font's alpha |

Images that the game decodes or makes while it runs (movie frames, pictures it decodes from its files, pictures it computes) are not twins' pictures and are not looked up. They change through the files they come from.

An image is made from its pixels once, when it is first drawn, so each picture is hashed once while its image lives. The context keeps the replacements it found by key while an image uses them, and remembers the keys that have none or whose file was refused, so a key is looked up and read at most once while it is in use.

## What a replacement may be

A replacement must be a PNG with 8 bits per channel and four channels (RGBA). Its width and its height must be those of the picture times one whole factor, the same on both sides (1, 2, 3, 4 ...), and neither side may be larger than 8192. A file that is not so is refused with one warning on the log channel `render.textures` that names the file and says why (not a PNG, 16 bits per channel, the number of channels, the size against the picture's), and the image keeps its own pixels.

Its alpha uses the ordinary scale, 255 opaque, and is brought to the console's scale on loading: `zr_image_alpha_from_png` takes the nearest whole value of alpha × 128 / 255, a half up, so 255 becomes 128. The dump writes the other way with `zr_image_alpha_to_png`, the nearest whole value of alpha × 255 / 128, a half up, at most 255. Every alpha from 0 to 128 comes back unchanged through both, so a dumped picture loaded as its own replacement gives the picture it was. An alpha above 128, which a console picture can hold, is written as 255 and comes back as 128.

## The own size and the stored size

An image keeps the size it was made with, its own size, whatever its replacement. `zr_image_size` returns it, and every computation of the drawing that depends on the picture's size uses it: the sprites drawn one texel per unit (`unit_texels` in `zr_frame.cpp`), the texture windows and coordinates the scene renderer computes from the twin's records, and the code of the games. Only the image's texture on the card is larger, the stored size. Texture coordinates go from 0 to 1 across the whole texture, so a picture stored twice as large covers the same place.

The device keeps the factor with the texture (`zr_gpu_texture_set_scale`, [the device layer](render-device.md)). The point sampling bias is the one place where the drawing program counts in texels of the texture: `draw.wgsl` divides the bias by the texture's dimensions, so the device gives it times the factor and the bias is still a thirty-second of a texel of the own size. A sample therefore falls in the same texel of the own size as without a replacement, and a replacement that repeats each texel factor × factor times draws the same picture as the image itself, at every internal resolution. A replacement with more detail shows its detail inside the place of each texel of the own size and never moves a texel across a border of one.

## Levels

An image with smaller levels of its own (Episode II's ground, roads and walls) replaced by a larger picture gets a full chain of levels made from the replacement by `zr_texture_levels_generate`, in place of the console's levels. An image to which the scene renderer gives levels later (`video.mipmaps` scenery, [the scene renderer](render-scene.md)) likewise gets them made from its replacement, with the alpha reference of its material, through `zr_image_replaced_levels`. The draws choose their level as before, by the original's rule from the perspective term or by the card's from the change of the coordinates, among the stored texture's levels: level n of a replaced texture has the factor's more detail than level n of the console's picture, as with the replaced textures of an emulator. Anisotropy works on the stored texture as on any other.

## The dump

`zr_context_set_image_dump(context, folder)` writes every picture given to `zr_image_update_twin` from then on to `folder/textures/<key>.png`, with its alpha brought to the ordinary scale, and adds a line to `folder/textures/index.csv` with the key, the width, the height and where the picture came from: the set's game path (or the twin's key for a set opened by key), the image's place in the set and its window (base, buffer width, format, palette) for a texture set; the font's path and the sheet for a font sheet. A field with a comma or a quote is quoted. Each key is written once; a folder that already holds an index keeps it, and the keys listed there are not written again, so several runs into one folder gather the pictures of all of them. The program's setting `files.dump_textures` (or `--dump-textures DIR` for one run) names the folder ([running the program](../guide/running.md#image-replacement)).

The dumped folder is a mod as it is: mounted above the game, it replaces every picture by itself. A mod is made by keeping the files to change, editing or enlarging them, and deleting the others.

## Exporting a twin's pictures

`zgc::export_texture_twin_images` (`engine/include/engine/zgc_texture_twin.h`) writes every picture of a texture set twin to a folder as `<key>.png`, exactly as the dump writes it, and lists each with its key, its place in the twin, its size, its levels and its window. The twins of texture sets, of the sets models are drawn with, of the effect files and of the picture sets share this layout, so one function exports the pictures of all of them without running the game. The list may gather several twins; a key already in it is not written again.

## How it is checked

`tests/test_zr_image_replace.cpp` checks the key against `zfs_content_key` of the head and the pixels and against a fixed value, and the alpha scales for every value. Without a window, at the original size and at 1080 lines, it draws pieces of an atlas one texel per pixel, mirrored, half a pixel off the pixels and enlarged, from an image updated as a twin's: replacements of the same picture at twice and four times the size give the picture of the image itself byte for byte; a replacement with a different right half in each texel shows each texel where the image showed it and both halves inside it; an image with levels of its own takes its replacement; a picture one pixel too wide, one with different factors and one with three channels are refused and change nothing; the dump of a run, mounted as a mod, gives the image itself, and its index has one line per key; a twin's export writes the same file as the dump.

A step run of each game with the dump, and the same run with the dumped folder mounted as a mod, give the picture hash of every frame of the run without them.
