#include "common.h"
#include "main/mcSaveImage.h"
#include "main/optionsSceneReturn.h"
#include "main/gameLoopRuntime.h"
#include "main/sefEffectRuntime.h"

/* Adds amount to the money and stores the sum clamped to 0..INVENTORY_MONEY_MAX. */
int x3_inventoryMoneyAdd(int amount) {
    int money;

    money = x3_itemCountGet(INVENTORY_KIND_MONEY, 0) + amount;
    if (money > INVENTORY_MONEY_MAX) {
        amount = INVENTORY_MONEY_MAX;
    } else if (money < 0) {
        amount = 0;
    } else {
        amount = money;
    }
    return x3_itemCountSet(INVENTORY_KIND_MONEY, 0, amount);
}


/* Empties the ring of recently obtained items kept in the save image: both indices to 0 and every slot cleared. */
void x3_xglMcAgedEntriesReset(void) {
    x3_gSaveImage.ringWriteIndex = 0;
    x3_gSaveImage.ringCursor = 0;
    memset(x3_gSaveImage.agedEntries, 0, sizeof(x3_gSaveImage.agedEntries));
}

/* Returns the slot of the recent-item ring that holds the entry (category, itemId), or -1 when no slot does. */
int x3_xglMcAgedEntriesFind(int category, int itemId) {
    s32 slot;

    for (slot = 0; slot < XGL_MC_AGED_ENTRY_COUNT; slot++) {
        if (x3_gSaveImage.agedEntries[slot].category == category && x3_gSaveImage.agedEntries[slot].itemId == itemId) {
            return slot;
        }
    }
    return -1;
}

/* Records (category, itemId) as the newest recent item. An entry already in the ring is moved to the newest slot: the
   other entries are compacted towards the end of the ring and the free slots at its start are cleared. */
void x3_xglMcAgedEntriesPush(int category, int itemId) {
    AgedEntry entry;
    AgedEntry compacted[XGL_MC_AGED_ENTRY_COUNT];
    s32 slot;
    s32 age;
    s32 found;

    if (category > 0 && category < 8 && itemId != 0) {
        found = x3_xglMcAgedEntriesFind(category, itemId);
        if (found != -1) {
            if (found == x3_gSaveImage.ringCursor) {
                return;
            }
            if (found != x3_gSaveImage.ringWriteIndex) {
                slot = XGL_MC_AGED_ENTRY_COUNT - 1;
                for (age = 0; age < XGL_MC_AGED_ENTRY_COUNT; age++) {
                    entry = *x3_xglMcTableGetAgedEntry(age);
                    if (entry.category != category || entry.itemId != itemId) {
                        compacted[slot] = entry;
                        slot--;
                    }
                }
                for (; slot >= 0; slot--) {
                    compacted[slot].category = 0;
                    compacted[slot].itemId = 0;
                }
                /* plain memcpy() compiled to a call; the original copies the ring inline */
                __builtin_memcpy(x3_gSaveImage.agedEntries, compacted, sizeof(compacted));
                x3_gSaveImage.ringCursor = XGL_MC_AGED_ENTRY_COUNT - 1;
                x3_gSaveImage.ringWriteIndex = 0;
            }
        }
        x3_gSaveImage.agedEntries[x3_gSaveImage.ringWriteIndex].category = category;
        x3_gSaveImage.agedEntries[x3_gSaveImage.ringWriteIndex].itemId = itemId;
        x3_gSaveImage.ringCursor = x3_gSaveImage.ringWriteIndex;
        x3_gSaveImage.ringWriteIndex++;
        if (x3_gSaveImage.ringWriteIndex >= XGL_MC_AGED_ENTRY_COUNT) {
            x3_gSaveImage.ringWriteIndex = 0;
        }
    }
}

/* Returns the slot of the recent-item ring written age entries before the newest one; age 0 is ringCursor itself. */
AgedEntry *x3_xglMcTableGetAgedEntry(int age) {
    s32 ringIndex;

    ringIndex = (x3_gSaveImage.ringCursor - age) + XGL_MC_AGED_ENTRY_COUNT;
    return &x3_gSaveImage.agedEntries[ringIndex % XGL_MC_AGED_ENTRY_COUNT];
}

