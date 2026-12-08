#include "common.h"
#include "x3_battle_tools.h"
#include "ov02/robo.h"
#include "ov02/command_queue.h"
#include "shared.h"
#include "main/saveScreen.h"
#include "main/undulate.h"
#include "main/battle_shared.h"
#include "main/xenoActor.h"
#include "ov02/battle_advance.h"
#include "ov02/scene_load.h"
#include "ov02/battle_data_records.h"
#include "ov02/calc.h"
#include "ov02/battle_model_load.h"
#include "ov02/kaogura.h"
#include "ov02/unit_tbl.h"
#include "ov02/unit_cmd.h"
#include "ov02/unit_cmd_vanish.h"
#include "ov02/battle_sef.h"
#include "ov02/battle_stat_flags.h"
#include "ov02/boost_gauge.h"
#include "ov02/unit_motion.h"
#include "ov02/unit_side_table.h"
#include "ov02/battle_sound_slots.h"
#include "main/xeno_actor_motion.h"

struct XenoActor;
struct XenoActor *x3_XenoActorAlloc(void);
void x3_XenoActorRequestLocalBlendB(struct XenoActor *actor);
void x3_XenoActorSetFaceBlendFrames(struct XenoActor *actor, float value);
void x3_XenoActorSetFaceMode(struct XenoActor *actor, int selector);
struct BattleUnit;
struct FadeTask;
int unitCurrentPhase(BattleUnit *battleUnit);
void unitSetPhase(BattleUnit *battleUnit, int phase);
void unitSetSelector(BattleUnit *battleUnit, int selector);
struct XenoLight;
int partyUnitHpLow(struct BattleUnit *owner);
int x3_unitCmdFinish(BattleUnit *battleUnit, BattleUnitCommand *command);
BattleUnit *x3_unitCreate(int id, int side);

/* Creates a player unit and enters it in the player side of the unit table; returns the unit or 0. */
BattleUnit *x3_unitPlayerCreate(int id) {
    BattleUnit *playerUnit;

    playerUnit = x3_unitCreate(id, 0);
    if (playerUnit != 0) {
        playerUnit->stats->tblSlot = x3_unitTblSet(0, playerUnit);
        /* PORT: the battle report notes the unit. */
        x3_battle_tools_unit(playerUnit, 0);
    }
    return playerUnit;
}

/* Creates an enemy unit and sets the 0xC bits of its targetingFlags word (before it checks the creation, so a failed
 * creation would be dereferenced), then enters it in the enemy side of the unit table; returns the unit or 0. */
BattleUnit *x3_unitEnemyCreate(int id) {
    BattleUnit *enemyUnit;

    enemyUnit = x3_unitCreate(id, 1);
    enemyUnit->targetingFlags |= 0xC;
    if (enemyUnit != 0) {
        enemyUnit->stats->tblSlot = x3_unitTblSet(1, enemyUnit);
        /* PORT: the battle report notes the unit. */
        x3_battle_tools_unit(enemyUnit, 1);
    }
    return enemyUnit;
}

s32 x3_unitTickCommandQueues(BattleUnit *battleUnit);
void x3_unitActorSetKey(BattleUnit *battleUnit);
void x3_unitCreateActors(BattleUnit *battleUnit);

/* Claims a free battle unit and binds it to the stats entry of id, then creates its motion actors. Returns the unit, or
 * 0 when no unit or stats entry is free. */
BattleUnit *x3_unitCreate(int id, int side) {
    BattleUnit *battleUnit;
    BattleStats *existingEntry;

    battleUnit = x3_unitSideClaim();
    if (battleUnit == 0) {
        return 0;
    }
    battleUnit->update = x3_unitTickCommandQueues;
    battleUnit->draw = x3_unitActorSetKey;
    battleUnit->targetingFlags = 0;
    x3_commandQueueInit(&battleUnit->commandQueue, battleUnit->commandQueueStorage, BATTLE_UNIT_COMMAND_CAPACITY);
    existingEntry = x3_battleEntryFindByKey(id);
    battleUnit->stats = x3_battleEntryAcquire(battleUnit, id);
    if (battleUnit->stats == 0) {
        return 0;
    }
    if (existingEntry == 0) {
        x3_unitSideInitEntry(battleUnit, id);
    }
    battleUnit->stats->waitWeight = 1;
    battleUnit->stats->soundSlot = -1;
    x3_unitCreateActors(battleUnit);
    return battleUnit;
}

/* Allocates the unit's motion actor and an actor for each weapon whose alt texture base resolves; the
 * child slots are cleared first. */
void x3_unitCreateActors(BattleUnit *battleUnit) {
    XenoActor *actor;
    int childIndex;

    actor = battleUnit->motionActor = x3_XenoActorAlloc();
    actor->shadowKind = 2;
    actor->unmodeled_0a0 = 0.5f;
    actor->alpha = 0.0f;
    actor->drawFlags = 8;
    for (childIndex = 0; childIndex < UNIT_CHILD_ACTOR_COUNT; childIndex++) {
        battleUnit->children[childIndex] = 0;
        if (battleUnit->stats->weapons[childIndex] != 0 &&
            x3_weaponModelFileKeyGet(battleUnit->stats->weapons[childIndex]) != 0) {
            actor = battleUnit->children[childIndex] = x3_XenoActorAlloc();
            actor->alpha = 0.0f;
        }
    }
}

