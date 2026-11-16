# Files and resources

Episode I reads its data through two layers of its own. The file layer turns a game path such as `data\font1.tex` into bytes in a buffer, with synchronous and queued reads, completion events and streams. Above it, the resource system loads what a scene needs (models, maps, motions, textures, effects, sound banks) into a table of slots, driven by a small script per scene. Both layers keep their interfaces and their rules, because the rest of the game depends on the values they return and the order of their events. What changed is the bottom: the file layer reads the data packs mounted through the base's file system ([packs and the file system](../base/files.md)) instead of a disc, and every loaded file is an allocation of the base's game memory ([game memory](../base/memory.md)) instead of an extent of a fixed area.

The card game has a small file store of its own, described at the end.

[← Back to Episode I](README.md)

## Source files

| File | Content |
| --- | --- |
| `src/main/xgl_cd.c` | The file layer: lookups, synchronous and queued reads with their callbacks, streams with ring buffers, the clock, the overlay load, the disc checks and a file selector of the developer tools |
| `src/main/res_get_path.c` | The resource system: resource ids and paths, the table of slots, the scene resource scripts and their commands, the scene archive reader, the sound banks a scene names |
| `src/main/xgl_timer0.c` | Timer 0 on the host's clock, and the expander of packed data (`x1_xglArxExtract`, `x1_xglArxExtractBounded`) |
| `port/x1_files.c` | Holds the file system the game reads from |
| `port/x1_resource.c` | The memory scope and the limit counter of the resource table |
| `port/x1_card_files.c` | The files of the card game |

## Where the files come from

Before a session starts, the program mounts three packs ([running the program](../guide/running.md)). The main pack `main.zpk` holds every data file of the disc under its game path, with files that were packed on the disc already expanded. The render pack `render.zpk` beside it holds the twins, pictures and geometry that the converter decoded for drawing, which the drawing code finds through entries named `twin:<game path>` (see [rendering](rendering.md) and [disc conversion](conversion.md)). The project data pack `x1.project.zpk` beside the program holds the game's text tables and lies below the others, so a file of the same path in a pack or folder mounted above it replaces its entries (see [text](text.md) and [translations](translations.md)).

`run` passes the mounted file system to `x1_files_set_system` before any game logic runs, and `x1_files_system` returns it to every reader in the game.

## The file layer

The console's file layer read a disc, a development host (the PC a developer's console was connected to) or the console's hard disk. It walked archive directories it kept in memory, read whole sectors of 2,048 bytes and expanded packed files in place. In the module a game path is a key of the mounted packs. The functions of `src/main/xgl_cd.c` keep their return values, their sizes rounded to sectors and their callback events, because the callers decide on them.

### Names

