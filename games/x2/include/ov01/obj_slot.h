#ifndef INCLUDE_OV01_OBJ_SLOT_H
#define INCLUDE_OV01_OBJ_SLOT_H

/* Functions of src/ov01/obj_slot.c that other files call, and the lookup block they share. */

#define DATA_LOOKUP_CAPACITY 12 /* items in a DataLookup block */

#define SAVE_STACK_LEVEL_CELLS 5 /* cells per SaveStack level */
#define SAVE_STACK_LEVELS 4      /* levels of a SaveStack (a push to this depth is refused) */

struct SaveStack;
/* A step of the battle step chain: ov01StepSetNext and ov01StackPush take one, and the chain driver calls it with its
 * stack. */
typedef void (*SaveStackStep)(struct SaveStack *context);

/* One item of a lookup block (0x18 bytes in the original). dataLookupAppend clears the word at +4 (the state word of
 * a unit command, Ov01Command in unit_cmd.h). The item must hold a whole Ov01Command, the largest record queued:
 * with 64-bit pointers that is 0x30 bytes, hence the size of the rest. */
struct DataLookupItem {
    int command; /* +0x00: the command word of a queued record (unitRunCommands dispatches on it); battle_init.c's match
                    key reads it back */
    union {
        int word;
    } next; /* +0x04 */
    long long unmodeled_08[5];
};

/* Lookup block (reached through DataTarget.lookup in battle_init.c, and as the command queue at +0x10 of an BattleUnit
 * in unit_cmd.c): up to DATA_LOOKUP_CAPACITY items, the read cursor and the index of the last item (-1 when
 * empty). */
struct DataLookup {
    struct DataLookupItem items[DATA_LOOKUP_CAPACITY];
    int cursor;
    int lastIndex;
    int flag;
};

/* Save stack of SAVE_STACK_LEVELS levels, held in a slot of the callback slot table of ov01_slot.c (its flags word,
 * update callback and draw callback come first). `top` is the live value and `count` the depth. The push from
 * depth c keeps the old top in cells[5c]; the slot values of level L are cells[5L + slot + 1]. In the original the
 * cells were words and the first one sat at +0x0C; here they are as wide as a pointer, since a saved top is a
 * step function. */
struct SaveStack {
    int unmodeled_00; /* the slot's flags word */
    union {
        intptr_t top;
        SaveStackStep
            step; /* the successor step ov01StepSetNext stores, and ov01StackPush pushes; the same value as top */
    };
    SaveStackStep draw; /* the slot's draw callback, cleared by ov01StackNew */
    intptr_t cells[SAVE_STACK_LEVELS * SAVE_STACK_LEVEL_CELLS];
    int count;
};

/* Index ring of the slots base..maxIndex (the same ring as X1's Fifo in obj.c): readIndex and writeIndex
 * are its cursors, count the number of entries. */
struct FifoRing {
    int base;
    int maxIndex;
    int readIndex;
    int writeIndex;
    int count;
};

/* Stores the record (one struct DataLookupItem) at the next item and returns the item, or 0 when the block is full. */
struct DataLookupItem *x2_dataLookupAppend(struct DataLookup *lookup, void *record);
void x2_objCmdClear(struct DataLookup *lookup);
void *x2_objCmdPtrGet(struct DataLookup *lookup);
void *x2_objCmdNext(struct DataLookup *lookup);
void x2_dataObjRelease(void *object);
/* Claims a free slot of the object table and returns it (0 when all are claimed). Returned as void *: each caller
 * reads the claimed record as its own panel struct (MenuState, IconListPanel, ...). */
void *x2_objSlotAlloc(void);
/* Size of an object slot. The original's slots were 0xB0 bytes; the records callers keep in them hold pointers, which
 * here are twice as wide, so a slot has twice the room. A caller's record must fit (sizeof <= OBJ_SLOT_BYTES). */
#define OBJ_SLOT_BYTES (2 * 0xB0)
void x2_ov01ClearTables(void);

/* The overlay heap: the address of its first block and the end address (ov01HeapInit sets both). */
struct Ov01HeapRange {
    unsigned char *first;
    unsigned char *end;
};
extern struct Ov01HeapRange x2_ov01HeapStart;

void x2_fifoInit(struct FifoRing *ring, int capacity);
int x2_fifoEdGet(struct FifoRing *ring);
int x2_fifoPush(struct FifoRing *ring);
int x2_fifoPop(struct FifoRing *ring);
int x2_fifoStGet(struct FifoRing *ring);
int x2_fifoNumGet(struct FifoRing *ring);
void x2_ov01ResetAll(void);
int x2_ov01RollPercent(int percent);
int x2_rnd(int max);
struct SaveStack *x2_ov01StackNew(void);
void x2_ov01StackPop(struct SaveStack *stack);
/* Keeps the top in the cell below the new level and makes step the top. */
void x2_ov01StackPush(struct SaveStack *stack, SaveStackStep step);
/* Sets the successor step of a battle step context. */
void x2_ov01StepSetNext(struct SaveStack *stack, SaveStackStep nextStep);
struct XglPacket;
void x2_ov01DrawAll(struct XglPacket *hookPacket);
void x2_ov01UpdateAll(void);
/* Releases a slot claimed with objSlotAlloc. */
int x2_objSlotRelease(void *slot);

/* PORT: the values of an object that its draw reads and that a picture between two logic frames shows on their way
 * from the logic frame before (obj_slot.c): a place in pixels, a float, a count that rises (an int, or a signed
 * byte). objStdInit names the place of an object's slide block; the constructors of the kinds name their own
 * values. Nothing for a value outside the object slot. */
enum { OBJ_SHOW_PLACE = 0, OBJ_SHOW_FLOAT = 1, OBJ_SHOW_COUNT = 2, OBJ_SHOW_BYTE_COUNT = 3 };
void x2_objSlotShowValue(void *slot, void *value, int kind);
/* The logic frame's value of a float named with x2_objSlotShowValue, while a picture shows another: for what the
 * original changes in steps (a number, a pip), which the pictures between two logic frames do not move. */
float x2_objSlotShowLogic(const void *slot, const float *value);
/* Takes the starts of the shown values, before the update pass of a logic frame (ov01UpdateAll). */
void x2_objSlotShowStart(void);

#endif /* INCLUDE_OV01_OBJ_SLOT_H */
