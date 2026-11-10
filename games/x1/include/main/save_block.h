#ifndef INCLUDE_MAIN_SAVE_BLOCK_H
#define INCLUDE_MAIN_SAVE_BLOCK_H

#include "main/xgl_mc.h"

/*
 * The layout of the save block (x1_SaveData, MC_SAVE_DATA_SIZE bytes), which the memory card
 * module writes and reads as one piece. The block is the original's byte for byte, so that a
 * save of the original game can be read: every field has a fixed width and a fixed offset and
 * nothing in it is an address. docs/formats/x1-save-block.md lists the fields. The game keeps
 * some of its state in the block all the time (the flags, the party state, the mail state and
 * the minigame blocks) and copies the rest in at save time (GamePushSaveDataUser).
 *
 * The block is a byte array that each owner views through an offset. The offsets below are the
 * only ones the port's code may use.
 */

/* The header. */
#define X1_SAVE_VERSION 0x00         /* u64, 3 */
#define X1_SAVE_CHECKSUM 0x08        /* u64 */
#define X1_SAVE_COUNT 0x10           /* s32: saves made */
#define X1_SAVE_UNIT_MAP_COUNT 0x14  /* s32: saves made on map 10 */
#define X1_SAVE_OPTION_SOUND 0x28    /* u8 */
#define X1_SAVE_DISPLAY_X 0x30       /* s16: screen position offset */
#define X1_SAVE_DISPLAY_Y 0x32       /* s16 */
#define X1_SAVE_OPTION_VIBRATION 0x3C /* u8 */
#define X1_SAVE_OPTION_HDD 0x40      /* u8: 0 uses the install on the disk */
#define X1_SAVE_OPTION_CURSOR 0x44   /* u8: 0 keeps the menu cursors */
#define X1_SAVE_GAME_USER 0x50       /* the origin of the offsets of GameUserSave (main/game.c) */
#define X1_SAVE_DATE 0x60            /* XglClock, 8 bytes */
#define X1_SAVE_PLAY_TIME 0x68       /* XglClock, 8 bytes */

/* The story flags: a packed bit array. */
#define X1_SAVE_FLAGS 0x74
#define X1_SAVE_FLAGS_SIZE 0x10000

/* The party state, PartyDataPrefix (main/party.h). */
#define X1_SAVE_PARTY_STATE 0x10078
#define X1_SAVE_PARTY_STATE_SIZE 0x188
#define X1_SAVE_LEADER_BATTLE_ID (X1_SAVE_PARTY_STATE + 0x2C) /* u16 */
#define X1_SAVE_RADAR (X1_SAVE_PARTY_STATE + 0x2E)            /* u8 */

/* The game user block. */
#define X1_SAVE_EVENT_ID 0x10200     /* s32 */
#define X1_SAVE_PARAMS 0x10204       /* float[8] */
#define X1_SAVE_ACTOR_POSITION 0x10230 /* float[4] */
#define X1_SAVE_ACTOR_ROTATION 0x10240 /* float[4] */
#define X1_SAVE_MAP_NO 0x10250       /* s16 */
#define X1_SAVE_SCENARIO_RANK 0x10252 /* u8, 1 to 3 */
#define X1_SAVE_MENU_SORT 0x10254    /* u8[8] */
#define X1_SAVE_UMN_WORK 0x1025C     /* u8[168]: 128 mail box slots, the discount levels, the work flags */
#define X1_SAVE_UMN_WORK_SIZE 168
#define X1_SAVE_UMN_BOX_SLOTS 128
#define X1_SAVE_UMN_FLAGS 0x102E2    /* u16, UMN work + 0x86 */
#define X1_SAVE_DISCOUNT 0x102DC     /* u8[5] */
#define X1_SAVE_UMN_MAIL 0x10304     /* u16[128] */
#define X1_SAVE_UMN_MAIL_COUNT 128
#define X1_SAVE_UNIT_RECORDS 0x10404 /* 33 records of 0x180 bytes */
#define X1_SAVE_UNIT_RECORD_SIZE 0x180
#define X1_SAVE_UNIT_RECORD_COUNT 33
#define X1_SAVE_CHARACTER_RECORDS 0x13584 /* 16 records of 0xA8 bytes */
#define X1_SAVE_CHARACTER_RECORD_SIZE 0xA8
#define X1_SAVE_CHARACTER_RECORD_COUNT 16
#define X1_SAVE_BOXES 0x14684        /* five boxes of 256 u16 */
#define X1_SAVE_BOX_ENTRIES 256      /* the game uses the first 255 */
#define X1_SAVE_MONEY 0x15088        /* u64 */
#define X1_SAVE_MINIGAME_0 0x15090   /* 256 bytes: the card game */
#define X1_SAVE_MINIGAME_1 0x15190   /* 256 bytes: the casino */
#define X1_SAVE_MINIGAME_2 0x15290   /* 256 bytes: cleared at a new game */
#define X1_SAVE_MINIGAME_SIZE 256
#define X1_SAVE_THUMBNAIL 0x15390    /* JPEG, at most 0x1000 bytes */
#define X1_SAVE_THUMBNAIL_SIZE 0x1000
#define X1_SAVE_USER_WORD 0x16390    /* u32 */
#define X1_SAVE_USER_LONGS 0x163A0   /* u64[2] */