/* The image is checksummed on a by-value copy whose checksum field reads 1. */
int x3_xglMcImageChecksum(SaveImage *image, int store) {
    SaveImage work;
    unsigned char *bytes;
    int i;
    u64 sum;
    u64 storedChecksum;

    work = *image;
    work.checksum = 1;
    storedChecksum = image->checksum;
    bytes = (unsigned char *)&work;
    sum = 0;
    for (i = 0; i < sizeof(work); i++) {
        sum += (u64)(unsigned char)~*bytes++ * (i + 1);
    }
    sum = ~sum;
    if (store) {
        image->checksum = sum;
    } else if (storedChecksum != sum) {
        return 0;
    }
    return 1;
}

extern int x3_gSavedBoostStock;
extern int x3_gSavedBoostProgress;
extern unsigned char x3_gDatabaseEntryFlags[];
extern unsigned char x3_gModelViewerSeenFlags[];
extern unsigned char x3_gSegmentDoorStates[];
extern u8 x3_gEpisodeTwoBonusFlag;
void x3_xglClockRead(XglClock *clock);
unsigned int x3_xglClockDayTime2UInt(XglClock *clock_time);
void x3_xglClockUInt2DayTime(XglClock *clock_time, unsigned int elapsed);
void x3_soundDriverSetStreamMode(s32 streamEnable);

/* The record of a unit in memory has real pointers for the last hit's unit and command (+0xD0 and +0xD8), where the
 * file holds two 32-bit words (+0xD0 and +0xD4). The file gets zero for them, since an address does not outlive the
 * run, and the rest of the record follows at +0xD8. A load sets both pointers to null. */
#define BATTLE_STATS_FRONT 0xD0
_Static_assert(offsetof(BattleStats, mainEntryUnit) == BATTLE_STATS_FRONT, "mainEntryUnit");
_Static_assert(sizeof(BattleStats) - offsetof(BattleStats, unk_D8) == SAVE_BATTLE_STATS_SIZE - 0xD8,
               "the tail of BattleStats");

static void battleStatsPack(unsigned char *file, const BattleStats *stats) {
    memcpy(file, stats, BATTLE_STATS_FRONT);
    memset(file + BATTLE_STATS_FRONT, 0, 8);
    memcpy(file + 0xD8, (const unsigned char *)stats + offsetof(BattleStats, unk_D8), SAVE_BATTLE_STATS_SIZE - 0xD8);
}

static void battleStatsUnpack(BattleStats *stats, const unsigned char *file) {
    memcpy(stats, file, BATTLE_STATS_FRONT);
    stats->mainEntryUnit = 0;
    stats->mainEntryLink = 0;
    memcpy((unsigned char *)stats + offsetof(BattleStats, unk_D8), file + 0xD8, SAVE_BATTLE_STATS_SIZE - 0xD8);
}

/* Stores the play time since the new-game clock, copies the roster, story state, battle, Database, model viewer and
 * Segment File tables into the image, notes the Episode II clear data flag and the clear mark, counts the save, stamps
 * formatMark and writes the checksum. kept: __builtin_memcpy, plain memcpy is emitted as a call. */
void x3_xglMcImagePack(void) {
    XglClock now;
    SaveBattleState *battle;
    int i;

    x3_xglClockRead(&now);
    x3_xglClockUInt2DayTime(&x3_gSaveImage.playTime, x3_xglClockDayTime2UInt(&now) - x3_gSaveGameHeader.startTime);
    __builtin_memcpy(&x3_gSaveImage.rosterTable, &x3_gBattleRosterTable, sizeof(x3_gBattleRosterTable));
    x3_stateSave(&x3_gSaveImage.savedState);
    battle = &x3_gSaveImage.battle;
    for (i = 0; i < BATTLE_UNIT_COUNT; i++) {
        battleStatsPack(battle->keySlots[i], &x3_gBattleKeySlots[i]);
    }
    __builtin_memcpy(battle->expRecords, x3_gExpRecords, sizeof(battle->expRecords));
    battle->savedBoostStock = x3_gSavedBoostStock;
    battle->savedBoostProgress = x3_gSavedBoostProgress;
    __builtin_memcpy(battle->partyRecords, x3_partyRecordTable, sizeof(battle->partyRecords));
    __builtin_memcpy(battle->enemyRecords, x3_enemyRecordTable, sizeof(battle->enemyRecords));
    __builtin_memcpy(&battle->statusBlock, &x3_gBattleStatusBlock, sizeof(x3_gBattleStatusBlock));
    __builtin_memcpy(x3_gSaveImage.newGameClearedRegion157C, x3_gDatabaseEntryFlags,
                     sizeof(x3_gSaveImage.newGameClearedRegion157C));
    __builtin_memcpy(x3_gSaveImage.newGameClearedRegion146D, x3_gSegmentDoorStates,
                     sizeof(x3_gSaveImage.newGameClearedRegion146D));
    __builtin_memcpy(x3_gSaveImage.newGameClearedRegion147C, x3_gModelViewerSeenFlags,
                     sizeof(x3_gSaveImage.newGameClearedRegion147C));
    x3_gSaveImage.episodeTwoBonusFlag = x3_gEpisodeTwoBonusFlag;
    if (x3_gGameLoopRuntimeStorage.loopFlags & 0x8000000) {
        x3_gSaveImage.clearMark = 1;
    }
    if (x3_gGameLoopRuntimeStorage.placeNumber == 0x1DB0) {
        x3_gSaveImage.map1DB0SaveCount++;
    }
    x3_gSaveImage.formatMark = 1;
    if (x3_gSaveImage.saveCount < XGL_MC_SAVE_COUNT_MAX) {
        x3_gSaveImage.saveCount++;
    }
    x3_xglMcImageChecksum(&x3_gSaveImage, 1);
}

