/*
 * The state steps of a battle command: the action block start, the cost payment, the step of a command queue, the chain
 * and counter set-up, the defeated and end-of-turn queues, the turn damage display and the wait for the auto-revive.
 */
#include "common.h"
#include "ov02/battle_data_records.h"
#include "ov02/unit_tbl.h"
#include "ov02/unit_cmd.h"
#include "ov02/battle_scene.h"
#include "ov02/battle_stat_flags.h"
#include "ov02/battle_special_action.h"
#include "ov02/battle_action_state.h"
#include "ov02/actionSession.h"
#include "ov02/scene_layout_text.h"
#include "ov02/exp_record.h"
#include "ov02/battle_inventory.h"
#include "ov02/battle_sef.h"
#include "ov02/boost_gauge.h"
#include "ov02/combat_session_place.h"
#include "ov02/battle_sound_slots.h"
#include "ov02/battle_advance.h"
#include "ov02/calc_hit.h"
#include "ov02/robo.h"
#include "ov02/battle_turn_order.h"
#include "ov02/battle_drops.h"
#include "ov02/battle_menu.h"
#include "ov02/unit_target_submit.h"
#include "ov02/data_vpad.h"
#include "ov02/battle_text.h"
#include "ov02/battle_counters.h"
#include "main/battleMode.h"

/* Step: nonzero when the target unit's command queue is done. */
s32 x3_battleTargetUnitStep(CommandQueue *queue, ActionStep *monsStep) {
    return x3_unitCommandQueueDone(monsStep->unit);
}

/* Starts an action block: spawns the session's SEF, resets the sound toggle and records the attacker's sound. */
void x3_battleActionBlockStart(CombatSession *session) {
    BattleCombatant *attacker;

    attacker = &session->attackers[0];
    x3_combatSessionSpawnSef(session);
    x3_soundToggleReset();
    x3_unitSoundStartRecord(attacker->unit, attacker->command);
}

/* Pays a command request: EP for kinds 1 and 2, boost stock for kind 4, one inventory item for kind 3; then adds the
 * command wait weight. */
void x3_unitPayCommandCost(BattleUnit *battleUnit, BattleCommand *costRequest) {
    CombatCommand *command;
    s32 commandValue;

    if (costRequest->kind == 1 || costRequest->kind == 3 || costRequest->kind == 2 || costRequest->kind == 5 ||
        costRequest->kind == 4) {
        command = costRequest->command;
        commandValue = costRequest->argument;
        switch (command->kind) {
        case 1:
        case 2:
            x3_calcEp(battleUnit, -x3_entryCostGet(battleUnit, command));
            x3_battleCountersAddAction(battleUnit, command, commandValue);
            break;
        case 4:
            x3_boostGaugeAddStockCurrent(battleUnit, -command->baseCost);
            x3_specialAttackUseCountIncrement(battleUnit->stats->lookupKey, commandValue);
            x3_battleCountersAddAction(battleUnit, command, commandValue);
            break;
        case 3: x3_battleInventoryTakeOne(1, commandValue); break;
        }
        battleUnit->stats->waitWeight += command->unk_0E & 0xF;
    }
}

static s32 gActionStepDone;

void x3_turnLaneTailReset(void);

/* Action state machine: steps 0 to 5 run the action, apply the targets' stat updates and pick the chain, counter or
 * end; returns 1 when the action is over. kept: the command id range 0x41..0x44 and the targetingFlags mask 0x300 have
 * no proven names. */
