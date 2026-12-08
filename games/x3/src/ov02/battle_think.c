/*
 * Battle thinking and unit parameters: the script message of the last result and the unit events, the command
 * choice of party and enemy units, the stat-field accessors and the boost gauge fields (battle overlay).
 */
#include "common.h"
#include "x3_sb_ref.h"
#include "main/sb_vm.h"
#include "ov02/battle_data_records.h"
#include "ov02/battle_boost_roll.h"
#include "ov02/battle_think.h"
#include "ov02/boost_gauge.h"
#include "ov02/calc_hit.h"
#include "ov02/robo.h"
#include "main/battle_shared.h"
#include "ov02/unit_tbl.h"
#include "ov02/battle_target_pick.h"
#include "ov02/battle_stat_flags.h"
#include "ov02/battle_action_pick.h"
#include "ov02/actionSession.h"
#include "ov02/battle_model_load.h"
#include "ov02/command_usable.h"

void x3_unitThinkParty(BattleUnit *attacker);

static s32 gSbLastResult;

/* Clears the last result of the scripted thinking (gSbLastResult). */
void x3_sbLastResultClear(void) {
    gSbLastResult = 0;
}

/* The last result of the scripted thinking: 1 after thinkSendEnd. */
s32 x3_sbLastResultGet(void) {
    return gSbLastResult;
}

int x3_sbThreadEnqueueByName(struct SbImageHeader *image, const char *name, SbMessage *message);

/* Posts postedValue to the value thread of the script image. */
void x3_sbThreadPostValue(s32 postedValue, s32 unused) {
    SbMessage message;

    message.kind = postedValue;
    x3_sbThreadEnqueueByName(x3_sbScriptImageGet(), "mainLoop", &message);
}

/* Sends the event of kind about the unit to the unit event thread, when the unit has targeting flag 4. */
void x3_unitScriptEventSend(s32 eventKind, ScriptEvent *event) {
    SbMessage message;

    if (!(event->unit->targetingFlags & 4)) {
        return;
    }
    message.kind = eventKind;
    message.args[0] = (u8)event->unit->stats->tblSlot;
    if (eventKind == 2) {
        message.args[1] = x3_sb_ref(event->command);
        message.args[0] = message.args[0] | ((u8)event->attacker->stats->tblSlot << 8) | ((u8)event->commandId << 16);
    }

    x3_sbThreadEnqueueByName(x3_sbScriptImageGet(), "think", &message);
}

/* Resolves the command of the record through its kind (1, 3, 5 use the command tables, 15 keeps the argument)
 * and its target index, then queues it for the unit. */
void x3_thinkDispatch(BattleUnit *battleUnit, BattleCommand *commandRecord) {
    BattleUnit **unitPointers;
    s16 *keyTable;

    x3_unitTblGet(2, &unitPointers);
    switch (commandRecord->kind) {
    case 1:
        keyTable = x3_unitCommandListGet(battleUnit->stats->lookupKey);
        keyTable += commandRecord->argument;
        commandRecord->command = x3_battleCommandEntryGet(*keyTable);
        commandRecord->target = unitPointers[commandRecord->targetIndex];
        break;
    case 3:
        commandRecord->command = x3_battleEtherEntryGet(commandRecord->argument);
        commandRecord->target = unitPointers[commandRecord->targetIndex];
        break;
    case 5:
        commandRecord->command = x3_battleSpecialEntryGet(commandRecord->argument);
        commandRecord->target = unitPointers[commandRecord->targetIndex];
        break;
    case 15:
        commandRecord->commandValue = commandRecord->argument;
        commandRecord->argument = 1;
        break;
    }
    x3_actionCommandQueueAdd(battleUnit, commandRecord);
}

/* Queues the end-of-think command (kind 9) and marks the result (gSbLastResult). */
void x3_thinkSendEnd(BattleUnit *battleUnit) {
    BattleCommand endCommand = {0};

    endCommand.kind = 9;
    x3_actionCommandQueueAdd(battleUnit, &endCommand);
    gSbLastResult = 1;
}

s32 x3_roboThinkForUnit(BattleUnit *unit);

