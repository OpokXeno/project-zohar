/*
 * OV02 original TU 70: 0x00aa1908..0x00aa2268 (17 functions)
 */
#include "common.h"
#include "ov02/robo_param.h"
#include "ov02/robo_res.h"
#include "ov02/robo_map.h"
#include "ov02/robo_motion.h"
#include "ov02/robo_cmd.h"
#include "ov02/robo_deadseq.h"
#include "ov02/robo_history.h"
#include "ov02/robo_kaogura.h"
#include "ov02/robo_menu.h"
#include "ov02/robo_pos.h"
#include "ov02/robo_script.h"
#include "ov02/robo_state.h"
#include "ov02/robo_think.h"
#include "ov02/robo_attackseq.h"
#include "ov02/robo_attackseq_state.h"
#include "ov02/robo_unit_natives.h"
#include "ov02/roboFacing.h"
#include "ov02/robo.h"
#include "ov02/robo_battle_table.h"
#include "ov02/robo_battle.h"
#include "main/assert_fail.h"
#include "ov02/robo_order.h"
#include "main/runtime.h"

typedef int s32;

typedef signed char s8;

typedef unsigned char u8;

/* Whether an order entry still takes part in the order. */
typedef enum RoboOrderEntryState { ROBO_ORDER_ENTRY_INACTIVE, ROBO_ORDER_ENTRY_ACTIVE } RoboOrderEntryState;

/* One entry of the robo order table: a key and an active flag. */
typedef struct RoboOrderEntry {
    s32 key; /* 0x00 */
    /* An enum, not s32: with s32 the insert in roboOrderInsertBefore orders its two stores differently (8 words; the
     * enum's own alias set lets the key store go first). */
    RoboOrderEntryState active; /* 0x04: cleared by roboOrderClearKey */
} RoboOrderEntry;

/* The robo order table at gRoboOrderTable, 0x78 bytes. */
typedef struct RoboOrderTable {
    RoboOrderEntry orderEntries[ROBO_BATTLE_UNIT_COUNT]; /* 0x00..0x67 */
    s32 orderEntryCount;                                 /* 0x68 */
    u8 unk_6C[4];
    s32 orderCursor; /* 0x70: -1 after reset */
    s32 currentKey;  /* 0x74: key of the entry the order last stopped on */
} RoboOrderTable;

static RoboOrderTable gRoboOrderTable;

/* Reads the special flag word of the battle (the field is named orderCurrentUnit, but it holds rule bits set by the
 * script native specialFlag, not a unit). */
s32 x3_roboSpecialFlagsGet(void) {
    return x3_gRoboBattleTable.specialFlags;
}

/* Writes the special flag word of the battle (script native specialFlag). */
void x3_roboSpecialFlagsSet(s32 unitId) {
    x3_gRoboBattleTable.specialFlags = unitId;
}

const char x3_gRoboOrderCallerFile[24] = "robo_order.euc.c";


/* Key of the order entry under the cursor, or -1 when the cursor is out of range (robo_battle.c passes it to
 * roboBattleUnitGet). */
s32 x3_roboOrderCursorKey(void) {
    RoboOrderTable *order = &gRoboOrderTable;
    s32 cursor;

    if (x3_roboOrderCursorOutOfRange() != 0) {
        return -1;
    }
    cursor = order->orderCursor;
    if (cursor < 0 || cursor >= order->orderEntryCount) {
        return -1;
    }
    return order->orderEntries[cursor].key;
}


