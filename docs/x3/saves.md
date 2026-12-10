# Saves

Episode III saves and loads its progress through its own save screens and its own memory card module, as on the console. The module keeps both and replaces only what lies under them. The memory card that the game talks to is a view of save stores, folders of numbered slot files in the user's data folder that the base's save module manages. The game also looks at Episode II's saves for clear data, as the original looked at Episode II's save folder on the card.

What is saved is one record, the save image of `0x130B0` bytes, written and read byte for byte as the console wrote it ([the save block](save-block.md)). The stores, their slot files and backups, and the console's card formats are described in [saves (zsv)](../base/saves.md).

[← Back to Episode III](README.md)

## The save screens

The screens are game code of Episode III in `games/x3/src/main/saveScreen.c`. `x3_saveScreenRun` runs the save screen in one of its modes: saving from a terminal (mode 0, or mode 4 without the field backdrop fade), loading from the title, game over or Data Mode (mode 1), configuring a new game with the Episode II clear data check (mode 2), checking clear data alone (mode 3), and opening the options from the title's added `OPTIONS` entry (mode 5, `x3_saveScreenOptionsRun`, which reads and writes no save file).

The file list shows 50 slots, numbered 1 to 50 on screen (stored as save numbers `00` to `49`). Each occupied slot shows the thumbnail, the leader's name and level, the play time (capped at `999:59:59`), the party's money, the place name (up to two lines from `x3_saveScreenRecordTable`), and the clear mark when set. Up to five thumbnails around the cursor are cached in memory as the player scrolls (`x3_saveScreenStartPendingLoads`).

### No card slot choice and computer wording

Because the saves live in one save folder on a computer, the screen skips the original's memory card slot menu. `x3_saveScreenPortMenuUpdate` (for save and load) and `x3_savePortMenuUpdate` (for the Episode II clear data check) select port 0 on their first turn once the folder answers, and `x3_saveScreenDrawMenu` draws nothing. Any return to that step after an error sheet leaves the screen or goes back to the confirm dialog.

`x3_messageTextGet` in `games/x3/src/main/systemMessageTable.c` replaces 21 system messages that named the memory card, its slots, or the console controller with save-folder wording listed in `games/x3/include/x3_computer_messages.inc`. The replacement texts live in `games/x3/text/main.en.txt` ([text](text.md)), and messages that previously formatted a card slot number no longer take one.

| Index | Text id | Computer wording |
| --- | --- | --- |
| 422 | `save_pc_vibration` | Set controller vibration. |
| 602, 603 | `save_pc_folder` | Save folder |
| 605 | `save_pc_title_save` | Save |
| 606 | `save_pc_title_load` | Load |
| 608 | `save_pc_prepare_question` | Prepare the save folder? |
| 650, 651, 826 | `save_pc_checking_short` | Checking save data. |
| 652 | `save_pc_no_access` | Unable to access the save folder. |
| 653 | `save_pc_no_space` | Insufficient space in the save folder (requiring `%dKB` free) |
| 654 | `save_pc_folder_not_ready` | The save folder is not ready. |
| 655 | `save_pc_preparing` | Preparing the save folder, do not close the game |
| 656 | `save_pc_prepare_failed` | The save folder could not be prepared |
| 657 | `save_pc_checking` | Checking save data, do not close the game |
| 660 | `save_pc_creating` | Creating Xenosaga III save data. |
| 662 | `save_pc_loading_selected` | Loading selected data. |
| 663 | `save_pc_saving` | Saving, do not close the game |
| 664 | `save_pc_loading` | Loading data, do not close the game |
| 665 | `save_pc_save_failed` | Save failed, check the save folder and try again |
| 666 | `save_pc_load_failed` | Load failed, check the save folder and try again |

### Requests and slot verification

The screens talk to the card with requests through `x3_xglMcRequest` in `games/x3/src/main/xgl_mc_request.c`, which queues entries in a 16-entry ring and advances `x3_xglMcMain`. The commands are free space (1), exist (2), list (3), load (4), save (5), create (6), format (7), check old data (8), and unformat (9). After a read or write finishes, Episode III also lists the save folder to confirm that `icon.sys` of `0x3C4` bytes is present.