`xglCdOpenFile` copies the name and changes every `/` into `\` unless the name begins with `\`, as the console's layer did. A name that begins with `\` named a file of the development host, and the rest of it is looked up as it is. The comparison is the pack's lookup, so case must match as it did against the disc's directory. The console's layer changed the caller's string in place. Here the caller's string is left alone. A name of 256 bytes or more is refused. `x1_xglCdLookupName` gives the last looked-up name to a callback on `CD_EVENT_LOOKUP`, where the console passed its address as the event's value.

### Reads

| Function | Behaviour |
| --- | --- |
| `x1_xglCdReadFilePart(name, buffer, mode, notify, offset, length)` | Reads from `offset`, rounded down to a sector, `length` bytes rounded up to sectors (0 or less reads to the end). Bit 0 of `mode` makes the read asynchronous. Bit 1 asked for the stored packed bytes, which the packs no longer have, so it has no effect |
| `x1_xglCdReadFile(name, buffer, mode, notify)` | A whole file. `notify` is a selector: 0 the global callback, 1 and 2 the two built-in callbacks that do nothing. The console's layer also took a callback's address in this integer, which does not fit on a 64-bit host |
| `x1_xglCdReadFileCallback` | A whole file with a callback function, for the callers that passed an address |
| `x1_xglCdGetFileSize`, `x1_xglCdGetFileData` | The size of a file, which for a file packed on the disc is its expanded size, or a position record that names the disc as the source and no packing |
| `x1_xglCdReadCancel`, `x1_xglCdSync` | Cancel the active read and empty the queue, or tell whether the reader is busy |
| `x1_xglCdSetCallback`, `x1_xglCdGetCallback`, `x1_xglCdReset` | The global callback and the reset of the reader |

`x1_xglCdReadFilePart` returns:

- the size rounded up to whole sectors, for a synchronous read that finished
- the exact file size, for an asynchronous read that started
- 0, when the request was queued behind another read
- -1 for a missing file, -2 for a failed read, -3 for a synchronous read while another read runs

The buffer is always written up to the next sector boundary, as the console's whole-sector reads did: `clear_sector_tail` clears the part the file does not fill. The console read the sectors that followed on the disc when a read went past the end of a file, which put bytes of the next file into the buffer. Here the read stops at the end of the file and the rest is cleared. That is one of the over-reads that the defect register lists under B11 (see [options and the defect register](options-and-defects.md)).

A read reports its events in the console's order: `CD_EVENT_LOOKUP`, `CD_EVENT_SIZE` with the size in whole sectors, progress, then `CD_EVENT_DONE`. A synchronous read reports its progress once, with all bytes. An asynchronous read is started with `zfs_read_async` and polled by the file service thread, `x1_xglCdControlThread`, once per round of the game threads (see [start-up, the frame and code overlays](start-up-and-code-overlays.md#the-four-threads)). It reports `CD_EVENT_PROGRESS_ASYNC` with the bytes done at least once before it finishes, then `CD_EVENT_DONE` with the number of requests still queued. The console repeated a failed disc read for ever. Here a failed read reports `CD_EVENT_READ_ERROR` once, the buffer is cleared, and the queue goes on.

Asynchronous requests made while a read runs go into a ring of 32 requests, each with a copy of its name of up to 0x6F characters. When a request finishes, the file service thread starts the next.

### Streams

A stream reads a file a little at a time into a ring buffer, for the sound streams and the movies. `x1_xglCdStreamOpen` opens a file as a stream source. A stream takes the reader over, and a read in progress is dropped. Up to four streams can be open. A stream with a ring buffer is registered in the single stream slot `StrList`, which the file service thread refills each round with `x1_xglCdStreamReadRingCore`, up to 32 sectors at a time. Stream reads return whole sectors, and sectors past the end of the file are zero. The interleaved kind of stream used by the movies sends each sector to the main or the alternate ring as the flag bytes of the source say. `x1_xglCdStreamRead`, `x1_xglCdStreamReadRing`, `x1_xglCdStreamRewind`, `x1_xglCdStreamClose` and `x1_xglCdStreamParamInit` complete the interface. The console streamed through a buffer in its second processor's memory, whose field stays in the record unused. See [movies](movies.md) and [sound](sound.md) for the users.

### Clock, disc and the rest

- `x1_xglClockRead` fills the game's clock record from the host's local time (`zp_wall_clock`), asking the host again once every ten rounds of the file service thread as the game asked the console's clock chip. The fields are plain numbers with the full year, kept between 2000 and 2099 because the chip counted two digits from 2000. `x1_xglClockDayTime2UInt` and `x1_xglClockUInt2DayTime` convert between the record and seconds counted from the start of 2000.
- `x1_xglCdDiskCheck` always reports the dual-layer disc, because the packs hold the data of every disc, so the game never asks for a disc change.
- `x1_xglCdArcCheck` does nothing: the packs need no directory in the game's memory.
- `x1_xglCdSifLoadModule` only logs, because there are no modules of a second processor to load.
- `x1_xglCdPowerOffCB` only records the request of the console's power button.
- `x1_xglCdLoadOverlay` makes a code overlay current, see [start-up, the frame and code overlays](start-up-and-code-overlays.md#code-overlays-in-one-program).
- Timer 0 of `src/main/xgl_timer0.c`, a 16-bit counter of the console, counts from the host's monotonic clock at the rate its mode selects, and in a step run from the time the step frames have lasted, so a run gives the same counts every time.

## The resource system

A scene of Episode I is a field place or a cutscene. Each one names the files it needs in a resource script, and the resource system loads them into the table `x1_GameResource`, 128 slots (`GAME_RESOURCE_COUNT`) that the field, the actors and the scripts refer to by number.

On the console, all of a scene's resources lived in one area of 16 MiB. A slot was an extent of that area, a load went to the first free byte, and a reset from a slot onward moved that byte back. In the module each slot owns an allocation of its own, made with `x1_resource_alloc` in the scene scope `x1 resources` (`port/x1_resource.c`), 64-byte aligned and zero. A reset frees the allocations of the slots it clears. `x1_resource_mem_close` closes the whole scope, after releasing the model twins and the movie memory registered in it.

### What the table still counts

The sizes in the table stay those of the console, in the console's bytes: the size of the area given at initialisation (`x1_GameResourceInit`), the size of each resource rounded up to 64 bytes with its header (16 bytes for a model of `.lex`, `.xtx` and `.jnt` files, 96 bytes for a map of `.lex`, `.xtx`, `.id` and think file), and the free rest in the first free slot. Code that compares these numbers decides as it did on the console. Memory itself sets no limit. A resource that would not have fitted is loaded all the same, and the event is counted with `x1_resource_limit_note`, which logs a warning on the channel `x1` and increments `x1_resource_limit_count`. The cases are a load or a block larger than the free rest, a slot that grows beyond the free space behind it, and a borrow that does not fit.

### Loading

The resource types (`enum ResourceType` of `include/main/res_get_path.h`) are an actor model, a map, a motion pack by id or by name, a model without joints, a plain file, an effect, a joint file, an enemy preset, a raw block, a small movie and a texture. A load through `x1_RES_loadFile` or `x1_RES_loadFileName` runs the type's loader twice: once to measure the bytes, then into a block of that size. On the console the loader got the free end of the area and simply ran. In the module the loader is always a function. A number in its place is logged as an error.

Slots keep their blocks across a battle. On the console, loading the same scene again put each file at the address it had before, because each slot sat at the sum of the sizes before it. The field relies on that after a battle: it reloads the scene's resources and then restores the actors saved before the battle, whose model, texture and motion pointers name those addresses. So when a reset in a resource script empties a slot, its block is kept, and when the slot is loaded again with a block of the same size it gets its old block back (`recycle_take`). The pointers stay valid. A kept block goes when its slot is loaded with another size, or when a reset outside a script empties the slot.

A slot behind the first free one has no place in the console's area. The console loaded it to address 0. Here the load is refused, logged and reported as entry B1 of the defect register: three rooms whose script loads a motion that is not on the disc, so the slot after it never gets an address.

The main functions:

| Function | Purpose |
| --- | --- |
| `x1_GameResourceInit(unused, size)` | Frees everything and sets up the table for an area of `size` bytes |
| `x1_GameResourceReset(slot)` | Frees `slot` and every slot after it, merges their sizes into `slot`, clears the enemy sound banks. A slot outside the table is refused and logged, where the console wrote outside the table |
| `x1_GameResourceAlloc(size)`, `x1_GameResourceRealloc` | A raw block from the first free slot, and its growth. A block that grows is a new allocation with the old contents |
| `x1_GameResourceSearch`, `x1_GameResourceGetIndex`, `x1_GameResourceName` | Find a slot by type and key or by address, and the name of its file |
| `x1_GameResourceGetFreeAddr`, `x1_GameResourceGetFreeSize` | The work block: a block of the area's size that no resource shares. The console returned the free end of the area |
| `x1_GameResourceWorkAlloc(size)`, `x1_GameResourceWorkReload` | A block for a screen that borrows the free part of the area (the menu, a shop, the terminal). When the borrow does not fit, the reload flag is set and `x1_GameResourceWorkReload` loads the scene again, as the console did because the borrow had written over resources |
| `x1_GameResourceDump` | Prints a page of the table with the debug font. The first number of a row is the slot's place in the console's area |

`x1_resource_options.reload_after_borrow` decides whether that reload happens. It is on by default, as on the console. In the module the borrowed block never damages a resource, so code can turn the reload off. It is a variable, not a setting.

The table can also be looked at while the game runs, in the debug panel "Resource table" (see [debug tools of Episode I](debug-tools.md)).

### Scene resource scripts

`x1_GameResourceLoad(scene_id)` reads the scene's resource script, a text of at most 0x800 bytes that starts with `#scn` and ends with `#end`. Each line is a slot number, a command name and its arguments. A line that starts with `;` is a comment. The commands, as the table `command` names them:

