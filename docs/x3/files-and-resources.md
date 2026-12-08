# Files and resources

Episode III reads every file it needs by a path, as the original read its discs. The module keeps the game's own file layer, three-channel read queue, event read ring and `Xc` resource loader, and places the converted data packs under them. The repository holds no game data. The user converts each disc once ([disc conversion](conversion.md)), and the program plays from the packs.

[← Back to Episode III](README.md)

## Where the files come from

The converter writes three packs of the game's files and three packs of decoded pictures, fonts and models.

| Pack | Holds | Entry tag |
| --- | --- | --- |
| `main.zpk` | The common archive group (group 0, pieces 00 to 02), which is the same on both discs | 0 |
| `disc1.zpk` | The files only disc 1 has (group 1, pieces 10 to 13), the first half of the story | 1 |
| `disc2.zpk` | The files only disc 2 has (group 2, pieces 20 to 23), the second half of the story | 2 |
| `render.zpk` | Twins decoded from `main.zpk`: fonts, picture sheets, model textures, models and effects | 0 |
| `render1.zpk` | Twins decoded from `disc1.zpk`, mainly the models and textures inside its event packs | 0 for twins, 1 for path entries and `.twins1` |
| `render2.zpk` | Twins decoded from `disc2.zpk`, mainly the models and textures inside its event packs | 0 for twins, 2 for path entries and `.twins2` |

A path in the file system is a key of the mounted packs, spelled as the game spells it with a backslash between folders (`snd\dat\Master.dap`, `mnu\us\window0.xtx`, `cf\us\7000.sb`). Unlike Episode I and Episode II, Episode III's disc archives store no files packed at the archive level: the game unpacks its own `Xc` containers at run time, so the converter writes every file's bytes unchanged into the packs. Movies (`.sfd`), sound streams (`.adx`), packed event archives (`.xep`) and images (`.jpg`, `.png`) are stored uncompressed in the packs (`ZPK_ENTRY_RAW`), because their coding leaves nothing to gain from a second compression. The project data pack `x3.project.zpk` holds the program's text tables (`text\main.en.txt` and `text\ov04.en.txt`). [Packs and the file system](../base/files.md) explains the pack format and mounts.

## Two discs in one file system

On the console the game asked for the disc it needed and showed the disc change screen until the player inserted it. Both discs held the common group and the program under each disc's product code (`SLUS_213.89` and `SLUS_214.17`), so the game could start from either. The module keeps that rule and replaces the drive with the converted packs.

The entries of `disc1.zpk` and `disc2.zpk` carry their disc's number as a tag, and `app/disc_packs.cpp` mounts `render1.zpk` beside `disc1.zpk` and `render2.zpk` beside `disc2.zpk`. The file system shows an entry when its tag is 0 or matches the disc selected with `zfs_set_disc`. The module manages disc visibility in `port/x3_files.c`:

- Each data pack holds the directory piece of its group as a mark: `.disc0` in `main.zpk`, `.disc1` in `disc1.zpk` and `.disc2` in `disc2.zpk`. Each disc's render pack holds a matching mark, `.twins1` in `render1.zpk` and `.twins2` in `render2.zpk`.
- `x3_files_refresh_discs` makes every disc visible first (`ZFS_DISC_ALL`) and then checks whether each disc has both its data mark and its twin mark mounted (`.disc1` with `.twins1`, `.disc2` with `.twins2`). When both discs are present, every entry stays visible. When only one disc is present, `zfs_set_disc` restricts visibility to that disc. Changes to the converted set are logged on channel `x3.cd`.
- `x3_xglCdDiskCheck` (`src/main/xgl_cd.c`) answers from `x3_files_discs()`: `CD_DISC_FLAG_ARC10` (1) for disc 1, `CD_DISC_FLAG_ARC20` (2) for disc 2, `CD_DISC_FLAGS_BOTH` (3) when both discs are converted, and `CD_CHECK_UNSUPPORTED` (-1) when none is converted.
- `x3_xglCdArcReset`, which stands where the console re-read the archive directories after a disc change, calls `x3_files_refresh_discs` again.
- `x3_files_set_disc_service`, `x3_files_look_for_discs` and `x3_files_wait_for_disc` connect the file module to the program's disc-polling service.

