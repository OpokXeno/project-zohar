/* header_harvest: hand-maintained (owner header of main/mcSaveImage; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_MCSAVEIMAGE_H
#define INCLUDE_MAIN_MCSAVEIMAGE_H

/* Types owned by main/mcSaveImage and shared with other TUs. */

#include <stddef.h>
#include "main/xgl_cd.h"
#include "main/partyRoster.h"
#include "main/battle_shared.h"
#include "main/gameLoopRuntime.h"
#include "ov04/option_state.h"

/* The save count of the image (SaveImage.saveCount) saturates here. */
#define XGL_MC_SAVE_COUNT_MAX 0xFFFFFFFFU

/* Number of slots in the ring of recently obtained items of the save image. */
#define XGL_MC_AGED_ENTRY_COUNT 50

/* One slot of the ring of recently obtained items: an inventory category and item id (xglMcAgedEntriesPush records
   them). */
typedef struct AgedEntry {
    unsigned char category; /* +0x0 */
    unsigned char itemId;   /* +0x1 */
} AgedEntry;

/* Return point of a temporary scene (sceneEnterWithReturn stores it, sceneReturnRestore goes back to it). */
typedef struct SceneReturnPoint {
    DoublewordVector4 position; /* +0x00: position of display model 0 */
    short placeNumber;          /* +0x10: GameLoopBlock.placeNumber */
    unsigned short rosterIndex; /* +0x12: battleCurrentRosterIndexGet */
} SceneReturnPoint;

/* One BattleStats record as the file holds it: 0xE8 bytes, with the two references of the last hit (+0xD0, +0xD4) as
 * 32-bit words. The record in memory holds them as pointers, so it is converted when it is packed or unpacked. */
#define SAVE_BATTLE_STATS_SIZE 0xE8

/* The battle tables the save image packs as one block at +0x2298 (0x1754 bytes). */
typedef struct SaveBattleState {
    unsigned char keySlots[BATTLE_UNIT_COUNT][SAVE_BATTLE_STATS_SIZE]; /* +0x0000: copy of gBattleKeySlots, in the
                                                                          file's byte layout (see xglMcImagePack) */
    ExpRecord expRecords[BATTLE_UNIT_COUNT]; /* +0x1050: copy of gExpRecords */
    int savedBoostStock;                     /* +0x1680: copy of gSavedBoostStock */
    int savedBoostProgress;                  /* +0x1684: copy of gSavedBoostProgress */
    int partyRecords[PARTY_RECORD_WORDS];    /* +0x1688: copy of partyRecordTable */
    int enemyRecords[ENEMY_RECORD_WORDS];    /* +0x16C8: copy of enemyRecordTable */
    BattleStatusBlock statusBlock;           /* +0x1728: copy of D_004CC320 */
} SaveBattleState;

/* The whole 0x130B0-byte saved game, at gSaveImage: the live options, play time, party, story and battle tables
   (xglMcImagePack packs it, xglMcImageUnpack unpacks it, xglMcImageChecksum checksums it). The name SaveImage
   comes from the small ring of recent items inside it. The newGameCleared* members are the bytes and regions
   newGameStateReset zeroes. */
