/*
 * Battle overlay original TU 31: 0x00a8c5e8..0x00a8cfb0 (21 script natives of the "bat" module that work on battle
 * units: thinking, targets, parameters, status, boost)
 */
#include "common.h"
#include "main/battle_shared.h"
#include "ov02/battle_target_pick.h"
#include "ov02/calc_hit.h"
#include "ov02/battle_think.h"
#include "ov02/exp_record.h"
#include "ov02/battleMapRecord.h"
#include "ov02/robo.h"
#include "ov02/unit_tbl.h"
#include "ov02/battle_stat_flags.h"
#include "ov02/battle_action_pick.h"
#include "ov02/battle_advance.h"
#include "ov02/battle_turn_order.h"

/* Target pick kinds of batTgtGet (the case of pickKind selects the battleTargetPick* function). */
#define TARGET_PICK_RANDOM 0
#define TARGET_PICK_HIGHEST_BREAK 1
#define TARGET_PICK_HIGHEST_HP 2
#define TARGET_PICK_LOWEST_HP 3
#define TARGET_PICK_MOST_SLOTS 4
#define TARGET_PICK_LAST_BROKEN 5
#define TARGET_PICK_LAST_AT_QUARTER 6
#define TARGET_PICK_LOWEST_BREAK 7

s32 x3_vmArgGet(s32 vm, s32 index);
/* Script native thinkG: starts the unit's thinking (unitThinkStart) for the unit named by argument 1; returns 1. */
s32 x3_batThinkG(s32 vm) {
    s32 battleUnitIndex;
    BattleUnit *battleUnit;

    battleUnitIndex = x3_vmArgGet(vm, 1);
    battleUnit = x3_unitTblEntryGet(battleUnitIndex);
    x3_unitThinkStart(battleUnit);
    return 1;
}

/* Script native thinkDmgG: runs unitThinkBoost (the thinking after damage) for the unit named by argument 1; returns 1.
 */
s32 x3_batThinkDmgG(s32 vm) {
    s32 battleUnitIndex;
    BattleUnit *battleUnit;

    battleUnitIndex = x3_vmArgGet(vm, 1);
    battleUnit = x3_unitTblEntryGet(battleUnitIndex);
    x3_unitThinkBoost(battleUnit);
    return 1;
}

/* Script native thinkSet: runs the unit's command. A linked command goes to targetPickLinked; otherwise the command is
 * checked with unitCommandUsable and dispatched. Sends the end of the thinking and returns the result. */
s32 x3_batThinkSet(s32 vm) {
    BattleCommand command;
    BattleUnit *battleUnit;
    s32 result;

    result = 1;
    battleUnit = x3_unitTblEntryGet(x3_vmArgGet(vm, 1));
    command.kind = x3_vmArgGet(vm, 2);
    command.argument = x3_vmArgGet(vm, 3);
    command.target = x3_vmArgGet(vm, 4);
    if (x3_calcStatGet(battleUnit, 0, 2) != 0) {
        x3_targetPickLinked(battleUnit, &command);
    } else {
        result = x3_unitCommandUsable(battleUnit, &command);
        if (result == 0) {
            return result;
        }
        x3_thinkDispatch(battleUnit, &command);
    }
    x3_thinkSendEnd(battleUnit);
    return result;
}

/* Script native tgtGet: picks a target for the unit (argument 1) with the pick kind of argument 2 (TARGET_PICK_*);
 * returns 0 for an unknown kind. */