/* Callees of this file, declared where the file needs them. */
void x3_XenoActorRelease(XenoActor *actor);
s32 x3_srsReleaseEffectRecordsByKey(s32 effectKey, s32 shouldRelease);
void x3_scWaterCrossingSample(XenoActor *actor);
void x3_XenoActorWrapRotation(XenoActor *actor);
s32 x3_unitCommandQueueRun(BattleUnit *battleUnit);

void x3_unitReleaseSoundAndResources(BattleUnit *battleUnit) {
    BattleStats *poolRow;

    poolRow = battleUnit->stats;
    if (poolRow->lookupKey < BATTLE_UNIT_COUNT) {
        x3_unitSoundSlotRelease(battleUnit);
    }
    x3_unitReleaseResources(battleUnit);
}

void x3_unitReleaseResources(BattleUnit *battleUnit) {
    int childIndex;
    BattleStats *poolRow;

    x3_unitSendAttackSefs(battleUnit);
    for (childIndex = 0; childIndex < UNIT_CHILD_ACTOR_COUNT; childIndex++) {
        if (battleUnit->children[childIndex] != 0) {
            x3_XenoActorRelease(battleUnit->children[childIndex]);
        }
    }
    x3_XenoActorRelease(battleUnit->motionActor);
    poolRow = battleUnit->stats;
    if (poolRow->lookupKey < BATTLE_UNIT_COUNT) {
        x3_srsReleaseEffectRecordsByKey(poolRow->sequenceIndex << 0xC, 1);
    }
    x3_unitSideRelease(battleUnit);
    x3_unitTblRemove(battleUnit);
}

/* Tail-calls unitCommandQueueRun with the unit it is given. */
s32 x3_unitTickCommandQueues(BattleUnit *battleUnit) {
    return x3_unitCommandQueueRun(battleUnit);
}

void x3_unitActorSetKey(BattleUnit *battleUnit) {
    x3_scWaterCrossingSample(battleUnit->motionActor);
}

void x3_unitSetPositionPercent(BattleUnit *battleUnit, s32 xPercent, s32 zPercent) {
    XenoActor *actor;

    actor = battleUnit->motionActor;
    actor->position.y = 0;
    actor->position.w = 1.0f;
    actor->position.x = xPercent / 100.0f;
    actor->position.z = zPercent / 100.0f;
    x3_XenoActorWrapRotation(actor);
}

void x3_unitSetTargetPercent(BattleUnit *battleUnit, s32 targetXPercent, s32 targetZPercent) {
    BattleStats *poolRow;

    poolRow = battleUnit->stats;
    poolRow->targetX = targetXPercent / 100.0f;
    poolRow->targetZ = targetZPercent / 100.0f;
}

void x3_unitSetFacing(BattleUnit *battleUnit, f32 rotationY) {
    XenoActor *actor;

    actor = battleUnit->motionActor;
    actor->rotation.y = rotationY;
    actor->rotation.x = 0;
    actor->rotation.z = 0;
    actor->rotation.w = 1.0f;
}

void x3_unitClearChildFlags(BattleUnit *battleUnit);

/* Clears the draw-hold bits of the actor and the targeting bit of the unit, then the child actors' bit. */
void x3_unitClearDrawFlagTree(BattleUnit *battleUnit) {
    battleUnit->motionActor->drawFlags &= ~(ACTOR_STATE_FADING | ACTOR_STATE_HIDDEN);
    battleUnit->targetingFlags &= ~BATTLE_UNIT_HIDDEN;
    x3_unitClearChildFlags(battleUnit);
}

void x3_unitClearChildFlags(BattleUnit *battleUnit) {
    s32 childIndex;
    XenoActor *child;

    for (childIndex = 0; childIndex < UNIT_CHILD_ACTOR_COUNT; childIndex++) {
        child = battleUnit->children[childIndex];
        if (child != 0) {
            child->drawFlags &= ~ACTOR_STATE_HIDDEN;
        }
    }
}

void x3_unitSetDrawFlagTree(BattleUnit *battleUnit) {
    XenoActor *actor;

    actor = battleUnit->motionActor;
    actor->drawFlags |= ACTOR_STATE_HIDDEN;
    battleUnit->targetingFlags |= BATTLE_UNIT_HIDDEN;
    x3_unitSetChildFlags(battleUnit);
}

void x3_unitSetChildFlags(BattleUnit *battleUnit) {
    s32 childIndex;
    XenoActor *child;

    for (childIndex = 0; childIndex < UNIT_CHILD_ACTOR_COUNT; childIndex++) {
        child = battleUnit->children[childIndex];
        if (child != 0) {
            child->drawFlags |= ACTOR_STATE_HIDDEN;
        }
    }
}

/* Nudges the actor's z by 2.0 while the pool row key is below 0x12, otherwise by -2 * scale.z. delta is negated in a
 * second statement: `delta = -(scale.z + scale.z)` differs by 2 words. */