s32 x3_actionStateStep(CommandQueue *queue, ActionStep *step) {
    CombatSession *session;
    BattleCombatant *attacker;
    s32 done;
    s32 i;
    u16 dropActionFlag;

    session = x3_battleRecordBlockGet();
    attacker = &session->attackers[0];
    switch (queue->commandSteps) {
    case 0:
        x3_actionSessionSavePositions();
        gActionStepDone = 0;
        queue->commandSteps++;
        /* fall through */
    case 1:
        x3_combatSessionPlaceAndStart(session);
        queue->commandSteps++;
        /* fall through */
    case 2:
        if (session->phase == 0) {
            queue->commandSteps++;
        } else {
            if (x3_actionSessionTryEnd() == 0) {
                break;
            }
            queue->commandSteps++;
        }
        /* fall through */
    case 3:
        for (i = 0; i < session->targetCount; i++) {
            x3_unitRestartAttackSefs(session->targets[i].unit);
        }
        x3_unitShowCommandName(attacker->unit, attacker->commandId, attacker->command);
        if (attacker->command->kind != 2 || (unsigned int)(attacker->commandId - 0x41) >= 4) {
            x3_battleActionBlockStart(session);
        }
        queue->commandSteps++;
        /* fall through */
    case 4:
        dropActionFlag = attacker->command->moveFlags & 1;
        if (dropActionFlag) {
            if (gActionStepDone == 0) {
                x3_battleSpecialActionArm(attacker);
                gActionStepDone++;
                done = 0;
            } else {
                done = x3_battleSpecialActionUpdate(attacker);
            }
        } else {
            x3_actionApplyHits(attacker);
            done = x3_actionSefReady(attacker);
        }
        if (done == 0) {
            return 0;
        }
        for (i = 0; i < session->targetCount; i++) {
            x3_calcStatAtk(attacker, &session->targets[i]);
            x3_unitUpdateStatSefs(session->targets[i].unit);
            session->targets[i].unit->targetingFlags &= ~0x300;
        }
        x3_sceneLayoutTextClear();
        x3_turnLaneTailReset();
        queue->commandSteps++;
        /* fall through */
    case 5:
        if (session->unk_42C != 0) {
            x3_battleStateEnterStep3(session);
            session->unk_42C = 0;
            queue->commandSteps = 1;
        } else if (x3_combatSessionCanChain(session) != 0) {
            x3_combatSessionSetupChain(session);
            queue->commandSteps = 1;
        } else if (x3_combatSessionCanCounter(session) != 0) {
            x3_battleStateEnterStep2(session);
            queue->commandSteps = 1;
        } else {
            x3_actionSessionEnd();
            x3_battleUnitsFaceFront();
            x3_battleTextSceneEnd();
            for (i = 0; i < session->targetCount; i++) {
                x3_unitRestartAttackSefs(session->targets[i].unit);
            }
            return 1;
        }
        break;
    }
    return 0;
}

/* Sets up the chained attack: the attacker's command comes from the robo key table, then both queues receive their
 * commands. */
void x3_combatSessionSetupChain(CombatSession *session) {
    BattleUnitCommand commandArgs;
    BattleCombatant *attacker;
    short *keyTable;
    BattleUnit **targetUnitRef;

    attacker = &session->attackers[0];
    targetUnitRef = &session->targets[0].unit;
    session->phase = 1;
    attacker->commandKind = 1;
    attacker->commandId = (attacker->command->unk_1E & 0xF) - 1;
    keyTable = x3_unitCommandListGet(attacker->unit->stats->lookupKey) + attacker->commandId;
    attacker->command = x3_battleCommandEntryGet(*keyTable);

    commandArgs.command = 8;
    x3_unitCommandQueuePush(attacker->unit, &commandArgs);
    x3_actionSessionBegin();
    commandArgs.command = 0x1A;
    x3_unitCommandQueuePush(attacker->unit, &commandArgs);

    commandArgs.command = attacker->commandKind;
    commandArgs.code = attacker->commandId;
    commandArgs.combatCommand = attacker->command;
    commandArgs.wait = (*targetUnitRef)->stats->tblSlot;
    x3_unitCommandQueuePush(attacker->unit, &commandArgs);
    x3_actionSessionSetOutcomes();
}

