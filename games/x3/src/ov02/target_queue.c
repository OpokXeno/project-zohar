/*
 * The target cursor of the player: one queue of up to nine target units per side, the cursor over it and the two
 * remembered cursor positions.
 */
#include "common.h"
#include "main/battle_shared.h"
#include "shared.h"
#include "main/xgl_pad.h"
#include "ov02/battle_target.h"
#include "ov02/battle_turn_order.h"
#include "ov02/battle_unit_panel.h"
#include "ov02/target_queue.h"
#include "ov02/calc_hit.h"
#include "ov02/battle_data_records.h"
#include "ov02/robo.h"
#include "ov02/battle_sound_slots.h"

/* One queue of targets per side. Flag 0x02 of the command selects the last target chosen through lastTargetA
 * instead of lastTargetB. */
typedef struct TargetQueue {
    BattleUnit *queuedTargets[9];
    s32 queuedCount;
    s32 targetCursor;
    s32 flags;               /* +0x2C: the command flags of the queued command */
    BattleUnit *lastTargetA; /* +0x30 */
    BattleUnit *lastTargetB; /* +0x34 */
} TargetQueue;

static TargetQueue gRecordQueueTable[2];


/* Clears the queues. Queue 0 is cleared twice and queue 1 never (a defect of the game, kept as written). */
void x3_targetQueueClear(void) {
    memset(&gRecordQueueTable[0], 0, sizeof(TargetQueue));
    memset(&gRecordQueueTable[0], 0, sizeof(TargetQueue));
}

/* The queue of the side the unit belongs to: side 0 for units below BATTLE_UNIT_COUNT. */
TargetQueue *x3_targetQueueForUnit(BattleUnit *unit) {
    if (unit->stats->lookupKey < BATTLE_UNIT_COUNT) {
        return &gRecordQueueTable[0];
    }
    return &gRecordQueueTable[1];
}

/* Fills the unit's queue with the targets the command collects, then runs the scene of the first target. */
void x3_targetQueueBuild(BattleUnit *unit, CombatCommand *command) {
    BattleCombatant combatant;
    CombatSession *session = x3_battleRecordBlockGet();
    TargetQueue *queue = x3_targetQueueForUnit(unit);
    s32 targetCount;
    BattleUnit *cursorTarget;
    s32 i;

    combatant.unit = unit;
    combatant.command = command;
    targetCount = x3_combatSessionCollectTargets(&combatant, 0);
    queue->queuedCount = 0;
    for (i = 0; i < targetCount; i++) {
        queue->queuedTargets[queue->queuedCount++] = session->targets[i].unit;
    }
    queue->targetCursor = 0;
    queue->flags = command->flags;
    if (queue->flags & 0x80) {
        queue->queuedCount--;
        x3_sceneResetBlockFlags();
        x3_sceneRunDefault(queue->queuedTargets[0]);
        x3_sceneRunDefault(queue->queuedTargets[1]);
        x3_sceneEnableBlockFlags();
    } else if (queue->flags & 8) {
        for (i = 0; i < queue->queuedCount; i++) {
            x3_sceneActorResetFlags(queue->queuedTargets[i]);
        }
        x3_sceneEnableBlockFlags();
    } else {
        cursorTarget = (queue->flags & BATTLE_SLOT_TARGETS_ARG_A) ? queue->lastTargetA : queue->lastTargetB;
        for (i = 0; i < queue->queuedCount; i++) {
            if (queue->queuedTargets[i] == cursorTarget) {
                queue->targetCursor = i;
                break;
            }
        }
        cursorTarget = x3_targetQueueCursorTarget(unit);
        if (cursorTarget != 0) {
            x3_sceneResetAndRun(cursorTarget);
            x3_sceneEnableBlockFlags();
        }
    }
}

/* Shows the queue after a key press: moves the cursor, then runs the scene of the target under it and, for the
 * 0x80 commands, of the next one. */
void x3_recordQueueMoveCursor(BattleUnit *unit, TargetQueue *queue);
void x3_targetQueueShow(BattleUnit *unit) {
    TargetQueue *queue = x3_targetQueueForUnit(unit);
    s32 i;

    if (queue->flags & 0x80) {
        x3_recordQueueMoveCursor(unit, queue);
        x3_sceneResetBlockFlags();
        x3_sceneRunDefault(x3_targetQueueCursorTarget(unit));
        x3_sceneRunDefault(x3_targetQueuePeekNext(unit));
    } else if (queue->flags & 8) {
        for (i = 0; i < queue->queuedCount; i++) {
            x3_sceneActorResetFlags(queue->queuedTargets[i]);
        }
    } else {
        x3_recordQueueMoveCursor(unit, queue);
        x3_sceneResetAndRun(x3_targetQueueCursorTarget(unit));
        if (queue->flags & BATTLE_SLOT_TARGETS_ARG_A) {
            queue->lastTargetA = x3_targetQueueCursorTarget(unit);
        } else {
            queue->lastTargetB = x3_targetQueueCursorTarget(unit);
        }
    }
}

/* Moves the cursor one target left or right with the pad (wrapping at both ends) and plays the cursor sound
 * when it moved. */
void x3_recordQueueMoveCursor(BattleUnit *unit, TargetQueue *queue) {
    s32 buttons = x3_dataVPadReadButtons(1);
    s32 previousCursor = queue->targetCursor;

    if (buttons & PAD_LEFT) {
        if (--queue->targetCursor < 0) {
            queue->targetCursor = queue->queuedCount - 1;
        }
    } else if (buttons & PAD_RIGHT) {
        if (++queue->targetCursor >= queue->queuedCount) {
            queue->targetCursor = 0;
        }
    }
    if (queue->targetCursor != previousCursor) {
        x3_seVoiceStartDefaultCall(1);
    }
}

/* The target under the cursor of the unit's queue, or 0 when the queue is empty. */
BattleUnit *x3_targetQueueCursorTarget(BattleUnit *unit) {
    TargetQueue *queue;

    queue = x3_targetQueueForUnit(unit);
    if (!(queue->queuedCount > 0)) {
        return 0;
    }
    return queue->queuedTargets[queue->targetCursor];
}

/* The target after the cursor (the original reads one past it without a wrap, which is kept). */
BattleUnit *x3_targetQueuePeekNext(BattleUnit *unit) {
    TargetQueue *queue;

    queue = x3_targetQueueForUnit(unit);
    if (!(queue->queuedCount > 0)) {
        return 0;
    }
    return queue->queuedTargets[queue->targetCursor + 1];
}

/* An empty callback, used where the queue needs a function and nothing has to happen. */
void x3_targetQueueNoOp(void) {}

/* .bss: the uninitialized data of this file, in address order. */
static TargetQueue gRecordQueueTable[2];