void x3_unitActorNudgeZ(BattleUnit *battleUnit) {
    BattleStats *poolRow;
    XenoActor *actor;
    float delta;

    if (x3_unitActorKeyNext(battleUnit) == 0x13) {
        return;
    }
    poolRow = battleUnit->stats;
    actor = battleUnit->motionActor;
    if (poolRow->lookupKey < BATTLE_UNIT_COUNT) {
        delta = 2.0f;
    } else {
        delta = actor->scale.z + actor->scale.z;
        delta = -delta;
    }
    actor->position.z += delta;
}

void x3_unitSnapActorToTarget(BattleUnit *battleUnit) {
    if (x3_unitActorKeyNext(battleUnit) - 0xF < 2U) {
        x3_unitSetMotionPhase(battleUnit, 0x13);
    }
    battleUnit->motionActor->position.z = battleUnit->stats->targetZ;
}

/* Sets up a half-unit z move of the actor (mirrored for pool row keys from 0x12 up, and when reverse). The vectors are
 * reached through one local pointer: direct member access on battleUnit gives 28 words instead of 30. */
void x3_unitSetupShortStep(BattleUnit *battleUnit, s32 reverse) {
    Vector4 *stepVectors;
    XenoActor *actor;
    float zMoveDelta;
    BattleStats *poolRow;

    stepVectors = battleUnit->stepVectors;
    poolRow = battleUnit->stats;
    actor = battleUnit->motionActor;
    zMoveDelta = 0.5f;
    if (poolRow->lookupKey >= BATTLE_UNIT_COUNT) {
        zMoveDelta = -0.5f;
    }
    if (reverse) {
        zMoveDelta = -zMoveDelta;
    }
    stepVectors[BATTLE_UNIT_STEP_TARGET].x = actor->position.x;
    stepVectors[BATTLE_UNIT_STEP_TARGET].y = actor->position.y;
    stepVectors[BATTLE_UNIT_STEP_TARGET].z = actor->position.z + zMoveDelta;
    stepVectors[BATTLE_UNIT_STEP_VELOCITY].x = 0;
    stepVectors[BATTLE_UNIT_STEP_VELOCITY].y = 0;
    stepVectors[BATTLE_UNIT_STEP_VELOCITY].z = zMoveDelta * 0.25f;
    stepVectors[BATTLE_UNIT_STEP_ACCELERATION].x = 0;
    stepVectors[BATTLE_UNIT_STEP_ACCELERATION].y = 0;
    stepVectors[BATTLE_UNIT_STEP_ACCELERATION].z = 0;
}

/* Distance below which the z move of a unit counts as arrived. */
#define UNIT_STEP_Z_EPSILON 0.000001f

/* One frame of the unit's z move: velocity += acceleration, position.z += velocity. Returns 1 once the move has arrived
 * (on the target, past it in the direction of travel, or within the epsilon), snapping position.z to the target.
 * Codegen: `return arrived > 0;` differs by 7 words and `if (arrived != 0)` by 3; a plain `if (distance < 0)
 * distance = -distance;` before the comparison differs by 42 words, so each sign arm compares on its own. */
s32 x3_unitUpdateShortStep(BattleUnit *battleUnit) {
    Vector4 *stepVectors;
    XenoActor *actor;
    s32 arrived;
    float distance;

    stepVectors = battleUnit->stepVectors;
    actor = battleUnit->motionActor;
    stepVectors[BATTLE_UNIT_STEP_VELOCITY].z += stepVectors[BATTLE_UNIT_STEP_ACCELERATION].z;
    actor->position.z += stepVectors[BATTLE_UNIT_STEP_VELOCITY].z;
    arrived = 0;
    if (actor->position.z == stepVectors[BATTLE_UNIT_STEP_TARGET].z) {
        arrived = 1;
    } else if ((stepVectors[BATTLE_UNIT_STEP_VELOCITY].z > 0.0f &&
                actor->position.z > stepVectors[BATTLE_UNIT_STEP_TARGET].z) ||
               (stepVectors[BATTLE_UNIT_STEP_VELOCITY].z < 0.0f &&
                actor->position.z < stepVectors[BATTLE_UNIT_STEP_TARGET].z) ||
               ((distance = stepVectors[BATTLE_UNIT_STEP_TARGET].z - actor->position.z) < 0.0f
                    ? (distance = -distance) <= UNIT_STEP_Z_EPSILON
                    : distance <= UNIT_STEP_Z_EPSILON)) {
        actor->position.z = stepVectors[BATTLE_UNIT_STEP_TARGET].z;
        arrived = 1;
    }
    if (arrived > 0) {
        return 1;
    }
    return 0;
}

void x3_unitCommandQueuePush(BattleUnit *battleUnit, BattleUnitCommand *command) {
    x3_commandQueuePush(&battleUnit->commandQueue, command);
}

void x3_unitCommandQueueReset(BattleUnit *battleUnit) {
    x3_commandQueueReset(&battleUnit->commandQueue);
}

