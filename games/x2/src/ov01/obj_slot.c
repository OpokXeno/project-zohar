#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "ov01/ov01_slot.h"
#include "ov01/ov01_task.h"
#include "ov01/mons_slot_run.h"
#include "ov01/unit_side_table.h"
#include "ov01/data_obj_table.h"
#include "ov01/obj_slot.h"
#include "ov01/obj.h"
#include "ov01/gr_gp_init.h"
#include "ov01/data_unit_org_get.h"
#include "ov01/unit_cmd.h"

/* A lookup item holds a whole command record (see struct DataLookupItem). */
_Static_assert(sizeof(struct DataLookupItem) == sizeof(Ov01Command), "a lookup item holds one Ov01Command");

#define OBJ_SLOT_COUNT 64 /* slots in objSlotTable */

struct ObjSlot;

/* One slot of the 64-slot table objSlotTable: OBJ_SLOT_BYTES bytes (obj_slot.h), aligned for the vectors of the
 * records that callers keep in it.
 * flags bit 0x1: in use (the claim in objSlotAlloc sets it, ov01SlotClear clears the word);
 * bit 0x2 skips the update pass (objSlotRunUpdate), bit 0x4 skips the draw pass (objSlotRunDraw). */
struct ObjSlot {
    _Alignas(16) int flags;
    void (*update)(struct ObjSlot *); /* first callback, run by the update pass */
    void (*draw)(struct ObjSlot *);   /* second callback, run by the draw pass */
    unsigned char unmodeled_rest[OBJ_SLOT_BYTES - 3 * sizeof(void *)];
};
_Static_assert(sizeof(struct ObjSlot) == OBJ_SLOT_BYTES, "an object slot is OBJ_SLOT_BYTES bytes");

/* Releases the data object (dataObjRelease): its only caller is objCurRemove (battle_init.c), which clears dataObject
 * after the call. Byte-identical to objSlotRelease (same body, same callee); the caller tells them apart. */
void x2_dataObjRelease(void *object) {
    x2_ov01SlotRelease(object);
}

static struct ObjSlot objSlotTable[OBJ_SLOT_COUNT];

/* objSlotClearAll: clears all OBJ_SLOT_COUNT slots. */
void x2_objSlotClearAll(void) {
    int i;

    for (i = 0; i < OBJ_SLOT_COUNT; i++) {
        x2_ov01SlotClear(&objSlotTable[i]);
    }
}

/* objSlotRunUpdate: calls the update callback of each slot that has one and is not suspended (flags bit 0x2). */
void x2_objSlotRunUpdate(void) {
    int i;
    struct ObjSlot *slot;

    for (i = 0; i < OBJ_SLOT_COUNT; i++) {
        slot = &objSlotTable[i];
        if (slot->update != 0 && !(slot->flags & OV01_SLOT_SKIP_UPDATE)) {
            slot->update(slot);
        }
    }
}

/* objSlotRunDraw: calls the draw callback of each slot that has one and is not skipped (flags bit 0x4). */
void x2_objSlotRunDraw(void) {
    int i;
    struct ObjSlot *slot;

    for (i = 0; i < OBJ_SLOT_COUNT; i++) {
        slot = &objSlotTable[i];
        if (slot->draw != 0 && !(slot->flags & OV01_SLOT_SKIP_DRAW)) {
            slot->draw(slot);
        }
    }
}

/* objSlotAlloc: returns the first slot that the claim (ov01SlotClaim) takes, or 0. */
void *x2_objSlotAlloc(void) {
    int i;

    for (i = 0; i < OBJ_SLOT_COUNT; i++) {
        if (x2_ov01SlotClaim(&objSlotTable[i].flags)) {
            return &objSlotTable[i];
        }
    }
    return 0;
}

/* Byte-identical to dataObjRelease; objSlotRelease is the slot's release, used by the menu panel steps. It is int
 * because menuComboPanelExtraStep returns its value. The original returned whatever ov01SlotRelease left in the
 * return register; here it returns 0. */
int x2_objSlotRelease(void *slot) {
    x2_ov01SlotRelease(slot);
    return 0;
}

/* ov01ClearTables: clears the other ov01 tables, then the object table. monsSlotClearAll is defined in
 * mons_slot_run.c. */
void x2_ov01ClearTables(void) {
    x2_ov01TaskClearAll();
    x2_monsSlotClearAll();
    x2_unitSideClearAll();
    x2_dataObjResetAll();
    x2_objSlotClearAll();
}