s32 x3_batTgtGet(s32 vm) {
    BattleUnit *unit;
    s32 pickKind;
    BattleCommand choice;

    unit = x3_unitTblEntryGet(x3_vmArgGet(vm, 1));
    pickKind = x3_vmArgGet(vm, 2);
    switch (pickKind) {
    case TARGET_PICK_RANDOM: x3_battleTargetPickRandom(unit, &choice); return choice.target;
    case TARGET_PICK_HIGHEST_BREAK: x3_battleTargetPickHighestBreak(unit, &choice); return choice.target;
    case TARGET_PICK_HIGHEST_HP: x3_battleTargetPickHighestHp(unit, &choice); return choice.target;
    case TARGET_PICK_LOWEST_HP: x3_battleTargetPickLowestHp(unit, &choice); return choice.target;
    case TARGET_PICK_MOST_SLOTS: x3_targetPickMostSlots(unit, &choice); return choice.target;
    case TARGET_PICK_LAST_BROKEN: x3_battleTargetPickLastBroken(unit, &choice); return choice.target;
    case TARGET_PICK_LAST_AT_QUARTER: x3_battleTargetPickLastAtQuarter(unit, &choice); return choice.target;
    case TARGET_PICK_LOWEST_BREAK: x3_battleTargetPickLowestBreak(unit, &choice); return choice.target;
    }
    return 0;
}

/* Script native tgtBicGet: finds a unit for the lookup key of argument 2. Argument 3 selects side 2 (the lookup key
 * match, returns its table slot) or the other units (a random slot among them); returns -1 when none is found. */
s32 x3_batTgtBicGet(s32 vm) {
    s32 tblSlots[8];
    BattleUnit **units[1];
    BattleUnit *unit;
    s32 lookupKey;
    s32 count;
    s32 candidateCount;
    s32 i;

    x3_unitTblEntryGet(x3_vmArgGet(vm, 1));
    lookupKey = x3_vmArgGet(vm, 2);
    if (x3_vmArgGet(vm, 3) != 0) {
        count = x3_unitTblGet(2, units);
        for (i = 0; i < count; i++) {
            unit = units[0][i];
            if (unit != 0 && !(unit->targetingFlags & BATTLE_UNIT_UNTARGETABLE) &&
                unit->stats->lookupKey == lookupKey) {
                return unit->stats->tblSlot;
            }
        }
    } else {
        candidateCount = 0;
        count = x3_unitTblGet(lookupKey >= BATTLE_UNIT_COUNT, units);
        for (i = 0; i < count; i++) {
            unit = units[0][i];
            if (unit != 0 && !(unit->targetingFlags & BATTLE_UNIT_UNTARGETABLE) &&
                unit->stats->lookupKey != lookupKey) {
                tblSlots[candidateCount++] = unit->stats->tblSlot;
            }
        }
        if (candidateCount > 0) {
            return tblSlots[x3_rnd(candidateCount - 1)];
        }
    }
    return -1;
}

/* Script native tgtBicOnlyChk: returns 0 when a targetable unit of the side named by argument 2 has another lookup key,
 * otherwise 1. */
s32 x3_batTgtBicOnlyChk(s32 vm) {
    BattleUnit *unit;
    BattleUnit **table;
    s32 lookupKey;
    s32 count;
    s32 i;

    x3_unitTblEntryGet(x3_vmArgGet(vm, 1));
    lookupKey = x3_vmArgGet(vm, 2);
    count = x3_unitTblGet(lookupKey >= BATTLE_UNIT_COUNT, &table);
    for (i = 0; i < count; i++) {
        unit = table[i];
        if (unit != 0 && (unit->targetingFlags & BATTLE_UNIT_UNTARGETABLE) == 0) {
            if (unit->stats->lookupKey != lookupKey) {
                return 0;
            }
        }
    }
    return 1;
}

/* Script native unitParaGet: unitParaFieldGet(unitIndex, fieldId) on the two arguments. The function is declared void,
 * but the value of the call is left in the return register and reaches the script. */
void x3_batUnitParaGet(s32 vm) {
    s32 unitIndex;
    s32 fieldId;

    unitIndex = x3_vmArgGet(vm, 1);
    fieldId = x3_vmArgGet(vm, 2);
    x3_unitParaFieldGet(unitIndex, fieldId);
}