A player who has converted only one disc sees the common files and that disc's half of the story. When the story needs the other disc, or when the synopsis screen checks `storyProgress` (`< 0xF0` asks for disc 1, `>= 0xF0` asks for disc 2), `x3_discChangeScreenRun` (`src/main/game_movie.c`) loads `diskchg.bin` and waits in a loop on `x3_xglCdDiskCheck`. Data Mode (`src/main/dataMode.c`) also checks `x3_xglCdDiskCheck` before replaying events. With both discs converted, the disc change screen never appears.

## The file layer

`src/main/xgl_cd.c` is the game's file layer on top of `zfs`. It keeps the original's calls, return values, sector-rounded sizes and callback events, because the rest of the game relies on them.

- **Names.** `xglCdOpenFile` drops a leading `data\`, turns every `/` into `\` unless the name begins with `\` (in which case the leading backslash is skipped), and compares against the mounted packs byte by byte so case must match. It records the path of the last lookup (`x3_xglCdLookupName`). Sizes are rounded up to 2,048-byte sectors (`CD_SECTOR_BYTES`).
- **Reads.** `x3_xglCdReadFile` and `x3_xglCdReadFilePart` run synchronous reads (`CD_READ_SYNC`, plus `CD_READ_WHILE_BUSY` while another read is active) or asynchronous reads (`CD_READ_ASYNC`, run on the file system's worker threads and polled by `x3_xglCdServiceRead`). Callbacks receive `CD_EVENT_LOOKUP`, `CD_EVENT_SIZE`, `CD_EVENT_PROGRESS`, `CD_EVENT_PROGRESS_ASYNC`, `CD_EVENT_DONE` and `CD_EVENT_READ_ERROR`. The request queue holds all 128 entries (`CD_QUEUE_SIZE`), matching the original's wrap mask `0x7F` where the original only named 32. Reads past the end of a file zero-fill the remainder of the last sector (`clear_sector_tail`). `x3_xglCdSetReadDelay` holds queued reads for a number of ticks of the file service.
- **Buffer tracking and texture sets.** A read starting at offset 0 records the buffer's game path through `zgs_loaded_note` so loaders that later meet bytes by address know which file they came from. It also releases any texture sets previously loaded in that address range (`x3_picture_set_release_range`) and, when the path ends with `.xtx`, loads the new texture set's twin (`x3_picture_set_load`).
- **Streams.** `x3_xglCdOpenStream` opens a `ZfsFile` directly by path for the movie player and ADX sound streams ([movies](movies.md), [sound](sound.md)).
- **Clock.** `x3_xglClockRead`, `x3_xglClockReadBcd`, `x3_xglClockDayTime2UInt` and `x3_xglClockUInt2DayTime` read the host wall clock every 10 ticks of the file service (`CD_CLOCK_READ_INTERVAL`) in the console's year-2000 calendar.
- **Overlays.** `x3_xglCdLoadOverlay` tracks the current overlay number and calls `x3_overlay_load` ([start-up](start-up-and-code-overlays.md#code-overlays-in-one-program)).

### The three-channel read queue and the event read ring

Two higher-level readers sit on top of `xgl_cd.c`:

- **Three-channel read queue (`src/main/xglCdReadQueue.c`).** Holds three FIFO channels (0, 1 and 2) of 64 `CdFileRequest` entries each. `x3_xglCdReadQueueService` dispatches queued reads in priority order: channel 2 first, then channel 0, then channel 1. `x3_xglCdReadRecordAllocate` allocates a sector-aligned block from the 18 MiB upper-memory pool (`x3_poolBlockAlloc`), and `x3_xglCdWaitQueueDrain` pumps the queue until the requested channel (or channel 3 for all channels) is empty.
- **Event read ring (`src/main/xglCdReadRing.c`).** Streams the clusters of an event file (`.xev`) through four ring buffers (`x3_gXevDesc.ringEntry[0..3]`). Each slot reads in two stages: first a `0x800`-byte cluster header read (`x3_xglCdIssueSlotRead`), then the complete cluster payload (`x3_xglCdServiceSlotRead`), advancing `readOffset` and wrapping back to the first cluster at the end of the cluster region.

## Resource keys and XC containers

Unlike Episode II's stem-based file sets, Episode III addresses most of its assets through 32-bit resource keys in `src/main/xc_decode.c`. The table `x3_gXcKeyRecords` lists 38 (`0x26`) key tables. The high bits masked by `0x7FFF0000` select the table, and the low 16 bits (`0xFFFF`) index an entry in that table. The tables cover field and battle maps (`mdl\map\cf\*.map`, `mdl\map\bat\*.map`), characters, NPCs, objects, enemies, E.S. units and weapons (`.chr`, `.wpn`, `.chp`), portraits (`.xtx`), motion packs (`.sme`), effects (`.esp`), sound banks and ADX streams (`.dat`, `.dap`, `.adx`), scripts (`.sb`), events, movies, menus, JPEG images and HaKox minigame files (`mg1\`).

`x3_xcKeyBuildFilePath` and `x3_xcKeyBuildNamedPath` assemble a game path from the table's folder prefix, the two-letter language folder when the record's `appendText` flag is set, the entry name (or caller-supplied stem) and the record's suffix. The language folder comes from `x3_xcLanguageFolder`, which calls `x3_xglGetLanguageCode` (`src/main/xglDebugFile.c`). That table holds `jp`, `jp`, `us`, `en`, `de`, `fr`, `it`, `es`, `zh` and `ko`, and default setting 0 selects entry 2 (`us`, producing `us\`). `x3_xcLoadFile` and `x3_xcLoadToPool` submit reads for a key on the three-channel queue, and `x3_xcTagBlockAndNotify` tags each pool block's word 0 with its resource key upon completion so later requests find already-loaded assets in the pool without reading them again.

### XC compression

Data containers carry an `Xc` envelope (`magic` `0x6358`, 16-bit version, unpacked size, stored size, section count and an optional `"Xp"` tag followed by `0x30` bytes of null-terminated section names). The payload starts at offset `0x40` for named containers and at `0x10` for unnamed ones. `x3_xcBlockDecode` (`src/main/xc_decode.c`) unpacks a container according to its version:

| Version | Decoder | Form |
| --- | --- | --- |
| `0x0001` | `x3_xcStreamCopy` | Stored uncompressed |
| `0x0101`, `0x0201` | `x3_xcDecodeLzShortStream`, `x3_xcDecodeLz12BitB` | LZ with 12-bit back-offsets (not used on the released discs) |
| `0x0301` | `x3_xcDecodeLzLongStream` | LZ with 16-bit back-offsets (used by `.xep` event packs) |
| `0x0401` | `x3_xcDecodeLzTwoBitStream` | LZ with two copy forms selected by a second flag bit (used by field `.map` files) |

An unpacked named payload begins with one `(offset, size)` pair of 32-bit words per section, locating sections such as `pxy` (model), `txy` (textures), `esp` (effects), collision data or motion data. [Disc conversion](conversion.md#the-xc-container) describes the container format and bounds checks in detail.

## The resource list of a place

A place has a four-digit decimal number `NNNN`. When entering a place, `x3_gameIdFileLoad` (`src/main/stageState.c`) reads its resource list on channel 2 into a 2,048-byte buffer (`x3_gGameIdFileBuffer`), trying the language-folder path `cf\<code>\NNNN.t` (key `0x01020000`) first and falling back to `cf\NNNN.t` (key `0x01030000`). The completion handler `x3_stateBlockCdReadDone` appends a terminating `$` marker at the end of the buffer, parses the list with `x3_sceneListParse` (`src/main/sceneResourceList.c`) and immediately queues the map container into slot 0 (`x3_sceneSlotLoadRequest`, later unpacked by `x3_slotZeroLoadDecode`).

`x3_sceneListParse` ignores empty lines and `#` comments until a line starting with `$`, dispatching each line's first word through `x3_gSceneCommandTable`:

| Command | What it adds |
| --- | --- |
| `map <mode> <name>` | The scene kind (`0` to `6`, or one of the letters `TDBERMG`) and the map key in table `0x01000000` |
| `act <name>` | An actor model key (searched across the character, NPC, object, enemy and E.S. tables) and its paired motion pack key (`.sme`) |
| `ene <name>` | An enemy model key and up to two paired motion pack keys |
| `mdl <name>` | An object, miscellaneous or packed model key |
| `mot <name>` | A standalone motion pack key |
| `effect <name>` | An effect file index resolved by `x3_srsParseEffectFileName` |
| `event <name>` | The event name of the place |
| `mapse <C\|L> <name>` | A sound bank list name, common (`C`) or local (`L`) |

`x3_sceneListSubmitKeys` submits every model, enemy, motion and effect key to the 18 MiB upper-memory pool (`src/main/poolBlock.c`), skipping keys already queued or tagged in the pool.

### The place's script

`x3_sbPlaceScriptLoad` (`src/main/sbNativeOwners.c`) builds the place script path through key `0x06000000` (`cf\<code>\NNNN.sb`, such as `cf\us\7000.sb`) and reads it into `x3_gSbPlaceScriptBuffer` ([the script machine](script-machine.md)). Unlike Episode II, Episode III has no separate language library file behind the script image: localized dialogue strings live directly inside the `.sb` file's string table ([text](text.md)).