| Group | Commands |
| --- | --- |
| Slots and scripts | `reset`, `script`, `dummy`, `disk`, `save` |
| Models and maps | `loadmap`, `loadact`, `loadface`, `loadmot`, `loadtex`, `loadene` |
| Effects and movies | `loadeffect`, `loadmovie`, `mpeg2`, `mpeg2_btl`, `mpeg2_nofade` |
| Sound | `loadse`, `loadsmd`, `enese`, `npcse` |
| Player and battle | `player`, `player_lock`, `event_btl` |

Three behaviours of the console that would read past the script are bounded:

- a script longer than the buffer is refused, where the console read it over the data behind the buffer
- a script whose text ends without `#end` stops at the end of the text or of the buffer
- a line that starts with `#` and is not `#end` is skipped, where the console stayed on it for ever (no script on the disc has one)

`x1_GameResourcePreLoad(scene)` starts reading the script and the scene archive ahead of time, in the background. `x1_GameResourceLoad` then waits until those reads are complete before it uses them. On the console that wait was left to the caller.

### Scene archives

A scene can have an archive: the script's path with the extension `a` (`data\scene\*.a`), holding the files the script loads, in load order, so that the scene's files come in one read. It starts with the size of its table in bytes and one end offset for each entry, and the entries start at the first 64-byte boundary behind the table. Some entries are packed with the game's ARX format (see [disc conversion](conversion.md#the-packed-format)).

