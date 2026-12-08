#include "common.h"
#include "shared.h"
#include "ov02/battle_slot.h"
#include "ov02/battle_turn_order.h"

/* Bits of a slot record's flags word (CallbackSlot, TaskRecord, MonsActorRecord, UnitSideSlot, DataObjectSlot,
 * ObjSlot): the claim bit of battleSlotClaim, the update sweep skips a record with SKIP_UPDATE, the draw sweep with
 * SKIP_DRAW. */

/* The two-entry callback slot table. Its slots are the step stacks of the battle's step chains (battleStackNew is the
 * only claimer), which begin with the three words of a slot record. */
static struct SaveStack battleCallbackSlotTable[BATTLE_CALLBACK_SLOT_COUNT];

/* Clears one slot record: the claim word and both hooks. Used on every slot table of this overlay. */
void x3_battleSlotClear(void *callbackSlot) {
    CallbackSlot *hookSlot = callbackSlot;

    hookSlot->claimAndSkipFlags = 0;
    hookSlot->updateHook = 0;
    hookSlot->drawHook = 0;
}

/* Claims a slot whose claim bit is clear: sets flags to 1 and returns 1. */
int x3_battleSlotClaim(int *claimFlags) {
    if (!(*claimFlags & BATTLE_SLOT_CLAIM)) {
        *claimFlags = BATTLE_SLOT_CLAIM;
        return 1;
    }
    return 0;
}

/* Releases one slot: clears the claim bit and both callbacks. Same body as battleSlotClear. */
void x3_battleSlotRelease(void *slot) {
    CallbackSlot *callbackSlot = slot;

    callbackSlot->claimAndSkipFlags = 0;
    callbackSlot->updateHook = 0;
    callbackSlot->drawHook = 0;
}

/* Returns nonzero while the claim bit 0x1 of *flags is set. */
int x3_battleSlotInUse(int *claimFlags) {
    if ((*claimFlags & BATTLE_SLOT_CLAIM) != 0) {
        return 1;
    }
    return 0;
}

/* Clears both entries of the callback table (battleSlotClear on each). */
void x3_battleCallbackSlotsClear(void) {
    int i;

    for (i = 0; i < BATTLE_CALLBACK_SLOT_COUNT; i++) {
        x3_battleSlotClear(&battleCallbackSlotTable[i]);
    }
}

/* Update sweep over the two-entry table: runs each slot's update unless flags & 2. */
void x3_battleCallbackSlotsRunUpdate(void) {
    SaveStackStep updateHook;
    int i;

    for (i = 0; i < BATTLE_CALLBACK_SLOT_COUNT; i++) {
        updateHook = battleCallbackSlotTable[i].step;
        if (updateHook != 0 && !(battleCallbackSlotTable[i].claimAndSkipFlags & BATTLE_SLOT_SKIP_UPDATE)) {
            updateHook(&battleCallbackSlotTable[i]);
        }
    }
}

/* Draw sweep over the two-entry table: runs each slot's draw unless flags & 4. */
void x3_battleCallbackSlotsRunDraw(void) {
    SaveStackStep drawHook;
    int i;

    for (i = 0; i < BATTLE_CALLBACK_SLOT_COUNT; i++) {
        drawHook = battleCallbackSlotTable[i].drawHook;
        if (drawHook != 0 && !(battleCallbackSlotTable[i].claimAndSkipFlags & BATTLE_SLOT_SKIP_DRAW)) {
            drawHook(&battleCallbackSlotTable[i]);
        }
    }
}

/* Claims the first free slot of the table: returns it, or 0 when both slots are claimed. */
void *x3_battleCallbackSlotClaim(void) {
    int i;

    for (i = 0; i < BATTLE_CALLBACK_SLOT_COUNT; i++) {
        if (x3_battleSlotClaim(&battleCallbackSlotTable[i].claimAndSkipFlags)) {
            return &battleCallbackSlotTable[i];
        }
    }
    return 0;
}

/* Releases a callback slot taken by battleCallbackSlotClaim; same body as battleSlotRelease. */
void x3_battleCallbackSlotRelease(void *callbackSlot) {
    x3_battleSlotRelease(callbackSlot);
}
