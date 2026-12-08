/*
 * Sort key compare, the test of the usable items of the battle (ready flags and item count), the check that an actor
 * can be selected and the store of an item value in a battle actor.
 */
#include "common.h"
#include "ov02/battle_data_records.h"
#include "ov02/battle_inventory.h"

typedef signed char s8;

typedef int s32;

typedef float f32;

typedef unsigned short u16;

typedef unsigned char u8;

/* Sort key read by entryCompareKey: a float at +4 of the entry. */
struct SortKeyEntry {
    s32 unk_00;
    f32 key;
};

/* Orders two sort entries by their key: -1, 1, or 0 when equal. */
s32 x3_entryCompareKey(const struct SortKeyEntry *left, const struct SortKeyEntry *right) {
    f32 leftValue;
    f32 rightValue;

    leftValue = left->key;
    rightValue = right->key;
    if (leftValue < rightValue) {
        return -1;
    }
    if (rightValue < leftValue) {
        return 1;
    }
    return 0;
}

/* Returns 1 when item itemNumber has both ready bits (0x12) set, and stores its count in *readyValue. */
s32 x3_itemReadyCountGet(s32 itemNumber, s32 *readyValue) {
    s32 isReady;

    isReady = (x3_battleItemRecordGet(itemNumber)->readyFlags & 0x12) == 0x12;
    if ((isReady != 0) && (readyValue != 0)) {
        *readyValue = x3_battleItemCountGet(itemNumber);
    }
    return isReady;
}

#include "ov02/robo.h"
#include "main/battle_shared.h"

/* Returns 1 when some item 1..64 is ready with a nonzero count, else 0. */
s32 x3_battleAnyItemReady(void) {
    s32 itemNumber;
    s32 readyValue;

    for (itemNumber = 1; itemNumber < 65; itemNumber++) {
        if (x3_itemReadyCountGet(itemNumber, &readyValue) && readyValue > 0) {
            return 1;
        }
    }
    return 0;
}

/* Returns 1 unless gBattleRequest.battleFlags has bit 0x2 set or the actor's battle unit faces away
 * (BATTLE_UNIT_FACING_AWAY). */
s32 x3_battleActorIsSelectable(BattleActor *actor) {
    if (!(x3_gBattleRequest.battleFlags & 2)) {
        if (!(actor->battleUnit->targetingFlags & BATTLE_UNIT_FACING_AWAY)) {
            return 1;
        }
    }
    return 0;
}

void x3_unitSetCommandTarget(BattleActor *actor, s32 commandIndex, s32 commandArg);

/* Stores the value in the battle actor when the item targets through commandArgA. unitSetCommandTarget
 * always runs first. */
void x3_battleUnitSetStatValue(BattleActor *battleUnit, s32 itemNumber, s32 battleStatValue) {
    x3_unitSetCommandTarget(battleUnit, itemNumber, battleStatValue);
    if (x3_battleItemRecordGet(itemNumber)->flags & BATTLE_SLOT_TARGETS_ARG_A) {
        x3_battleActorStoreAndRefresh(battleUnit, battleStatValue);
    }
}