When a slot image is loaded for the list, `x3_saveScreenLoadFileRecord` checks its checksum with `x3_xglMcImageChecksum`. Any slot whose checksum does not match gets state 4 and is shown as damaged ([the save block](save-block.md#format-mark-and-checksum)).

### The thumbnail

When a save screen opens in save mode, `x3_saveScreenSetup` reduces the last finished 512 by 448 frame to 128 by 112 pixels with bilinear filtering (`saveThumbnailMakeCopy`) and encodes it as a 4:4:4 JPEG (`x3_saveThumbnailEncode`). Encoding starts at quality 75 and lowers quality by 25 until the result fits in the `0x1000`-byte thumbnail block (values of 0 or less encode at quality 10). The slot list draws each decoded 128 by 112 picture into an 80 by 70 rectangle (`x3_saveScreenDrawIcon`).

Above the original internal resolution, the slot windows draw a sharper picture where the slot has one (`games/x3/port/x3_save_picture.c`, see [the picture of a save](../base/saves.md#the-picture-of-a-save)): the middle 4:3 portion of a wide frame at the size of the 80 by 70 rectangle at the internal resolution. It is captured right after the JPEG thumbnail is encoded, both when the save screen opens and during an automatic save, and written as a section beside the save image in the slot file. `x3_saveThumbnailDecode` loads that picture for each slot, and `x3_saveScreenDestroy` releases them when the screen closes. At the original resolution nothing extra is captured or drawn.

### The automatic save

The game module exposes `x3_autosave_wait_reason` and `x3_autosave_write` (`games/x3/port/x3_autosave.c`) to the program's automatic save service.

`x3_autosave_wait_reason` returns null only when the player has control in a field place where the main menu or a save terminal would open: the play session is running with `LOOP_FLAG_SCENE_ENABLED`, the top routine on the step stack is `x3_gameMainPlayStep`, no place transition, battle, party switch, temporary scene, menu, or screen fade is active, and display model 0 exists with `MODEL_PLAYER_CONTROLLED` and player mode 0. Otherwise it returns one of seven localization keys (`x3.autosave.wait.not_field`, `leaving`, `battle`, `loading`, `menu`, `no_player`, `script`).

`x3_autosave_write` builds a complete `SaveImage` without disturbing the live copy in `x3_gSaveImage`. It saves `x3_gSaveImage` aside, encodes the 128 by 112 thumbnail from the last finished frame at quality 75 down by 25, captures the sharper picture beside it, packs the state with `x3_xglMcImagePack`, writes the image and picture section to `ZSV_SLOT_AUTOSAVE` (`autosave.zsav` in the store folder), releases the temporary picture, and restores `x3_gSaveImage`. Because every Episode III save stores the player's place and position in `StateSaveImage` and `x3_gameStartSavedPlacement` starts from that position, loading an automatic save needs no special placement path.

The title screen (`games/x3/src/ov01/title.c`) treats a valid automatic save as a save to continue from (`titleAutosaveFound`), moving the default cursor to Continue. `x3_last_save_disc` (`games/x3/port/x3_last_save.c`) also scans `ZSV_SLOT_AUTOSAVE` alongside the numbered slots so that when both discs are converted, the title displays the disc of the newest save (disc 2 when `storyProgress` is `0xF0` or higher, disc 1 otherwise).

### The autosave row

The in-game Save and Load screens (`games/x3/src/main/saveScreen.c`, modes 0 and 1) display the automatic save (`autosave.zsav`, `ZSV_SLOT_AUTOSAVE`) as row 0 above slot 1 whenever `x3_autosave_entry_shown` is nonzero. On entry, `save_auto_record_load` uses the `x3_autosave_*` helpers in `games/x3/port/x3_autosave.c` (`x3_autosave_entry_texts`, `x3_autosave_slot_state`, `x3_autosave_read` and `x3_autosave_age_text`, backed by the `autosave_*` entries in `games/x3/text/main.en.txt`) to load `saveAutoImage`, populate `saveAutoRecord` (empty state 1 when absent, damaged state 4 when corrupt or unreadable), decode its 128 by 112 thumbnail and sharper save picture via `x3_saveThumbnailDecode`, and format the save age shown on the row.

On the Load screen (mode 1), the default cursor starts on row 0 when `x3_autosave_newer_than` reports the automatic save is newer than the newest numbered slot, and confirming copies `saveAutoImage` directly into `x3_gSaveImage` without an extra card read. On the Save screen (mode 0), the autosave row is load-only: selecting it opens the locked-slot notice sheet (`saveAutoLocked`) and returns to the file list.

### Saving anywhere

When `saves.save_anywhere` is turned on (`x3_save_anywhere_on` in `games/x3/port/x3_autosave.c`), the field main menu (`games/x3/src/main/mainMenu.c`) appends a `Save` entry (`save_anywhere_menu_label` and `save_anywhere_menu_help` in `games/x3/text/main.en.txt`) to its top-level list whenever the player has normal field control (`x3_save_anywhere_field_ready`), outside tutorials, forced Database or Segment File openings, and temporary scenes (`LOOP_FLAG_SCENE_RETURN`). The row uses `PAGED_TABLE_KEY_FIXED_FRAME` so L2 and R2 page switching skips it, and the top-right page counter excludes it. Returning to the main page from Options refreshes the row immediately if the player toggled the setting.

Choosing `Save` sets `x3_gMainMenuSaveChosen` and closes the main menu cleanly. Once the menu's cross-fade back to the field finishes (`x3_slotTransitionFramesLeft() == 0`), `x3_gameMainPlayStep` in `games/x3/src/main/gameScene.c` opens `x3_saveScreenRun(0)` in the same camera and sound wrapper a save terminal uses (`terminalObject.c`), so `saveScreenBackdropFrame` renders a clean field frame for the thumbnail and `x3_xglMcImagePack` saves the player's current place and position.

## The card is a set of save stores

The console's memory card library is replaced by `engine/zgs_card.h`, presenting one formatted card in port 0 and an empty port 1. Each kind of save folder is a family with a base name, a backing store, and optional side files. Calls complete at once and `zgs_card_sync` hands the result back when `x3_xglMcMain` polls.

A save folder of a family is its base name followed by the two digits of a save number (`00` to `99`), and it exists when that slot holds a valid save. Inside the folder, the file with the folder's own name holds the save block. Side files (`icon.sys`, the three icon files, and `dummy.bin`) are accepted and discarded on write, listed with their configured sizes on directory scans, and reported as missing on read.

Episode III's card (`cardFamilies` in `games/x3/src/main/xgl_mc_request.c`) registers five families:

| Family | Base name | Store | Rule |
| --- | --- | --- | --- |
| Episode III saves | `/BASLUS-21389Xeno3` (or `/BISLPS-25640Xeno3` on Japanese data) | `x3_saves_store` | Read and written. Five side files: `icon.sys` (`0x3C4` bytes), `system.ico`, `copy.ico`, `delete.ico`, and `dummy.bin` |
| Episode II saves | `/BASLUS-20892Xeno2` (or `/BISLPS-25368Xeno2` on Japanese data) | `x3_saves_episode2_store` | Read only |
| Japanese Episode I saves | `/BISLPS-29002Xeno` | `x3_saves_no_store`, always null | Read only, always empty |
| Japanese Episode I Reloaded saves | `/BISLPS-29005Xeno` | `x3_saves_no_store`, always null | Read only, always empty |
| Japanese Episode II saves | `/BISLPS-25353` | `x3_saves_no_store`, always null | Read only, always empty |

The card reports `0x10000` kilobytes (64 MiB) free. A read or write failure is reported through `zdbg_report_save_failed` ([problems, detectors, stand-ins and the run report](../base/problems-and-reports.md)).

## The stores

`games/x3/port/x3_saves.c` opens the stores on first use, once per run, through `engine/zgs_saves.h` (`zgs_save_home_x3`).

- **Episode III's store** has 100 slots (matching the card module's 100 two-digit save numbers, `00` to `99`, of which the save screen exposes 50), game id `x3`, and the program label as data set (`ZGameRunArgs.program`, set via `x3_saves_set_program`). Both discs of a release share one store. For the North American program (`SLUS-21389`), the store lives in `x3/saves` under the user data folder. For the Japanese program (`SLPS-25640`) or another program, it lives in `x3/saves-<program>` (`x3/saves-SLPS-25640`), keeping saves from different releases separate.
- **Episode II's store** is opened read-only with 100 slots and game id `x2`: `x2/saves` (`SLUS-20892`) for the North American program, and `x2/saves-SLPS-25368` (`SLPS-25368`) for the Japanese program. Nothing is written to it. Other programs get no Episode II store.
- When a folder cannot be opened, the store pointer is null and the game sees no memory card.

`x3_saves_set_stores` overrides both stores for tests, and passing null restores the user data folders.

## The check for Episode II clear data

When starting a new game (mode 2 of the save screen), the screen offers to check for Episode II clear data. Accepting queues `MC_REQ_CHECK_OLD` (command 8) through `x3_saveSlotListUpdate`.

In `xgl_mc_request.c`, `MC_REQ_CHECK_OLD` starts directly at search mode 3 (`/BASLUS-20892Xeno2`), scanning the valid folders of `x3_saves_episode2_store` from the newest timestamp outward. For each Episode II save, it reads the image and tests byte `0x50E6` (`MC_OLD3_FLAG`, the map clear flag inside Episode II's party record). When that byte is nonzero, it reports `data[0] = 1` to `x3_saveCardRequestCallback`, which sets `clearDataFound`.

If clear data is found, `x3_saveBonusNoticeMenu` and `x3_saveBonusNoticeDraw` display the notice and set `x3_gEpisodeTwoBonusFlag = 1`. `x3_newGameStateReset` then grants the bonus item `(category 2, item 0x4D)`, and `x3_xglMcImagePack` saves the flag in `SaveImage.episodeTwoBonusFlag`. Loading a save preserves the flag in either direction: if the live flag is clear it takes the save's value, and if the live flag is already set it marks the loaded image too.

## At the start

Before the credit slides and title screen, `x3_mc_check` in `games/x3/src/ov01/logo.c` polls both ports until nine consecutive polls agree, queries free space (`MC_REQ_FREE_SPACE`), and counts existing saves (`MC_REQ_LIST`). If no card is ready, or if a ready card holds no saves and has less than 95 KB free, it prints the matching warning from `mnu\xx\devchk.txd` and lets the player continue or wait for a card. With a working store, port 0 reports `0x10000` KB free and the check passes without a prompt.

## Importing and exporting console saves

The launcher's page Import and export saves imports Episode III saves from console memory card formats and exports them back through the base's transfer layer ([where import and export happen](../base/saves.md#where-import-and-export-happen)). `games/x3/port/x3_save_card.c` supplies the Episode III descriptor (`x3_save_transfer`).

On a console card, each save lives in a folder named `BASLUS-21389Xeno3NN`, where `NN` is the two-digit save number `00` to `49` (displayed as 1 to 50 on the save screen, matching store slots `0` to `49`). Inside the folder, the file with the folder's own name holds the `0x130B0`-byte save image. The create request writes `system.ico`, `copy.ico`, `delete.ico`, and `dummy.bin`, and the save request writes the image and `icon.sys`.

| Function | What it does |
| --- | --- |
| `x3_save_card_checksum` | Computes the 64-bit checksum of a `0x130B0`-byte save image as `x3_xglMcImageChecksum` does |
| `x3_save_card_block_check` | Validates an image before import or export: size `0x130B0`, `formatMark == 1` at offset `0x00`, and a matching checksum at offset `0x08` |
| `x3_save_card_folder_files` | Builds the exported folder files from `mnu\us\icon.bin` inside `main.zpk` (loaded into a `0x42000`-byte zero-padded buffer). The file starts with 16 little-endian 32-bit offsets followed by `icon.sys` (`0x3C4` bytes) at `0x40`. Each icon spans two consecutive offsets from `offsets[1]` onward (starts rounded up to 64 bytes, relative to `offsets[0]` rounded up to 64 bytes). If `offsets[3]` is zero (as in the retail `mnu\us\icon.bin`, where all three icon names point to `system.ico`), only `system.ico` is emitted with no dummy file. Otherwise `dummy.bin` pads the folder to `0x42400` bytes (counting each icon rounded up to 1 KiB) using bytes from the start of the buffer |

Before exporting, `x3_save_card_folder_files` writes `slot + 1` as two full-width Shift-JIS digits into character positions 14 and 15 of the `icon.sys` title (`0x40 + 0xC0`), matching `x3_xglMcSetIconTitle`. On the in-game save screen, `x3_saveScreenBuildIconTitle` also appends the leader's name, two-digit level, and clear word to `icon.sys`. On export, those trailing characters remain as the template in `mnu\us\icon.bin` holds them.

## Limits

- One formatted card in port 0. Port 1 is always empty.
- The store holds 100 slots (`00` to `99`), matching the card layer, while the save screen and console card transfer use slots `00` to `49` (displayed as 1 to 50).
- Saves are read and written only through the card's registered families.

## How it is checked

The sizes and key offsets of `SaveImage`, `SaveBattleState`, `StateSaveImage`, `BattleRosterTable`, `OptionState`, and `McIconSys` are verified at compile time with `_Static_assert`. The base's save store and console card format tests cover slot storage, atomic writes, and card images ([saves (zsv)](../base/saves.md)).
