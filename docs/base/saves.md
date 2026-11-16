# Saves

On the console, a game saved to a memory card, a small removable flash memory with a file system of its own. Each save was a folder on the card holding the game's save data and an icon. On a PC there is no card, and the program keeps saves as ordinary files. Players still have saves from the console, though, copied off their cards with save tools or kept by an emulator, and some want to carry a save made on the PC back to the console. The save module, `zsv`, serves both needs.

It has two parts. The **slot store** (header `base/include/zohar/zsv.h`, source `base/services/save/zsv.cpp`) keeps the program's own saves: numbered slots, one file each, in the user's data folder. The **card layer** (header `base/include/zohar/zsv_card.h`, sources `base/services/save/zsv_card.cpp` and `zsv_lzari.cpp`) reads the console's save formats into one common structure, writes a save back out in two of them, and checks card images. Neither part knows what a game's save data means: a game module hands the store its save block, the bytes the game wrote to the card, and decides what to import and export. How Episode I uses both is described in [Saves](../x1/saves.md), and the layout of its save block in [The save block](../x1/save-block.md).

[← Back to the index](README.md)

## The slot store

### Slots and stores

A store is a folder with a fixed number of slots. `zsv_store_open(folder, game_id, data_set_id, slot_count)` opens one and creates the folder if needed. `game_id` is the game module's id (at most 8 characters, such as `x1`). `data_set_id` (at most 16 characters) names the disc release the save block belongs to, because releases of one game may lay out their save data differently. `slot_count` is 1 to 999. The store is the same mechanism for all three games: each game opens its own store in its own folder.

As an example, Episode I keeps its slots in `x1/saves` inside the user data folder, with the data set of the disc release it supports. How the user data folder is found is described in [Running the program](../guide/running.md).

| Function | What it does |
| --- | --- |
| `zsv_store_open`, `zsv_store_close`, `zsv_slot_count` | Open and close a store, give its slot count |
| `zsv_slot_info(store, slot, out)` | Fills a `ZsvSlotInfo`: the slot's state, the payload size, the write time and whether the backup is what will be read |
| `zsv_slot_read(store, slot, block, size)` | Reads the save block. `size` must be its exact size |
| `zsv_slot_write(store, slot, block, size)` | Writes a save block of at most 16 MiB |
| `zsv_slot_delete(store, slot)` | Removes the slot file and its backup |

A slot's state is one of:

| State | Meaning |
| --- | --- |
| `ZSV_SLOT_ABSENT` | No slot file |
| `ZSV_SLOT_VALID` | A good slot file, or a damaged one with a good backup |
| `ZSV_SLOT_CORRUPT` | The slot file is damaged and the backup is damaged or missing |
| `ZSV_SLOT_OTHER_DATA_SET` | A whole, undamaged slot file of the same game written for another data set. It is not read |

### Writing without losing a save

A save is the one file a player cannot get back. The store is built so that no failure, whether a full disk, a crash or a power cut in the middle of a write, leaves a slot worse than it was.

Slot `n` lives in `slotNNN.zsav` (three digits), with `slotNNN.zsav.bak` as its backup and `slotNNN.zsav.tmp` while a write is in progress. `zsv_slot_write` writes the header and the block to the temporary file, flushes and closes it, and reads it back. Only a file that reads back valid replaces anything. The current slot file, if it is whole (valid, or valid for another data set), is renamed to the backup. Then the temporary file is renamed to the slot file. A damaged slot file never replaces a good backup, and a failed write leaves the slot as it was.

`zsv_slot_read` reads the slot file and, when it is damaged, falls back to the backup and logs a warning on the `save` channel. It returns `Z_ERROR_NOT_FOUND` for a missing slot, `Z_ERROR_CORRUPT` when both files are damaged, `Z_ERROR_UNSUPPORTED` for a slot of another data set and `Z_ERROR_FORMAT` when the block's size differs from the size asked for. A missing slot file counts as absent even when a backup exists.

A slot of another data set is kept, not overwritten blindly: a write to that slot moves it to the backup. A player who switches between disc releases does not lose the other release's save by saving once.

### The slot file

All values are little-endian. The header is 64 bytes:

| Offset | Size | Contents |
| --- | --- | --- |
| 0 | 4 | Magic `ZSV1` |
| 4 | 4 | Container version, 1 |
| 8 | 8 | Game id, zero padded |
| 16 | 16 | Data set id, zero padded |
| 32 | 8 | Write time, seconds since 1970 UTC |
| 40 | 4 | Payload size |
| 44 | 16 | XXH3-128 hash of the payload, in canonical byte order |
| 60 | 4 | Zero |
| 64 | | The payload: the game's save block exactly as the game wrote it |

A file counts as valid when its magic, version and game id are right, its payload size is at most 16 MiB, the whole payload is there and its hash matches. A file of another game id is treated as damaged. The payload is never changed, so a block taken from a console save and a block written by the program are the same bytes.

## The console's save formats

### Where these files come from

A player's console saves reach a PC in a few forms, made by the tools that exist for the console's memory cards:

- a **card image**, a copy of a whole memory card, page by page. Card readers, homebrew backup programs and emulators produce these. Emulators also use them as their virtual cards.
- a **folder card**, an emulator's virtual card kept as a folder on the host, one subfolder per save.
- a **single-save file**, one save folder packed into one file for sharing. `.psu` is a plain layout made by save managers. `.max` is a compressed layout made by a commercial save-transfer accessory.

The card layer reads all of these into one structure, so a game module's import code deals with one thing.

### The card structure

Every source reads into a `ZsvCard`: a list of save folders (`ZsvCardFolder`), each with a name, a mode, attributes, creation and modification times and its files (`ZsvCardFile`: name, mode, attributes, times, size and bytes). A folder or file whose data had an error the reader could not repair is marked `damaged`, so the caller can still list it and decide.

Times are `ZsvCardTime` values of the console's clock, which runs in Japan time (UTC+9). `zsv_card_time_from_unix` and `zsv_card_time_to_unix` convert to and from seconds since 1970 UTC.

`zsv_card_read(path, info, error)` recognises a source by its content, not its name, and `zsv_card_read_memory` does the same for bytes in memory (a card image, a `.psu` or a `.max` file). `ZsvCardReadInfo` reports what the source was, how many pages were repaired and how many could not be, how many entries were skipped, the result of a checksum for `.max` files and a message. `zsv_card_folder_count`, `zsv_card_folder` and `zsv_card_folder_file` walk the result. Everything belongs to the card until `zsv_card_free`.

| Format | `ZSV_CARD_` | Read | Written |
| --- | --- | --- | --- |
| Card image with a spare area after each page | `IMAGE_ECC` | Yes, with error correction | Yes |
| Card image of the pages alone | `IMAGE_RAW` | Yes | Yes, into an existing image of this kind |
| Folder card on the host | `FOLDER` | Yes | No |
| `.psu` file | `PSU` | Yes | Yes |
| `.max` file | `MAX` | Yes | No |

### Card images

A card image holds the console's memory card file system. Its first page holds a superblock, which gives the geometry: the page size (512 or 1024 bytes), pages per cluster and per erase block, the number of clusters, where the allocation area and the root directory start, two backup blocks and a list of bad blocks. Files are chains of clusters recorded in a two-level allocation table: an indirect table names the clusters that hold the allocation table itself. Directories are lists of 512-byte entries. Because the reader takes everything from the superblock, cards larger than the standard 8 MB read the same way.

A real card stores, after each 512-byte page, a 16-byte spare area whose first 12 bytes are an error correction code: three bytes for each 128 bytes of the page, made of the parities of the columns of bits and of the bytes at offsets with a 0 and with a 1 in each offset bit, all inverted. The code finds and repairs one flipped bit in each 128 bytes, and detects two. Images made by dumping a card keep the spare areas, while some tools strip them. The file size tells the reader which kind it has.

The reader decodes every page with the code first. `zsv_card_ecc_compute` computes the code of 128 bytes and `zsv_card_ecc_repair` checks 128 bytes against their code, repairs one flipped bit of the data or of the code and returns -1 for an error it cannot repair. An image whose superblock is damaged, or reads differently after repair, is refused.

### Folder cards

A folder card is a folder of the host. Each subfolder is a save folder, or the folder itself is one when it has no subfolders. Hidden files and the files in which an emulator keeps its own notes about the card are skipped. Folders and files get their times from the host's file times.

### Single-save files