typedef struct SaveImage {
    u64 formatMark;                            /* +0x00: the pack stores 1 */
    u64 checksum;                              /* +0x08: complemented weighted byte sum */
    unsigned int saveCount;                    /* +0x10: saves of this game, stops at
                                                  XGL_MC_SAVE_COUNT_MAX; zeroed by the new-game
                                                  reset */
    unsigned int map1DB0SaveCount;             /* +0x14: saves made on place 0x1DB0 (a placement
                                                  start moves such a save to map 0x5A0); zeroed
                                                  by the new-game reset */
    XglClock newGameClock;                     /* +0x18: clock read when a new game starts */
    unsigned char unmodeled_0020[0x28 - 0x20]; /* +0x20 */
    unsigned char soundMode;                   /* +0x28: sound mode, the soundDriverSetStreamMode argument */
    unsigned char unmodeled_0029[0x32 - 0x29]; /* +0x29 */
    short screenOffsetX;                       /* +0x32: screen X offset step of the monitor setup */
    short screenOffsetY;                       /* +0x34: screen Y offset step of the monitor setup */
    unsigned char unmodeled_0036[0x3A - 0x36]; /* +0x36 */
    short screenLevel;                         /* +0x3A: level handed to monitorBrightnessStore */
    unsigned char unmodeled_003C[0x3E - 0x3C]; /* +0x3C */
    unsigned char language;                    /* +0x3E: language setting, one of the gLanguageChoices entries */
    unsigned char subtitlesOn;                 /* +0x3F: subtitles option, movie text captions are drawn when nonzero
                                              (captionStepText, captionDrawCues) */
    unsigned char unmodeled_0040[0x42 - 0x40]; /* +0x40 */
    unsigned char vibrationOff;                /* +0x42: vibration off when 1 */
    unsigned char unmodeled_0043[0x46 - 0x43]; /* +0x43 */
    unsigned char cursorMemoryOff;             /* +0x46: cursor memory off when 1 (default 1) */
    unsigned char messageSkip; /* +0x47: the Message Skip option (1 = ON), the message mode of the event windows */
    unsigned char unmodeled_0048[0x4A - 0x48];               /* +0x48 */
    unsigned char newGameClearedFlag4A;                      /* +0x4A */
    unsigned char clearMark;                                 /* +0x4B: clear mark of the save */
    unsigned char unmodeled_004C[0x50 - 0x4C];               /* +0x4C */
    XglClock playTime;                                       /* +0x50: play time when the image was packed */
    unsigned char thumbnail[0x1000];                         /* +0x58: the thumbnail as a JPEG file */
    BattleRosterTable rosterTable;                           /* +0x1058: copy of gBattleRosterTable */
    unsigned char unmodeled_1308[0x1310 - 0x1308];           /* +0x1308 */
    SceneReturnPoint sceneReturn;                            /* +0x1310: way back from a temporary scene */
    unsigned char unmodeled_1328[0x1330 - 0x1328];           /* +0x1328 (sceneReturn is 0x18 bytes, 8-aligned) */
    unsigned char newGameClearedRegion1330[0x1408 - 0x1330]; /* +0x1330 */
    AgedEntry agedEntries[XGL_MC_AGED_ENTRY_COUNT];          /* +0x1408: ring of recently obtained items */
    unsigned char episodeTwoBonusFlag; /* +0x146C: Episode II clear data flag (gEpisodeTwoBonusFlag) at the save */
    unsigned char
        newGameClearedRegion146D[0x147C - 0x146D]; /* +0x146D: copy of gSegmentDoorStates (Segment File door states) */
    unsigned char
        newGameClearedRegion147C[0x157C - 0x147C]; /* +0x147C: copy of gModelViewerSeenFlags (model viewer flags) */
    unsigned char
        newGameClearedRegion157C[0x177C - 0x157C]; /* +0x157C: copy of gDatabaseEntryFlags (Database entry flags) */
    unsigned char unmodeled_177C[0x1838 - 0x177C]; /* +0x177C */
    StateSaveImage savedState;                     /* +0x1838: written by stateSave */
    unsigned char unmodeled_2278[0x2298 - 0x2278]; /* +0x2278 */
    SaveBattleState battle;                        /* +0x2298 */
    unsigned char unmodeled_39EC[0x3A0C - 0x39EC]; /* +0x39EC */
    /* Packed + aligned(4): on MSVC ABI a typedef's aligned(4) cannot reduce a struct member's
     * natural 8-byte alignment (from BoardImage.cameraFocus) without packed on the member. */
    SavedOptionState optionImage __attribute__((packed, aligned(4))); /* +0x3A0C: the options of the mini game
                                                                         (gOptionSaveImage), 0xF620 bytes, cleared by
                                                                         the new-game reset */
    unsigned char unmodeled_1302C[0x130AA - 0x1302C];         /* +0x1302C */
    unsigned char ringWriteIndex;                             /* +0x130AA: slot the next entry goes to */
    unsigned char ringCursor;                                 /* +0x130AB: slot of the newest entry */
    unsigned char unmodeled_130AC[0x130B0 - 0x130AC];         /* +0x130AC */
} SaveImage;

