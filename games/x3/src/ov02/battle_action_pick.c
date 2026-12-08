/*
 * Command picks of the enemy thinking: a weighted index roll, the lists of usable slots, the ascending and descending
 * action picks, the heal pick and the pick of a unit that follows another.
 */
#include "common.h"
#include "ov02/battle_action_pick.h"
#include "ov02/battle_data_records.h"
#include "ov02/battleMapRecord.h"
#include "ov02/calc_hit.h"
#include "ov02/unit_tbl.h"
#include "ov02/robo.h"
#include "ov02/battle_target_pick.h"
#include "ov02/battle_stat_flags.h"
#include "ov02/boost_gauge.h"
#include "ov02/battle_think.h"

/* The sum 1 + 2 + ... + lastTerm; 0 when lastTerm is not positive. */
s32 x3_triangularNumber(s32 lastTerm) {
    s32 i;
    s32 triangleSum;

    triangleSum = 0;
    i = 1;
    if (lastTerm > 0) {
        do {
            triangleSum += i;
            i += 1;
        } while (lastTerm >= i);
    }
    return triangleSum;
}

/* Picks an index of count entries, weighted towards the first ones: attempt k (1-based) rolls 100 / T * k percent,
 * T being triangularNumber(count); the first success at attempt k gives index count - k, and when none succeeds the
 * result is 0. The first entry is the most likely (56 percent of three). */
s32 x3_triangularRoll(s32 candidateCount) {
    s32 i;
    s32 chosenIndex;
    s32 percentPerAttempt;
    s32 attempt;

    i = 0;
    chosenIndex = 0;
    percentPerAttempt = 100 / x3_triangularNumber(candidateCount);
    while (i < candidateCount) {
        attempt = i + 1;
        if (x3_battleRollPercent(percentPerAttempt * attempt) != 0) {
            chosenIndex = candidateCount - i - 1;
            break;
        }
        i = attempt;
    }
    return chosenIndex;
}

/* Does nothing unless status 2 of row 0 is set. Then the attack (kind 1, argument 0) aims at the unit's linked unit
 * when that one can be targeted, otherwise at a random target. */
void x3_targetPickLinked(BattleUnit *battleUnit, BattleCommand *choice) {
    BattleUnit *linkedTarget;
    s16 linkedUnitIndex;

    if (x3_calcStatGet(battleUnit, 0, 2) == 0) {
        return;
    }
    linkedUnitIndex = battleUnit->stats->linkedUnit;
    linkedTarget = x3_unitTblEntryGet(linkedUnitIndex);
    if (linkedTarget == 0 || (linkedTarget->targetingFlags & BATTLE_UNIT_UNTARGETABLE) != 0) {
        x3_battleTargetPickRandom(battleUnit, choice);
    } else {
        choice->targetIndex = linkedUnitIndex;
    }
    choice->argument = 0;
    choice->kind = 1;
    x3_thinkDispatch(battleUnit, choice);
}

static s32 gPickChunkIndexes[8];

static s32 gPickSlotNumbers[88];

static s32 gPickChunkCount;

static s32 gPickSlotCount;

static s32 gPickTargetCount;

/* Lists the affordable chunk keys and slot entries, then picks one with triangularRoll; the chunk and slot tables
 * are shared with the other pickers. */
void x3_unitPickActionAscending(BattleUnit *battleUnit, BattleCommand *pickedCommand) {
    s32 i;
    s32 slotNumber;
    s32 actionKind;
    s32 chunkKey;
    s16 *chunkKeys;

    if (x3_unitPickHealSlot(battleUnit, pickedCommand) != 0) {
        return;
    }
    gPickChunkCount = gPickSlotCount = gPickTargetCount = 0;
    for (i = 0; i < 7; i++) {
        chunkKeys = x3_unitCommandListGet(battleUnit->stats->lookupKey) + i;
        chunkKey = *chunkKeys;
        if (chunkKey != 0) {
            if (battleUnit->stats->ep >= x3_entryCostGet(battleUnit, x3_battleCommandEntryGet(chunkKey))) {
                gPickChunkIndexes[gPickChunkCount++] = i;
            }
        }
    }
    for (i = 0; i < BATTLE_ENTRY_NUMBER_COUNT; i++) {
        slotNumber = battleUnit->stats->entryNumbers[i];
        if (slotNumber != 0) {
            if (battleUnit->stats->ep >= x3_entryCostGet(battleUnit, x3_battleEtherEntryGet(slotNumber))) {
                actionKind = x3_battleEtherEntryGet(slotNumber)->actionKind;
                if (actionKind == 1 || actionKind == 6) {
                    gPickSlotNumbers[gPickSlotCount++] = slotNumber;
                }
            }
        }
    }
    if (gPickSlotCount == 0 || x3_battleRollPercent(50) != 0) {
        pickedCommand->kind = 1;
        pickedCommand->argument = gPickChunkIndexes[x3_triangularRoll(gPickChunkCount)];
    } else {
        pickedCommand->kind = 3;
        pickedCommand->argument = gPickSlotNumbers[x3_triangularRoll(gPickSlotCount)];
    }
}

