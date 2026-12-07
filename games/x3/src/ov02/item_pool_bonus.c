/*
 * The bonuses of a battle unit (equipment, skills and extra entries): the sum of the matching pool table entries of one
 * kind.
 */
#include "common.h"
#include "ov02/battle_data_records.h"
#include "main/battle_shared.h"
#include "ov02/item_pool_bonus.h"
#include "ov02/exp_record.h"
#include "ov02/battle_unit_steps.h"
#include "ov02/robo.h"
#include "shared.h"

/* Sums the pool values of the unit's accessories, disks and extra entries that match poolKind and poolSubKind; nonzero
 * when one matched. */
s32 x3_unitPoolBonusGet(BattleUnit *battleUnit, s32 poolKind, s32 poolSubKind, s32 *valueOut) {
    s32 poolValue;
    s32 bonusTotal;
    s32 matchCount;
    s32 i;
    s32 j;
    s32 entryId;
    s32 itemId;

    bonusTotal = 0;
    matchCount = 0;
    if (battleUnit->stats->lookupKey >= 1 && battleUnit->stats->lookupKey <= 12) {
        for (i = 0; i < 3; i++) {
            entryId = battleUnit->stats->accessories[i];
            if (entryId != 0) {
                for (j = 0; j < 4; j++) {
                    itemId = x3_battleAccessoryEntryGet(entryId)->items[j];
                    if (itemId != 0) {
                        matchCount += x3_poolItemMatch(battleUnit, itemId, poolKind, poolSubKind, &poolValue);
                        bonusTotal = x3_poolValueAccumulate(bonusTotal, poolKind, poolSubKind, poolValue);
                    }
                }
            }
        }
        for (i = 1; i < 0x78; i++) { /* kept: the loop bound 0x78 has no proven name */
            if (x3_skillIsLearned(battleUnit->stats->lookupKey, i) != 0) {
                matchCount += x3_poolItemMatch(battleUnit, i, poolKind, poolSubKind, &poolValue);
                bonusTotal = x3_poolValueAccumulate(bonusTotal, poolKind, poolSubKind, poolValue);
            }
        }
    } else if (battleUnit->stats->lookupKey >= 13 && battleUnit->stats->lookupKey <= 17) {
        for (i = 0; i < 10; i++) {
            entryId = battleUnit->stats->disks[i];
            if (entryId != 0) {
                for (j = 0; j < 4; j++) {
                    itemId = x3_battleEsDiskEntryGet(entryId)->items[j];
                    if (itemId != 0) {
                        matchCount += x3_poolItemMatch(battleUnit, itemId, poolKind, poolSubKind, &poolValue);
                        bonusTotal = x3_poolValueAccumulate(bonusTotal, poolKind, poolSubKind, poolValue);
                    }
                }
            }
        }
    } else if (battleUnit->stats->lookupKey >= BATTLE_UNIT_COUNT) {
        for (i = 0; i < 3; i++) {
            itemId = battleUnit->stats->extraEntries[i];
            if (itemId != 0) {
                matchCount += x3_poolItemMatch(battleUnit, itemId, poolKind, poolSubKind, &poolValue);
                bonusTotal = x3_poolValueAccumulate(bonusTotal, poolKind, poolSubKind, poolValue);
            }
        }
    }
    if (valueOut != 0) {
        *valueOut = bonusTotal;
    }
    return matchCount != 0;
}

/* Pool item index matches when its kind is poolKind and its flags share a bit with flagMask; its value goes to
 * valueOut. */
s32 x3_poolItemMatch(BattleUnit *battleUnit, s32 poolIndex, s32 poolKind, s32 flagMask, s32 *valueOut) {
    ItemPoolEntry *poolEntry = x3_battleSkillEntryGet(poolIndex);

    if (poolEntry != 0 && poolEntry->kind == poolKind && (poolEntry->flags & flagMask)) {
        if (valueOut != 0) {
            *valueOut = poolEntry->value;
        }
        return 1;
    }
    if (valueOut != 0) {
        *valueOut = 0;
    }
    return 0;
}

/* Combines a matched value into the running total: kinds 3, 4, 5, 9 and 14 OR the bits, the others add. */
s32 x3_poolValueAccumulate(s32 accumulated, s32 poolKind, s32 unused, s32 matchedValue) {
    switch (poolKind) {
    case 3:
    case 4:
    case 5:
    case 9:
    case 14: accumulated |= matchedValue; break;
    default: accumulated += matchedValue; break;
    }
    return accumulated;
}
