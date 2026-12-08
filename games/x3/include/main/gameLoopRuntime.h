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

/* The image is part of the save file: its size is the original's. */
_Static_assert(sizeof(StateSaveImage) == 0xA40, "the saved state keeps its file layout");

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

int x3_gameLoopLoadStreams(void);
/* Fetches and installs the loaded stream blocks (character code stream, no VM involved). */
int x3_streamInstallPoll(int resetRequested);

/* Reset the game-loop runtime state that tracks RPC query results and per-session flags. */
s32 x3_gameLoopResetRpcState(void);

/* Picks the file key of the menu atlas (gMenuAtlasBuffer) for the current story progress and queues its load unless the
 * runtime storage already holds it. `forceDefault` resets the stored id first. */
s32 x3_menuAtlasLoadForStoryProgress(s32 forceDefault);

/* Requests the resident file (RESIDENT_FILE_KEY) into the block RESIDENT_FILE_TAG; returns non-zero when the request
   was queued or the block already holds it. */
s32 x3_residentFileRequest(void);

/* Caches up to three ids of the current battle roster and finds the slot of the cursor entry. */
void x3_battleRosterCacheRefresh(void);

/* The runtime block is read through the global directly: a local pointer changes the base register allocation. */
s32 x3_gameLoopLoadFirstStream(s32 forceReload);

/* pathBuffer is held in a register across the calls, as in the original. */
s32 x3_gameLoopLoadSoundStream(void);

/* Rebuilds the queue of resolved block slots in the game-loop runtime block: every non-zero first key of the state
 * block's committed triples is resolved and the results are appended to the queue, counted by queueCount. */
void x3_gameLoopRebuildQueue(void);

/*
 * Queues the loads of the party resource files: for every cached roster entry its model file, two selectable files and
 * second file go into the tagged pool blocks (no hardware register is written), then the cursor entry's payload;
 * returns 1 when every request succeeded.
 * Every storage access goes through gameLoopRuntimeStorageGet(), as the original reloads the
 * storage address for the loop test, the id walk and the cursor read.
 */
s32 x3_partyResourcesRequest(void);

#endif
