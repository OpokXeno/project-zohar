# The save block

A save of Episode III is one record of `0x130B0` bytes, `SaveImage` (`games/x3/include/main/mcSaveImage.h`). The game writes it to a memory card, and the module writes it into a slot file, byte for byte as it lies on the console. This page is the reference for its layout: the fields the game names, the format mark and checksum that guard it, and how the game packs and unpacks it.

The image holds no pointers and no pointer-sized fields, so the same bytes are compatible between 64-bit PC builds and the original console. The section [Why the image holds no addresses](#why-the-image-holds-no-addresses) explains how pointer-bearing runtime records are converted on save and load.

[← Back to Episode III](README.md)

## Overview

Offsets on this page count from the start of `SaveImage`. Numbers are little-endian. Fields not referenced by game code are carried untouched across loads and saves. Compile-time `_Static_assert` checks stop the build if `sizeof(SaveImage)` changes from `0x130B0` or if any major sub-block shifts offset.

```text
0x00000  header: format mark, checksum, counts, clocks, options, clear mark   kept / stamped
0x00058  thumbnail of the screen, a JPEG in 0x1000 bytes                      encoded at save
0x01058  battle roster table, 0x2B0 bytes                                     copied at save
0x01310  temporary scene return point, 0x18 bytes                             kept
0x01330  shop seen-item flags, 0xD8 bytes                                     kept
0x01408  recent-item ring, 50 two-byte entries                                kept
0x0146C  Episode II bonus flag, 1 byte                                        copied at save
0x0146D  Segment File door states, 0x0F bytes                                 copied at save
0x0147C  model viewer seen flags, 0x100 bytes                                 copied at save
0x0157C  Database entry flags, 0x200 bytes                                    copied at save
0x01838  saved state (place, position, story, flags, inventory), 0xA40 bytes  copied at save
0x02298  battle state (units, exp, boost, records, status), 0x1754 bytes      packed at save
0x03A0C  puzzle game saved option state, 0xF620 bytes                         kept (copied by ov04)
0x130AA  recent-item ring write index and cursor, 2 bytes                     kept
0x130B0  end
```

Regions marked kept live directly inside `x3_gSaveImage` while the game runs. The other regions are copied or packed into `x3_gSaveImage` by `x3_xglMcImagePack` before a write and restored by `x3_xglMcImageUnpack` and `x3_stateRestore` after a read. The puzzle game overlay (`ov04`) copies its own `0xF620`-byte block in and out of `x3_gSaveImage.optionImage` with `x3_optionStateSave` and `x3_optionStateLoad`.

## Format mark and checksum

Two 64-bit values at the start of the image guard its integrity:

- **Format mark** at `0x0000`, an unsigned 64-bit integer. `x3_xglMcImagePack` stores `1`. `x3_save_card_block_check` requires `formatMark == 1` when importing or exporting console saves.
- **Checksum** at `0x0008`, an unsigned 64-bit integer (`x3_xglMcImageChecksum` in `games/x3/src/main/mcSaveImage.c` and `x3_save_card_checksum` in `games/x3/port/x3_save_card.c`). It is computed over a copy of the entire `0x130B0`-byte image whose 8-byte `checksum` field is set to `1` (`01 00 00 00 00 00 00 00` little-endian). Each byte `b` at offset `i` contributes `(uint64_t)(uint8_t)(~b) * (i + 1)` to a wrapping 64-bit sum, and the stored checksum is the bitwise complement `~sum`.

When the save screen scans a slot, `x3_saveScreenLoadFileRecord` calls `x3_xglMcImageChecksum` and marks any slot whose checksum fails as damaged (state 4), refusing to load it. Because the checksum covers every byte of the `0x130B0`-byte record including unmodeled gaps, any external edit must recompute it.

## Field list

| Offset | Size | Type | Meaning |
| --- | --- | --- | --- |
| `0x0000` | 8 | `u64` | Format mark, `1` |
| `0x0008` | 8 | `u64` | Checksum |
| `0x0010` | 4 | `u32` | Number of saves made, saturates at `0xFFFFFFFF`, cleared on new game |
| `0x0014` | 4 | `u32` | Number of saves made on place `0x1DB0` (7600), cleared on new game |
| `0x0018` | 8 | `XglClock` | Clock read when a new game starts |
| `0x0028` | 1 | `u8` | Sound mode passed to `x3_soundDriverSetStreamMode` (`1` stereo, `0` mono) |
| `0x0029` | 1 | `u8` | Dolby byte (`x3_gSaveDolbyByte`), toggled by the movie list, unread elsewhere |
| `0x0032` | 2 | `s16` | Horizontal display offset step |
| `0x0034` | 2 | `s16` | Vertical display offset step |
| `0x003A` | 2 | `s16` | Monitor brightness level (`monitorBrightnessStore`) |
| `0x003E` | 1 | `u8` | Language setting, an entry of `gLanguageChoices` |
| `0x003F` | 1 | `u8` | Subtitles setting, movie captions are drawn when nonzero |
| `0x0042` | 1 | `u8` | Vibration off when `1` |
| `0x0046` | 1 | `u8` | Cursor memory off when `1` (original default `1`) |
| `0x0047` | 1 | `u8` | Message Skip option (`1` = ON), message mode of event windows |
| `0x004A` | 1 | `u8` | Flag byte cleared on new game |
| `0x004B` | 1 | `u8` | Clear mark, set to `1` when `loopFlags & 0x8000000` |
| `0x0050` | 8 | `XglClock` | Play time when the image was packed |
| `0x0058` | `0x1000` | bytes | Thumbnail, a 128 by 112 JPEG with 4:4:4 sampling |
| `0x1058` | `0x2B0` | `BattleRosterTable` | Copy of `x3_gBattleRosterTable` |
| `0x1310` | `0x18` | `SceneReturnPoint` | Return point from a temporary scene (position vector, `placeNumber`, `rosterIndex`) |
| `0x1330` | `0xD8` | bytes | Shop seen-item flags (`x3_gShopSeenItems`), cleared on new game |
| `0x1408` | `0x64` | `AgedEntry[50]` | Ring of 50 recently obtained items (`category`, `itemId`), cleared on new game |
| `0x146C` | 1 | `u8` | Episode II clear data bonus flag (`x3_gEpisodeTwoBonusFlag`) |
| `0x146D` | `0x0F` | bytes | Copy of `x3_gSegmentDoorStates` (Segment File door states) |
| `0x147C` | `0x100` | bytes | Copy of `x3_gModelViewerSeenFlags` (model viewer seen flags) |
| `0x157C` | `0x200` | bytes | Copy of `x3_gDatabaseEntryFlags` (Database entry flags) |
| `0x1838` | `0xA40` | `StateSaveImage` | Saved field, story, flag, and inventory state |
| `0x2298` | `0x1754` | `SaveBattleState` | Packed battle unit stats, experience, boost, party/enemy records, and status block |
| `0x3A0C` | `0xF620` | `SavedOptionState` | Puzzle game options, unlocks, best records, and 10 saved boards |
| `0x130AA` | 1 | `u8` | Next write slot of `agedEntries` (`ringWriteIndex`) |
| `0x130AB` | 1 | `u8` | Newest slot of `agedEntries` (`ringCursor`) |

`XglClock` (`games/x3/include/main/xgl_cd.h`) is an 8-byte record holding `status`, `second`, `minute`, `hour`, `day`, `month` (1 byte each), and `year` (2 bytes, counting from 2000). The options stored in the header (`soundMode`, `subtitlesOn`, `vibrationOff`, `cursorMemoryOff`, `messageSkip`, `screenOffsetX`, `screenOffsetY`) remain in the file format for console compatibility, while the port overrides them on load with the program's `game.x3.system.*` settings ([options and the defect register](options-and-defects.md#system-options)).

### Saved state (`0x1838`)

`StateSaveImage` (`0xA40` bytes, `games/x3/include/main/gameLoopRuntime.h`) is written by `x3_stateSave` and restored by `x3_stateRestore`. Offsets below count from `0x1838`:

| Offset | Size | Type | Meaning |
| --- | --- | --- | --- |
| `0x000` | 4 | `s32` | Place number (`saveTag`, from `GameLoopBlock.placeNumber`) |
| `0x004` | 16 | `f32[4]` | Player unit position `x`, `y`, `z` (display model 0) and yaw `w` (`actor->rotation.y`) |
| `0x014` | 4 | `s32` | Story progress word (`x3_gStoryProgress`). Values from `0xF0` upward belong to disc 2 |
| `0x018` | `0x80` | `u8[0x80]` | Primary script flag bitmap (`x3_gSaveBitmapA`, 1024 bits) |
| `0x098` | `0x20` | `u8[0x20]` | Script flag bytes (`x3_gSaveFlagBytes`, 32 bytes) |
| `0x0B8` | `0x200` | `u8[0x200]` | Save word bit table (`x3_gSaveWordTable`, beaten-enemy bits) |
| `0x2B8` | `0x80` | `u8[0x80]` | Secondary script flag bitmap (`x3_gSaveBitmapB`, 1024 treasure bits) |
| `0x338` | `0x6C0` | `s8[0x6C0]` | Inventory counts (`x3_gInventoryTable`, 9 categories of `0xC0` items) |
| `0x9F8` | 4 | `s32` | Money (`x3_gInventoryMoney`, clamped to `0..99999999`) |
| `0x9FC` | `0x44` | `u8[0x44]` | Party costume resource slots (`x3_gPartyCostumes`) |

### Battle roster (`0x1058`) and battle state (`0x2298`)

`BattleRosterTable` (`0x2B0` bytes, `games/x3/include/main/partyRoster.h`) holds the character roster (roster 0, ids below `0xD`, up to 7 members) and the E.S. roster (roster 1, ids from `0xD`, up to 4 units), each with its count, cursor, and 14-byte entry list, followed by `entryMask` (`+0x20`), two guest ids (`+0x24`, `+0x25`), `currentRosterIndex` (`+0x26`), `unlockFlags` (`+0x27`), and 18 `BattleCharacterRecord` entries (`0x24` bytes each, holding skill-board bits or E.S. skill count/cost and two equipment defaults).

`SaveBattleState` (`0x1754` bytes at `0x2298`) holds:

| Offset | Size | Type | Meaning |
| --- | --- | --- | --- |
| `0x0000` | `0x1050` | `u8[18][0xE8]` | Packed `BattleStats` for all 18 battle units (`x3_gBattleKeySlots`) |
| `0x1050` | `0x630` | `ExpRecord[18]` | Experience, skill points, growth, learned ethers/techs/skills, and special attacks (`0x58` bytes each) |
| `0x1680` | 4 | `s32` | Saved Boost stock (`x3_gSavedBoostStock`) |
| `0x1684` | 4 | `s32` | Saved Boost gauge progress (`x3_gSavedBoostProgress`) |
| `0x1688` | `0x40` | `s32[16]` | Copy of `x3_partyRecordTable` |
| `0x16C8` | `0x60` | `s32[24]` | Copy of `x3_enemyRecordTable` |
| `0x1728` | `0x2C` | `s32[11]` | Copy of `x3_gBattleStatusBlock` |

The save list reads the leader's id from `rosterTable.rosterPair.rosters[0]` at its cursor, the leader's level from `battle.keySlots[leader - 1]` at `offsetof(BattleStats, expLevel)` (`+0x14`), the play time from `playTime`, the money from `savedState.money`, the place from `savedState.saveTag`, and the clear mark from `clearMark`, displaying each slot without loading the whole game state.

### Puzzle game state (`0x3A0C`)

`SavedOptionState` (`0xF620` bytes, 4-byte aligned inside `SaveImage`, `games/x3/include/ov04/option_state.h`) stores the HaKox puzzle minigame state (`OptionState`): 5 unlock bitmap words (characters in word 0, 100 stages in words 1 to 4), best clear times and best scores for 100 stages (5 rows each), camera inversion and speed, confirm button, 4 selected characters, flags and cheat bits, 4 lift pad assignments, and 10 saved `BoardImage` boards (`gBoardTable` 82 to 91).

## How the game fills and reads the image

`x3_xglMcImagePack` (`games/x3/src/main/mcSaveImage.c`) reads the clock, writes elapsed play time (`now - x3_gSaveGameHeader.startTime`) into `playTime`, copies `x3_gBattleRosterTable`, runs `x3_stateSave`, packs all 18 `BattleStats` records and copies the remaining battle, Database, Segment File, and model viewer tables, records `episodeTwoBonusFlag`, sets `clearMark` when `loopFlags & 0x8000000`, increments `map1DB0SaveCount` when saving in place `0x1DB0`, sets `formatMark = 1`, increments `saveCount` up to `0xFFFFFFFF`, and computes and stores the checksum.

`x3_xglMcImageUnpack` reverses the copy: it shifts `x3_gSaveGameHeader.startTime` back by the saved `playTime`, restores `x3_gBattleRosterTable`, unpacks all 18 `BattleStats` records and copies back the battle, Database, Segment File, and model viewer tables, calls `x3_xglMcOptionsApply` so the program's system settings stay in force, and merges `episodeTwoBonusFlag`. `x3_gameStartSavedPlacement` (`games/x3/src/main/gameScene.c`) runs `x3_stateRestore`, calls `x3_xglMcImageUnpack`, sets `LOOP_FLAG_ENTRY_POSITION` with the saved coordinates and yaw, restores `loopFlags` bit `0x8000000` if bitmap bit `0xC7` is set, and redirects saves made in place `0x1DB0` (7600) to place `0x5A0` (1440) at `(8.2, 1.2, 4.31)` with story progress `0x16E`.

## Why the image holds no addresses

Every sub-block of `SaveImage` is fixed-width data except `BattleStats` (`games/x3/include/main/battle_stats.h`). In memory, `BattleStats` holds two real pointers for the last hit's target unit and command (`mainEntryUnit` and `mainEntryLink`) starting at `+0xD0`, which on a 64-bit PC take 16 bytes instead of the console's two 32-bit words (`+0xD0` and `+0xD4`).

`SaveBattleState` therefore stores each unit's stats as a raw `0xE8`-byte array (`SAVE_BATTLE_STATS_SIZE`). `battleStatsPack` (`games/x3/src/main/mcSaveImage.c`) copies the first `0xD0` bytes, zeroes the 8 bytes at `+0xD0..+0xD7` (since runtime addresses never outlive a session), and copies the remaining tail from `offsetof(BattleStats, unk_D8)` to `+0xD8..+0xE7`. `battleStatsUnpack` does the reverse and sets both pointers to null. Compile-time `_Static_assert` checks verify both the front offset (`0xD0`) and the tail length.

## How it is checked

`sizeof(SaveImage) == 0x130B0`, `sizeof(SaveBattleState) == 0x1754`, `sizeof(StateSaveImage) == 0xA40`, `sizeof(BattleRosterTable) == 0x2B0`, `sizeof(OptionState) == 0xF620`, every major field offset inside `SaveImage`, and the `BattleStats` pack offsets are checked at compile time with `_Static_assert`. Every slot scan verifies the checksum before displaying or loading a save, and `x3_save_card_block_check` verifies the size, format mark, and checksum during console save transfers ([saves](saves.md)).
