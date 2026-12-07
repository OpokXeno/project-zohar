/* header_harvest: hand-maintained (tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_GAMELOOPRUNTIME_H
#define INCLUDE_MAIN_GAMELOOPRUNTIME_H

/* Functions of main/gameLoopRuntime used by other TUs. */

#include "shared.h"

/* Save image written by stateSave and read back by stateRestore (0xA40 bytes). */
typedef struct StateSaveImage {
    s32 saveTag;              /* 0x00: copy of GameLoopBlock.placeNumber, the place number */
    f32 positionX;            /* 0x04: position of display model 0 (model +0x40); the placement starts
                                       put 0x04..0x10 back into GameLoopBlock.entryPosition */
    f32 positionY;            /* 0x08: model +0x44 */
    f32 positionZ;            /* 0x0C: model +0x48 */
    f32 positionW;            /* 0x10: model subobject +0x54 */
    s32 storyProgress;        /* 0x14: copy of gStoryProgress, the story progress word */
    u8 bitmapA[0x80];         /* 0x18: copy of gSaveBitmapA */
    u8 saveFlagBytes[0x20];   /* 0x98: copy of gSaveFlagBytes */
    u8 saveWordTable[0x200];  /* 0xB8: copy of gSaveWordTable */
    u8 bitmapB[0x80];         /* 0x2B8: copy of gSaveBitmapB */
    s8 inventoryTable[0x6C0]; /* 0x338: copy of gInventoryTable */
    s32 money;                /* 0x9F8: copy of gInventoryMoney */
    u8 tail[0x44];            /* 0x9FC: copy of gPartyCostumes (per-character resource slot values) */
} StateSaveImage;

s32 x3_stateSave(StateSaveImage *saveImage);
s32 x3_stateRestore(StateSaveImage *saveImage);

int x3_itemHeldOrWornTest(int rollKind);
int x3_itemCountGet(int category, int itemId);
int x3_bitmapTestBit(int bitIndex);
int x3_bitmapSetBit(int bitIndex, int newBit);
int x3_bitmapSecondTestBit(int bitIndex);
int x3_bitmapSecondSetBit(int bitIndex, int newBit);
/* Read and write the story progress word (gStoryProgress), the number that measures how far the story has gone. */
int x3_storyProgressGet(void);
int x3_storyProgressSet(int storyProgress);
unsigned char x3_saveFlagByteGet(int flagNumber);
int x3_saveFlagByteSet(int flagNumber, int storedFlagByte);
int x3_saveWordTestBit(int bitIndex, int useSecondHalf);
int x3_saveWordSetBit(int bitIndex, int useSecondHalf, int newBit);
int x3_itemCountSet(int category, int itemId, int count);
int x3_resourceKeyReplace(int key);

/* itemCountGet / itemCountSet: the inventory gInventoryTable holds INVENTORY_CATEGORY_CAPACITY item counts per category
 * ([category * INVENTORY_CATEGORY_CAPACITY + itemId]); category INVENTORY_KIND_MONEY is the money, gInventoryMoney. */
#define INVENTORY_KIND_MONEY 10
#define INVENTORY_CATEGORY_CAPACITY 0xC0
/* Most money gInventoryMoney holds (itemCountSet and inventoryMoneyAdd clamp to it). */
#define INVENTORY_MONEY_MAX 99999999

extern signed char x3_gInventoryTable[];
extern int x3_gInventoryMoney;

/* Refreshes the party resources after a change of the party (not a per-frame update). */
void x3_partyResourcesUpdate(void);

/* Types owned by main/gameLoopRuntime (the stream/payload loader) and shared with other TUs. */

/* Payload header returned by xcLocatePayload. */
typedef struct XcDataSection {
    unsigned char unk_00[0x8];
    int headerWord08;  /* 0x08: read by partyResourcesUpdate */
    int headerWord0C;  /* 0x0C: read by partyResourcesUpdate */
    int contentOffset; /* 0x10, added to the header address */
    int contentSize;   /* 0x14 */
} XcDataSection;

int x3_gameLoopLoadStreams(void);
/* Fetches and installs the loaded stream blocks (character code stream, no VM involved). */
int x3_streamInstallPoll(int resetRequested);

#endif