/* ov01ResetAll: clears the two-slot callback table of ov01_slot.c, then every table (ov01ClearTables). */
void x2_ov01ResetAll(void) {
    x2_ov01CallbackSlotsClear();
    x2_ov01ClearTables();
}

/* ov01UpdateAll: first callbacks of the five tables, then the object table (objSlotRunUpdate). */
void x2_ov01UpdateAll(void) {
    x2_ov01CallbackSlotsRunUpdate();
    x2_ov01TaskRunUpdate();
    x2_monsSlotRunUpdate();
    x2_unitSideRunUpdate();
    x2_dataObjUpdateAll();
    x2_objSlotRunUpdate();
}

/* ov01DrawAll: the second callbacks of the five tables, then the object table's draw pass (objSlotRunDraw). It is the
 * scene's draw hook (sRender.battle_draw_callback, set by ov01SceneInit) and does not use the hook's packet. The
 * original first masked the depth writes of the draws that follow; in the port every packet of gr_gp_init.c starts
 * with a state that does not write depth (grGpInit). */
void x2_ov01DrawAll(struct XglPacket *hookPacket) {
    x2_monsSlotRunDraw();
    x2_unitSideRunDraw();
    x2_dataObjDrawAll();
    x2_objSlotRunDraw();
    x2_ov01TaskRunDraw();
}

/* ov01StackNew: takes a save stack from ov01CallbackSlotClaim (ov01_slot.h) and resets its depth and top. */
struct SaveStack *x2_ov01StackNew(void) {
    struct SaveStack *stack;

    stack = x2_ov01CallbackSlotClaim();
    if (stack != 0) {
        stack->count = 0;
        stack->top = 0;
        stack->draw = 0;
    }
    return stack;
}

/* Sets the successor step of a battle step context (ov01StepSetNext, obj_slot.c): stores nextStep at +0x04.
 * Its callers pass step functions. */
void x2_ov01StepSetNext(struct SaveStack *stack, SaveStackStep nextStep) {
    stack->step = nextStep;
}

/* ov01StackPush: keeps the top in the cell below the new level and makes value the top.
 * The depth stops at SAVE_STACK_LEVELS - 1; a push that reaches the limit leaves the top alone. */
void x2_ov01StackPush(struct SaveStack *stack, SaveStackStep value) {
    int index;
    intptr_t *savedTop;

    index = stack->count;
    stack->count = index + 1;
    savedTop = &stack->cells[index * SAVE_STACK_LEVEL_CELLS];
    *savedTop = stack->top;
    if (index + 1 >= SAVE_STACK_LEVELS) {
        stack->count = SAVE_STACK_LEVELS - 1;
        return;
    }
    stack->step = value;
}

/* ov01StackPop: restores the top kept by the last push. */
void x2_ov01StackPop(struct SaveStack *stack) {
    int index;
    intptr_t *savedTop;

    index = stack->count - 1;
    stack->count = index;
    if (index < 0) {
        stack->count = 0;
        return;
    }
    savedTop = &stack->cells[index * SAVE_STACK_LEVEL_CELLS];
    stack->top = *savedTop;
}

/* ov01StackSetSlot: writes value to slot of the current level; returns the cell's byte offset from the first slot
 * cell. */
int x2_ov01StackSetSlot(struct SaveStack *stack, int slot, int value) {
    int cellIndex;
    intptr_t *cell;

    cellIndex = stack->count * SAVE_STACK_LEVEL_CELLS + slot;
    cell = &stack->cells[cellIndex + 1];
    *cell = value;
    return cellIndex * (int)sizeof(stack->cells[0]);
}

/* ov01StackGetSlot: reads slot of the current level. */
int x2_ov01StackGetSlot(struct SaveStack *stack, int slot) {
    intptr_t *cell = &stack->cells[stack->count * SAVE_STACK_LEVEL_CELLS + slot + 1];
    return (int)*cell;
}

/* fifoInit: an empty ring over `capacity` slots (X1 fifoInit in obj.c builds the same ring). */
void x2_fifoInit(struct FifoRing *ring, int capacity) {
    ring->maxIndex = capacity - 1;
    ring->base = 0;
    ring->readIndex = 0;
    ring->writeIndex = 0;
    ring->count = 0;
}

/* fifoPush: reserves the next write slot, or returns -1 when the ring is full. */
int x2_fifoPush(struct FifoRing *ring) {
    int nextWriteIndex;

    if (ring->count >= ring->maxIndex - ring->base + 1) {
        return -1;
    }
    ring->count++;
    nextWriteIndex = ring->writeIndex + 1;
    ring->writeIndex = nextWriteIndex;
    if (ring->maxIndex < nextWriteIndex) {
        ring->writeIndex = ring->base;
    }
    return ring->writeIndex;
}