/* Script native unitParaSet: unitParaFieldSet(unitIndex, fieldId, fieldValue) on arguments 1 to 3; returns 1. */
s32 x3_batUnitParaSet(s32 vm) {
    s32 unitIndex;
    s32 fieldId;
    s32 fieldValue;

    unitIndex = x3_vmArgGet(vm, 1);
    fieldId = x3_vmArgGet(vm, 2);
    fieldValue = x3_vmArgGet(vm, 3);
    x3_unitParaFieldSet(unitIndex, fieldId, fieldValue);
    return 1;
}

/* Script native tecParaGet: reads combatCommandFieldSelect to the command pointer (argument 1) with the field of
 * argument 2. */
void x3_batTecParaGet(s32 vm) {
    s32 command;
    s32 field;

    command = x3_vmArgGet(vm, 1);
    field = x3_vmArgGet(vm, 2);
    x3_combatCommandFieldSelect((CombatCommand *)command, field);
}

/* Script native partyParaGet: boostGaugeGetField(gaugeIndex, gaugeFieldId) on arguments 1 and 2; the value reaches the
 * script (declared void, value left in the return register). */
void x3_batPartyParaGet(s32 vm) {
    s32 gaugeIndex;
    s32 gaugeFieldId;

    gaugeIndex = x3_vmArgGet(vm, 1);
    gaugeFieldId = x3_vmArgGet(vm, 2);
    x3_boostGaugeGetField(gaugeIndex, gaugeFieldId);
}

/* Script native partyParaSet: boostGaugeSetField on arguments 1 to 3; returns 1. */
s32 x3_batPartyParaSet(s32 vm) {
    s32 gaugeIndex;
    s32 gaugeFieldId;
    s32 gaugeByteValue;

    gaugeIndex = x3_vmArgGet(vm, 1);
    gaugeFieldId = x3_vmArgGet(vm, 2);
    gaugeByteValue = x3_vmArgGet(vm, 3);
    x3_boostGaugeSetField(gaugeIndex, gaugeFieldId, gaugeByteValue);
    return 1;
}

/* Script native thinkChk: checks the command given by arguments 2 and 3 for the unit of argument 1 (unitCommandUsable);
 * the value reaches the script (declared void, value left in the return register). */
void x3_batThinkChk(s32 vm) {
    s32 battleUnitIndex;
    BattleUnit *battleUnit;
    BattleCommand command;

    battleUnitIndex = x3_vmArgGet(vm, 1);
    battleUnit = x3_unitTblEntryGet(battleUnitIndex);
    command.kind = x3_vmArgGet(vm, 2);
    command.argument = x3_vmArgGet(vm, 3);
    x3_unitCommandUsable(battleUnit, &command);
}

/* Script native statGet: calcStatRowMask for the unit of argument 1 and the row of argument 2; the value reaches the
 * script (declared void, value left in the return register). */
void x3_batStatGet(s32 vm) {
    s32 battleUnitIndex;
    BattleUnit *battleUnit;
    s32 statRow;

    battleUnitIndex = x3_vmArgGet(vm, 1);
    battleUnit = x3_unitTblEntryGet(battleUnitIndex);
    statRow = x3_vmArgGet(vm, 2);
    x3_calcStatRowMask(battleUnit, statRow);
}

/* Script native statSet: calcStatSet on the unit of argument 1 with the row of argument 2 and the mask of argument 3;
 * returns 1. */
s32 x3_batStatSet(s32 vm) {
    s32 battleUnitIndex;
    BattleUnit *battleUnit;
    s32 statRow;
    s32 statMask;

    battleUnitIndex = x3_vmArgGet(vm, 1);
    battleUnit = x3_unitTblEntryGet(battleUnitIndex);
    statRow = x3_vmArgGet(vm, 2);
    statMask = x3_vmArgGet(vm, 3);
    x3_calcStatSet(battleUnit, statRow, statMask);
    return 1;
}