_Static_assert(MC_SAVE_DATA_SIZE == 0x163B0, "the block of the original");
_Static_assert(X1_SAVE_GAME_USER + 0x101B0 == X1_SAVE_EVENT_ID, "GameUserSave starts at 0x50");
_Static_assert(X1_SAVE_FLAGS + X1_SAVE_FLAGS_SIZE <= X1_SAVE_PARTY_STATE, "the flags end before the party state");
_Static_assert(X1_SAVE_PARTY_STATE + X1_SAVE_PARTY_STATE_SIZE == X1_SAVE_EVENT_ID, "the party state ends at the event");
_Static_assert(X1_SAVE_UMN_WORK + X1_SAVE_UMN_WORK_SIZE == X1_SAVE_UMN_MAIL, "the mail work ends at the mail data");
_Static_assert(X1_SAVE_DISCOUNT == X1_SAVE_UMN_WORK + X1_SAVE_UMN_BOX_SLOTS, "the discount levels follow the mail box slots");
_Static_assert(X1_SAVE_UMN_FLAGS == X1_SAVE_UMN_WORK + 0x86, "the work flags");
_Static_assert(X1_SAVE_UMN_MAIL + X1_SAVE_UMN_MAIL_COUNT * 2 <= X1_SAVE_UNIT_RECORDS, "the mail data");
_Static_assert(X1_SAVE_UNIT_RECORDS + X1_SAVE_UNIT_RECORD_COUNT * X1_SAVE_UNIT_RECORD_SIZE <= X1_SAVE_CHARACTER_RECORDS,
               "the unit records");
_Static_assert(X1_SAVE_CHARACTER_RECORDS + X1_SAVE_CHARACTER_RECORD_COUNT * X1_SAVE_CHARACTER_RECORD_SIZE <=
                   X1_SAVE_BOXES,
               "the character records");
_Static_assert(X1_SAVE_BOXES + 5 * X1_SAVE_BOX_ENTRIES * 2 <= X1_SAVE_MONEY, "the boxes");
_Static_assert(X1_SAVE_MONEY + 8 <= X1_SAVE_MINIGAME_0, "the money");
_Static_assert(X1_SAVE_MINIGAME_0 + 3 * X1_SAVE_MINIGAME_SIZE == X1_SAVE_THUMBNAIL, "the minigame blocks");
_Static_assert(X1_SAVE_THUMBNAIL + X1_SAVE_THUMBNAIL_SIZE <= X1_SAVE_USER_WORD, "the thumbnail");
_Static_assert(X1_SAVE_USER_LONGS + 16 == MC_SAVE_DATA_SIZE, "the block ends with the user longs");
/* The 64-bit fields lie at multiples of 8, so a block that starts at a multiple of 8 reads them aligned. */
_Static_assert(X1_SAVE_VERSION % 8 == 0 && X1_SAVE_CHECKSUM % 8 == 0 && X1_SAVE_MONEY % 8 == 0 &&
                   X1_SAVE_USER_LONGS % 8 == 0 && X1_SAVE_PLAY_TIME % 8 == 0,
               "8-byte fields");

#endif /* INCLUDE_MAIN_SAVE_BLOCK_H */