### Decoded preview pictures

Screens that display JPEG files (such as the scene list previews `mnu\umn\<n>.jpg` in `src/main/sceneList.c`, decoded at 128 x 112 by `x3_xglJpegDecode`) read them through `x3_xglCdReadFile` and upload the decoded pixels to a `ZrImage` owned by the buffer address (`x3_picture_image` in `port/x3_picture.c`).

## The renderer's windows into texture files

The original's drawing code reads pictures from texture memory by a window: a base block, a buffer width, a pixel format and, for indexed pictures, a palette block. A picture sheet (`.xtx`) can upload one large 8-bit rectangle with palettes stored in its lower rows, read through many different palette blocks by menus and minigame screens. The converter lists those windows by file ([disc conversion](conversion.md#texture-windows)), and at run time `port/x3_draw.c` reports any window that a draw requests and no uploaded set holds on channel `x3.draw`.

## Limits

- File paths are limited to 256 bytes (`CD_PATH_MAX`), and queued request names in `xgl_cd.c` are limited to 107 bytes (`CD_REQUEST_NAME_BYTES` 0x6C including the terminator).
- Place resource lists (`cf\NNNN.t`) are read into a 2,048-byte buffer (`GAME_ID_FILE_BUFFER_SIZE`).
- A path that the mounted packs do not hold is a missing file. The detector `x3.file.missing` reports it ([debug tools](debug-tools.md#detectors)).

## How it is checked

`tests/test_x3_xc.cpp` tests all five `Xc` versions, malformed stream rejection, section tables and font twins on synthetic inputs, and on converted packs unpacks every `Xc` container and verifies both font twins. `tests/test_x3_model_twin.cpp` tests model decoding and checks every model twin across the converted packs. Every automated run exercises the file layer and read queues, and repository scans keep game data out of the program ([automated checks](../guide/checks.md)).