/* fifoPop: releases the read slot and returns the new read index, or -1 when the ring is empty. */
int x2_fifoPop(struct FifoRing *ring) {
    int nextReadIndex;

    if (ring->count <= 0) {
        return -1;
    }
    nextReadIndex = ring->readIndex + 1;
    ring->count--;
    ring->readIndex = nextReadIndex;
    if (ring->maxIndex < nextReadIndex) {
        ring->readIndex = ring->base;
    }
    return ring->readIndex;
}

/* Reads the write index (+0x0C, the tail) of the command fifo ring (fifoEdGet): cmdListSet indexes cmdList
 * with it before fifoPush. */
int x2_fifoEdGet(struct FifoRing *ring) {
    return ring->writeIndex;
}

/* Reads the read index (+0x08, the head) of the command fifo ring (fifoStGet): battleExecNorm indexes
 * cmdList with it before fifoPop. */
int x2_fifoStGet(struct FifoRing *ring) {
    return ring->readIndex;
}

/* Reads the count (+0x10) of the command fifo ring (fifoNumGet): battleExecNorm returns when it is zero. */
int x2_fifoNumGet(struct FifoRing *ring) {
    return ring->count;
}

/* objCmdClear: empties the block (lastIndex = -1, cursor = 0). */
void x2_objCmdClear(struct DataLookup *lookup) {
    lookup->lastIndex = -1;
    lookup->cursor = 0;
    lookup->flag = 0;
}

/* objCmdPtrGet: the item at the cursor, or 0 when the cursor is past lastIndex. */
void *x2_objCmdPtrGet(struct DataLookup *lookup) {
    if (lookup->lastIndex < lookup->cursor) {
        return 0;
    }
    return &lookup->items[lookup->cursor];
}

/* dataLookupAppend: stores the record (one item) at the next index and returns its item.
 * Past DATA_LOOKUP_CAPACITY items it returns 0 but keeps counting lastIndex. */
struct DataLookupItem *x2_dataLookupAppend(struct DataLookup *lookup, void *record) {
    struct DataLookupItem *source = record;
    struct DataLookupItem *item;

    lookup->lastIndex++;
    if (lookup->lastIndex >= DATA_LOOKUP_CAPACITY) {
        return 0;
    }
    *(lookup->items + lookup->lastIndex) = *source;
    item = lookup->items + lookup->lastIndex;
    item->next.word = 0;
    return lookup->items + lookup->lastIndex;
}

/* objCmdNext: advances the cursor; past lastIndex, resets the block and returns 0. */
void *x2_objCmdNext(struct DataLookup *lookup) {
    int nextIndex;
    int exhausted;

    nextIndex = lookup->cursor + 1;
    exhausted = lookup->lastIndex < nextIndex;
    lookup->cursor = nextIndex;
    if (exhausted) {
        x2_objCmdClear(lookup);
        return 0;
    }
    lookup->flag = 0;
    return &lookup->items[nextIndex];
}

/* dataLookupIsEmpty: 1 when the block's lastIndex word is negative (empty, after a reset); the sign bit is read as an
 * unsigned shift, so the index is viewed unsigned. */
u32 x2_dataLookupIsEmpty(struct DataLookup *lookup) {
    return (u32)lookup->lastIndex >> 31;
}

/* rnd: uniform integer in 0..max. The same name and signature are extern in the other ov01 TUs and in X1. */
int x2_rnd(int max) {
    return x2_xglSRand() % (max + 1);
}

/* ov01RollPercent: 1 with probability percent/100 (rnd(99) + 1 is 1..100). */
int x2_ov01RollPercent(int percent) {
    if (percent < x2_rnd(99) + 1) {
        return 0;
    }
    return 1;
}


/* objStdInit: zeroes the 0x80-byte slide block, then sets position.w and the four scale values to 1.0; the reason
 * for that pattern is not shown in this TU. */
void x2_objStdInit(SlideBlock *block) {
    memset(block, 0, sizeof(*block));
    block->position.w = 1.0f;
    block->scale.w = 1.0f;
    block->scale.z = 1.0f;
    block->scale.y = 1.0f;
    block->scale.x = 1.0f;
}

/* Overlay heap range (ov01HeapInit sets it, data_unit_org_get.c reads it). */
struct Ov01HeapRange x2_ov01HeapStart;
