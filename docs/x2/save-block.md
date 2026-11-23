# The save block

A save of Episode II is one record of 0x5160 bytes, the save image. The game writes it to a memory card, and the module writes it into a slot file, exactly as it lies in memory. The sections below are the reference of its layout: the fields the game names, the checksum and the version that guard it, and how the game fills and reads it.

The image has one property that matters more than any single field: it holds no addresses and no field the size of a pointer. That is why the same bytes work in a program built for a PC with 64-bit pointers and on the console. The section [Why the image holds no addresses](#why-the-image-holds-no-addresses) explains how that is kept.

[← Back to the index](README.md)

## Overview

Offsets on this page count from the start of the image. Numbers are little-endian. The game's code names the fields it reads or writes. The rest of the image is carried as it was read, and is shown here as bytes the game does not name. A compile-time check stops the build if the record's size changes from 0x5160.

```text
0x0000  header: checksum, save count, options, version, times        kept
0x0074  script flags, 0x100 bytes of packed bits                      kept
0x0174  thumbnail of the screen, a JPEG in 0x1000 bytes               copied at save
0x1174  battle slot table, 16 blocks                                  copied at save
0x2274  slot records                                                  copied at save
0x2674  four tables of 0xFF shorts (item quantities)                  copied at save
0x2E6C  start stock count, broken enemy buffer                        copied at save
0x2E80  the game work record, 0x1B30 bytes                            copied at save
0x4E80  quest flags, citizen flags, segment flags                     copied at save
0x4EF0  the party                                                     copied at save
0x5150  the balance                                                   copied at save
0x5160  end
```

The regions marked kept are the live copy that the game reads and writes in place while it runs. The other regions are copied into the image from the game's state when the player saves, and copied back when the player loads.

## Version and checksum

Two values guard the image.

- **Version** at 0x50, a 64-bit number. It is 200 (0xC8). The save screen accepts only that value and shows any other slot as damaged.
- **Checksum** at 0x08, a 64-bit number. It is the sum over every byte of the image, with the eight checksum bytes counted as zero, of `byte[i] × (i + 1) + 0x793`, where i is the byte's offset. The sum is 64 bits wide and wraps (`x2_saveChecksum` in `pt_member.c`).

A slot whose stored checksum differs from the computed one, or whose version is not 200, is shown as damaged and cannot be loaded. The checksum covers every byte, gaps included, so any change made to an image outside the game must recompute it.

## Field list

| Offset | Size | Type | Meaning |
| --- | --- | --- | --- |
| 0x0008 | 8 | s64 | Checksum |
| 0x0010 | 4 | s32 | Number of saves made |
| 0x0028 | 1 | u8 | Sound mode, 0 to 2. A value other than 0 gives the sound function its stereo flag |
| 0x0029 | 1 | u8 | Dolby Digital on. The movie render buffer gets its extra block |
| 0x0032 | 2 | s16 | Horizontal display offset |
| 0x0034 | 2 | s16 | Vertical display offset |
| 0x003A | 1 | u8 | Caption setting. Nonzero shows every caption line. It also indexes the table of language codes (the save default is 2, which gives `en`) |
| 0x003E | 1 | u8 | Actuator mode, copied to both pads. Nonzero clears the actuators |
| 0x0046 | 1 | u8 | Cursor memory |
| 0x0047 | 1 | u8 | Cursor memory, alternate |
| 0x0050 | 8 | s64 | Version, 200 |
| 0x0060 | 8 | clock | Date and time of the last save |
| 0x0068 | 8 | clock | Play time at the time of the save |
| 0x0074 | 0x100 | bytes | Script flags, packed bits that the script calls set and test |
| 0x0174 | 0x1000 | bytes | Thumbnail, a JPEG of 88 by 77 pixels |
| 0x1174 | 0x1080 | s32[0x420] | Battle slot table: 16 blocks of unit parameters |
| 0x2274 | 0x400 | s32[0x100] | The slot records (experience points of the party members) |
| 0x2674 | 4 × 0x1FE | s16[0xFF] each | Four tables of item quantities |
| 0x2E6C | 4 | s32 | Start stock count |
| 0x2E70 | 0x10 | s32[4] | Broken enemy buffer |
| 0x2E80 | 0x1B30 | record | The game work record |
| 0x4E80 | 0x24 | bytes | Quest flags |
| 0x4EA4 | 0x32 | bytes | Citizen flags |
| 0x4ED6 | 0x12 | bytes | Segment flags |
| 0x4EF0 | 0x218 | record | The party |
| 0x5150 | 4 | s32 | The balance, the party's money |

The clock is a record of 8 bytes that holds a date and a time and a status byte. The game's own clock counts from the year 2000. The bytes between the named fields are carried as they were read.

### The party

The party record at 0x4EF0 holds, with offsets from its start:

| Offset | Size | Meaning |
| --- | --- | --- |
| 0x00 | 10 | The id of each party slot |
| 0x0A | 10 | The id of each roster entry |
| 0x14 | 2 | The member mask |
| 0x18 | 4 | The place number, `mapId` |
| 0x20 | 2 × 8 | The party's position: x and y in the first 64-bit value, z in the second, as floats |
| 0x30 | 1 | The saved split mode |
| 0x31 | 1 | The split mode |
| 0x32 | 1 | The front index |
| 0x33 | 1 | The back index |
| 0x34 | 3 | Counts |
| 0x37 | 10 × 0x2B | The taken bits of each member (header, cells, the highest open group, the taken count and the entries) |
| 0x1E6 | 1 | The leader's id |
| 0x1E7 | 1 | The leader's level |
| 0x1E8 | 7 × 2 | Seven slot values |
| 0x1F6 | 1 | The map flag, set when the game's end place is entered |
| 0x1F7 | 0x20 | The eligibility bitmap, one bit for each data box entry of category 3 |

The save list reads the leader's id and level, the seven slot values, the play time and the place number straight from the image, at their offsets, to show a slot without loading it.

## How the game fills and reads the image

`x2_saveWriteImage` refreshes the party, stores the play time (now minus the progress record's start), copies the global blocks into the image, fills the party record, increments the save count, sets the version to 200, stamps the time and computes the checksum. `x2_saveReadImage` is the reverse: it restores the play time base, the global blocks and the party from the image. The blocks are copied through their address in the image, as constants of the image's layout, so that a block lands at the same offset on every machine.

## Why the image holds no addresses

The game work record is copied whole into the image, and in the original it held addresses of buffers. A program with 64-bit pointers cannot save those. The module moves every address out of the record into `GameLinks` (`include/main/game_data.h`): the end of the work area, the resource record being loaded, the script image, the script library image and the effect handle. The game sets them again after a load, as the original did after it read a save. A camera range's anchor is stored as an index or a reference number, not an address ([the script machine](script-machine.md#references)). The result is that the image's bytes are the same on every machine, and a save written by the console loads in the program.

## How it is checked

The record's size is checked at compile time. The slot scan checks every image's version and checksum when it reads it.
