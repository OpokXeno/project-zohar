/*
 * Battle TU 82: 0x00aaca68..0x00aace98 (12 functions). The command slots and the target lookups of a battle unit.
 */
#include "common.h"
#include "ov02/robo_param.h"
#include "ov02/robo_res.h"
#include "ov02/robo_map.h"
#include "ov02/robo_motion.h"
#include "ov02/robo_order.h"
#include "ov02/robo_cmd.h"
#include "ov02/robo_deadseq.h"
#include "ov02/robo_history.h"
#include "ov02/robo_kaogura.h"
#include "ov02/robo_menu.h"
#include "ov02/robo_pos.h"
#include "ov02/robo_script.h"
#include "ov02/robo_state.h"
#include "ov02/robo_think.h"
#include "ov02/robo_attackseq.h"
#include "ov02/robo_attackseq_state.h"
#include "ov02/robo_unit_natives.h"
#include "ov02/roboFacing.h"
#include "main/mcSaveImage.h"
#include "ov02/battle_data_records.h"
#include "ov02/robo.h"
#include "ov02/robo_battle.h"
#include "main/runtime.h"

typedef int s32;
typedef unsigned char u8;

/* Nonzero while the cursor memory option (gSaveImage.cursorMemoryOff, byte 0x46 of the option block) is on, that is 0.
 */
s32 x3_roboCursorMemoryOn(void) {
    return x3_gSaveImage.cursorMemoryOff == 0;
}


/* 1 when the actor is a player unit under manual control or the leader, so that its menu choices are remembered. */
s32 x3_unitCommandSlotActive(BattleActor *actor) {
    s32 isActive;

    isActive = 0;
    if (x3_roboCurrentIsPlayer(actor) != 0) {
        isActive = x3_roboActorIsManual(actor) != 0;
    }
    return isActive;
}

/* The shared cursor memory of the manually controlled party units: word 0 the target slot, word 1 the command, word 2
 * the opponent target and word 3 the ally target; words 0, 2 and 3 are reset to -1 before each battle. */
static s32 gManualCommandMemory[4];

/* Clears the four command slots, then sets slots 0, 2 and 3 to -1. */
void x3_unitCommandSlotsReset(void) {
    memset(&gManualCommandMemory, 0, sizeof(gManualCommandMemory));
    gManualCommandMemory[0] = -1;
    gManualCommandMemory[3] = -1;
    gManualCommandMemory[2] = -1;
}

void x3_unitSetLinkedIndex(BattleActor *actor, s32 linkedIndex) {
    actor->linkedIndex = linkedIndex;
}

/*
 * Stores the value in command slot 0 when the unit's command slot is active. The slot base is held in a local loaded
 * before the call: a plain `gManualCommandMemory[0] = commandArg` gives 12 words instead of 15.
 */
void x3_unitSetCommandUnitIndex(BattleActor *actor, s32 commandArg) {
    s32 *commandSlots;

    commandSlots = gManualCommandMemory;
    if (x3_unitCommandSlotActive(actor) != 0) {
        commandSlots[0] = commandArg;
    }
}

/* Stores the selected command index in the actor, and in command slot 1 when the slot is active. */
void x3_unitSetCommandIndex(BattleActor *actor, s32 commandIndex) {
    s32 *commandSlots;

    commandSlots = gManualCommandMemory;
    actor->selectedCommandIndex = commandIndex;
    if (x3_unitCommandSlotActive(actor)) {
        commandSlots[1] = commandIndex;
    }
}

/*
 * Stores the command argument in the actor (commandArgA when the slot targets through it, else commandArgB), and in
 * command slot 2 or 3 when the unit's command slot is active.
 */
void x3_unitSetCommandTarget(BattleActor *actor, s32 commandIndex, s32 commandArg) {
    s32 *commandSlots;
    CombatCommand *battleSlotEntry;

    commandSlots = gManualCommandMemory;
    battleSlotEntry = x3_battleItemRecordGet(commandIndex);
    actor->selectedCommandIndex = commandIndex;
    if (battleSlotEntry->flags & BATTLE_SLOT_TARGETS_ARG_A) {
        actor->commandArgA = commandArg;
        if (x3_unitCommandSlotActive(actor) != 0) {
            commandSlots[2] = commandArg;
            return;
        }
        return;
    }
    actor->commandArgB = commandArg;
    if (x3_unitCommandSlotActive(actor) != 0) {
        commandSlots[3] = commandArg;
    }
}