/* The same lists as unitPickActionAscending, read from the last entry down; the pick is the same too. */
void x3_unitPickActionDescending(BattleUnit *battleUnit, BattleCommand *pickedCommand) {
    s32 i;
    s32 slotNumber;
    s32 actionKind;
    s32 chunkKey;
    s16 *chunkKeys;

    if (x3_unitPickHealSlot(battleUnit, pickedCommand) != 0) {
        return;
    }
    gPickChunkCount = gPickSlotCount = gPickTargetCount = 0;
    for (i = 6; i >= 0; i--) {
        chunkKeys = x3_unitCommandListGet(battleUnit->stats->lookupKey) + i;
        chunkKey = *chunkKeys;
        if (chunkKey != 0) {
            if (battleUnit->stats->ep >= x3_entryCostGet(battleUnit, x3_battleCommandEntryGet(chunkKey))) {
                gPickChunkIndexes[gPickChunkCount++] = i;
            }
        }
    }
    for (i = BATTLE_ENTRY_NUMBER_COUNT - 1; i >= 0; i--) {
        slotNumber = battleUnit->stats->entryNumbers[i];
        if (slotNumber != 0) {
            if (battleUnit->stats->ep >= x3_entryCostGet(battleUnit, x3_battleEtherEntryGet(slotNumber))) {
                actionKind = x3_battleEtherEntryGet(slotNumber)->actionKind;
                if (actionKind == 1 || actionKind == 6) {
                    gPickSlotNumbers[gPickSlotCount++] = slotNumber;
                }
            }
        }
    }
    if (gPickSlotCount == 0 || x3_battleRollPercent(50) != 0) {
        pickedCommand->kind = 1;
        pickedCommand->argument = gPickChunkIndexes[x3_triangularRoll(gPickChunkCount)];
    } else {
        pickedCommand->kind = 3;
        pickedCommand->argument = gPickSlotNumbers[x3_triangularRoll(gPickSlotCount)];
    }
}

/* Collects into gPickSlotNumbers the entry numbers of the unit that match actionKind and flagMask and cost no more EP
 * than the unit has; returns how many. */
s32 x3_unitCollectUsableSlots(BattleUnit *battleUnit, s32 actionKind, s32 flagMask) {
    CombatCommand *slotEntry;
    s32 *slotOut;
    s32 usableCount;
    s32 i;
    u8 entryNumber;

    usableCount = 0;
    slotOut = gPickSlotNumbers;
    for (i = 0; i < 5; i++) {
        entryNumber = battleUnit->stats->entryNumbers[i];
        slotEntry = x3_battleEtherEntryGet(entryNumber);
        if (entryNumber == 0) {
            continue;
        }
        if (battleUnit->stats->ep < x3_entryCostGet(battleUnit, slotEntry)) {
            continue;
        }
        if (slotEntry->actionKind != actionKind) {
            continue;
        }
        if ((slotEntry->flags & flagMask) == 0) {
            continue;
        }
        *slotOut = entryNumber;
        slotOut++;
        usableCount++;
    }
    return usableCount;
}

static s32 gPickTargetIds[9];

/* Tries, in order, a heal-kind slot on a unit at a quarter, two action kinds on the targets of their stat test and
 * a last kind on the units with a non-zero stat row. Each try rolls its own percent chance; returns 1 when one picked.
 */
