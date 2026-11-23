# Files and resources

Episode II reads every file it needs by a path, as the original read its discs. The module keeps the game's own file layer and puts the converted data packs under it. This page explains where the files come from, how a path becomes a file, how two discs share one file system, and how the game turns the name of a place into the files that place needs.

The repository holds no game data. The user converts each disc once ([disc conversion](conversion.md)), and the program plays from the packs.

[← Back to the index](README.md)

## Where the files come from

The converter writes three packs of the game's files and one of decoded pictures and models.

| Pack | Holds | Entry tag |
| --- | --- | --- |
| `main.zpk` | The common archive group, which is the same on both discs | 0 |
| `disc1.zpk` | The files only disc 1 has, the first half of the story | 1 |
| `disc2.zpk` | The files only disc 2 has, the second half of the story | 2 |
| `render.zpk` | The twins: fonts, texture sets, models and effect pictures decoded for the renderer | 0 |

A path in the file system is a key of the mounted packs, spelled as the game spells it with a backslash between folders (`sound\vsf\SYS_SE.vsf`, `omiya\talk01.xtx`, `cf\sc7001.sb`). The packs hold every file expanded: the disc stores some files packed, and the converter expands them. Movies (`.sfd`) and sound streams (`.adx`, `.afs`) are stored as they are, because their coding leaves nothing to gain from a second compression. The project data pack `x2.project.zpk` holds the text tables. [Packs and the file system](../base/files.md) explains the pack format and the mounts.

## Two discs in one file system

On the console the game asked for the disc it needed and showed a message until the player inserted it. Both discs held the common group and the programs, so the game could start from either. The module keeps the rule and replaces the drive with the converted packs.

The entries of `disc1.zpk` and `disc2.zpk` carry their disc's number as a tag. The file system shows an entry when its tag is 0 or equals the disc selected with `zfs_set_disc`. The module selects the disc in `port/x2_files.c`:

- Each pack holds a mark of the directory piece of its group, an entry named `.disc0` in `main.zpk`, `.disc1` in `disc1.zpk` and `.disc2` in `disc2.zpk`. The game looked for these pieces to learn which disc it had, and the file layer looks for the same names.
- `x2_files_refresh_discs` makes every disc visible first and then looks for `.disc1` and `.disc2`. When both are present, every entry stays visible. When only one is present, the file system shows that disc's entries. The log channel `x2.cd` names the converted discs when the set changes.
- The game's disc check, `x2_xglCdDiskCheck`, answers from that set: both discs give the answer of a dual-layer disc, one disc gives the answer of the first or the second disc, and none gives the answer for an unsupported disc. The synopsis screen asks for disc 2 once the story progress flag reaches 0x4C.
- `x2_xglCdArcCheck`, which stands where the game re-read the archive directories after a disc change, refreshes the set again.

A player who has converted only one disc therefore sees the common files and that disc's half of the story, and the game asks for the other disc where the original did.

When one disc is converted, the game plays until the story needs the other. It then shows the original's "insert disc N" screen with a line under it from the program, and looks for the missing disc's pack in the data folder about once a second (`x2_files_look_for_discs` and `x2_files_wait_for_disc` in `port/x2_files.c`, called from the wait loop of `x2_GameDiskChange`). It mounts the pack as soon as the pack opens at its final name, which is the rule the launcher uses, since the writer renames the pack last. When the pack appears, the line and the screen go away and the game continues by itself. With both discs converted the screen never appears.

## The file layer

`src/main/xgl_cd.c` is the game's file layer on the file system. It keeps the original's calls, return values, sector-rounded sizes and callback events, because the rest of the game relies on them.

