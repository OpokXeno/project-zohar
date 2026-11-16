# The save block

A save of Episode I is one record of 0x163B0 bytes, the save block. The game writes it to a memory card, and the game module writes it into a slot file, exactly as it lies in memory. The sections below are the reference of its layout: every field with its offset, size and meaning, the checksum and version that guard it, and the limits the game applies to the values it stores.

The block has one property that matters more than any single field: it holds no addresses and no field the size of a pointer. That is why the same bytes work in a program built for a PC with 64-bit pointers and on the console, and why a save of one loads in the other. The section [Why the block holds no addresses](#why-the-block-holds-no-addresses) explains how that is kept.

[← Back to the index](README.md)

## Overview

Offsets on this page are from the start of the block. Numbers are little-endian. The types are `u8`, `s8`, `u16`, `s16`, `s32`, `u32`, `u64`, `s64` and `f32`, a clock record of 8 bytes, and `bytes` for a region the game stores without reading it as a field.

The block falls into a few regions. Some are kept in the block all the time while the game runs, so the game reads and writes them in place. Others are copied in from the live game state when the player saves.

The diagram below shows the regions in order, with their offsets.

```text
0x00000  header: version, checksum, save counts, game options      kept
0x00050  start of the game user block (offsets of the copy count from here)
0x00060  date of the last save, play time                          copied at save
0x00074  story flags, 0x10000 bytes of packed bits                 kept
0x10078  party state, 0x188 bytes                                  kept
0x10200  scene to resume, script parameters, actor position        copied at save
0x1025C  mail box, discounts, terminal flags, mail data            kept
0x10404  unit and character records                                kept
0x14684  five item boxes and the money                             kept (live copies)
0x15090  three minigame blocks of 256 bytes                        kept
0x15390  thumbnail of the screen, a JPEG of at most 0x1000 bytes   copied at save
0x16390  user word and user longs                                  copied at save
0x163B0  end
```

The item boxes and the money have live copies outside the block while the game runs. They are copied element by element into the block at save time and back at load.

## Version and checksum

The first 16 bytes guard the rest.

- **Version** at 0x00, a `u64`. It is 3. The save screen refuses any other value and shows the slot as damaged.
- **Checksum** at 0x08, a `u64`. It is the sum over every byte of the block of `byte[i] × i + 0x7CA`, where `i` is the byte's offset and the eight bytes of the checksum field count as zero. The sum is 64 bits wide and wraps.

A block whose stored checksum differs from the computed one is shown as damaged and cannot be loaded. The checksum covers every byte, gaps included, so any change to a save outside the game must recompute it.

## Field list

| Offset | Size | Type | Meaning |
| --- | --- | --- | --- |
| 0x00000 | 8 | u64 | Version of the block, 3 |
| 0x00008 | 8 | u64 | Checksum |
| 0x00010 | 4 | s32 | Number of saves made in this game |
| 0x00014 | 4 | s32 | Number of saves made on map 10 |
| 0x00018 | 16 | bytes | Not used |
| 0x00028 | 1 | u8 | Sound output: 1 stereo, 0 mono |
| 0x00029 | 7 | bytes | Not used |
| 0x00030 | 2 | s16 | Horizontal screen position offset |
| 0x00032 | 2 | s16 | Vertical screen position offset |
| 0x00034 | 8 | bytes | Not used |
| 0x0003C | 1 | u8 | Controller vibration: 1 on |
| 0x00040 | 1 | u8 | Use of a hard disk install: 0 uses it |
| 0x00044 | 1 | u8 | Menu cursor memory: 0 keeps the cursors |
| 0x00050 | 16 | bytes | Start of the game user block. Not read before 0x60 |
| 0x00060 | 8 | clock | Date and time of the last save |
| 0x00068 | 8 | clock | Total play time |
| 0x00070 | 4 | bytes | Not used |
| 0x00074 | 0x10000 | bits | Story flags, packed |
| 0x10074 | 4 | bytes | Not used |
| 0x10078 | 0x188 | record | Party state, see below |
| 0x10200 | 4 | s32 | Event or field scene to resume |
| 0x10204 | 32 | f32[8] | Script parameters |
| 0x10224 | 12 | bytes | Not used |
| 0x10230 | 16 | f32[4] | Saved actor position |
| 0x10240 | 16 | f32[4] | Saved actor rotation |
| 0x10250 | 2 | s16 | Map number of the last save |
| 0x10252 | 1 | u8 | Scenario rank, 1 to 3, shown as the chapter |
| 0x10253 | 1 | u8 | Not used |
| 0x10254 | 8 | u8[8] | Sort order of each tab of the item menu |
| 0x1025C | 128 | s8[128] | Mail box: mail ids in order of arrival, -1 for a free entry |
| 0x102DC | 5 | u8[5] | Shop discount levels, one per price class |
| 0x102E1 | 1 | u8 | Not used |
| 0x102E2 | 2 | u16 | Terminal plug-in flags, one bit per plug-in |
| 0x102E4 | 4 | u8[4] | Database: enemies met, one bit per enemy id 0x22 to 0x3E |
| 0x102E8 | 12 | bytes | Not used |
| 0x102F4 | 4 | u8[4] | Database: enemies analysed, the same ids |
| 0x102F8 | 12 | bytes | Not used |
| 0x10304 | 256 | u16[128] | Mail data, two bytes per mail id |
| 0x10404 | 0x3180 | bytes | Unit records, 33 of 0x180 bytes |
| 0x13584 | 0xA80 | bytes | Character records, 16 of 0xA8 bytes |
| 0x14004 | 0x680 | bytes | Not used |
| 0x14684 | 512 | u16[256] | Item box: quantity by item id minus one |
| 0x14884 | 512 | u16[256] | Weapon box |
| 0x14A84 | 512 | u16[256] | Bullet box |
| 0x14C84 | 512 | u16[256] | Accessory box |
| 0x14E84 | 512 | u16[256] | Event item box |
| 0x15084 | 4 | bytes | Not used |
| 0x15088 | 8 | u64 | Money |
| 0x15090 | 256 | bytes | Card game block: the card game's save record, with the card collection |
| 0x15190 | 256 | bytes | Casino block: 0x50 flags of prizes bought, then an `s32` coin balance |
| 0x15290 | 256 | bytes | Third minigame block, cleared at a new game and not read otherwise |
| 0x15390 | 0x1000 | bytes | JPEG thumbnail of the screen at the last save, empty when it did not fit |
| 0x16390 | 4 | u32 | User word: the event that a jump into a minigame returns to |
| 0x16394 | 12 | bytes | Not used |
| 0x163A0 | 16 | u64[2] | User longs: the player position saved with the user word |
| 0x163B0 | | | End of the block |

"Not used" means that the game never reads or writes those bytes by a fixed offset. They are saved and loaded with the rest, and the checksum covers them. A tool that edits a save should keep them as they are.

The mail box, the discount levels, the plug-in flags and the database bits together form the terminal's work area of 168 bytes, from 0x1025C up to the mail data. The minigame blocks hold records that the card game and the casino read and write in place while they run.

### Story flags

The 0x10000 bytes at 0x74 are one array of bits, 0x80000 in all. A flag is addressed by its bit offset and its width, from 1 to 32 bits, and may cross a byte boundary. Scripts read and write flags through the natives `Runtime.getFlags(bit, count)` and `Runtime.setFlags(bit, count, value)`. A flag 32 bits wide reads as 0 and a write to it changes nothing, because the game builds the field's mask by shifting 1 by the width and the console's shift takes the count modulo 32.

### Party state at 0x10078

Offsets in this table are from the start of the party state.

| Offset | Size | Type | Meaning |
| --- | --- | --- | --- |
| 0x000 | 0x24 | bytes | Read as bit masks by the party counters. Their shape is not settled |
| 0x024 | 2 | u16 | Lock mask: bit id minus one for party ids 1 to 12, id 4 unused. A set bit locks the member out |
| 0x026 | 2 | u16 | Out mask, the same ids. A set bit takes the member out of the selectable party |
| 0x028 | 2 | u16 | Friend mask: bit id minus one for party ids 1 to 7, id 4 unused. The members who have joined |
| 0x02A | 2 | u16 | A.G.W.S. mask: bit id minus 17 for ids 17 to 32 |
| 0x02C | 2 | u16 | Battle id of the party leader |
| 0x02E | 1 | u8 | Radar shown in the field |
| 0x02F | 1 | | Alignment |
| 0x030 | 12 | 3 × 4 bytes | The three attack slots: a `u16` party id (0 for an empty slot), an `s8` attack position, one byte of alignment |
| 0x03C | 0x100 | 8 × 32 bytes | Technique records: four arrays of 8 bytes each, level, speed, wait and level limit |
| 0x13C | 4 | bytes | Not used |
| 0x140 | 8 | u8[8] | Skill level of each character |
| 0x148 | 64 | s64[8] | Points to the next skill level of each character |

The alignment bytes are part of the record. They are copied with it and cleared at a new game. The record's size and every offset above are checked when the game module is compiled (`games/x1/include/main/party.h`).

### Mail data at 0x10304

Each mail id has two bytes. The first holds its flags, among them 0x01 received and 0x02 read, and the flags of the mail screen for replies and events. The second holds the attachment. The mail box at 0x1025C lists the received ids in order of arrival, with -1 for a free entry. A mail id is a number from 0 to 127.

## Why the block holds no addresses

On the console a pointer is 4 bytes wide. In a PC build it is 8. A save that stored an address would therefore change size between the two, and even with the same size its value would mean nothing in another process, because the program and its memory load at different places each run. The checksum would also depend on where the program was loaded. The block avoids all of this by three rules, which the game's layout already follows and the game module keeps:

1. Every field has a fixed width and a fixed offset. No field is the size of a pointer.
2. No field holds an address. The block holds numbers, masks, ids, floats, clocks and records of plain bytes.
3. Code that works with the block views it through an offset into one byte array (`x1_SaveData` in `games/x1/src/main/xgl_mc.c`). The views are structures without pointer members.

What looks address-shaped in the game is kept outside the block:

| What | Where it lives | How the block relates to it |
| --- | --- | --- |
| The card game's pointer to its block | The card game's runtime record | Points at 0x15090 while the card game runs. Never saved |
| The casino's pointer to its block | A static variable of the casino | Points at 0x15190 while the casino runs. Never saved |
| The memory card request that writes the block | The card module's request record | Holds the address of the block for one request. Not part of the block |
| The live game loop state | The game loop's record | Holds pointers, but only its numbers (event id, floats, position, rotation, user word and longs) are copied into the block |

The offset of every field the code uses is defined once, in `games/x1/include/main/save_block.h`, together with compile-time checks that the regions follow each other as listed above and that the block ends at 0x163B0. The 64-bit fields (version, checksum, play time, money, user longs) lie at multiples of 8, so a block that starts at a multiple of 8 reads them aligned.

## Limits of the stored values

The party and inventory code applies the original's limits to the values it stores. Where the console would have read or written outside the block for a number a script chose, the game module stores nothing and the native that passed the number reports a script fault.

| Value | Limit |
| --- | --- |
| Friend mask | Party ids 1 to 7, id 4 has no member |
| Lock and out masks | Party ids 1 to 12, id 4 has no member |
| A.G.W.S. mask | Party ids 17 to 32 |
| Attack slots | Three. A slot outside 0 to 2 is refused |
| Item boxes | Item ids 1 to 255, at most 99 of each. Another id or an unknown category does nothing |
| Item categories | 0 item, 1 weapon, 2 bullet, 3 accessory, 10 event item |
| Money | At most 999,999,999. A total above sets the maximum and the add reports failure |
| Story flags | Bit offsets inside the 0x80000 bits of the area |
| Mail ids | 0 to 127 |

The save screen loads only blocks of the right size, version 3 and a matching checksum.