s32 x3_unitPickHealSlot(BattleUnit *battleUnit, BattleCommand *pickedCommand) {
    BattleUnit **units;
    s32 unitCount;
    s32 pickedIndex;
    s32 i;

    unitCount = x3_unitTblGet(1, &units);
    gPickTargetCount = 0;
    gPickSlotCount = x3_unitCollectUsableSlots(battleUnit, 2, 1);
    if (gPickSlotCount > 0) {
        for (i = 0; i < unitCount; i++) {
            if (units[i] != 0 && !(units[i]->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
                if (x3_unitIsAtQuarter(units[i]) != 0) {
                    gPickTargetIds[gPickTargetCount++] = units[i]->stats->tblSlot;
                }
            }
        }
        if (gPickTargetCount > 0 && x3_battleRollPercent(50) != 0) {
            pickedCommand->kind = 3;
            pickedCommand->argument = gPickSlotNumbers[x3_triangularRoll(gPickSlotCount)];
            pickedCommand->targetIndex = gPickTargetIds[x3_rnd(gPickTargetCount - 1)];
            return 1;
        }
    }
    gPickTargetCount = 0;
    gPickSlotCount = x3_unitCollectUsableSlots(battleUnit, 4, 1);
    if (gPickSlotCount > 0) {
        s32 j;

        pickedIndex = 0;
        for (j = 0; j < gPickSlotCount; j++) {
            CombatCommand *slotEntry = x3_battleEtherEntryGet(gPickSlotNumbers[j]);
            for (i = 0; i < unitCount; i++) {
                if (units[i] != 0 && !(units[i]->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
                    if (x3_calcStatGet(units[i], slotEntry->statRow, slotEntry->statMask) == 0) {
                        pickedIndex = j;
                        gPickTargetIds[gPickTargetCount++] = units[i]->stats->tblSlot;
                    }
                }
            }
            if (gPickTargetCount != 0) {
                break;
            }
        }
        if (gPickTargetCount > 0 && x3_battleRollPercent(25) != 0) {
            pickedCommand->kind = 3;
            pickedCommand->argument = gPickSlotNumbers[pickedIndex];
            pickedCommand->targetIndex = gPickTargetIds[x3_rnd(gPickTargetCount - 1)];
            return 1;
        }
    }
    gPickTargetCount = 0;
    gPickSlotCount = x3_unitCollectUsableSlots(battleUnit, 5, 1);
    if (gPickSlotCount > 0) {
        for (i = 0; i < unitCount; i++) {
            if (units[i] != 0 && !(units[i]->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
                if (x3_calcStatRowMask(units[i], 0) & ~1) {
                    gPickTargetIds[gPickTargetCount++] = units[i]->stats->tblSlot;
                }
            }
        }
        if (gPickTargetCount > 0 && x3_battleRollPercent(25) != 0) {
            pickedCommand->kind = 3;
            pickedCommand->argument = gPickSlotNumbers[x3_rnd(gPickSlotCount - 1)];
            pickedCommand->targetIndex = gPickTargetIds[x3_rnd(gPickTargetCount - 1)];
            return 1;
        }
    }
    unitCount = x3_unitTblGet(0, &units);
    gPickTargetCount = 0;
    gPickSlotCount = x3_unitCollectUsableSlots(battleUnit, 4, 2);
    if (gPickSlotCount > 0) {
        s32 j;

        pickedIndex = 0;
        for (j = 0; j < gPickSlotCount; j++) {
            CombatCommand *slotEntry = x3_battleEtherEntryGet(gPickSlotNumbers[j]);
            for (i = 0; i < unitCount; i++) {
                if (units[i] != 0 && !(units[i]->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
                    if (x3_calcStatGet(units[i], slotEntry->statRow, slotEntry->statMask) == 0) {
                        pickedIndex = j;
                        gPickTargetIds[gPickTargetCount++] = units[i]->stats->tblSlot;
                    }
                }
            }
            if (gPickTargetCount != 0) {
                break;
            }
        }
        if (gPickTargetCount > 0 && x3_battleRollPercent(25) != 0) {
            pickedCommand->kind = 3;
            pickedCommand->argument = gPickSlotNumbers[pickedIndex];
            pickedCommand->targetIndex = gPickTargetIds[x3_rnd(gPickTargetCount - 1)];
            return 1;
        }
    }
    return 0;
}

/* Picks kind 7 when the owner is below half its max HP, otherwise a descending action pick. */
void x3_listOwnerPickState(BattleUnit *battleOwner, BattleCommand *pickedState) {
    s32 maxHp;
    s32 isBelowHalf;
    BattleStats *ownerStats;

    ownerStats = battleOwner->stats;
    maxHp = ownerStats->maxHp;
    isBelowHalf = ownerStats->hp < (maxHp / 2);
    if (isBelowHalf != 0) {
        pickedState->kind = 7;
        return;
    }
    x3_unitPickActionDescending(battleOwner, pickedState);
}

/* .bss: the uninitialized data of this file, in address order. */
static s32 gPickChunkIndexes[8];
static s32 gPickSlotNumbers[88];
static s32 gPickTargetIds[9];
static s32 gPickChunkCount;
static s32 gPickSlotCount;
static s32 gPickTargetCount;
