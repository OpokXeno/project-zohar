#include "common.h"
#include "shared.h"

#include "main/saveScreen.h"
#include "main/undulate.h"
#include "main/xenoActor.h"
#include "main/xgl_cd.h"
#include "ov02/scene_load.h"
#include "ov02/unit_tbl.h"
#include "ov02/robo.h"
#include "ov02/battle_stat_flags.h"
#include "ov02/battle_counters.h"

struct XenoActor;

struct BattleUnit;

struct FadeTask;

/* Side argument of unitTblGet and the count helpers: players, enemies, or anything else for both tables. */
enum { UNIT_SIDE_PLAYER = 0, UNIT_SIDE_ENEMY = 1, UNIT_SIDE_ALL = 2 };

/* Slot layout of unitTbl: players use slots 0 to UNIT_PL_SLOTS - 1, enemies the next UNIT_EN_SLOTS of UNIT_TBL_SLOTS.
 */
#define UNIT_PL_SLOTS 3
#define UNIT_EN_SLOTS 5
#define UNIT_TBL_SLOTS 8

/* The unit objects of the battle: players first, then enemies. */
static BattleUnit *unitTbl[UNIT_TBL_SLOTS];
static int unitPlNum;
static int unitEnNum;

typedef struct ObjectTask ObjectTask;

struct XenoLight;

extern XglTaskPrefix *xglTaskEntryPrev(XglTaskScheduler *scheduler, int (*callback)(XglTaskPrefix *task),
                                       XglTaskPrefix *entry);
extern XglTaskPrefix *xglTaskEntryNext(XglTaskScheduler *scheduler, int (*callback)(XglTaskPrefix *task),
                                       XglTaskPrefix *entry);

struct ObjectTask {
    XglTaskPrefix task;   /* the scheduler header xglTaskEntryNext maintains. */
    void *workAllocation; /* the unit remover passes this slot to objWorkFree. */
};


/*
 * Partial view of the unit record beyond the published ObjectTask prefix
 * (task+work, ending at +0x14, include/shared.h): unitSetInterpTime and
 * unitMotGet both follow a pointer immediately after that prefix, and
 * unitWpnMotSet reads a 4-entry pointer array starting eight bytes further.
 * Both point at actors (struct XenoActor): unitWpnMotSet forwards the entry it reads to
 * ACT_animGetData/ACT_setMotion. No other byte of this wider record is
 * claimed, and the relationship between this pointer and ObjectTask.workAllocation is
 * not evidenced here.
 */
typedef struct BattleUnitActors BattleUnitActors;

struct BattleUnitActors {
    ObjectTask task;                          /* +0x00..+0x13: the ObjectTask
                                               * prefix, opaque here */
    struct XenoActor *motionActor;            /* +0x14 */
    unsigned char unmodeled_018[0x1c - 0x18]; /* +0x18..+0x1b */
    struct XenoActor *wpnActor[4];            /* +0x1c */
    struct XenoActor *subActor;               /* +0x2c: unitRemoveActor disposes it
                                               * first when it is set */
};

/* The same eight unit pointers have full-record and scheduler-prefix views. */
typedef union UnitTableStorage {
    BattleUnitActors *actorSets[8];
    ObjectTask *taskHeaders[8];
} UnitTableStorage;

void x3_unitInit(void) {
    memset(&unitTbl, 0, sizeof(unitTbl));
    unitPlNum = 0;
    unitEnNum = 0;
}

int x3_unitTblGet(int side, BattleUnit ***sideUnitTable) {
    if (side == UNIT_SIDE_PLAYER) {
        *sideUnitTable = unitTbl;
        return UNIT_PL_SLOTS;
    }
    if (side == UNIT_SIDE_ENEMY) {
        *sideUnitTable = &unitTbl[UNIT_PL_SLOTS];
        return UNIT_EN_SLOTS;
    }
    *sideUnitTable = unitTbl;
    return UNIT_TBL_SLOTS;
}