The console read the archive to the top of memory. The module reads it whole into an allocation of the resource scope (`scene_archive_read`). While an archive is open, the loaders take the next entry from it instead of reading a file (`next_arc_size`). A packed entry is expanded with `x1_xglArxExtractBounded`, a plain one is copied. An entry that does not lie inside the archive or does not fit its block is logged, and the archive is closed. After the last entry the archive closes, and later loads read their own files. For each model and texture set member, the loader registers the twin of `twin:<archive>#<member>` (see [rendering](rendering.md#twins-of-models-and-texture-sets)).

`x1_RES_arcOpen`, `x1_RES_arcLeft`, `x1_RES_arcNext` and `x1_RES_arcClose` are the archive reader by itself, for tools and tests.

## The card game's files

The card game (overlay 10) read every file of `data\carddata` to an address written in its code and drew from those addresses. `port/x1_card_files.c` gives each file an allocation of its own size instead, rounded up to whole sectors as the file layer reads, 64-byte aligned, in an overlay scope `x1 card files` that lives while the card game runs. The code finds the data again by the name it read the file under (`x1_card_file`), and names compare without regard to case. Up to 512 files can be loaded at once. An address inside a file becomes the file's data plus the offset.

| Function | Purpose |
| --- | --- |
| `x1_card_file_load(name)` | Reads `data\carddata\<name>`, replacing an earlier load of the same name, and registers the twins: the model of a `.lex`, the texture set of a `.xtx`, and for a `.bin` file every texture set of the chain it holds |
| `x1_card_file`, `x1_card_file_size`, `x1_card_file_drop` | The data, the size, and freeing one file |
| `x1_card_files_release` | Frees every file and its twins when the card game ends |
| `x1_card_atac_overlap`, `x1_card_set_atac_overlap` | Whether the card game reproduces the console's overlapping load of its two attack effect files. On by default, off when the option `game.x1.fix.card_attack_palette` is on |

See [minigames](minigames.md) for the card game and [options and the defect register](options-and-defects.md) for the option.

## Limits

- The first-free-slot rule of the console stays: a slot behind the first free one is not loaded (B1).
- The packs hold expanded files, so a caller that asks for the stored packed bytes gets the expanded data and must take it as it is.
- The game's clock follows the host's local time.

## How it is checked

Tests against the user's converted main pack check the return values and callback events of synchronous and queued reads, the streams, the clock, the expander of packed data, the resource table on its allocations, resets, the archive reader and scene scripts, and that every model and map of two scenes has its twins registered. A round trip through the overlays compares the table's slots and free size after every round. See [automated checks](../guide/checks.md).