/* Marks units for a half turn (mode 1: the enemy slots, mode 2: the player slots), resets the order and advances it. */
s32 x3_roboOrderStart(s32 orderMode) {
    s32 battleSlot;
    BattleActor *actor;

    if (orderMode == 1) {
        for (battleSlot = ROBO_BATTLE_PLAYER_COUNT; battleSlot < ROBO_BATTLE_UNIT_COUNT; battleSlot++) {
            actor = x3_roboBattleUnitGet(battleSlot, x3_gRoboOrderCallerFile, 0x34);
            if (x3_battleActorHasUnitHandle(actor) != 0) {
                actor->battleUnit->targetingFlags |= BATTLE_UNIT_FACING_AWAY;
            }
        }
    }
    if (orderMode == 2) {
        for (battleSlot = 0; battleSlot < ROBO_BATTLE_PLAYER_COUNT; battleSlot++) {
            actor = x3_roboBattleUnitGet(battleSlot, x3_gRoboOrderCallerFile, 0x3E);
            if (x3_battleActorHasUnitHandle(actor) != 0) {
                actor->battleUnit->targetingFlags |= BATTLE_UNIT_FACING_AWAY;
            }
        }
    }
    x3_roboOrderReset();
    return x3_roboOrderAdvance(orderMode);
}

/* Clears the order table and sets its cursor to -1 (before the first entry). */
void x3_roboOrderReset(void) {
    memset(&gRoboOrderTable, 0, sizeof(RoboOrderTable));
    gRoboOrderTable.orderCursor = -1;
}

/* Whether the cursor is outside the entries of the order. */
s32 x3_roboOrderCursorOutOfRange(void) {
    s32 cursorOutOfRange;

    cursorOutOfRange = 0;
    if ((gRoboOrderTable.orderCursor < 0) || (gRoboOrderTable.orderCursor >= gRoboOrderTable.orderEntryCount)) {
        cursorOutOfRange = 1;
    }
    return cursorOutOfRange;
}

/* Number of entries in the order. */
s32 x3_roboOrderGetCounter(void) {
    return gRoboOrderTable.orderEntryCount;
}

/* Marks every entry keyed key inactive. The original also left the key of the last entry visited in the result
 * register, which no caller reads. */
void x3_roboOrderClearKey(s32 key) {
    RoboOrderEntry *orderEntry;
    s32 lastKey;
    s32 remaining;

    remaining = gRoboOrderTable.orderEntryCount;
    if (remaining > 0) {
        orderEntry = gRoboOrderTable.orderEntries;
        do {
            lastKey = orderEntry->key;
            if (lastKey == key) {
                orderEntry->active = ROBO_ORDER_ENTRY_INACTIVE;
            }
            remaining -= 1;
            orderEntry += 1;
        } while (remaining != 0);
    }
}

/* Advances the order in mode 0. The result of roboOrderAdvance(0) is left in $v0 and read by the caller. */
s32 x3_roboOrderAdvanceDefault(void) {
    return x3_roboOrderAdvance(0);
}

/* Appends an active entry for battleSlot at the end of the order. */
void x3_roboOrderAppend(s32 battleSlot) {
    s32 entryPosition;

    if (gRoboOrderTable.orderEntryCount >= ROBO_BATTLE_UNIT_COUNT) {
        x3_assertFailed("pOrder->nListNum < (int)NUM_OF(pOrder->aList)", x3_gRoboOrderCallerFile, 0x7E);
    }
    x3_roboBattleUnitGet(battleSlot, x3_gRoboOrderCallerFile, 0x81);
    gRoboOrderTable.orderEntries[gRoboOrderTable.orderEntryCount].key = battleSlot;
    /* The count is held in entryPosition: orderEntries[orderEntryCount++] differs by 10 words. */
    entryPosition = gRoboOrderTable.orderEntryCount;
    gRoboOrderTable.orderEntryCount = entryPosition + 1;
    gRoboOrderTable.orderEntries[entryPosition].active = ROBO_ORDER_ENTRY_ACTIVE;
}

/* Inserts an active entry for newKey in front of the entry keyed key, keeps the cursor on the same entry and
 * refreshes the current key; logs an error when key is not in the order. */
