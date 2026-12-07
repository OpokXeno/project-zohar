/*
 * OV02 original TU 44: 0x00a8fb00..0x00a914d0 (36 functions)
 *
 * The action session engine. Despite the "mons" names it works on every unit: the primary command queue, the secondary
 * step queue, session start and end, hits and reactions (battle-engine.md "Action sessions").
 */
#include "common.h"
#include "main/sceneStateLayout.h"
#include "main/battle_shared.h"
#include "ov02/command_queue.h"
#include "ov02/unit_cmd.h"
#include "ov02/battle_data_records.h"
#include "ov02/actionSession.h"
#include "ov02/battle_turn_order.h"
#include "ov02/battle_sef.h"
#include "ov02/combat_session_place.h"
#include "ov02/battle_sound_slots.h"
#include "ov02/boost_gauge.h"
#include "ov02/battle_advance.h"
#include "ov02/calc_hit.h"
#include "main/partyRoster.h"
#include "ov02/unit_tbl.h"
#include "ov02/robo.h"
#include "ov02/battle_stat_flags.h"
#include "ov02/battle_target.h"
#include "ov02/battle_think.h"
#include "ov02/unit_motion.h"
#include "ov02/unit_target_submit.h"
#include "ov02/battleMapRecord.h"
#include "ov02/scene_layout_text.h"
#include "x3_battle_tools.h"
#include "ov02/battle_text.h"
#include "ov02/command_usable.h"
#include "ov02/battle_action_state.h"
#include "main/battleMode.h"
#include "main/filter.h"

/* The sef effect system names its source actors by pointer here (the original passed the address as an int). */
int x3_sefActorFlagsGet(struct XenoActor *actor);
s32 x3_sefGroupHasMatch(struct XenoActor *actor, s32 effectKey);

/* Outcome code of a target that missed (CombatTarget.outcome, set by actionSessionSetMisses). */
#define SESSION_OUTCOME_MISS 0xC

/* Entries of the two queues of the action session. */
#define ACTION_COMMAND_SLOT_COUNT 0x40
#define ACTION_STEP_SLOT_COUNT 0x30

extern ActionQueuedCommand x3_actionCommandSlots[ACTION_COMMAND_SLOT_COUNT];
extern ActionStep x3_actionStepCommandPool[ACTION_STEP_SLOT_COUNT];
static CommandQueue actionCommandQueueCursor;
static CommandQueue actionStepCommandQueueCursor;
/* Clears the primary and secondary action queues (cursors and slots) and initialises both cursors. The queues keep
 * their entries in the two tables below. */
void x3_actionCommandQueuesInit(void) {
    memset(&actionCommandQueueCursor, 0, sizeof(actionCommandQueueCursor));
    memset(x3_actionCommandSlots, 0, sizeof(x3_actionCommandSlots));
    x3_commandQueueInitSized(&actionCommandQueueCursor, x3_actionCommandSlots, ACTION_COMMAND_SLOT_COUNT,
                             sizeof(ActionQueuedCommand));
    memset(&actionStepCommandQueueCursor, 0, sizeof(actionStepCommandQueueCursor));
    memset(x3_actionStepCommandPool, 0, sizeof(x3_actionStepCommandPool));
    x3_commandQueueInitSized(&actionStepCommandQueueCursor, x3_actionStepCommandPool, ACTION_STEP_SLOT_COUNT,
                             sizeof(ActionStep));
}

/* Appends a command to the primary action queue and stores it in the slot at the queue's limit. */
void x3_actionCommandPush(CommandQueue *cursor, ActionQueuedCommand *commandData) {
    x3_commandQueuePush(cursor, 0);
    x3_actionCommandSlots[cursor->limit] = *commandData;
}

/* Returns the primary queue slot at the cursor, or 0 when the queue has no next entry. */
ActionQueuedCommand *x3_actionCommandSlotFor(CommandQueue *cursor) {
    ActionQueuedCommand *commandSlot;

    commandSlot = x3_commandQueueNext(cursor);
    if (commandSlot != 0) {
        commandSlot = &x3_actionCommandSlots[cursor->cursor];
    }
    return commandSlot;
}

/* Pops the next primary queue entry and returns its slot, or 0 when none is queued. */
ActionQueuedCommand *x3_actionCommandPop(CommandQueue *cursor) {
    ActionQueuedCommand *commandSlot;

    commandSlot = x3_commandQueueNext(cursor);
    if (commandSlot == 0) {
        return 0;
    }
    return &x3_actionCommandSlots[cursor->cursor++];
}

/* Appends a step to the secondary action queue and stores it in the slot at the queue's limit. */
void x3_actionStepCommandPush(CommandQueue *queue, ActionStep *secondaryStep) {
    x3_commandQueuePush(queue, 0);
    x3_actionStepCommandPool[queue->limit] = *secondaryStep;
}