- **Names.** A lookup finds a file by its path and keeps the name of the last lookup. Sizes are given in 2048-byte sectors, rounded up, as the disc gave them.
- **Reads.** A read is synchronous or queued with a completion callback. The queue has 128 entries. The original kept room for 32 and wrapped its indices as if there were 128, so the 33rd request of a burst wrote past the queue. The module keeps all 128 ([options and defects](options-and-defects.md)). A read that goes past the end of a file gets zeros for the rest, where the original read what followed on the disc.
- **Streams.** A stream has a ring buffer that the layer fills in steps of 32 sectors from the file. Up to four streams are open at once, two on the service list and two without a ring. The stream player of the sound system reads its file by path ([sound](sound.md)).
- **Clock.** The layer also keeps the game's clock functions, in the calendar the original used (year 2000 as the base).
- **Overlays.** `x2_xglCdLoadOverlay` keeps the loaded overlay's number and calls the load rule ([start-up](start-up-and-code-overlays.md#code-overlays-in-one-program)).

A read into a buffer that gets a texture set file (a name ending in `.xtx`) also tells the picture module ([rendering](../base/render.md)) that the buffer's pictures changed. The pictures of a texture set that the buffer held go, and the pictures of the new set come with it.

## The resource script of a place

A place has a number, four decimal digits, and the game gets from the number to the files through the resource script.

The resource script of place NNNN is `cf\cfNNNN.txt`. It starts with a header word and has one command to a line. `x2_resScriptRun` in `src/main/res_get_path.c` parses it with a table of commands.

| Command | What it adds |
| --- | --- |
| `map`, `act`, `mot`, `mobj` | A map, an actor model, a motion pack or a map object resource, by name |
| `effect` | An effect file |
| `mapse` | The two sound banks of the map |
| `bgm`, `bgmvol` | The music names of the place and a volume |
| `foot`, `enefoot` | Footstep sounds, by the three-letter key of a material |
| `disk`, `save` | An event entry for the disc request and for the save screen |
| `;mpeg2` | A story movie played at that point |

Each command resolves its names into entries of the resource table, with a kind (actor, map, motion, map object, effect, sound) and a block of the game's resource area. The area is a heap that the game sets up when a session starts (`GAME_RES_AREA_SIZE`), and the loader gives each resource a block of it.

### The file set of a name

A resource name stands for a set of files with the same stem. `x2_xglCdLoadFileSet` loads the set of a name into a block: a header, then the `.xap` file and the name's `.epf`, `.xhr`, `.txy` and `.pxy` files, each rounded up to the block alignment. The `.pxy` file is a model and the `.txy` file its texture file ([disc conversion](conversion.md#the-texture-file-and-the-model-file)). When the `.xap` of a name is missing, the loader replaces the trailing digits of the name, then an `H` before them, by `00`, and as a last resort uses `man.xap`. A second loader, `x2_xglCdLoadBinFileSet`, loads the `.bin`, the language file `.sbl`, the `.id`, `.txy` and `.pxy` files of a name for the places that use that form. With a null slot both only measure the files.

### The place's script and its library

When the field enters a place, `x2_mapSceneScriptLoad` (`src/main/ytachi_test.c`) reads two more files: the place's script image `cf\scNNNN.sb` and its language library `cf\<code>\scNNNNl`. The code is two letters chosen by the caption setting of the save image (`x2_xglGetLanguageCode`): the table holds `en`, `jp`, `en`, `de`, `fr`, `it`, `es`, `zh` and `ko`, and the save default selects `en`. The library goes behind the image in one buffer and is linked to it ([the script machine](script-machine.md)). Story movie captions use the same code in the path of their text file (`<movie folder><code>/<movie name>.txt`, [movies](movies.md)).

## The renderer's windows into texture files

The original's drawing code reads pictures from texture memory by a window: a base, a buffer width, a pixel format and a palette. A texture set file can upload one rectangle that the drawing code reads as several small pictures with palettes beside them. The converter lists such windows by file ([disc conversion](conversion.md#texture-windows)), and the run time reports a window that a draw asks for and no uploaded set holds, on the log channel `x2.draw`.

## Limits

- Paths are limited to 256 bytes, as are the names of movies.
- A path that the packs do not hold is a missing file. The detector `x2.file.missing` reports it ([debug tools](debug-tools.md#detectors)).

## How it is checked

The converter's tests build small packs and read them back. The file layer is exercised by every automated run, because the game cannot start without it. The text pass report and the scans of the build keep game text and game data out of the program ([automated checks](../guide/checks.md)).