void x3_roboOrderInsertBefore(s32 key, s32 newKey) {
    RoboOrderTable *order = &gRoboOrderTable;
    s32 insertPosition;
    s32 i;

    insertPosition = -1;
    for (i = 0; i < order->orderEntryCount + 1; i++) {
        if (order->orderEntries[i].key == key) {
            insertPosition = i;
            break;
        }
    }
    if (insertPosition == -1) {
        /* JP: 置換元が見つかりません
         * EN: Replacement source not found */
        x3_debugLogSourcePosition(
            x3_gRoboOrderCallerFile, 0x9C,
            "\303\326\264\271\270\265\244\254\270\253\244\304\244\253\244\352\244\336\244\273\244\363");
        return;
    }
    {
        /* Copies counted from the last entry: the plain downward loop from orderEntryCount to insertPosition differs by
         * 15 words. */
        s32 tailIndex = order->orderEntryCount - 1;

        for (i = 0; i < order->orderEntryCount - insertPosition; i++) {
            order->orderEntries[tailIndex - i + 1] = order->orderEntries[tailIndex - i];
        }
    }
    order->orderEntries[insertPosition].key = newKey;
    order->orderEntries[insertPosition].active = ROBO_ORDER_ENTRY_ACTIVE;
    order->orderEntryCount++;
    if (insertPosition < order->orderCursor) {
        order->orderCursor++;
    }
    if (order->orderCursor < 0) {
        x3_assertFailed("0 <= pOrder->nPos", x3_gRoboOrderCallerFile, 0xAF);
    }
    order->currentKey = order->orderEntries[order->orderCursor].key;
}

/* Key of the entry at orderEntryIndex. */
s32 x3_roboOrderEntryKey(s32 orderEntryIndex) {
    return gRoboOrderTable.orderEntries[orderEntryIndex].key;
}

/* Index of the first active entry keyed key, or -1. */
s32 x3_roboOrderEntryFindByKey(s32 key) {
    /* Table held in a local: with direct gRoboOrderTable access the function is 21 words, not 22. */
    RoboOrderTable *order = &gRoboOrderTable;
    s32 entryPosition;

    for (entryPosition = 0; entryPosition < order->orderEntryCount; entryPosition++) {
        if (order->orderEntries[entryPosition].active != 0 && order->orderEntries[entryPosition].key == key) {
            return entryPosition;
        }
    }
    return -1;
}

/* Returns the order cursor (the position in the order; roboBattleStart and roboBattleTurnBegin compare it with 0 and
 * the entry count). */
s32 x3_roboOrderGetCursor(void) {
    return gRoboOrderTable.orderCursor;
}


/* Advances the order to the next unit that has a handle and nonzero HP and stores its key as the current
 * key. Past the last entry it calls roboOrderBuild(orderMode) and returns 1, otherwise 0. */
s32 x3_roboOrderAdvance(s32 orderMode) {
    /* Table held in a local: direct gRoboOrderTable access gives 81 words, not 74. */
    RoboOrderTable *order = &gRoboOrderTable;
    BattleActor *actor;
    s32 pastEnd;

    pastEnd = 0;
    /* The bound is tested inside the loop: as the for condition (with the end test after the
     * loop) it is copied to the loop entry: 83 words instead of 74. */
    for (order->orderCursor++;; order->orderCursor++) {
        if (order->orderCursor >= order->orderEntryCount) {
            x3_roboOrderBuild(orderMode);
            pastEnd = 1;
            break;
        }
        actor = x3_roboBattleUnitGet(order->orderEntries[order->orderCursor].key, x3_gRoboOrderCallerFile, 0xE3);
        if (x3_battleActorHasUnitHandle(actor) != 0 && ROBO_ACTOR_STATS(actor)->hp != 0) {
            x3_roboBattleUnitGet(order->orderEntries[order->orderCursor].key, x3_gRoboOrderCallerFile, 0xE8);
            if (order->orderCursor < 0) {
                x3_assertFailed("0 <= pOrder->nPos", x3_gRoboOrderCallerFile, 0xED);
            }
            order->currentKey = order->orderEntries[order->orderCursor].key;
            break;
        }
    }
    return pastEnd;
}


/* Compares two units by their turn score ((100 - speed) * delay plus a roll), then by slot; returns the difference of
 * the two ranks. */