/* Returns the secondary queue slot at the cursor, or 0 when the queue has no next entry. */
ActionStep *x3_actionStepEntryFor(CommandQueue *cursor) {
    ActionStep *secondaryCommandSlot;

    secondaryCommandSlot = x3_commandQueueNext(cursor);
    if (secondaryCommandSlot != 0) {
        secondaryCommandSlot = &x3_actionStepCommandPool[cursor->cursor];
    }
    return secondaryCommandSlot;
}

/* Pops the next secondary step and returns its slot, or 0 when none is queued. */
ActionStep *x3_actionStepCommandPop(CommandQueue *cursor) {
    if (x3_commandQueueNext(cursor) == 0) {
        return 0;
    }
    return &x3_actionStepCommandPool[cursor->cursor++];
}

void x3_actionCommandQueueAdd(BattleUnit *battleUnit, BattleCommand *command) {
    ActionQueuedCommand queued;

    queued.unit = battleUnit;
    queued.command = *command;
    /* PORT: the battle report counts the command. */
    x3_battle_tools_command(battleUnit, command->kind, command->argument);
    x3_actionCommandPush(&actionCommandQueueCursor, &queued);
}

/* Returns 1 when the primary action queue has no next entry. */
s32 x3_actionCommandQueueEmpty(void) {
    return x3_actionCommandSlotFor(&actionCommandQueueCursor) == 0;
}


/* Runs the next primary queued command by its kind. Kinds 3 to 5 queue their secondary steps before the session
 * starts; kind 3 first checks the stat and the record slot. Kinds 6, 9 and 7 queue secondary steps, kind 7 for
 * every live unit. Returns 0 when the queue was empty, 1 otherwise. */