/* Script native statClr: calcStatReset (clears the mask) on the unit of argument 1 with the row of argument 2 and the
 * mask of argument 3; returns 1. */
s32 x3_batStatClr(s32 vm) {
    s32 battleUnitIndex;
    BattleUnit *battleUnit;
    s32 statRow;
    s32 statMask;

    battleUnitIndex = x3_vmArgGet(vm, 1);
    battleUnit = x3_unitTblEntryGet(battleUnitIndex);
    statRow = x3_vmArgGet(vm, 2);
    statMask = x3_vmArgGet(vm, 3);
    x3_calcStatReset(battleUnit, statRow, statMask);
    return 1;
}

/* Script native boost: calcBoostChk on the unit of argument 1 with the level mode of argument 2; when it applies,
 * unitBoostApply runs. Returns its result. */
s32 x3_batBoost(s32 vm) {
    s32 battleUnitIndex;
    BattleUnit *battleUnit;
    s32 levelMode;
    s32 effectApplied;

    battleUnitIndex = x3_vmArgGet(vm, 1);
    battleUnit = x3_unitTblEntryGet(battleUnitIndex);
    levelMode = x3_vmArgGet(vm, 2);
    effectApplied = x3_calcBoostChk(battleUnit, levelMode);
    if (effectApplied != 0) {
        x3_unitBoostApply(battleUnit, levelMode);
    }
    return effectApplied;
}

/* Script native boostChk: calcBoostChk on the unit of argument 1 with the level mode of argument 2, without applying
 * it; the value reaches the script (declared void). */
void x3_batBoostChk(s32 vm) {
    s32 battleUnitIndex;
    BattleUnit *battleUnit;
    s32 levelMode;

    battleUnitIndex = x3_vmArgGet(vm, 1);
    battleUnit = x3_unitTblEntryGet(battleUnitIndex);
    levelMode = x3_vmArgGet(vm, 2);
    x3_calcBoostChk(battleUnit, levelMode);
}

/* Script native boostAct: returns 1 when the unit of argument 1 has targetingFlags bit 0x800 set, otherwise 0. */
s32 x3_batBoostAct(s32 vm) {
    s32 battleUnitIndex;

    battleUnitIndex = x3_vmArgGet(vm, 1);
    if ((x3_unitTblEntryGet(battleUnitIndex)->targetingFlags & 0x800) != 0) {
        return 1;
    }
    return 0;
}

/* Script native statBadProtect: clears (argument 3 is 0) or sets the mask of argument 2 in the stats word unk_24 of the
 * unit of argument 1; returns 1. */
s32 x3_batStatBadProtect(s32 vm) {
    s32 battleUnitIndex;
    BattleUnit *battleUnit;
    s32 statBitMask;

    battleUnitIndex = x3_vmArgGet(vm, 1);
    battleUnit = x3_unitTblEntryGet(battleUnitIndex);
    statBitMask = x3_vmArgGet(vm, 2);
    if (x3_vmArgGet(vm, 3) == 0) {
        battleUnit->stats->unk_24 &= ~statBitMask;
    } else {
        battleUnit->stats->unk_24 |= statBitMask;
    }
    return 1;
}

/* Script native spAdd: skillPointsAdd(recordNumber, pointsDelta) with arguments 1 and 2; returns 1. */
s32 x3_batSpAdd(s32 vm) {
    s32 recordNumber;
    s32 pointsDelta;

    recordNumber = x3_vmArgGet(vm, 1);
    pointsDelta = x3_vmArgGet(vm, 2);
    x3_skillPointsAdd(recordNumber, pointsDelta);
    return 1;
}

/* Script native rnd: a random number below argument 1; the value reaches the script (declared void, value left in the
 * return register). */
void x3_batRnd(s32 vm) {
    s32 randomLimit;

    randomLimit = x3_vmArgGet(vm, 1);
    x3_rnd(randomLimit);
}