int x3_unitCommandQueueDone(BattleUnit *battleUnit) {
    return x3_commandQueueDone(&battleUnit->commandQueue);
}

/* Handlers of the unit commands, indexed by BattleUnitCommand.command (the table is still in the data asm). */
#define UNIT_COMMAND_COUNT 0x1D

extern s32 (*x3_gUnitCommandHandlers[])(BattleUnit *battleUnit, BattleUnitCommand *command);

/* Runs the command queue of the unit. An unfinished handler counts the frame and returns 1; a finished one
 * advances the queue. A command number past the table also advances it and returns 0, as does an empty queue. The
 * number is held in a local: indexing with command->command directly differs by 22 words. */
s32 x3_unitCommandQueueRun(BattleUnit *battleUnit) {
    CommandQueue *queue;
    BattleUnitCommand *command;
    s32 number;

    queue = &battleUnit->commandQueue;
    while ((command = x3_commandQueueNext(queue)) != 0) {
        number = command->command;
        if (number >= UNIT_COMMAND_COUNT) {
            queue->commandWaitFrames = 0;
            queue->commandSteps = 0;
            x3_commandQueueAdvance(queue);
            return 0;
        }
        if (number != 0 && queue->commandWaitFrames == 0) {
            battleUnit->targetingFlags |= BATTLE_UNIT_COMMAND_ACTIVE;
        }
        if (x3_gUnitCommandHandlers[number](battleUnit, command) == 0) {
            queue->commandWaitFrames += 1;
            return 1;
        }
        queue->commandWaitFrames = 0;
        queue->commandSteps = 0;
        x3_commandQueueAdvance(queue);
    }
    return 0;
}

s32 x3_unitCmdNoop(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand) {
    return 1;
}

/* unitCmdStartSlotCode and unitCmdStartSlotCodeRefresh read BattleUnitCommand.combatCommand, the battle slot record. */
s32 x3_unitCmdStartSlotCode(BattleUnit *battleUnit, BattleUnitCommand *command) {
    CombatCommand *combatCommand;

    combatCommand = command->combatCommand;
    if (battleUnit->commandQueue.commandSteps == 0) {
        x3_unitSetMotionPhase(battleUnit, combatCommand->code);
        battleUnit->commandQueue.commandSteps += 1;
    } else if (x3_unitIsActorDone(battleUnit) != 0) {
        if ((combatCommand->flags & BATTLE_SLOT_SHOT) != 0) {
            x3_unitSetMotionPhase(battleUnit, 1);
        }
        return 1;
    }
    return 0;
}

s32 x3_unitCmdStartSlotCodeRefresh(BattleUnit *battleUnit, BattleUnitCommand *command) {
    CombatCommand *combatCommand;

    combatCommand = command->combatCommand;
    if (battleUnit->commandQueue.commandSteps == 0) {
        x3_unitSetMotionPhase(battleUnit, combatCommand->code);
        battleUnit->commandQueue.commandSteps += 1;
    } else if (x3_unitIsActorDone(battleUnit) != 0) {
        if ((combatCommand->flags & BATTLE_SLOT_SHOT) != 0) {
            x3_unitRefreshPhase(battleUnit);
        }
        return 1;
    }
    return 0;
}

/* Frames the two refresh-phase commands wait before they report done. */
#define UNIT_CMD_REFRESH_WAIT_FRAMES 0x1F

/* Starts the unit once (refresh phase, steps 0 -> 1, returns 0), then reports whether UNIT_CMD_REFRESH_WAIT_FRAMES
 * frames have passed. A return 0 inside the start block differs by 15 words (20 words instead of 22). */
s32 x3_unitCmdRefreshPhaseWait(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand) {
    if (battleUnit->commandQueue.commandSteps == 0) {
        x3_unitRefreshPhase(battleUnit);
        battleUnit->commandQueue.commandSteps += 1;
    } else if (battleUnit->commandQueue.commandWaitFrames >= UNIT_CMD_REFRESH_WAIT_FRAMES) {
        return 1;
    }
    return 0;
}

/* Same shape as unitCmdRefreshPhaseWait. */
s32 x3_unitCmdRefreshPhaseWait2(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand) {
    if (battleUnit->commandQueue.commandSteps == 0) {
        x3_unitRefreshPhase(battleUnit);
        battleUnit->commandQueue.commandSteps += 1;
    } else if (battleUnit->commandQueue.commandWaitFrames >= UNIT_CMD_REFRESH_WAIT_FRAMES) {
        return 1;
    }
    return 0;
}

/* Starts the command once, then reports whether the unit actor is done. A return 0 inside the start block differs by
 * 8 words (21 words instead of 23). */
s32 x3_unitCmdDeadMotionWait(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand) {
    if (battleUnit->commandQueue.commandSteps == 0) {
        x3_unitStartDeadMotion(battleUnit);
        battleUnit->commandQueue.commandSteps += 1;
    } else if (x3_unitIsActorDone(battleUnit) != 0) {
        return 1;
    }
    return 0;
}

