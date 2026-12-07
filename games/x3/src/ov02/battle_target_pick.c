/*
 * Enemy target picks: a random target, the highest or lowest HP or Break gauge, the unit with the most usable slots,
 * the last broken unit and the last unit at a quarter of its HP, alone or chosen by a roll.
 */
#include "common.h"
#include "main/battle_shared.h"
#include "ov02/unit_tbl.h"
#include "ov02/robo.h"
#include "ov02/calc_hit.h"
#include "ov02/battle_data_records.h"
#include "ov02/exp_record.h"
#include "ov02/battleMapRecord.h"
#include "shared.h"
#include "ov02/battle_target_pick.h"
#include "ov02/boost_gauge.h"

/* 30% a random target, otherwise the unit with the highest hp (battleTargetPickHighestHp). */
void x3_battleTargetPickRandomOrHighestHp(BattleUnit *attacker, BattleCommand *targetChoice) {
    if (x3_rnd(0x64) < 0x1E) {
        x3_battleTargetPickRandom(attacker, targetChoice);
        return;
    }
    x3_battleTargetPickHighestHp(attacker, targetChoice);
}

/* Rolled: under 20 the highest hp, under 50 a random target, otherwise the highest breakAmount
 * (battleTargetPickHighestBreak). */
void x3_battleTargetPickRolledHighest(BattleUnit *attacker, BattleCommand *targetChoice) {
    s32 roll;

    roll = x3_rnd(0x64);
    if (roll < 0x14) {
        x3_battleTargetPickHighestHp(attacker, targetChoice);
        return;
    }
    if (roll < 0x32) {
        x3_battleTargetPickRandom(attacker, targetChoice);
        return;
    }
    x3_battleTargetPickHighestBreak(attacker, targetChoice);
}

/* Rolled: under 10 a random target, under 30 the highest breakAmount, under 80 targetPickMostSlots, otherwise the
 * lowest hp. */
void x3_targetPickRolled(BattleUnit *attacker, BattleCommand *targetChoice) {
    s32 roll;

    roll = x3_rnd(0x64);
    if (roll < 0xA) {
        x3_battleTargetPickRandom(attacker, targetChoice);
        return;
    }
    if (roll < 0x1E) {
        x3_battleTargetPickHighestBreak(attacker, targetChoice);
        return;
    }
    if (roll < 0x50) {
        x3_targetPickMostSlots(attacker, targetChoice);
        return;
    }
    x3_battleTargetPickLowestHp(attacker, targetChoice);
}

/* Rolled: under 20 the highest breakAmount (battleTargetPickHighestBreak), under 50 targetPickMostSlots, otherwise the
 * lowest hp. */
void x3_battleTargetPickRolledHighestOrLowest(BattleUnit *attacker, BattleCommand *targetChoice) {
    s32 roll;

    roll = x3_rnd(0x64);
    if (roll < 0x14) {
        x3_battleTargetPickHighestBreak(attacker, targetChoice);
        return;
    }
    if (roll < 0x32) {
        x3_targetPickMostSlots(attacker, targetChoice);
        return;
    }
    x3_battleTargetPickLowestHp(attacker, targetChoice);
}

/* A random target among the unit table entries of the attacker's filter, skipping empty and excluded units. */
void x3_battleTargetPickRandom(BattleUnit *attacker, BattleCommand *targetChoice) {
    BattleUnit **units;
    s32 candidateCount;
    BattleUnit *candidateUnit;
    s32 targetId;

    candidateCount = x3_unitTblGet(attacker->stats->lookupKey < BATTLE_UNIT_COUNT, &units) - 1;
    do {
        candidateUnit = units[x3_rnd(candidateCount)];
    } while ((candidateUnit == 0) || (candidateUnit->targetingFlags & BATTLE_UNIT_UNTARGETABLE));
    targetId = candidateUnit->stats->tblSlot;
    targetChoice->targetIndex = targetId;
}