A `.psu` file holds one save folder: three entries (the folder, `.` and `..`), then each file as its directory entry followed by its data padded to 1024 bytes. It keeps the console's modes and times.

A `.max` file holds one save folder, compressed. Its header of `0x5C` bytes holds a magic text, a CRC-32 of the whole file, the folder's name, the name the save shows in the console's browser, the size of the compressed stream, the number of files and the size of the decoded body. The stream is compressed with LZARI, a published scheme from 1989 that combines LZSS back-references with adaptive arithmetic coding. `zsv_lzari.cpp` holds the decoder. The decoded body holds the files one after the other, each with its size and name. The format keeps no modes and no times, so the reader gives the folder and its files the console's usual modes for a save and the file's modification time (or the time of the read for a source in memory).

The reader checks the CRC-32 and reports the result in `checksum` (1 when it matches, -1 when it does not). A mismatch does not stop the read: the files are still decoded, with a note in the message, because the game module checks each save block by itself and a block may well be intact. A `.max` file whose decoded body would pass 64 MB is refused. The module never writes `.max` files.

## Writing to the console's formats

| Function | What it writes |
| --- | --- |
| `zsv_card_write_psu(path, folder)` | One save folder as a `.psu` file |
| `zsv_card_write_image(path, folder)` | One save folder into the card image at `path`, replacing a folder of the same name |

When the target of `zsv_card_write_image` does not exist, the module makes a new formatted 8 MB card with spare areas, in the layout the console's own formatter leaves: the superblock in cluster 0, the indirect table in cluster 8, the allocation table after it, the allocation area up to the two backup blocks at the end. An existing image keeps its own kind, with or without spare areas, and in an image with spare areas every page written gets its error correction code. An image whose file system has damage the reader cannot repair is refused with `Z_ERROR_CORRUPT`, and a card without room for the folder is left unchanged.

Both writers go through a temporary file that replaces the target only when it is complete, so a failed write leaves the target as it was. Folder and file names must be 1 to 31 printable characters, without a path separator, and not `.` or `..`. The writers write exactly the files the caller gives. They add no icon and no metadata of their own: a game module that exports a save builds the whole folder, icon files included.

## Checking a card image

`zsv_card_check_image(path, report)` and `zsv_card_check_image_memory` walk a card image the way a careful file system check would: every page's code, every chain from the root directory and every cluster marked used. `ZsvCardCheckReport` counts the pages with a wrong code, the clusters used, reached, reached twice and lost, the broken chains (chains that leave the card, loop, end on a free cluster or end too early), the folders and files, and names the first problem. The result is `Z_OK` when nothing is wrong and `Z_ERROR_CORRUPT` when something is.

## Where import and export happen

The program never touches a memory card format while a game runs. Import and export are explicit actions of the user, run outside the game:

- the launcher's saves screen lists the slots, imports the saves of a card image, folder card, `.psu` or `.max` file into the slots, and exports a slot as a `.psu` file or into a card image.
- the converter's `zconv saves` commands do the same from the command line, and add `list` (the save folders of a source) and `check` (a card image's consistency walk, or a `.max` file decoded whole with its checksum compared).

Both call the game module's import and export functions, which pick the game's save folders, check each save block, and build the folder to write, including the icon files taken from the game's data pack. How to use them is described in [Data packs and tools](../guide/data-packs-and-tools.md).

## Things to know before changing it

- Every source is treated as hostile. Each offset, count and chain is checked against limits (files up to 64 MiB, bounded folder and root directory sizes, sources up to 2 GiB), and a damaged source gives an error code, never a crash. Any new reader code must keep that rule.
- Every write of a file the user keeps (slot file, `.psu` file, card image) goes through a temporary file that replaces the target only when complete.
- The magic texts of the console's formats are stored in the program shifted by one letter and restored at run time, so that the console's name does not appear as a string in the program.
- Calls are for one thread at a time per store and per card.
- The module registers no settings. The folder, the game id, the data set and the slot count come from the caller.

## How it is checked

Unit tests write, damage and read back slot files, including the fall-back to the backup and the refusal of another game's save. The card tests build synthetic saves themselves, write them into new and existing card images with and without spare areas and as `.psu` files, build `.max` files with an encoder of their own, and feed truncated, bit-flipped and re-coded sources to every reader to check that each gives an error or a consistent card.
