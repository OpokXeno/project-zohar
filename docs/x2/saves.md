# Saves

Episode II saves and loads its progress through its own save screens and its own memory card module, as on the console. The module keeps both and replaces only what lies under them. The memory card that the game talks to is a view of save stores, folders of numbered slot files in the user's data folder that the base's save module manages. The game also looks at Episode I's saves, as the original looked at Episode I's save folder on the card.

What is saved is one record, the save image of 0x5160 bytes, written and read byte for byte as the console wrote it ([the save block](save-block.md)). The stores, their slot files and backups, and the console's card formats are described in [saves (zsv)](../base/saves.md).

[← Back to the index](README.md)

## The save screens

The screens are game code of Episode II in `games/x2/src/main/save_screen.c`. `x2_MenuFileMain` runs the save and load screens, and `x2_configScreenRun` runs the configuration screen. The save UI is a state machine with a mode (save or load) and one state for each step the player sees: choose the card, scan the slots, browse the list with its thumbnails, confirm, write or read, and show the result. The list shows 20 slots, and each slot shows the thumbnail, the leader's id and level, the party's seven row values, the play time and the place.

The screens talk to the card with requests. `x2_xglMcRequest` in `xgl_mc_request.c` queues a request in a queue of 16 entries and runs one step of the card's state machine. The commands are free space, exist, list, load, save, create, format, check old data and unformat. A request gives its result through a pointer and calls a callback for each entry of a list or a scan. The slot scan reads each slot's image and accepts it when its checksum matches and its version marker is 0xC8 (200). Anything else is shown as a damaged slot ([the save block](save-block.md#version-and-checksum)).

### The thumbnail

When a save starts, the screen encodes an 88 by 77 thumbnail of the frame as a JPEG with 4:4:4 sampling. It starts at quality 100 and lowers the quality by 25 until the result fits in the thumbnail block of 0x1000 bytes. The thumbnail block is part of the image, and the list decodes it for each slot (`x2_saveSlotFromData`).

Above the original internal resolution the slot windows draw a sharper picture where the slot has one (`port/x2_save_picture.c`, see [the picture of a save](../base/saves.md#the-picture-of-a-save)): the whole 4:3 picture (the middle of a wide one) at the size of the 88 x 77 rectangle at the internal resolution. It is taken after the game encodes its thumbnail, at a save screen's start and in the autosave, and written beside the image that holds that thumbnail. `save_record_from_data` loads it for each record (record r is store slot r + 1, the autosave row the autosave slot). At the original resolution nothing is taken or drawn.

`x2_GameSaveScreenOpen(anywhere)` (`game_data.c`) opens the save screen. A save point uses 0 and its saves are the original's. The menu's Save card (the setting `saves.save_anywhere`) and the debug action `x2.save` use 1 (`x2_saveKeepPosition`): their images, like the autosave's, enter the place at the party's stored position (entry key -2 with the position in the party record), so a load puts the party where it stood.

### The autosave row

The save and load screens show the autosave slot as the first row, above slot 1 (`save_screen.c`). It has a yellow frame and its AUTOSAVE label and age in gold, and it is only loaded from: on the save screen it buzzes and reads "Autosave: load only". The image is `x2_saveWriteImage`'s with the entry key -2 and the party's position, so a load enters the place at the party's stored position: `game_data.c` ends the load there instead of at the save point. The game's own saves still load at the save point. The file is `autosave.zsav` in the store's folder. The texts of the row, and the help line of the menu's Save card (`save_anywhere_menu_help`), are entries of the game's text table `games/x2/text/main.en.txt` (`autosave_*`), English whatever the interface language, like every text drawn inside the game.

## The card is a set of save stores

The memory card library of the console is replaced by `engine/zgs_card.h`, which every game module can use. The card it presents is made of save stores: one formatted card with free space in port 0 and an empty port 1. A game describes the kinds of save folder its card can hold, each kind a family: a base name, the store that holds its saves and the other files of a folder. The library keeps the asynchronous shape of the original. A call does its work at once and holds its result, and `zgs_card_sync` hands it over when the game's state machine asks.

A save folder of a family is its base name and the two digits of a slot, and it exists when the slot holds a save. Inside it, the file with the folder's own name is the save block, the slot's payload. The other files are the icons that the console's own browser showed. They are accepted when written and dropped, and a folder lists them with the size the family gives, so that a game that looks for them finds them. Reading one fails as a missing file.

Episode II's card (`cardFamilies` in `src/main/xgl_mc_request.c`) has three families.

| Family | Base name | Store | Rule |
| --- | --- | --- | --- |
| Its own saves | `/BASLUS-20892Xeno2` (or `/BISLPS-25368Xeno2` on Japanese data) | `x2_saves_store` | Read and written. Five side files: `icon.sys` (0x3C4 bytes), the system, copy and delete icons, and a dummy file |
| Episode I's saves | `/BASLUS-20469Xeno` (or `/BISLPS-29002Xeno` on Japanese data) | `x2_saves_episode1_store` | Read only |
| Saves of the other release of Episode I | `/BISLPS-29005Xeno` | `x2_saves_no_store`, always null | Read only, always empty |

The card reports 0x10000 kilobytes free. A read or write that fails goes to the base's problem report (`zdbg_report_save_failed`).

## The stores

`port/x2_saves.c` opens the stores the first time the game asks, once per run, so that a folder that cannot be used does not start working between two frames.

- **Its own store** has 100 slots (the game's 100 save numbers), the game id `x2` and the label of the program of the game's data as the data set (`ZGameRunArgs.program`, set with `x2_saves_set_program`). Both discs of a release carry one program and share it, and so does every variant of that program. The store of the North American program, `SLUS-20892`, is in `x2/saves` under the user data folder. The store of the Japanese program, `SLPS-25368` (or another program started with `--start-unsupported`), is in `x2/saves-<program>` (for example `x2/saves-SLPS-25368`), so neither program reads the other's saves.
- **Episode I's store** is opened read-only with 99 slots and game id `x1`: `x1/saves` (`SLUS-20469`) for the North American program, and `x1/saves-SLPS-29002` (`SLPS-29002`) for the Japanese program. Nothing is written to it. Other programs get no Episode I store.
- When a folder cannot be used, the store is null and the game sees no memory card.

`x2_saves_set_stores` gives the module other stores for tests, and null returns it to the user's data folders. Where the user data folder lies is decided by the program option `--data-dir` ([running the program](../guide/running.md)).

## The check for Episode I's saves

The configuration screen of a new game checks the card for old data. It asks both ports for a scan of the families (the request `MC_REQ_CHECK_OLD`) and gets a callback for each entry. `x2_configOldDataCallback` turns the callback into notice bits: an Episode I save was found (code 0), a save of Episode I Reloaded, the other release of the first game, was found (code 1), or, for code 2, two marker bytes of a file set the kind bits and a flag. A found save raises the maxima the screen shows (`x2_oldDataMaximaRaise`), and the screen shows a notice before the player goes on. Only the family of Episode I's store has saves here, because the other family has no store.

## At the start

The logos check the card before the title. `src/ov02/logo.c` asks both ports for their free space and the number of saves. A port with no save of the game and less than 34 KB free gets a message: no card, not enough room on slot 1, on slot 2 or on both, or the prompt to insert a card with 34 KB free.

## Importing and exporting console saves

The launcher's page Import and export saves brings Episode II's saves over from the console and takes them back, through the base's transfer of saves ([where import and export happen](../base/saves.md#where-import-and-export-happen)). `games/x2/port/x2_save_card.c` gives it what is specific to Episode II (`x2_save_transfer`).

On a card, each save lives in a folder named `BASLUS-20892Xeno2` and the two digits of its number, 01 to 20 as the save screen shows them, the same number as its slot in the store. Inside, the save image is the file with the folder's own name. The other files are those the game writes when it saves (`xgl_mc_request.c`): the create request writes `system.ico`, `copy.ico`, `delete.ico` and `dummy.bin`, then the save request writes the image and `icon.sys`.

| Function | What it does |
| --- | --- |
| `x2_save_card_block_check` | Checks an image as the slot scan does: the size 0x5160, the marker 200 and the checksum (`x2_save_card_checksum`, every byte weighted by its position from 1 plus 0x793, the checksum's own eight bytes counted as zero) |
| `x2_save_card_folder_files` | The files of a folder for an export, from the bytes of the disc file `carddata.bin`, which the save screen loads whole. The file starts with a table of 16 offsets and holds `icon.sys` at 0x40. Each icon spans two offsets of the table, its start rounded up to 64 bytes, from the header's size rounded the same way. A table whose fourth offset is zero has `system.ico` alone and no dummy file. `dummy.bin` fills the folder to 0x42400 bytes, counting each icon rounded up to 1 KiB, with the bytes of the buffer's start |

Before the create request, the save screen writes the save's number and its play time into the buffer's `icon.sys` (`xglMcSetEntryNumbers`), so they appear in the browser's title: two full-width digits for the number, the hours and minutes of play. The play time is the image's own, with its days counted into hours and capped at 99:59 (`PartyTimeDispChange`). The export writes them the same way, and because the dummy file is taken from the buffer's start, it carries them too.

## Limits

- One formatted card in port 0. Port 1 is always empty.
- Saves are read and written only through the card's families.

## How it is checked

`test_x2_save_card` builds an image and a `carddata.bin` of its own: it checks the image check, the files of a folder with the number and the play time in `icon.sys` (under ten hours, past 99 hours), a table with one icon, and the way from a slot to a `.psu` file or a card image and back into an empty store. The console's card formats are covered by `test_zsv_card` and the save store tests of the base ([saves (zsv)](../base/saves.md)). The save image's size is a compile-time check (`_Static_assert` on `sizeof(struct x2_SaveData)`).