/* Swaps attacker and target (facing and position), resets the target's queue and queues the counter attack. */
void x3_combatSessionSetupCounter(CombatSession *session) {
    BattleUnitCommand commandArgs;
    DoublewordVector4 position;
    BattleCombatant *attacker;
    CombatTarget *targetEntry;
    BattleUnit *swapUnit;
    float facing;
    s16 *keyTable;
    s32 counterCommandId;

    attacker = &session->attackers[0];
    targetEntry = &session->targets[0];
    session->total = 0;
    session->hits = 0;
    swapUnit = attacker->unit;
    attacker->unit = targetEntry->unit;
    targetEntry->unit = swapUnit;
    facing = attacker->facing;
    attacker->facing = targetEntry->facing;
    targetEntry->facing = facing;
    position.words[0] = attacker->position.words[0];
    position.words[1] = attacker->position.words[1];
    attacker->position.words[0] = targetEntry->position.words[0];
    attacker->position.words[1] = targetEntry->position.words[1];
    targetEntry->position.words[0] = position.words[0];
    targetEntry->position.words[1] = position.words[1];
    targetEntry->accumulated = 0;
    targetEntry->stepCount = 0;
    x3_unitCommandQueueReset(targetEntry->unit);
    commandArgs.command = 0x19;
    commandArgs.code = 1;
    x3_unitCommandQueuePush(targetEntry->unit, &commandArgs);
    commandArgs.command = 8;
    x3_unitCommandQueuePush(targetEntry->unit, &commandArgs);
    x3_actionDetachActor(targetEntry->unit);
    attacker->commandKind = 1;
    counterCommandId = session->phase;
    if (counterCommandId != 2) {
        counterCommandId = 1;
    }
    attacker->commandId = counterCommandId;
    keyTable = x3_unitCommandListGet(attacker->unit->stats->lookupKey) + attacker->commandId;
    attacker->command = x3_battleCommandEntryGet(*keyTable);
    x3_actionSessionBegin();
    commandArgs.command = 0x1A;
    x3_unitCommandQueuePush(attacker->unit, &commandArgs);
    commandArgs.command = attacker->commandKind;
    commandArgs.code = attacker->commandId;
    commandArgs.combatCommand = attacker->command;
    commandArgs.wait = targetEntry->unit->stats->tblSlot;
    x3_unitCommandQueuePush(attacker->unit, &commandArgs);
    attacker->unit->targetingFlags &= ~0x300;
    targetEntry->unit->motionActor->rsrc[6] = attacker->unit->motionActor->rsrc[4];
    x3_actionSessionSetOutcomes();
}

/* Sets the session phase to 2 and sets up the counter attack. */
void x3_battleStateEnterStep2(CombatSession *session) {
    session->phase = 2;
    x3_combatSessionSetupCounter(session);
}

/* Sets the session phase to 3 and sets up the counter attack. */
void x3_battleStateEnterStep3(CombatSession *session) {
    session->phase = 3;
    x3_combatSessionSetupCounter(session);
}

/* Clears the pending flag and returns 1 once no unit is flagged 2. */
s32 x3_battleReviveQueueTryClose(CommandQueue *queue, ActionStep *step) {
    if (x3_unitCountCommandActive(2) == 0) {
        x3_battleCameraSuspend(0);
        return 1;
    }
    return 0;
}

/* Queues the dead command for every targetable unit with zero HP, clears its panel and removes it from the Boost grid.
 */
s32 x3_battleExecDead(CommandQueue *queue, ActionStep *step) {
    BattleUnitCommand deadArgs;
    BattleUnit **units;
    BattleUnit *deadUnit;
    int tableUnitCount;
    int i;

    tableUnitCount = x3_unitTblGet(2, &units);
    for (i = 0; i < tableUnitCount; i++) {
        if (units[i] == 0) {
            continue;
        }
        if (units[i]->targetingFlags & BATTLE_UNIT_UNTARGETABLE) {
            continue;
        }
        if (units[i]->stats->hp != 0) {
            continue;
        }
        x3_unitRollDrops(units[i]);
        deadArgs.command = 0xE;
        x3_unitCommandQueuePush(units[i], &deadArgs);
        deadUnit = units[i];
        deadUnit->targetingFlags |= BATTLE_UNIT_UNTARGETABLE | BATTLE_UNIT_COMMAND_ACTIVE;
        x3_vpadUnitPanelClear(deadUnit);
        x3_boostGridRemove(units[i]);
    }
    return 1;
}

void x3_damageNumberShow(XenoActor *actor, s32 value, s32 style);

void x3_damageNumberShowLevel(XenoActor *actor, s32 value, s32 style, s32 level);

void x3_hudDamageMarkersSetVisible(s32 value);