s32 x3_unitCmdRelease(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand) {
    if (battleUnit->commandQueue.commandSteps == 0) {
        x3_unitSetMotionPhase(battleUnit, 0xB);
        x3_unitFadeOutStart(battleUnit);
        battleUnit->commandQueue.commandSteps += 1;
    } else if (x3_unitIsActorDone(battleUnit) != 0) {
        x3_unitReleaseSoundAndResources(battleUnit);
        return 1;
    }
    return 0;
}

/* First frame: releases the command (unitSetMotionPhase with 0xB for pool keys below BATTLE_UNIT_COUNT), runs the unit
 * set-up calls and counts the step. Later frames wait until the fade task is gone, then set the draw flags of a pool
 * key below BATTLE_UNIT_COUNT, clear the active flag and record the side in the advance block. */
s32 x3_unitCmdFadeOut(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand) {
    if (battleUnit->commandQueue.commandSteps == 0) {
        if (battleUnit->stats->lookupKey < BATTLE_UNIT_COUNT) {
            x3_unitSetMotionPhase(battleUnit, 0xB);
        }
        x3_unitFadeOutStart(battleUnit);
        x3_calcStatReset(battleUnit, 0, -1);
        x3_calcStatReset(battleUnit, 1, -1);
        x3_unitSendAttackSefs(battleUnit);
        battleUnit->commandQueue.commandSteps += 1;
    } else if (battleUnit->fade == 0) {
        if (battleUnit->stats->lookupKey < BATTLE_UNIT_COUNT) {
            x3_unitSetDrawFlagTree(battleUnit);
        }
        battleUnit->targetingFlags &= ~BATTLE_UNIT_COMMAND_ACTIVE;
        if (battleUnit->stats->lookupKey < BATTLE_UNIT_COUNT) {
            x3_advanceBlockGet()->releaseSide = 1;
        } else {
            x3_advanceBlockGet()->releaseSide = 2;
        }
        return 1;
    }
    return 0;
}

/* Finishes at once: unitRefreshPhase, clears the active flag, reports done. */
int x3_unitCmdFinish(BattleUnit *battleUnit, BattleUnitCommand *unusedStep) {
    x3_unitRefreshPhase(battleUnit);
    battleUnit->targetingFlags &= ~BATTLE_UNIT_COMMAND_ACTIVE;
    return 1;
}

s32 x3_unitCmdFinishFlagged(BattleUnit *battleUnit, BattleUnitCommand *command) {
    battleUnit->targetingFlags |= 0x10;
    return x3_unitCmdFinish(battleUnit, command);
}

/* Frames the pose-arrive command waits before it finishes; 100 when the unit is at the quarter. */
#define UNIT_CMD_ARRIVE_FRAMES 0x46
#define UNIT_CMD_ARRIVE_FRAMES_AT_QUARTER 0x64

/* Starts the command once (unitSetMotionPhase with 0xA), then reports whether the unit actor is done. Same layout as
 * unitCmdDeadMotionWait. */
s32 x3_unitCmdStartCodeA(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand) {
    if (battleUnit->commandQueue.commandSteps == 0) {
        x3_unitSetMotionPhase(battleUnit, 0xA);
        battleUnit->commandQueue.commandSteps += 1;
    } else if (x3_unitIsActorDone(battleUnit) != 0) {
        return 1;
    }
    return 0;
}

/* Runs one frame of a unit command that calls the slot record and the short z step. Each step returns from its own
 * case in the switch, with a shared return 0 after it: an if-chain with a single exit differs by 55 words. The
 * packed faceTarget word is read before the record: loading the record first differs by 2 words. The zero arm of the
 * reverse flag is a ternary: an if that sets reverse = 0 first differs by 3 words. */
/* The producer (actionSessionQueueReaction) stores the packed kind and flag word in faceFlags and the record's unit in
 * codeUnit. The original kept them in the words of faceTarget and code. */
s32 x3_unitCmdSlotMotionStep(BattleUnit *battleUnit, BattleUnitCommand *command) {
    CombatCommand *combatCommand;
    s32 packedFaceTarget;
    s32 faceKind;
    s32 faceFlag;
    s32 reverse;

    packedFaceTarget = command->faceFlags;
    faceKind = packedFaceTarget & 0xFF;
    faceFlag = (packedFaceTarget >> 8) & 0xFF;
    combatCommand = command->combatCommand;
    switch (battleUnit->commandQueue.commandSteps) {
    case 0:
        x3_unitSetModeMotion(battleUnit, combatCommand, faceKind, faceFlag);
        reverse = command->codeUnit != 0 ? command->codeUnit->targetingFlags & 0x80 : 0;
        if (combatCommand != 0 && (combatCommand->moveFlags & BATTLE_SLOT_NO_SHORT_STEP) == 0) {
            x3_unitSetupShortStep(battleUnit, reverse);
        }
        battleUnit->commandQueue.commandSteps += 1;
        break;
    case 1:
        if (faceKind != 2 && combatCommand != 0 &&
            (combatCommand->flags & (BATTLE_SLOT_SHOT | BATTLE_SLOT_SINGLE_REACTION)) == 0 &&
            (combatCommand->moveFlags & BATTLE_SLOT_NO_SHORT_STEP) == 0) {
            if (x3_unitUpdateShortStep(battleUnit) != 0) {
                battleUnit->commandQueue.commandSteps += 1;
            }
        }
        /* fall through */
    case 2:
        if (x3_unitIsActorDone(battleUnit) != 0) {
            battleUnit->targetingFlags &= ~BATTLE_UNIT_COMMAND_ACTIVE;
            if (battleUnit->stats->hp == 0) {
                return 1;
            }
            if (faceKind == 2) {
                x3_unitActorNudgeZ(battleUnit);
                x3_unitSetMotionPhase(battleUnit, 0x12);
                battleUnit->commandQueue.commandSteps = 3;
                break;
            }
            x3_unitRefreshPhase(battleUnit);
            return 1;
        }
        break;
    default:
        if (x3_unitIsActorDone(battleUnit) != 0) {
            x3_unitRefreshPhase(battleUnit);
            return 1;
        }
        break;
    }
    return 0;
}