s32 x3_actionCommandQueueRun(void) {
    ActionStepArgs actionArgs;
    BattleUnitCommand unitCommand;
    ActionSwapArgs swapArgs;
    BattleUnit *unitList[4];
    BattleUnit **unitTable;
    ActionQueuedCommand *queued;
    s32 unitCount;
    s32 i;
    BattleUnit *battleUnit;

    queued = x3_actionCommandPop(&actionCommandQueueCursor);
    if (queued == 0) {
        return 0;
    }
    battleUnit = queued->unit;
    if (!(battleUnit->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
        switch (queued->command.kind) {
        case 3:
        case 4:
        case 5:
            if (queued->command.kind == 3) {
                if (x3_calcStatGet(queued->unit, 0, 0x400) != 0) {
                    x3_sceneLayoutTextShow(x3_stringTableGet(0x3F));
                    unitCommand.command = 0x14;
                    x3_unitCommandQueuePush(queued->unit, &unitCommand);
                    break;
                }
                if (x3_unitEtherUsable(queued->unit, queued->command.argument) == 0) {
                    x3_sceneLayoutTextShow(x3_stringTableGet(0x40));
                    unitCommand.command = 0x14;
                    x3_unitCommandQueuePush(queued->unit, &unitCommand);
                    break;
                }
            }
            actionArgs.kind = queued->command.kind;
            actionArgs.id = queued->command.argument;
            actionArgs.unit = queued->unit;
            x3_actionStepAddCommand(0xB, &actionArgs);
            x3_actionStepAddCommand(0xA, 0);
            x3_actionStepAddCommand(0xC, &actionArgs);
            x3_actionStepAddCommand(0xD, 0);
            battleUnit = queued->unit;
            /* fall through */
        case 1:
        case 2: x3_actionSessionStart(battleUnit, &queued->command); break;
        case 6:
            x3_actionStepAddRequest(queued->unit, &queued->command);
            unitList[0] = queued->unit;
            x3_actionStepAddCommand(2, unitList);
            swapArgs.entryId = queued->command.argument;
            swapArgs.slot = queued->unit->stats->tblSlot;
            swapArgs.x = queued->unit->stats->targetX;
            swapArgs.z = queued->unit->stats->targetZ;
            x3_actionStepAddVector(8, &swapArgs);
            x3_actionStepAddCommand(0xA, 0);
            x3_actionStepAddVector(9, &swapArgs);
            x3_actionStepAddCommand(0xD, 0);
            x3_actionStepAddVector(0xE, &swapArgs);
            unitCommand.command = 0xA;
            x3_actionStepAddUnitCommand(queued->unit, &unitCommand);
            x3_actionStepAddVector(0xF, &swapArgs);
            x3_actionLinkActorToTarget(swapArgs.entryId, queued->unit->stats->lookupKey);
            x3_battleCameraSuspend(1);
            break;
        case 9:
            x3_actionStepAddRequest(queued->unit, &queued->command);
            x3_actionStepAddCommand(6, 0);
            x3_actionStepAddCommand(5, 0);
            x3_actionStepAddCommand(7, 0);
            x3_actionStepAddCommand(4, 0);
            break;
        case 7:
            unitCount = x3_unitTblGet(queued->unit->stats->lookupKey >= BATTLE_UNIT_COUNT, &unitTable);
            for (i = 0; i < unitCount; i++) {
                if (unitTable[i] != 0 && !(unitTable[i]->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
                    x3_actionStepAddRequest(unitTable[i], &queued->command);
                }
            }
            x3_battleTextSceneEnd();
            x3_sceneLayoutTextShow(x3_stringTableGet(0xD));
            break;
        default: x3_actionStepAddRequest(queued->unit, &queued->command); break;
        }
    }
    return 1;
}

/* Swaps the roster entries of an actor and its target when both ids resolve to a roster index. */
void x3_actionLinkActorToTarget(s32 actorEntryId, s32 targetActorHandle) {
    s32 actorSlotIndex;
    s32 targetActorSlotIndex;

    actorSlotIndex = x3_battleRosterEntryIdIndexGet(actorEntryId);
    targetActorSlotIndex = x3_battleRosterEntryIdIndexGet(targetActorHandle);
    if ((actorSlotIndex != -1) && (targetActorSlotIndex != -1)) {
        x3_battleRosterEntrySwap(actorSlotIndex, targetActorSlotIndex, 0);
    }
}


/* Clears the session send-command state, starts voice call 0x23 and sets the pending flag. */
void x3_actionSessionBegin(void) {
    x3_filterCutInStart();
    x3_seVoiceStartDefaultCall(0x23);
    x3_battleCameraSuspend(1);
}


/* Ends the session when no slot is active and some slot is inactive: clears the pending flag and returns 1. */
s32 x3_actionSessionTryEnd(void) {
    if ((x3_filterCutInCapturing() == 0) && (x3_filterCutInIdle() != 0)) {
        x3_battleCameraSuspend(0);
        return 1;
    }
    return 0;
}

/* Starts a session for one queued command: records the attacker in the current session record, queues its
 * unit command for kinds 1 to 4, then sets the outcomes or the misses of the targets. */
void x3_actionSessionStart(BattleUnit *battleUnit, BattleCommand *queuedCommand) {
    BattleUnit *unitList[4];
    BattleUnitCommand unitCommand;
    CombatSession *session;
    BattleCombatant *attacker;

    session = x3_battleRecordBlockGet();
    unitList[0] = battleUnit;
    x3_actionStepAddCommand(2, unitList);
    session->phase = 0;
    attacker = &session->attackers[session->count++];
    attacker->unit = battleUnit;
    attacker->commandKind = queuedCommand->kind;
    attacker->commandId = queuedCommand->argument;
    attacker->command = (CombatCommand *)queuedCommand->command;
    /* Picks the targets of an attacker's step through combatSessionPickTargets. */
    if (x3_actionSessionStep(attacker, (BattleUnit *)queuedCommand->target) == 0) {
        return;
    }
    switch (queuedCommand->kind) {
    case 1:
        if (!(attacker->command->flags & 0x20)) {
            unitCommand.command = 0x16;
            x3_unitCommandQueuePush(battleUnit, &unitCommand);
        }
        break;
    case 2:
        unitCommand.command = 0x13;
        x3_unitCommandQueuePush(battleUnit, &unitCommand);
        x3_unitCamShotTargetSecondary(battleUnit);
        break;
    case 3:
        unitCommand.command = 0x14;
        unitCommand.code = queuedCommand->argument;
        x3_unitCommandQueuePush(battleUnit, &unitCommand);
        x3_unitCamShotTargetLatched(battleUnit);
        break;
    case 4:
        unitCommand.command = 0x15;
        unitCommand.code = queuedCommand->argument;
        unitCommand.owner = queuedCommand->target;
        x3_unitCommandQueuePush(battleUnit, &unitCommand);
        x3_unitCamShotTargetLatchedSecond(battleUnit);
        break;
    }
    x3_actionStepAddRequest(battleUnit, queuedCommand);
    if (x3_combatSessionTargetEvades(session) != 0) {
        session->unk_42C = 1;
        x3_actionSessionSetMisses();
    } else {
        x3_actionSessionSetOutcomes();
    }
    x3_actionStepAddCommand(3, 0);
    x3_unitPayCommandCost(battleUnit, queuedCommand);
}

/* Applies the first attacker to every target of the current session record. */
void x3_actionSessionSetOutcomes(void) {
    CombatSession *session;
    BattleCombatant *attacker;
    s32 i;

    i = 0;
    session = x3_battleRecordBlockGet();
    attacker = session->attackers;
    for (; i < session->targetCount; i++) {
        x3_battleUnitSetValueByKind(attacker, &session->targets[i]);
    }
}

/* Marks every target of the current session record as a miss (SESSION_OUTCOME_MISS) and clears its kind word. */
void x3_actionSessionSetMisses(void) {
    CombatSession *session;
    CombatTarget *target;
    s32 missOutcome;
    s32 i;

    session = x3_battleRecordBlockGet();
    i = 0;
    if (session->targetCount > 0) {
        missOutcome = SESSION_OUTCOME_MISS;
        target = session->targets;
        do {
            target->kindWord = 0;
            target->flags = (u8)target->flags;
            target->outcome = missOutcome;
            i++;
            target++;
        } while (i < session->targetCount);
    }
}

s32 x3_actionSessionStep(BattleCombatant *attacker, BattleUnit *target) {
    return x3_combatSessionPickTargets(attacker, target);
}

void x3_objectApplyLinkedValue(s32 handle, s32 value);

void x3_objectApplyLinkedFlag(s32 handle, s32 flag);

/* Saves the motion position and facing of every attacker and target of the session record. A unit found in no record
 * gets its actor tree hidden (unitSetDrawFlagTree). */
void x3_actionSessionSavePositions(void) {
    BattleUnit **unitTable[1];
    CombatSession *session;
    DoublewordVector4 *savedPosition;
    s32 unitCount;
    s32 found;
    s32 i;
    s32 j;

    session = x3_battleRecordBlockGet();
    x3_objectApplyLinkedValue(-1, 0);
    x3_objectApplyLinkedFlag(-1, 0);
    unitCount = x3_unitTblGet(2, unitTable);
    for (i = 0; i < unitCount; i++) {
        if (unitTable[0][i] != 0) {
            found = 0;
            for (j = 0; j < session->count; j++) {
                if (unitTable[0][i] == session->attackers[j].unit) {
                    XenoActor *actor;

                    found = 1;
                    savedPosition = &session->attackers[j].position;
                    actor = unitTable[0][i]->motionActor;
                    savedPosition->words[0] = ((DoublewordVector4 *)&actor->position)->words[0];
                    savedPosition->words[1] = ((DoublewordVector4 *)&actor->position)->words[1];
                    session->attackers[j].facing = unitTable[0][i]->motionActor->rotation.y;
                    unitTable[0][i]->stats->lastDamage = 0;
                    break;
                }
            }
            for (j = 0; j < session->targetCount; j++) {
                session->targets[j].unit->motionActor->rsrc[6] = session->attackers[0].unit->motionActor->rsrc[4];
                if (unitTable[0][i] == session->targets[j].unit) {
                    XenoActor *actor;

                    found = 1;
                    savedPosition = &session->targets[j].position;
                    actor = unitTable[0][i]->motionActor;
                    savedPosition->words[0] = ((DoublewordVector4 *)&actor->position)->words[0];
                    savedPosition->words[1] = ((DoublewordVector4 *)&actor->position)->words[1];
                    session->targets[j].facing = unitTable[0][i]->motionActor->rotation.y;
                    break;
                }
            }
            if (found == 0) {
                x3_unitSetDrawFlagTree(unitTable[0][i]);
            }
        }
    }
}

void x3_XenoActorSetSolverPasses(struct XenoActor *actor, s32 word);

void x3_hudDamageMarkersSetVisible(s32 value);

void x3_sefReleaseUnflaggedRecords(void);

/* Ends the session: writes the saved positions and facings back, resets the attackers' commands, applies the boost gain
 * to each target, snaps the units to their targets and releases the session records and sounds. */
void x3_actionSessionEnd(void) {
    BattleUnitCommand unitCommand;
    ScriptEvent scriptEvent;
    BattleUnitCommand targetCommand;
    BattleUnit **unitTable[1];
    CombatSession *session;
    BattleCombatant *attacker;
    CommandQueue *queue;
    s32 *nextWord;
    s32 boostBefore;
    s32 unitCount;
    s32 i;
    s32 k;

    session = x3_battleRecordBlockGet();
    for (i = 0; i < session->count; i++) {
        BattleUnit *battleUnit;
        XenoActor *actor;
        DoublewordVector4 *savedPosition;

        battleUnit = session->attackers[i].unit;
        savedPosition = &session->attackers[i].position;
        actor = battleUnit->motionActor;
        ((DoublewordVector4 *)&actor->position)->words[0] = savedPosition->words[0];
        ((DoublewordVector4 *)&actor->position)->words[1] = savedPosition->words[1];
        battleUnit->motionActor->rotation.y = session->attackers[i].facing;
        x3_unitCommandQueueReset(battleUnit);
        unitCommand.command = 8;
        x3_unitCommandQueuePush(battleUnit, &unitCommand);
        battleUnit->targetingFlags &= ~0x80;
        x3_unitClearSlotCounters(battleUnit);
        x3_actionDetachActor(battleUnit);
        x3_soundSlotReleaseCurrent();
        x3_XenoActorSetSolverPasses(battleUnit->motionActor, 0x14);
    }
    for (i = 0; i < session->targetCount; i++) {
        BattleUnit *battleUnit;
        XenoActor *actor;
        CombatTarget *targetSlot;

        targetSlot = &session->targets[i];
        battleUnit = targetSlot->unit;
        actor = battleUnit->motionActor;
        ((DoublewordVector4 *)&actor->position)->words[0] = targetSlot->position.words[0];
        ((DoublewordVector4 *)&actor->position)->words[1] = targetSlot->position.words[1];
        ((DoublewordVector4 *)&battleUnit->motionActor->rotation)->vector.y = targetSlot->facing;
        boostBefore = x3_boostGaugeGet(session->attackers[0].unit)->stock;
        attacker = &session->attackers[0];
        x3_calcBoostGain(attacker, targetSlot);
        if (boostBefore < x3_boostGaugeGet(attacker->unit)->stock) {
            x3_seVoiceStartDefaultCall(
                (x3_boostGaugeGet(attacker->unit)->stock >= x3_boostGaugeGet(attacker->unit)->maxStock) ? 0x22 : 0x21);
        }
        queue = &battleUnit->commandQueue;
        nextWord = x3_commandQueueNext(queue);
        if (nextWord != 0 && *nextWord == 0xC) {
            queue->commandWaitFrames = 0;
            queue->commandSteps = 0;
            x3_commandQueueAdvance(queue);
        }
        targetCommand.command = 8;
        x3_unitCommandQueuePush(battleUnit, &targetCommand);
        x3_XenoActorSetSolverPasses(battleUnit->motionActor, 0x14);
        battleUnit->targetingFlags &= ~0x300;
        x3_unitClearSlotCounters(battleUnit);
        x3_unitRestartAttackSefs(battleUnit);
        if ((targetSlot->kindWord & 0xFF) != 0) {
            scriptEvent.unit = battleUnit;
            scriptEvent.command = session->attackers[0].command;
            scriptEvent.attacker = session->attackers[0].unit;
            scriptEvent.commandId = session->attackers[0].commandId;
            x3_unitScriptEventSend(2, &scriptEvent);
        }
    }
    unitCount = x3_unitTblGet(2, unitTable);
    for (k = 0; k < unitCount; k++) {
        if (unitTable[0][k] != 0) {
            x3_unitSnapActorToTarget(unitTable[0][k]);
            if ((unitTable[0][k]->targetingFlags & BATTLE_UNIT_HIDDEN) && !(unitTable[0][k]->targetingFlags & 0x4000)) {
                x3_unitClearDrawFlagTree(unitTable[0][k]);
            }
        }
    }
    x3_hudDamageMarkersSetVisible(0);
    x3_labelSlotsReset();
    x3_sefReleaseUnflaggedRecords();
    x3_objectApplyLinkedValue(-1, 1);
    x3_objectApplyLinkedFlag(-1, 1);
}

/* Turns every unit flagged BATTLE_UNIT_FACING_AWAY round to face front once the turn order is done: PI_F for a
 * lookup key below BATTLE_UNIT_COUNT, 0 otherwise. */
void x3_battleUnitsFaceFront(void) {
    BattleUnit **unitTable[1];
    s32 unitCount;
    s32 i;
    f32 angle;

    if (x3_battleTurnOrderIsDone() != 0 && x3_advanceBlockGet()->roundCount == 0) {
        unitCount = x3_unitTblGet(2, unitTable);
        for (i = 0; i < unitCount; i++) {
            if (unitTable[0][i] != 0 && (unitTable[0][i]->targetingFlags & BATTLE_UNIT_FACING_AWAY) != 0) {
                if (unitTable[0][i]->stats->lookupKey < BATTLE_UNIT_COUNT) {
                    angle = PI_F;
                } else {
                    angle = 0.0f;
                }
                x3_unitSetFacing(unitTable[0][i], angle);
                unitTable[0][i]->targetingFlags &= ~BATTLE_UNIT_FACING_AWAY;
            }
        }
    }
}

void x3_damageNumberShow(struct XenoActor *actor, s32 value, s32 style);

void x3_damageNumberShowLevel(struct XenoActor *actor, s32 value, s32 style, s32 level);

void x3_comboTotalSet(s32 value, s32 hits, s32 negative);

/* Absolute value of a hit amount. */
static inline s32 hitAbs(s32 amount) {
    if (amount < 0) {
        return -amount;
    }
    return amount;
}

/* Applies every target of the session to the attacker: the sef flags, the hit state and the block submit of the
 * target's kind (kinds 1 to 10, grouped as in the switch), tallying the session total and the hit count. */
void x3_actionApplyHits(BattleCombatant *attacker) {
    CombatSession *session;
    CombatTarget *target;
    s32 style;
    s32 level;
    s32 negative;
    s32 targetKind;
    s32 i;

    session = x3_battleRecordBlockGet();
    x3_actionApplyActorFlags(attacker);
    for (i = 0; i < session->targetCount; i++) {
        target = &session->targets[i];
        x3_actionApplySefFlags(attacker, target);
        /* Returns 1 when the target's actor has sef flag bit 1. */
        if (x3_actionActorHasSefFlagOne(attacker, target) == 0) {
            continue;
        }
        if ((target->kindWord & 0xFF) == 0) {
            if (target->unit->targetingFlags & 0x100) {
                continue;
            }
            target->unit->targetingFlags |= 0x100;
        }
        x3_battleUnitSetValueByKindSecondary(attacker, target);
        /* Returns 1 when the target's actor has sef flag 0x10000000. */
        if (x3_actionActorSefFlagBit28(attacker, target) != 0) {
            x3_calcHitStateStep(attacker, target);
        }
        x3_actionQueueReaction(attacker, target);
        level = 1;
        x3_damageMarkerAdd(target->unit->motionActor, x3_combatHitStateGet(attacker, target));
        style = ((target->kindWord >> 8) & 1) << 1;
        if ((target->kindWord >> 8) & 0x10) {
            style |= 1;
        }
        if ((target->kindWord >> 8) & 2) {
            style |= 4;
        }
        switch (target->kindWord & 0xFF) {
        case 1:
        case 3:
        case 9:
            if (target->result >= 0) {
                x3_damageNumberShow(target->unit->motionActor, target->result, style);
            } else {
                x3_damageNumberShowLevel(target->unit->motionActor, -target->result, style, 1);
            }
            session->total += target->result;
            session->hits++;
            attacker->unit->stats->lastDamage = session->total;
            negative = 0;
            if (session->total < 0) {
                negative = 1;
            }
            x3_comboTotalSet(hitAbs(session->total), session->hits, negative);
            x3_hudDamageMarkersSetVisible(1);
            if (x3_actionActorSefFlagBit28(attacker, target) != 0 &&
                attacker->unit->stats->lookupKey < BATTLE_UNIT_COUNT && target->unit->stats->hp == 0 &&
                attacker->command->kind == 4) {
                x3_labelSlotBind(target->unit->motionActor);
            }
            break;
        case 2:
        case 4:
        case 10:
            style &= ~1;
            if ((target->kindWord & 0xFF) == 10 && x3_unitIsBroken(target->unit) != 0) {
                break;
            }
            targetKind = target->kindWord & 0xFF;
            if (targetKind == 4) {
                level = 2;
            } else if (targetKind == 10) {
                level = 3;
            }
            x3_damageNumberShowLevel(target->unit->motionActor, hitAbs(target->result), style, level);
            if ((target->altResult >= 0) ? (target->altResult > 0) : (-target->altResult > 0)) {
                x3_damageNumberShowLevel(target->unit->motionActor, hitAbs(target->altResult), style, 2);
            }
            x3_hudDamageMarkersSetVisible(1);
            break;
        case 7:
        case 8:
            level = ((target->kindWord & 0xFF) == 8) ? 5 : 4;
            x3_damageNumberShow(target->unit->motionActor, hitAbs(target->result), style);
            x3_damageNumberShowLevel(attacker->unit->motionActor, target->altResult, 0, level);
            session->total += target->result;
            session->hits++;
            attacker->unit->stats->lastDamage = session->total;
            x3_comboTotalSet(hitAbs(session->total), session->hits, 0);
            x3_hudDamageMarkersSetVisible(1);
            break;
        case 5:
        case 6: x3_hudDamageMarkersSetVisible(1); break;
        case 0: x3_hudDamageMarkersSetVisible(1); break;
        }
    }
}

/* Returns the hit state of a target against an attacker: 4 when the target's kind word is 0, 1 when the attacker's
 * action kind is 4 and the target's stat mask bit is set, 0 otherwise. */
s32 x3_combatHitStateGet(BattleCombatant *attacker, CombatTarget *target) {
    CombatCommand *attackCommand;
    s32 mask;
    s32 hitState;

    hitState = 0;
    if ((u8)target->kindWord == 0) {
        hitState = 4;
    } else {
        attackCommand = attacker->command;
        if (attackCommand->handlerKind != 2 && attackCommand->actionKind == 4) {
            mask = attackCommand->statMask;
            if (mask != 0 && attackCommand->statRow == 0) {
                hitState = (target->unit->stats->unk_24 & mask) != 0;
            }
        }
    }
    return hitState;
}

/* Command kinds 0xB and 0xD carry a payload word; the other queued kinds do not. */
void x3_actionQueueReaction(BattleCombatant *attacker, CombatTarget *target) {
    BattleUnitCommand reaction;
    CommandQueue *queue;
    BattleUnitCommand *pending;

    if ((u32)(x3_unitActorKeyNext(target->unit) - 0x1C) < 0xA) {
        return;
    }
    reaction.command = target->outcome;
    if (attacker != 0) {
        reaction.combatCommand = attacker->command;
        reaction.codeUnit = attacker->unit;
    } else {
        reaction.combatCommand = 0;
        reaction.codeUnit = 0;
    }
    switch (target->outcome) {
    case 0xB:
    case 0xD: reaction.faceFlags = target->flags; break;
    case 0xC:
    case 0xE:
    case 0xF:
    case 0x10:
    case 0x11:
    case 0x12: break;
    }
    queue = &target->unit->commandQueue;
    pending = x3_commandQueueNext(queue);
    if ((pending != 0) && ((pending->command == 0xB) || (pending->command == 0xD)) &&
        ((target->outcome == 0xB) || (target->outcome == 0xD))) {
        queue->commandWaitFrames = 0;
        queue->commandSteps = 0;
        x3_commandQueueAdvance(queue);
    }
    target->unit->targetingFlags |= BATTLE_UNIT_COMMAND_ACTIVE;
    x3_unitCommandQueuePush(target->unit, &reaction);
}

/* Applies the sef actor flags of the attacker's actor: plays the named sound (0x20), shows (0x80) or hides (0x100) it.
 */
void x3_actionApplyActorFlags(BattleCombatant *attacker) {
        struct BattleMapRecord **activeSlots;
    s32 actorFlags;

    x3_battleMapActiveGet(&activeSlots);
    actorFlags = x3_sefActorFlagsGet(attacker->unit->motionActor);
    if (actorFlags & 0x20) {
        x3_unitSoundPlayNamed(attacker->unit, attacker->command);
    }
    if (actorFlags & 0x80) {
        x3_battleMapShowActor(activeSlots[0]);
    }
    if (actorFlags & 0x100) {
        x3_battleMapHideActor(activeSlots[0]);
    }
}

/* Applies the sef actor flags of a target: an alternate sound slot start (0x20000000), a single reaction per target
 * (BATTLE_SLOT_SINGLE_REACTION) and the reset flags (0x10 sets, 0x08 clears). */
void x3_actionApplySefFlags(BattleCombatant *attacker, CombatTarget *target) {
        s32 actorFlags;

    actorFlags = x3_sefActorFlagsGet(target->unit->motionActor);
    if (actorFlags & 0x20000000) {
        x3_soundSlotAlternateStart();
    }
    if (attacker->command->flags & BATTLE_SLOT_SINGLE_REACTION) {
        if (!(target->unit->targetingFlags & 0x200)) {
            x3_actionQueueReaction(attacker, target);
            target->unit->targetingFlags |= 0x200;
        }
    }
    if (actorFlags & 0x10) {
        target->unit->motionActor->resetFlags |= 1;
    }
    if (actorFlags & 8) {
        target->unit->motionActor->resetFlags &= ~1;
    }
}

s32 x3_actionActorHasSefFlagOne(BattleCombatant *attacker, CombatTarget *target) {
    
    if ((x3_sefActorFlagsGet(target->unit->motionActor) & 1) != 0) {
        return 1;
    }
    return 0;
}

/* Returns 1 when the attacker's actor has sef flag 0x08000000, or when no sef group matches its session key. */
s32 x3_actionSefReady(BattleCombatant *attacker) {
        s32 sefFlagBits;
    CombatSession *session;

    sefFlagBits = x3_sefActorFlagsGet(attacker->unit->motionActor) & 0x08000000;
    if (sefFlagBits != 0) {
        return 1;
    }
    session = x3_battleRecordBlockGet();
    return x3_sefGroupHasMatch(attacker->unit->motionActor, session->unk_428) == 0;
}

s32 x3_actionActorSefFlagBit28(BattleCombatant *attacker, CombatTarget *target) {
    
    if ((x3_sefActorFlagsGet(target->unit->motionActor) & (1 << 28)) != 0) {
        return 1;
    }
    return 0;
}

XenoActor *x3_XenoActorAlloc(void);

/* Attaches the template actor of an action entry, when it has one, to child slot 3 and records its weapon and joint. */
void x3_actionAttachActor(BattleUnit *battleUnit, s32 spawnId) {
    s32 templateId;

    templateId = x3_battleSpecialEntryGet(spawnId)->templateId;
    if (templateId != 0) {
        battleUnit->children[3] = x3_XenoActorAlloc();
        battleUnit->stats->weapons[3] = templateId;
        battleUnit->stats->joints[3] = x3_battleWeaponEntryGet(templateId)->joint;
    }
}

void x3_XenoActorRelease(XenoActor *actor);

/* Releases the child actor in slot 3 and clears its weapon slot. */
void x3_actionDetachActor(BattleUnit *battleUnit) {
    XenoActor *actor;

    actor = battleUnit->children[3];
    if (actor != 0) {
        x3_XenoActorRelease(actor);
        battleUnit->children[3] = 0;
        battleUnit->stats->weapons[3] = 0;
    }
}

/* The unit command a think request becomes: the original queued the request words as they were, so the kind is the
 * dispatch index, the record and the argument ride in the words of the same place, and the target unit is the owner. */
static void actionRequestToUnitCommand(const BattleCommand *request, BattleUnitCommand *unitCommand) {
    memset(unitCommand, 0, sizeof(*unitCommand));
    unitCommand->command = request->kind;
    unitCommand->combatCommand = request->command;
    unitCommand->state = request->commandValue;
    unitCommand->code = request->argument;
    unitCommand->owner = request->target;
    unitCommand->wait = request->targetIndex;
    unitCommand->faceFlags = request->unk_10;
}

/* Queues a step 1 request (unit and command) on the secondary queue. */
void x3_actionStepAddRequest(BattleUnit *battleUnit, BattleCommand *command) {
    ActionStep secondaryStep;

    secondaryStep.step = 1;
    secondaryStep.queued.unit = battleUnit;
    actionRequestToUnitCommand(command, &secondaryStep.queued.command);
    x3_actionStepCommandPush(&actionStepCommandQueueCursor, &secondaryStep);
}

/* Queues a unit command as a step 1 request. */
void x3_actionStepAddUnitCommand(BattleUnit *battleUnit, const BattleUnitCommand *command) {
    ActionStep secondaryStep;

    secondaryStep.step = 1;
    secondaryStep.queued.unit = battleUnit;
    secondaryStep.queued.command = *command;
    x3_actionStepCommandPush(&actionStepCommandQueueCursor, &secondaryStep);
}

/* Queues a secondary step with the vector of args copied in, when args is not null. */
void x3_actionStepAddCommand(s32 stepNumber, const void *stepVector) {
    ActionStep secondaryStep;

    secondaryStep.step = stepNumber;
    if (stepVector != 0) {
        secondaryStep.args = *(const Vector4 *)stepVector;
    }
    x3_actionStepCommandPush(&actionStepCommandQueueCursor, &secondaryStep);
}

/* Queues a secondary step with a vector argument, copied the same way as actionStepAddCommand. */
void x3_actionStepAddVector(s32 stepNumber, const void *stepVector) {
    ActionStep secondaryStep;

    secondaryStep.step = stepNumber;
    if (stepVector != 0) {
        secondaryStep.args = *(const Vector4 *)stepVector;
    }
    x3_actionStepCommandPush(&actionStepCommandQueueCursor, &secondaryStep);
}

typedef s32 (*ActionStepHandler)(CommandQueue *, ActionStep *);

extern ActionStepHandler x3_gActionSecondarySteps[];

/* Runs the secondary queue: each step calls its gActionSecondarySteps function and the run waits when that function
 * is not done. A step kind of 0x10 or more ends the run. */
s32 x3_actionStepQueueRun(void) {
    CommandQueue *queue;
    ActionStep *queuedStep;
    s32 stepKind;

    queue = &actionStepCommandQueueCursor;
    while ((queuedStep = x3_actionStepEntryFor(queue)) != 0) {
        stepKind = queuedStep->step;
        if (stepKind >= 0x10) {
            return 0;
        }
        if (x3_gActionSecondarySteps[stepKind](queue, queuedStep) == 0) {
            queue->commandWaitFrames++;
            return 1;
        }
        queue->commandWaitFrames = 0;
        queue->commandSteps = 0;
        x3_actionStepCommandPop(queue);
    }
    return 0;
}

/* Step readiness callback that is always ready. */
s32 x3_actionStepAlwaysReady(CommandQueue *queue, ActionStep *step) {
    return 1;
}

/* Step 1 callback: pushes the queued unit command of the step to its unit. */
s32 x3_actionStepUnitCommand(CommandQueue *queue, ActionStep *step) {
    x3_unitCommandQueuePush(step->queued.unit, &step->queued.command);
    return 1;
}

s32 x3_battleTargetUnitStep(CommandQueue *queue, ActionStep *monsStep);
s32 x3_actionStateStep(CommandQueue *queue, ActionStep *step);
s32 x3_battleReviveQueueTryClose(CommandQueue *queue, ActionStep *step);
s32 x3_battleExecDead(CommandQueue *queue, ActionStep *step);
s32 x3_battleTurnEndUpdate(CommandQueue *queue, ActionStep *step);
s32 x3_battleReviveQueueWait(CommandQueue *queue, ActionStep *step);
s32 x3_unitStepModelLoad(CommandQueue *queue, ActionStep *monsStep);
s32 x3_unitPlaceAt(CommandQueue *queue, ActionStep *monsStep);
s32 x3_unitStepWaitDisc(CommandQueue *queue, ActionStep *step);
s32 x3_unitStepActionModelLoad(CommandQueue *queue, ActionStep *monsStep);
s32 x3_unitStepActionModelBind(CommandQueue *queue, ActionStep *monsStep);
s32 x3_unitStepWaitVoiceBanks(CommandQueue *queue, ActionStep *step);
s32 x3_unitActionInitFromTable(CommandQueue *queue, ActionStep *monsStep);
s32 x3_menuWepSpPanelSetUnits(CommandQueue *queue, ActionStep *step);

/* Step table of the secondary queue, indexed by ActionStep.step (0 to 0xF). */
ActionStepHandler x3_gActionSecondarySteps[0x10] = {
    x3_actionStepAlwaysReady,     x3_actionStepUnitCommand,
    x3_battleTargetUnitStep,      x3_actionStateStep,
    x3_battleReviveQueueTryClose, x3_battleExecDead,
    x3_battleTurnEndUpdate,       x3_battleReviveQueueWait,
    x3_unitStepModelLoad,         x3_unitPlaceAt,
    x3_unitStepWaitDisc,          x3_unitStepActionModelLoad,
    x3_unitStepActionModelBind,   x3_unitStepWaitVoiceBanks,
    x3_unitActionInitFromTable,   x3_menuWepSpPanelSetUnits,
};

/* .bss: the uninitialized data of this file, in address order. */
ActionQueuedCommand x3_actionCommandSlots[ACTION_COMMAND_SLOT_COUNT];
ActionStep x3_actionStepCommandPool[ACTION_STEP_SLOT_COUNT];