/* Starts the think of the unit: a party unit picks its own command, an enemy follows its AI flags. */
void x3_unitThinkStart(BattleUnit *battleUnit) {
    if (x3_gBattleRequest.battleFlags & 1) {
        x3_roboThinkForUnit(battleUnit);
        return;
    }
    if (battleUnit->stats->lookupKey < BATTLE_UNIT_COUNT) {
        x3_unitThinkParty(battleUnit);
    } else {
        x3_unitThinkEnemy(battleUnit);
    }
    x3_thinkSendEnd(battleUnit);
}

/* Boost step of the unit: party units call the empty hook, enemies roll their boost. */
void x3_unitThinkBoost(BattleUnit *battleUnit) {
    if (x3_gBattleRequest.battleFlags & 1) {
        return;
    }
    if (battleUnit->stats->lookupKey < BATTLE_UNIT_COUNT) {
        x3_battleUnitBoostHookEmpty(battleUnit);
        return;
    }
    x3_unitRollBoostByEntry(battleUnit);
}

/* Parameter field of the unit at slot (0 when the unit is missing or the field is unknown). */
s32 x3_unitParaFieldGet(s32 tableSlot, s32 fieldId) {
    BattleUnit *battleUnit;
    BattleStats *battleStats;

    battleUnit = x3_unitTblEntryGet(tableSlot);
    if (battleUnit == 0)
        return 0;
    battleStats = battleUnit->stats;
    switch (fieldId) {
    case 0: return battleStats->maxHp;
    case 1: return battleStats->maxEp;
    case 2: return battleStats->physAttack;
    case 3: return battleStats->physDefence;
    case 4: return battleStats->magAttack;
    case 5: return battleStats->magDefence;
    case 6: return battleStats->hitRate;
    case 7: return battleStats->evadeRate;
    case 8: return battleStats->speed;
    case 9: return battleStats->critRate;
    case 10: return battleStats->hp;
    case 11: return battleStats->ep;
    case 12: return battleStats->lookupKey;
    case 13: return battleStats->currentPoints;
    case 14: return battleStats->modeNumber;
    case 15: return battleStats->activeMode;
    case 16: return battleStats->breakAmount;
    case 17: return battleStats->maxBreak;
    case 18: return battleStats->expLevel;
    case 19: return battleStats->resist[0];
    case 20: return battleStats->resist[1];
    case 21: return battleStats->resist[2];
    case 22: return battleStats->resist[3];
    case 23: return battleStats->resist[4];
    }
    return 0;
}

/* Sets parameter field of the unit at slot to value. */
void x3_unitParaFieldSet(s32 tableSlot, s32 fieldId, s32 fieldValue) {
    BattleUnit *battleUnit;
    BattleStats *battleStats;

    battleUnit = x3_unitTblEntryGet(tableSlot);
    if (battleUnit != 0) {
        battleStats = battleUnit->stats;
        switch (fieldId) {
        case 0: battleStats->maxHp = fieldValue; break;
        case 1: battleStats->maxEp = fieldValue; break;
        case 2: battleStats->physAttack = fieldValue; break;
        case 3: battleStats->physDefence = fieldValue; break;
        case 4: battleStats->magAttack = fieldValue; break;
        case 5: battleStats->magDefence = fieldValue; break;
        case 6: battleStats->hitRate = fieldValue; break;
        case 7: battleStats->evadeRate = fieldValue; break;
        case 8: battleStats->speed = fieldValue; break;
        case 9: battleStats->critRate = fieldValue; break;
        case 10: battleStats->hp = fieldValue; break;
        case 11: battleStats->ep = fieldValue; break;
        case 13: battleStats->currentPoints = fieldValue; break;
        case 14: battleStats->modeNumber = fieldValue; break;
        case 15: battleStats->activeMode = fieldValue; break;
        case 16: battleStats->breakAmount = fieldValue; break;
        case 17: battleStats->maxBreak = fieldValue; break;
        case 18: battleStats->expLevel = fieldValue; break;
        case 19: battleStats->resist[0] = fieldValue; break;
        case 20: battleStats->resist[1] = fieldValue; break;
        case 21: battleStats->resist[2] = fieldValue; break;
        case 22: battleStats->resist[3] = fieldValue; break;
        case 23: battleStats->resist[4] = fieldValue; break;
        }
    }
}