s32 x3_unitCmdWaitClearActive(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand) {
    if (battleUnit->commandQueue.commandSteps == 0) {
        x3_unitSetMotionPhase(battleUnit, 6);
        x3_unitSoundSlotStart(battleUnit, 1);
        battleUnit->commandQueue.commandSteps += 1;
    } else if (x3_unitIsActorDone(battleUnit) != 0) {
        battleUnit->targetingFlags &= ~BATTLE_UNIT_COMMAND_ACTIVE;
        return 1;
    }
    return 0;
}

/* Step 0 starts the command (unitSetMotionPhase with 7, sound slot 2) and sets up the short z step; step 1 runs the
 * step until it arrives. The record can suppress either. Then, once the actor is done, the phase is refreshed and the
 * active flag cleared. */
s32 x3_unitCmdShortStep(BattleUnit *battleUnit, BattleUnitCommand *command) {
    CombatCommand *combatCommand;

    combatCommand = command->combatCommand;
    switch (battleUnit->commandQueue.commandSteps) {
    case 0:
        x3_unitSetMotionPhase(battleUnit, 7);
        x3_unitSoundSlotStart(battleUnit, 2);
        if (combatCommand != 0 && (combatCommand->moveFlags & BATTLE_SLOT_NO_SHORT_STEP) == 0) {
            x3_unitSetupShortStep(battleUnit, 0);
        }
        battleUnit->commandQueue.commandSteps += 1;
        break;
    case 1:
        if (combatCommand != 0 && (combatCommand->flags & (BATTLE_SLOT_SHOT | BATTLE_SLOT_SINGLE_REACTION)) == 0 &&
            (combatCommand->moveFlags & BATTLE_SLOT_NO_SHORT_STEP) == 0) {
            if (x3_unitUpdateShortStep(battleUnit) != 0) {
                battleUnit->commandQueue.commandSteps += 1;
            }
        }
        /* fall through */
    default:
        if (x3_unitIsActorDone(battleUnit) != 0) {
            x3_unitRefreshPhase(battleUnit);
            battleUnit->targetingFlags &= ~BATTLE_UNIT_COMMAND_ACTIVE;
            return 1;
        }
        break;
    }
    return 0;
}

int x3_calcStatGet(BattleUnit *battleUnit, int row, int statMask);
void x3_calcStatSet(BattleUnit *unit, s32 row, s32 statMask);
s32 x3_sefGroupHasMatch(struct XenoActor *actor, s32 flags);