static inline s32 hitAbs(s32 amount) {
    if (amount < 0) {
        amount = -amount;
    }
    return amount;
}

/* Shows a value on the unit: nonnegative and negative values take separate branches with their own outcome and kind
 * codes. */
void x3_unitShowTurnDamage(BattleUnit *unit, s32 shownValue, s32 displayMode) {
    CombatTarget hitRecord;
    s32 reactionKind;
    s32 reactionLevel;

    hitRecord.unit = unit;
    hitRecord.accumulated = shownValue;
    hitRecord.result = shownValue;
    hitRecord.flags = 0;
    if (shownValue >= 0) {
        hitRecord.outcome = 0xB;
        switch (displayMode) {
        case 0: reactionKind = 1; break;
        case 1: reactionKind = 3; break;
        case 2: reactionKind = 10; break;
        default: return;
        }
        hitRecord.kindWord = (hitRecord.kindWord & 0xFF00) | reactionKind;
        x3_damageNumberShow(unit->motionActor, hitAbs(shownValue), 0);
    } else {
        hitRecord.outcome = 0x11;
        reactionLevel = 1;
        switch (displayMode) {
        case 0: reactionKind = 2; break;
        case 1:
            reactionKind = 4;
            reactionLevel = 2;
            break;
        case 2:
            reactionKind = 9;
            reactionLevel = 3;
            break;
        case 3:
            hitRecord.outcome = 0x12;
            reactionKind = 0x802;
            break;
        default: return;
        }
        hitRecord.kindWord = (hitRecord.kindWord & 0xFF00) | reactionKind;
        x3_damageNumberShowLevel(unit->motionActor, -shownValue, 0, reactionLevel);
    }
    x3_hudDamageMarkersSetVisible(1);
    hitRecord.kindWord |= 0x400;
    x3_actionQueueReaction(0, &hitRecord);
}

/* End of turn: once the unit's queues are done, applies the end drains and, when calcStatGet(..., 0x1000) is 2 or more,
 * queues the event. */
s32 x3_battleTurnEndUpdate(CommandQueue *queue, ActionStep *step) {
    BattleUnit *battleUnit;
    BattleUnitCommand command;
    s32 endValue;

    battleUnit = x3_advanceBlockGet()->turnEndUnit;
    if (battleUnit != 0 && (x3_calcStatRowMask(battleUnit, 0) | x3_calcStatRowMask(battleUnit, 1)) != 0) {
        if (x3_unitCommandQueueDone(battleUnit) == 0) {
            return 0;
        }
        x3_unitTurnEndDrains(battleUnit, x3_battleRecordBlockGet()->targets);
        endValue = x3_calcStatGet(battleUnit, 0, 0x1000);
        if (endValue >= 2) {
            x3_unitCamShotTargetPrimary(battleUnit);
            x3_sceneLayoutTextShow(x3_stringTableGet(endValue + 0x6A));
            battleUnit->targetingFlags |= BATTLE_UNIT_COMMAND_ACTIVE;
            command.command = 0x19;
            command.code = 0x3C;
            x3_unitCommandQueuePush(battleUnit, &command);
            command.command = 9;
            x3_unitCommandQueuePush(battleUnit, &command);
        }
    }
    return 1;
}

/* Returns 0 while a unit with a revive status still has queued commands; otherwise runs the auto-revive
 * (battleUnitsAutoRevive) and returns 1. */
s32 x3_battleReviveQueueWait(CommandQueue *queue, ActionStep *step) {
    BattleUnit **units;
    BattleUnit *battleUnit;
    int sideUnitCount;
    int i;

    sideUnitCount = x3_unitTblGet(2, &units);
    for (i = 0; i < sideUnitCount; i++) {
        battleUnit = units[i];
        if (battleUnit != 0) {
            if (x3_calcStatGet(battleUnit, 1, 1) != 0 || x3_calcStatGet(battleUnit, 1, 2) != 0) {
                if (x3_unitCommandQueueDone(battleUnit) == 0) {
                    return 0;
                }
            }
        }
    }
    x3_battleUnitsAutoRevive();
    return 1;
}

/* .bss: the uninitialized data of this file, in address order. */
static s32 gActionStepDone;