/* Moves the new-game clock back by the saved play time and copies every table xglMcImagePack packs back out; the
 * caller restores the state record. The Episode II clear data flag (gEpisodeTwoBonusFlag) is taken from the image when
 * it is clear in the game, otherwise the game's flag is written into the image. */
void x3_xglMcImageUnpack(void) {
    XglClock now;
    unsigned int playTime;
    SaveBattleState *battle;
    int i;

    x3_xglClockRead(&now);
    playTime = x3_xglClockDayTime2UInt(&x3_gSaveImage.playTime);
    x3_gSaveGameHeader.startTime = x3_xglClockDayTime2UInt(&now) - playTime;
    __builtin_memcpy(&x3_gBattleRosterTable, &x3_gSaveImage.rosterTable, sizeof(x3_gBattleRosterTable));
    battle = &x3_gSaveImage.battle;
    for (i = 0; i < BATTLE_UNIT_COUNT; i++) {
        battleStatsUnpack(&x3_gBattleKeySlots[i], battle->keySlots[i]);
    }
    __builtin_memcpy(x3_gExpRecords, battle->expRecords, sizeof(battle->expRecords));
    x3_gSavedBoostStock = battle->savedBoostStock;
    x3_gSavedBoostProgress = battle->savedBoostProgress;
    __builtin_memcpy(x3_partyRecordTable, battle->partyRecords, sizeof(battle->partyRecords));
    __builtin_memcpy(x3_enemyRecordTable, battle->enemyRecords, sizeof(battle->enemyRecords));
    __builtin_memcpy(&x3_gBattleStatusBlock, &battle->statusBlock, sizeof(x3_gBattleStatusBlock));
    __builtin_memcpy(x3_gDatabaseEntryFlags, x3_gSaveImage.newGameClearedRegion157C,
                     sizeof(x3_gSaveImage.newGameClearedRegion157C));
    __builtin_memcpy(x3_gSegmentDoorStates, x3_gSaveImage.newGameClearedRegion146D,
                     sizeof(x3_gSaveImage.newGameClearedRegion146D));
    __builtin_memcpy(x3_gModelViewerSeenFlags, x3_gSaveImage.newGameClearedRegion147C,
                     sizeof(x3_gSaveImage.newGameClearedRegion147C));
    /* PORT: the options are the program's settings, not the save's. The original set the sound mode of the save
     * here, x3_xglMcOptionsApply sets that of the settings. */
    x3_xglMcOptionsApply();
    if (x3_gEpisodeTwoBonusFlag == 0) {
        x3_gEpisodeTwoBonusFlag = x3_gSaveImage.episodeTwoBonusFlag;
    } else if (x3_gSaveImage.episodeTwoBonusFlag == 0) {
        x3_gSaveImage.episodeTwoBonusFlag = 1;
    }
}

/* The save image. Its parts that other files name (options, thumbnail, shop rows) are macros of the header. */
SaveImage x3_gSaveImage;

int x3_gSavedBoostStock = 0;
int x3_gSavedBoostProgress = 0;