/* The filtered unit with the highest breakAmount, skipping empty and excluded ones. */
void x3_battleTargetPickHighestBreak(BattleUnit *attacker, BattleCommand *targetChoice) {
    BattleUnit **units;
    s32 targetId;
    s32 candidateCount;
    BattleUnit **cursor;
    s32 remaining;
    BattleUnit *candidateUnit;
    BattleUnit *best;
    best = 0;
    candidateCount = x3_unitTblGet((attacker->stats->lookupKey) < BATTLE_UNIT_COUNT, &units);
    if (candidateCount > 0) {
        cursor = units;
        remaining = candidateCount;
        do {
            candidateUnit = *cursor;
            cursor += 1;
            if ((candidateUnit != 0) && !(candidateUnit->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
                if (best == 0) {
                    best = candidateUnit;
                } else {
                    if ((best->stats->breakAmount) < (candidateUnit->stats->breakAmount)) {
                        best = candidateUnit;
                    }
                }
            }
            remaining -= 1;
        } while (remaining != 0);
    }
    targetId = best->stats->tblSlot;
    targetChoice->targetIndex = targetId;
}

/* The filtered unit with the highest hp, skipping empty and excluded ones. */
void x3_battleTargetPickHighestHp(BattleUnit *attacker, BattleCommand *targetChoice) {
    BattleUnit **units;
    s32 targetId;
    s32 candidateCount;
    BattleUnit **cursor;
    s32 remaining;
    BattleUnit *candidateUnit;
    BattleUnit *best;
    best = 0;
    candidateCount = x3_unitTblGet((attacker->stats->lookupKey) < BATTLE_UNIT_COUNT, &units);
    if (candidateCount > 0) {
        cursor = units;
        remaining = candidateCount;
        do {
            candidateUnit = *cursor;
            cursor += 1;
            if ((candidateUnit != 0) && !(candidateUnit->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
                if (best == 0) {
                    best = candidateUnit;
                } else {
                    if ((best->stats->hp) < (candidateUnit->stats->hp)) {
                        best = candidateUnit;
                    }
                }
            }
            remaining -= 1;
        } while (remaining != 0);
    }
    targetId = best->stats->tblSlot;
    targetChoice->targetIndex = targetId;
}

/* The filtered unit with the lowest hp, skipping empty and excluded ones. */
void x3_battleTargetPickLowestHp(BattleUnit *attacker, BattleCommand *targetChoice) {
    BattleUnit **units;
    s32 targetId;
    s32 candidateCount;
    BattleUnit **cursor;
    s32 remaining;
    BattleUnit *candidateUnit;
    BattleUnit *best;
    best = 0;
    candidateCount = x3_unitTblGet((attacker->stats->lookupKey) < BATTLE_UNIT_COUNT, &units);
    if (candidateCount > 0) {
        cursor = units;
        remaining = candidateCount;
        do {
            candidateUnit = *cursor;
            cursor += 1;
            if ((candidateUnit != 0) && !(candidateUnit->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
                if (best == 0) {
                    best = candidateUnit;
                } else {
                    if ((candidateUnit->stats->hp) < (best->stats->hp)) {
                        best = candidateUnit;
                    }
                }
            }
            remaining -= 1;
        } while (remaining != 0);
    }
    targetId = best->stats->tblSlot;
    targetChoice->targetIndex = targetId;
}

/* How many of the slot numbers 1..9 (the loop stops below 0xA) the unit has and can pay the entry cost of. */
s32 x3_unitCountUsableSlots(BattleUnit *attacker) {
    s32 usableCount;
    s32 i;
    s16 currentEp;

    usableCount = 0;
    for (i = 1; i < 0xA; i++) {
        if (x3_etherIsLearned(attacker->stats->lookupKey, i) != 0) {
            currentEp = attacker->stats->ep;
            if (currentEp >= x3_entryCostGet(attacker, x3_battleEtherEntryGet(i))) {
                usableCount++;
            }
        }
    }
    return usableCount;
}

/* The filtered unit whose unitCountUsableSlots score is highest (later units only win strictly). */
void x3_targetPickMostSlots(BattleUnit *attacker, BattleCommand *targetChoice) {
    BattleUnit **units;
    s32 targetId;
    s32 candidateCount;
    s32 candidateIndex;
    BattleUnit *candidateUnit;
    BattleUnit *chosen;
    candidateIndex = 0;
    chosen = 0;
    candidateCount = x3_unitTblGet((attacker->stats->lookupKey) < BATTLE_UNIT_COUNT, &units);
    if (candidateCount > 0) {
        do {
            candidateUnit = units[candidateIndex];
            if ((candidateUnit != 0) && !(candidateUnit->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
                if (chosen == 0) {
                    chosen = candidateUnit;
                } else {
                    if (x3_unitCountUsableSlots(chosen) < x3_unitCountUsableSlots(units[candidateIndex])) {
                        chosen = units[candidateIndex];
                    }
                }
            }
            candidateIndex++;
        } while (candidateIndex < candidateCount);
    }
    targetId = chosen->stats->tblSlot;
    targetChoice->targetIndex = targetId;
}

/* The last filtered unit that unitIsBroken accepts; the target id, or -1 when none. */
void x3_battleTargetPickLastBroken(BattleUnit *attacker, BattleCommand *targetChoice) {
    BattleUnit **units;
    s32 targetId;
    s32 candidateCount;
    s32 candidateIndex;
    BattleUnit *candidateUnit;
    BattleUnit *chosen;
    candidateIndex = 0;
    chosen = 0;
    candidateCount = x3_unitTblGet((attacker->stats->lookupKey) < BATTLE_UNIT_COUNT, &units);
    if (candidateCount > 0) {
        do {
            candidateUnit = units[candidateIndex];
            if (((candidateUnit != 0) && (!(candidateUnit->targetingFlags & BATTLE_UNIT_UNTARGETABLE))) &&
                (x3_unitIsBroken(candidateUnit) != 0)) {
                chosen = units[candidateIndex];
            }
            candidateIndex++;
        } while (candidateIndex < candidateCount);
    }
    if (chosen != 0) {
        targetId = chosen->stats->tblSlot;
    } else {
        targetId = -1;
    }
    targetChoice->targetIndex = targetId;
}

/* The last filtered unit that unitIsAtQuarter accepts; the target id, or -1 when none. */
void x3_battleTargetPickLastAtQuarter(BattleUnit *attacker, BattleCommand *targetChoice) {
    BattleUnit **units;
    s32 targetId;
    s32 candidateCount;
    s32 candidateIndex;
    BattleUnit *candidateUnit;
    BattleUnit *chosen;
    candidateIndex = 0;
    chosen = 0;
    candidateCount = x3_unitTblGet((attacker->stats->lookupKey) < BATTLE_UNIT_COUNT, &units);
    if (candidateCount > 0) {
        do {
            candidateUnit = units[candidateIndex];
            if (((candidateUnit != 0) && (!(candidateUnit->targetingFlags & BATTLE_UNIT_UNTARGETABLE))) &&
                (x3_unitIsAtQuarter(candidateUnit) != 0)) {
                chosen = units[candidateIndex];
            }
            candidateIndex++;
        } while (candidateIndex < candidateCount);
    }
    if (chosen != 0) {
        targetId = chosen->stats->tblSlot;
    } else {
        targetId = -1;
    }
    targetChoice->targetIndex = targetId;
}

/* The filtered unit with the lowest breakAmount, skipping empty and excluded ones. */
void x3_battleTargetPickLowestBreak(BattleUnit *attacker, BattleCommand *targetChoice) {
    BattleUnit **units;
    s32 targetId;
    s32 candidateCount;
    BattleUnit **cursor;
    s32 remaining;
    BattleUnit *candidateUnit;
    BattleUnit *best;
    best = 0;
    candidateCount = x3_unitTblGet((attacker->stats->lookupKey) < BATTLE_UNIT_COUNT, &units);
    if (candidateCount > 0) {
        cursor = units;
        remaining = candidateCount;
        do {
            candidateUnit = *cursor;
            cursor += 1;
            if ((candidateUnit != 0) && !(candidateUnit->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
                if (best == 0) {
                    best = candidateUnit;
                } else {
                    if ((candidateUnit->stats->breakAmount) < (best->stats->breakAmount)) {
                        best = candidateUnit;
                    }
                }
            }
            remaining -= 1;
        } while (remaining != 0);
    }
    targetId = best->stats->tblSlot;
    targetChoice->targetIndex = targetId;
}