/* Field of a combat command: 0 kind, 1 handler kind, 2 action kind, 3 element, 4 flags. */
s32 x3_combatCommandFieldSelect(CombatCommand *command, s32 fieldId) {
    switch (fieldId) {
    case 0: return command->kind;
    case 1: return command->handlerKind;
    case 2: return command->actionKind;
    case 3: return command->element;
    case 4: return command->flags;
    }
    return 0;
}

/* Field of the boost gauge: 0 the maximum stock, 1 the stock. */
s32 x3_boostGaugeGetField(s32 gaugeIndex, s32 gaugeFieldId) {
    struct BoostGauge *gauge;

    gauge = x3_boostGaugeAt(gaugeIndex);
    switch (gaugeFieldId) {
    case 0: return gauge->maxStock;
    case 1: return gauge->stock;
    }
    return 0;
}

/* Sets the field of the boost gauge (see boostGaugeGetField) to value. */
void x3_boostGaugeSetField(s32 gaugeIndex, s32 gaugeFieldId, s32 fieldValue) {
    struct BoostGauge *gauge;

    gauge = x3_boostGaugeAt(gaugeIndex);
    switch (gaugeFieldId) {
    case 0: gauge->maxStock = fieldValue; return;
    case 1: gauge->stock = fieldValue; break;
    }
}

/* Nonzero when the unit can use the record: slot kind 3 needs a record slot, kind 5 a stock slot. */
s32 x3_unitCommandUsable(BattleUnit *battleUnit, BattleCommand *commandRecord) {
    switch (commandRecord->kind) {
    case 3: return x3_unitEtherUsable(battleUnit, commandRecord->argument);
    case 5: return x3_unitSpecialAttackUsable(battleUnit, commandRecord->argument);
    }
    return 1;
}

/* Party unit think: a random target for the command of kind 1 (argument 0). */
void x3_unitThinkParty(BattleUnit *attacker) {
    BattleCommand targetChoice = {0};

    targetChoice.kind = 1;
    targetChoice.argument = 0;
    x3_battleTargetPickRandom(attacker, &targetChoice);
    x3_thinkDispatch(attacker, &targetChoice);
}

/* Enemy think: the AI flags of the enemy (low nibble: action order, next nibble: target rule, 0xF00: boost)
 * pick the command, the target and the boost. */
void x3_unitThinkEnemy(BattleUnit *battleUnit) {
    BattleCommand choice = {0};
    s32 aiFlags;

    aiFlags = *x3_battleEnemyFlagsGet(battleUnit->stats->lookupKey);
    choice.targetIndex = -1;
    if (x3_calcStatGet(battleUnit, 0, 2) != 0) {
        x3_targetPickLinked(battleUnit, &choice);
        return;
    }
    switch (aiFlags & 0xF) {
    case 1: x3_unitPickActionDescending(battleUnit, &choice); break;
    case 3: x3_listOwnerPickState(battleUnit, &choice); break;
    default: x3_unitPickActionAscending(battleUnit, &choice); break;
    }
    if (choice.targetIndex == -1) {
        switch (aiFlags & 0xF0) {
        case 0x10: x3_battleTargetPickRolledHighest(battleUnit, &choice); break;
        case 0x20: x3_targetPickRolled(battleUnit, &choice); break;
        case 0x30: x3_battleTargetPickRolledHighestOrLowest(battleUnit, &choice); break;
        default: x3_battleTargetPickRandomOrHighestHp(battleUnit, &choice); break;
        }
    }
    switch (aiFlags & 0xF00) {
    case 0x100: x3_unitRollBoost(battleUnit, 10); break;
    case 0x200: x3_unitRollBoost(battleUnit, 20); break;
    case 0x300: x3_unitRollBoost(battleUnit, 30); break;
    }
    x3_thinkDispatch(battleUnit, &choice);
}

/* .bss: the uninitialized data of this file, in address order. */
static s32 gSbLastResult;