/* Runs the command state machine of the unit: a sound and setup step, the stat set-up, then the wait for the motion. */
s32 x3_unitCmdStartMotionSef(BattleUnit *battleUnit, BattleUnitCommand *command) {
    BattleStats *finishStats;
    BattleStats *poolRow;
    int motionSelector;
    int defaultVoiceNumber;
    int motionPhase;
    int pendingStatGet;
    int pendingStatReset;
    int done;
    int motionMode;

    motionMode = battleUnit->stats->motionFlags & 3;
    if (motionMode == 0) {
        motionSelector = 15;
        defaultVoiceNumber = 40;
    } else if (motionMode == 1) {
        motionSelector = 14;
        defaultVoiceNumber = 42;
    } else {
        motionSelector = 13;
        defaultVoiceNumber = 41;
    }

    switch (battleUnit->commandQueue.commandSteps) {
    case 0:
        if (battleUnit->stats->motionFlags & 0x80) {
            motionPhase = 17;
            x3_unitSoundSlotStart(battleUnit, 8);
        } else {
            motionPhase = 19;
            x3_unitSetupPhaseActor(battleUnit, 10);
        }
        x3_unitSetMotionPhase(battleUnit, motionPhase);
        x3_unitSendAttackSefs(battleUnit);
        pendingStatGet = x3_calcStatGet(battleUnit, 1, 1);
        pendingStatReset = x3_calcStatGet(battleUnit, 1, 2);
        x3_calcStatReset(battleUnit, 0, -1);
        x3_calcStatReset(battleUnit, 1, -1);
        poolRow = battleUnit->stats;
        poolRow->breakAmount = 0;
        if (poolRow->lookupKey >= 18) {
            if (poolRow->motionFlags & 0x80) {
                if (poolRow->lookupKey == 179) {
                    x3_unitSpawnSef(battleUnit, 728, 10);
                }
            } else {
                x3_unitSpawnSef(battleUnit, 310, motionSelector);
                x3_seVoiceStartDefaultCall(defaultVoiceNumber);
                x3_unitSetDrawFlagTree(battleUnit);
            }
        } else {
            if (pendingStatGet != 0) {
                x3_calcStatSet(battleUnit, 1, 1);
            }
            if (pendingStatReset != 0) {
                x3_calcStatSet(battleUnit, 1, 2);
            }
        }
        x3_unitSoundPlay(battleUnit, 10);
        battleUnit->commandQueue.commandSteps++;
        break;
    case 1:
        if (battleUnit->stats->lookupKey >= 18) {
            if (battleUnit->stats->motionFlags & 0x80) {
                if (x3_unitIsActorDone(battleUnit) != 0 || battleUnit->commandQueue.commandWaitFrames >= 321) {
                    x3_unitSetMotionPhase(battleUnit, 37);
                    done = 1;
                } else {
                    done = 0;
                }
            } else {
                done = x3_sefGroupHasMatch(battleUnit->motionActor, motionSelector | 0x136000) == 0;
            }
        } else {
            done = 1;
        }
        if (done) {
            battleUnit->targetingFlags &= ~BATTLE_UNIT_COMMAND_ACTIVE;
            finishStats = battleUnit->stats;
            if (finishStats->lookupKey >= 18 && !(finishStats->motionFlags & 0x80)) {
                x3_unitReleaseSoundAndResources(battleUnit);
            }
            return 1;
        }
        break;
    default: break;
    }
    return 0;
}

/* Starts the code held in command->state. With command->code 0 it is done on the next frame, else when the actor is. */
s32 x3_unitCmdStartCode(BattleUnit *battleUnit, BattleUnitCommand *command) {
    if (battleUnit->commandQueue.commandSteps == 0) {
        x3_unitSetMotionPhase(battleUnit, command->state);
        battleUnit->commandQueue.commandSteps += 1;
    } else if (command->code == 0) {
        return 1;
    } else if (x3_unitIsActorDone(battleUnit) != 0) {
        return 1;
    }
    return 0;
}

s32 x3_unitCmdPoseArrive(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand) {
    BattleStats *poolRow;
    s32 arriveFrameLimit;

    poolRow = battleUnit->stats;
    if (battleUnit->commandQueue.commandSteps == 0) {
        if (poolRow->lookupKey < BATTLE_UNIT_COUNT) {
            if (x3_unitIsAtQuarter(battleUnit) == 0) {
                x3_unitSoundSlotStart(battleUnit, 9);
                x3_unitSetMotionPhase(battleUnit, 0x14);
            }
        } else {
            x3_unitSetMotionPhase(battleUnit, 1);
        }
        x3_unitSendAttackSefs(battleUnit);
        x3_calcStatReset(battleUnit, 0, -1);
        x3_calcStatReset(battleUnit, 1, -1);
        battleUnit->stats->breakAmount = 0;
        battleUnit->commandQueue.commandSteps += 1;
    } else {
        arriveFrameLimit = UNIT_CMD_ARRIVE_FRAMES;
        if (poolRow->lookupKey < BATTLE_UNIT_COUNT) {
            if (x3_unitIsAtQuarter(battleUnit) != 0) {
                arriveFrameLimit = UNIT_CMD_ARRIVE_FRAMES_AT_QUARTER;
            }
        }
        if (arriveFrameLimit < battleUnit->commandQueue.commandWaitFrames) {
            battleUnit->targetingFlags &= ~BATTLE_UNIT_COMMAND_ACTIVE;
            return 1;
        }
    }
    return 0;
}

s32 x3_unitCmdClearActive(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand) {
    battleUnit->targetingFlags &= ~BATTLE_UNIT_COMMAND_ACTIVE;
    return 1;
}

s32 x3_unitCmdSoundWaitRefresh(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand) {
    if (battleUnit->commandQueue.commandSteps == 0) {
        x3_unitSetMotionPhase(battleUnit, 0x12);
        x3_unitSoundPlay(battleUnit, 0xB);
        battleUnit->commandQueue.commandSteps += 1;
    } else if (x3_unitIsActorDone(battleUnit) != 0) {
        battleUnit->targetingFlags &= ~BATTLE_UNIT_UNTARGETABLE;
        battleUnit->targetingFlags &= ~BATTLE_UNIT_COMMAND_ACTIVE;
        x3_battleUnitRefreshActionCode(battleUnit);
        x3_unitRefreshPhase(battleUnit);
        return 1;
    }
    return 0;
}

s32 x3_unitCmdSetupPhaseActor(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand) {
    if (battleUnit->commandQueue.commandSteps == 0) {
        x3_unitSetMotionPhase(battleUnit, 9);
        x3_unitSetupPhaseActor(battleUnit, 4);
        x3_unitSpawnSef(battleUnit, ROBO_EFFECT_CATEGORY, 0x11);
        x3_unitSoundSlotStart(battleUnit, 3);
        battleUnit->commandQueue.commandSteps += 1;
    } else if (x3_unitIsActorDone(battleUnit) != 0) {
        x3_unitSetupPhaseActor(battleUnit, 0);
        return 1;
    }
    return 0;
}