_Static_assert(sizeof(SaveBattleState) == 0x1754, "SaveBattleState");
_Static_assert(sizeof(SaveImage) == 0x130B0, "the save image is the card file");
_Static_assert(offsetof(SaveImage, rosterTable) == 0x1058, "rosterTable");
_Static_assert(offsetof(SaveImage, sceneReturn) == 0x1310, "sceneReturn");
_Static_assert(offsetof(SaveImage, agedEntries) == 0x1408, "agedEntries");
_Static_assert(offsetof(SaveImage, savedState) == 0x1838, "savedState");
_Static_assert(offsetof(SaveImage, battle) == 0x2298, "battle");
_Static_assert(offsetof(SaveImage, optionImage) == 0x3A0C, "optionImage");
_Static_assert(offsetof(SaveImage, optionImage) + sizeof(SavedOptionState) == 0x1302C, "optionImage end");
_Static_assert(offsetof(SaveImage, ringWriteIndex) == 0x130AA, "ringWriteIndex");

extern SaveImage x3_gSaveImage;

/* The options and other labels that the original gave to single bytes of the image. They are the image's own
 * bytes here, so the options are saved and loaded with it. Each is the address of the first byte. */
#define x3_gSaveNewGameClock ((unsigned char *)&x3_gSaveImage.newGameClock)
#define x3_gSaveSoundModeBlock (&x3_gSaveImage.soundMode)
#define x3_xglLanguageSetting (&x3_gSaveImage.language)
#define x3_gSubtitlesOption (&x3_gSaveImage.subtitlesOn)
#define x3_gVibrationOff (&x3_gSaveImage.vibrationOff)
#define x3_gCursorMemoryOff (&x3_gSaveImage.cursorMemoryOff)
#define x3_gMessageMode (&x3_gSaveImage.messageSkip)
#define x3_gSaveClearMark (&x3_gSaveImage.clearMark)
#define x3_gSaveThumbnailEncoded (x3_gSaveImage.thumbnail)
/* Byte 0x29 of the image, which no code of the game reads but the movie list toggles. */
#define x3_gSaveDolbyByte (((unsigned char *)&x3_gSaveImage)[0x29])
#define x3_gShopSeenItems (x3_gSaveImage.newGameClearedRegion1330)
/* The options of the mini game as the save data keeps them (the original gOptionSaveImage). */
#define x3_gOptionSaveImage (x3_gSaveImage.optionImage)

/* Adds amount to the money (inventory category INVENTORY_KIND_MONEY) clamped to 0..99999999; returns itemCountSet's
   result. */
int x3_inventoryMoneyAdd(int amount);

/* Empties the ring of recent items: both indices to 0 and every slot cleared. */
void x3_xglMcAgedEntriesReset(void);
/* Returns the recent-item slot written age entries before the newest one. Requires 0 <= age < XGL_MC_AGED_ENTRY_COUNT;
   age 0 selects ringCursor. */
AgedEntry *x3_xglMcTableGetAgedEntry(int age);

/* Returns the recent-item slot that holds the entry (category, itemId), or -1. */
int x3_xglMcAgedEntriesFind(int category, int itemId);
/* Makes (category, itemId) the newest entry of the recent-item ring (category 1..7, itemId nonzero; itemCountSet
   calls it when a count grows). */
void x3_xglMcAgedEntriesPush(int category, int itemId);
/* Checksums the save image: the complement of the sum of (~byte * position) over the image with checksum taken as 1.
   store != 0 writes it to image->checksum and returns 1; otherwise returns whether the stored checksum agrees. */
int x3_xglMcImageChecksum(SaveImage *image, int store);
/* Packs the game state into gSaveImage before a card write and checksums it. */
void x3_xglMcImagePack(void);
/* Copies the game state back from gSaveImage after a card load. */
void x3_xglMcImageUnpack(void);

#endif /* INCLUDE_MAIN_MCSAVEIMAGE_H */