int x3_roboOrderCompare(const void *firstUnitIdPtr, const void *secondUnitIdPtr) {
    const s32 *firstUnitId = firstUnitIdPtr;
    const s32 *secondUnitId = secondUnitIdPtr;
    BattleActor *firstActor;
    BattleActor *secondActor;
    s32 firstRank;
    s32 secondRank;

    firstActor = x3_roboBattleUnitGet(*firstUnitId, x3_gRoboOrderCallerFile, 0xFB);
    secondActor = x3_roboBattleUnitGet(*secondUnitId, x3_gRoboOrderCallerFile, 0xFC);
    firstRank = x3_roboParamRollScore(firstActor);
    secondRank = x3_roboParamRollScore(secondActor);
    if (firstRank == secondRank) {
        firstRank = x3_roboBattleUnitSlot(firstActor);
        secondRank = x3_roboBattleUnitSlot(secondActor);
    }
    return firstRank - secondRank;
}

/* Rebuilds the order from the battle units that have a handle, sorted by roboOrderCompare, and appends them for
 * orderMode: 0 all units, 1 the player slots (below ROBO_BATTLE_PLAYER_COUNT), 2 the enemy slots, 3 players then
 * enemies, 4 enemies then players, 5 the first unit whose active flag is set, then the rest. Leaves the cursor on the
 * first entry. */
void x3_roboOrderBuild(s32 orderMode) {
    s32 unitSlots[ROBO_BATTLE_UNIT_COUNT];
    BattleActor *actor;
    s32 unitCount;
    s32 battleSlot;
    s32 i;
    s32 leadSlot;
    RoboOrderTable *order = &gRoboOrderTable;

    x3_roboOrderReset();
    unitCount = 0;
    for (battleSlot = 0; battleSlot < ROBO_BATTLE_UNIT_COUNT; battleSlot++) {
        actor = x3_roboBattleUnitGet(battleSlot, x3_gRoboOrderCallerFile, 0x118);
        if (x3_battleActorHasUnitHandle(actor) != 0) {
            unitSlots[unitCount] = battleSlot;
            unitCount++;
        }
    }
    qsort(unitSlots, unitCount, sizeof(s32), x3_roboOrderCompare);
    if (orderMode == 0) {
        for (i = 0; i < unitCount; i++) {
            x3_roboOrderAppend(unitSlots[i]);
        }
    } else if (orderMode == 5) {
        leadSlot = -1;
        for (i = 0; i < unitCount; i++) {
            actor = x3_roboBattleUnitGet(unitSlots[i], x3_gRoboOrderCallerFile, 0x12D);
            if (actor->isLeader == 0) {
                continue;
            }
            leadSlot = unitSlots[i];
            break;
        }
        if (leadSlot != -1) {
            x3_roboOrderAppend(leadSlot);
        }
        for (i = 0; i < unitCount; i++) {
            if (leadSlot != unitSlots[i]) {
                x3_roboOrderAppend(unitSlots[i]);
            }
        }
    } else if (orderMode == 3 || orderMode == 1) {
        for (i = 0; i < unitCount; i++) {
            if ((u32)unitSlots[i] < 4U) {
                x3_roboOrderAppend(unitSlots[i]);
            }
        }
        if (orderMode == 3) {
            for (i = 0; i < unitCount; i++) {
                if ((u32)(unitSlots[i] - 4) < 9U) {
                    x3_roboOrderAppend(unitSlots[i]);
                }
            }
        }
    } else if (orderMode == 4 || orderMode == 2) {
        for (i = 0; i < unitCount; i++) {
            if ((u32)(unitSlots[i] - 4) < 9U) {
                x3_roboOrderAppend(unitSlots[i]);
            }
        }
        if (orderMode == 4) {
            for (i = 0; i < unitCount; i++) {
                if ((u32)unitSlots[i] < 4U) {
                    x3_roboOrderAppend(unitSlots[i]);
                }
            }
        }
    }
    if (order->orderEntryCount > 0) {
        order->orderCursor = 0;
    }
}