/* Start step of command codes 0x41..0x44: each code has its own sound, any other code plays sound 3. */
s32 x3_unitCmdPlayCodeSound(BattleUnit *battleUnit, BattleUnitCommand *command) {
    s32 soundKind;

    if (battleUnit->commandQueue.commandSteps == 0) {
        x3_unitSetMotionPhase(battleUnit, 8);
        x3_unitSetupPhaseActor(battleUnit, 0xD);
        switch (command->code) {
        case 0x41: soundKind = 4; break;
        case 0x42: soundKind = 5; break;
        case 0x43: soundKind = 6; break;
        case 0x44: soundKind = 7; break;
        default: soundKind = 3; break;
        }
        x3_unitSoundPlay(battleUnit, soundKind);
        battleUnit->commandQueue.commandSteps += 1;
    } else if (x3_unitIsActorDone(battleUnit) != 0) {
        return 1;
    }
    return 0;
}

/* Start step: if bit 0 of the slot entry's flags is set, plays sound 8 for the command's own unit, 9 otherwise. */
s32 x3_unitCmdPlayOwnerSound(BattleUnit *battleUnit, BattleUnitCommand *command) {
    BattleUnit *owner;

    if (battleUnit->commandQueue.commandSteps == 0) {
        x3_unitSetMotionPhase(battleUnit, 5);
        /* Held in a local: the original reads it before the call; command->arg.owner in the ternary differs (21 words).
         */
        owner = command->owner;
        if ((x3_battleItemRecordGet(command->code)->flags & BATTLE_SLOT_OWNER_VOICE) != 0) {
            x3_unitSoundPlay(battleUnit, owner == battleUnit ? 8 : 9);
        }
        battleUnit->commandQueue.commandSteps += 1;
    } else if (x3_unitIsActorDone(battleUnit) != 0) {
        return 1;
    }
    return 0;
}

s32 x3_unitCmdPlayMotionAndWait(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand) {
    if (battleUnit->commandQueue.commandSteps == 0) {
        x3_unitSetMotionPhase(battleUnit, 4);
        x3_unitSoundSlotStart(battleUnit, 0x11);
        battleUnit->commandQueue.commandSteps += 1;
    } else if (x3_unitIsActorDone(battleUnit) != 0) {
        return 1;
    }
    return 0;
}

s32 x3_unitCmdResetPlacement(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand) {
    XenoActor *actor;

    actor = battleUnit->motionActor;
    actor->position.z = -2.0f;
    actor->rotation.y = 0;
    x3_unitSetMotionPhase(battleUnit, 1);
    battleUnit->targetingFlags |= 0x80;
    return 1;
}

/* Runs the command state machine of the unit: a sound and setup step, the stat set-up, then the wait for the motion. */
s32 x3_unitCmdStartMotionSef(BattleUnit *battleUnit, BattleUnitCommand *command);
s32 x3_unitCmdPlayMotionAndWait(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand);
s32 x3_unitCmdVanish(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand);
s32 x3_counterReachesLimit(BattleUnit *battleUnit, BattleUnitCommand *command);
s32 x3_unitCmdSessionTryEnd(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand);
s32 x3_unitCmdStartCode7(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand);
s32 x3_unitCmdFaceCutInsFree(BattleUnit *battleUnit, BattleUnitCommand *unusedCommand);

s32 (*x3_gUnitCommandHandlers[UNIT_COMMAND_COUNT + 3])(BattleUnit *battleUnit, BattleUnitCommand *command) = {
    x3_unitCmdNoop,
    x3_unitCmdStartSlotCode,
    x3_unitCmdStartSlotCodeRefresh,
    x3_unitCmdRefreshPhaseWait,
    x3_unitCmdRefreshPhaseWait2,
    x3_unitCmdDeadMotionWait,
    x3_unitCmdRelease,
    x3_unitCmdFadeOut,
    x3_unitCmdFinish,
    x3_unitCmdFinishFlagged,
    x3_unitCmdStartCodeA,
    x3_unitCmdSlotMotionStep,
    x3_unitCmdWaitClearActive,
    x3_unitCmdShortStep,
    x3_unitCmdStartMotionSef,
    x3_unitCmdStartCode,
    x3_unitCmdPoseArrive,
    x3_unitCmdClearActive,
    x3_unitCmdSoundWaitRefresh,
    x3_unitCmdSetupPhaseActor,
    x3_unitCmdPlayCodeSound,
    x3_unitCmdPlayOwnerSound,
    x3_unitCmdPlayMotionAndWait,
    x3_unitCmdResetPlacement,
    x3_unitCmdVanish,
    x3_counterReachesLimit,
    x3_unitCmdSessionTryEnd,
    x3_unitCmdStartCode7,
    x3_unitCmdFaceCutInsFree,
    0,
    0,
    0,
};