/*
 * Stores object in the first empty slot of the side's range: side 0 uses slots 0..2 (players), side 1 uses
 * slots 3..7 (enemies). Returns the slot index, or -1 when the side is unknown or no slot is free.
 */
int x3_unitTblSet(int side, BattleUnit *battleUnit) {
    int sideFirst;
    int sideEnd;
    int i;

    if (side == UNIT_SIDE_PLAYER) {
        sideFirst = 0;
        sideEnd = UNIT_PL_SLOTS;
    } else if (side == UNIT_SIDE_ENEMY) {
        sideFirst = UNIT_PL_SLOTS;
        sideEnd = UNIT_TBL_SLOTS;
    } else {
        return -1;
    }
    for (i = sideFirst; i < sideEnd; i++) {
        if (unitTbl[i] == 0) {
            unitTbl[i] = battleUnit;
            if (i < UNIT_PL_SLOTS) {
                x3_counterBlockIncrementById(battleUnit->stats->lookupKey);
                unitPlNum++;
            } else {
                unitEnNum++;
            }
            return i;
        }
    }
    return -1;
}

int x3_unitTblRemove(BattleUnit *battleUnit) {
    BattleUnit **units = unitTbl;
    int i;

    for (i = 0; i < UNIT_TBL_SLOTS; i++) {
        if (units[i] == battleUnit) {
            units[i] = 0;
            if (i < UNIT_PL_SLOTS) {
                unitPlNum--;
            } else {
                unitEnNum--;
            }
            return 1;
        }
    }
    return 0;
}

/* Counts the units of side that are not flagged 0x8000, or that calcStatGet accepts for row 1 with flag 1 or 2. */
int x3_unitLiveNumGet(int side) {
    BattleUnit **sideUnitTable;
    int sideUnitCount;
    int i;
    int acceptedCount;

    acceptedCount = 0;
    i = 0;
    sideUnitCount = x3_unitTblGet(side, &sideUnitTable);
    if (sideUnitCount > 0) {
        do {
            if (sideUnitTable[i] != 0) {
                if (!(sideUnitTable[i]->targetingFlags & BATTLE_UNIT_UNTARGETABLE) ||
                    x3_calcStatGet(sideUnitTable[i], 1, 1) != 0 || x3_calcStatGet(sideUnitTable[i], 1, 2) != 0) {
                    acceptedCount++;
                }
            }
            i++;
        } while (i < sideUnitCount);
    }
    return acceptedCount;
}

/* Counts the non-null units of side whose targetingFlags has BATTLE_UNIT_COMMAND_ACTIVE set. */
int x3_unitCountCommandActive(int side) {
    BattleUnit **sideUnitTable;
    BattleUnit **cursor;
    int sideUnitCount;
    int remaining;
    int flaggedUnitCount;

    sideUnitCount = x3_unitTblGet(side, &sideUnitTable);
    flaggedUnitCount = 0;
    if (sideUnitCount > 0) {
        cursor = sideUnitTable;
        remaining = sideUnitCount;
        do {
            BattleUnit *sideUnit = *cursor;

            cursor++;
            if (sideUnit != 0) {
                flaggedUnitCount += sideUnit->targetingFlags & BATTLE_UNIT_COMMAND_ACTIVE;
            }
            remaining--;
        } while (remaining != 0);
    }
    return flaggedUnitCount;
}

s32 x3_unitPlNumGet(void) {
    return unitPlNum;
}

s32 x3_unitEnNumGet(void) {
    return unitEnNum;
}

/* Returns the unit at an index of the combined unit table (side 2), or 0 for a negative index or one above the count.
 * The check is count < index, so index == count is not rejected and reads the slot after the table. */
BattleUnit *x3_unitTblEntryGet(int combinedUnitIndex) {
    BattleUnit **combinedUnits;
    int combinedUnitCount;

    combinedUnitCount = x3_unitTblGet(UNIT_SIDE_ALL, &combinedUnits);
    if (combinedUnitCount < combinedUnitIndex || combinedUnitIndex < 0) {
        return 0;
    }
    return combinedUnits[combinedUnitIndex];
}