/* The actor's remembered menu position (linkedIndex) when the cursor memory is on or the argument is set, else 0x13,
 * the Attack row of the menu. */
s32 x3_unitGetLinkedIndex(BattleActor *actor, s32 commandArg) {
    if (x3_roboCursorMemoryOn() != 0 || commandArg != 0) {
        return actor->linkedIndex;
    }
    return 0x13;
}

/* The slot base is held in a local (direct gManualCommandMemory access gives 15 words instead of 16) and the active
 * test comes first (the not-active early return differs by 3 words). */
s32 x3_unitGetCommandUnitIndex(BattleActor *actor) {
    s32 *commandSlots;

    commandSlots = gManualCommandMemory;
    if (x3_unitCommandSlotActive(actor) != 0) {
        return commandSlots[0];
    }
    return actor->targetSlot;
}

/* Same shape as unitGetCommandUnitIndex. */
s32 x3_unitGetCommandIndex(BattleActor *actor) {
    s32 *commandSlots;

    commandSlots = gManualCommandMemory;
    if (x3_unitCommandSlotActive(actor) != 0) {
        return commandSlots[1];
    }
    return actor->selectedCommandIndex;
}

/* Indexed by (current is enemy ? 2 : 0) | (side != 0). */
const RoboSlotRange x3_gRoboCommandSlotRanges[4] = {
    {0, 4},
    {4, 13},
    {4, 13},
    {0, 4},
};

/* Returns the first slot of the selected range whose unit has a handle, or -1. The actor's side selects the range. */
s32 x3_roboSideFirstSlot(BattleActor *actor, s32 side) {
    s32 slotRangeIndex;
    s32 candidateSlot;

    slotRangeIndex = 0;
    if (x3_roboCurrentIsEnemy(actor) != 0) {
        slotRangeIndex = 2;
    }
    if (side != 0) {
        slotRangeIndex |= 1;
    }
    for (candidateSlot = x3_gRoboCommandSlotRanges[slotRangeIndex].firstSlot;
         candidateSlot < x3_gRoboCommandSlotRanges[slotRangeIndex].endSlot; candidateSlot++) {
        if (x3_battleActorHasUnitHandle(x3_roboBattleUnitGet(candidateSlot, "robo_history.euc.c", 0xB2)) != 0) {
            return candidateSlot;
        }
    }
    return -1;
}


/* The stored command target (an opponent or ally slot, by the slot flag), else the first such unit with a handle. */
s32 x3_unitGetCommandTarget(BattleActor *actor, s32 commandIndex) {
    s32 *commandSlots;
    s32 command;

    commandSlots = gManualCommandMemory;
    /* The flag selects the first pair of command words (+0x2D4 and gManualCommandMemory[2]). */
    if ((x3_battleItemRecordGet(commandIndex)->flags & BATTLE_SLOT_TARGETS_ARG_A) != 0) {
        command = x3_unitCommandSlotActive(actor) != 0 ? commandSlots[2] : actor->commandArgA;
        /* A combined guard with the fallback in one branch: returning the command first differs by 15 words. */
        if (command == -1 || x3_battleActorHasUnitHandle(x3_roboBattleUnitGet(command, "robo_history.euc.c", 0xCD)) == 0) {
            command = x3_battleActorFirstOpponentSlot(actor);
        }
        return command;
    }
    command = x3_unitCommandSlotActive(actor) != 0 ? commandSlots[3] : actor->commandArgB;
    if (command == -1 || x3_battleActorHasUnitHandle(x3_roboBattleUnitGet(command, "robo_history.euc.c", 0xDD)) == 0) {
        command = x3_battleActorFirstAllySlot(actor);
    }
    return command;
}

/* .bss: the uninitialized data of this file, in address order. */
static s32 gManualCommandMemory[4];
