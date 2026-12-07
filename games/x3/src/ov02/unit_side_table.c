#include "common.h"
#include "shared.h"
#include "ov02/battle_slot.h"
#include "ov02/unit_side_table.h"
#include "ov02/battle_task.h"
#include "ov02/battleMapRecords.h"

void x3_unitSideClearAll(void);
void dataObjResetAll(void);

#define OBJ_SLOT_COUNT 64 /* slots in objSlotTable */

/* Bits of a unit side slot's claimAndSkipFlags word: the claim bit of battleSlotClaim, 0x2 and 0x4 the update and draw
 * skip bits. */
#define UNIT_SIDE_SKIP_UPDATE 0x2
#define UNIT_SIDE_SKIP_DRAW 0x4

struct ObjSlot;

/* One 0xB0-byte slot of the 64-slot table objSlotTable.
 * claimAndSkipFlags bit 0x1: in use (the claim in objSlotAlloc sets it, battleSlotClear clears the word);
 * bit 0x2 skips the update pass (objSlotRunUpdate), bit 0x4 skips the draw pass (objSlotRunDraw). */
struct ObjSlot {
    int claimAndSkipFlags;
    void (*update)(struct ObjSlot *); /* +0x04: first callback, run by the update pass */
    void (*draw)(struct ObjSlot *);   /* +0x08: second callback, run by the draw pass */
    unsigned char unmodeled_0c[0xA4];
};

extern struct ObjSlot objSlotTable[OBJ_SLOT_COUNT];
void objSlotClearAll(void);
void x3_battleSlotRelease();
struct BattleUnit;

/*
 * Releases one battle map record slot (battleMapRecordRelease): the only caller is battleMapRelease
 * (battleMapRecord.c), which calls it before it releases the actor. It takes no argument, so battleSlotRelease frees
 * whatever slot the caller left in the argument register (the record being released). Same body as the other release
 * wrappers.
 */
void x3_battleMapRecordRelease(void) {
    x3_battleSlotRelease();
}

/* Entries in the unit side table gUnitSideSlotTable (the unit-side slots of the battle units). */
#define UNIT_SIDE_COUNT 9

struct UnitSideSlot {
    int claimAndSkipFlags;
    void (*update)(struct UnitSideSlot *);
    void (*draw)(struct UnitSideSlot *);
    unsigned char unmodeled_0c[0x304];
};

static struct UnitSideSlot gUnitSideSlotTable[UNIT_SIDE_COUNT];

/* Clears every unit side slot (battleSlotClear on each). */
void x3_unitSideClearAll(void) {
    int i;

    for (i = 0; i < UNIT_SIDE_COUNT; i++) {
        x3_battleSlotClear(&gUnitSideSlotTable[i]);
    }
}

/* Update sweep over the unit side table: runs each slot's update unless flags & UNIT_SIDE_SKIP_UPDATE. */
void x3_unitSideRunUpdate(void) {
    struct UnitSideSlot *unitSideSlot;
    int i;

    unitSideSlot = gUnitSideSlotTable;
    for (i = 0; i < UNIT_SIDE_COUNT; i++) {
        if (unitSideSlot->update != 0 && !(unitSideSlot->claimAndSkipFlags & UNIT_SIDE_SKIP_UPDATE)) {
            unitSideSlot->update(unitSideSlot);
        }
        unitSideSlot++;
    }
}

/* Draw sweep over the unit side table: runs each slot's draw unless flags & UNIT_SIDE_SKIP_DRAW. */
void x3_unitSideRunDraw(void) {
    struct UnitSideSlot *unitSideSlot;
    int i;

    unitSideSlot = gUnitSideSlotTable;
    for (i = 0; i < UNIT_SIDE_COUNT; i++) {
        if (unitSideSlot->draw != 0 && !(unitSideSlot->claimAndSkipFlags & UNIT_SIDE_SKIP_DRAW)) {
            unitSideSlot->draw(unitSideSlot);
        }
        unitSideSlot++;
    }
}

/* Claims the first free unit side slot and returns it as a unit, or 0 when all slots are claimed. */
BattleUnit *x3_unitSideClaim(void) {
    struct UnitSideSlot *unitSideSlot;
    int i;

    unitSideSlot = gUnitSideSlotTable;
    for (i = 0; i < UNIT_SIDE_COUNT; i++) {
        if (x3_battleSlotClaim(&unitSideSlot->claimAndSkipFlags)) {
            return (BattleUnit *)unitSideSlot;
        }
        unitSideSlot++;
    }
    return 0;
}

/* Releases the unit side slot of a unit (unitRemove calls it). */
void x3_unitSideRelease(struct BattleUnit *battleUnit) {
    x3_battleSlotRelease(battleUnit);
}

void x3_unitSideClearAll(void);

/* Clears the task table, the battle map record table and the unit side table. */
void x3_battleClearTaskAndSlotTables(void) {
    x3_battleTaskClearAll();
    x3_battleMapRecordsClear();
    x3_unitSideClearAll();
}

/* battleResetCallbacksAndTables: clears the two-slot callback table of battle_slot.c, then every table
 * (battleClearTaskAndSlotTables). */
void x3_battleResetCallbacksAndTables(void) {
    x3_battleCallbackSlotsClear();
    x3_battleClearTaskAndSlotTables();
}

void x3_unitSideRunUpdate(void);

/*
 * Per-frame update of every table (callback slots, tasks, map records and unit side slots), called once a frame by
 * battleSceneLoop (battleMapRecord.c).
 */
void x3_battleRunUpdateAll(void) {
    x3_battleCallbackSlotsRunUpdate();
    x3_battleTaskRunUpdate();
    x3_battleMapRecordsUpdate();
    x3_unitSideRunUpdate();
}

void x3_unitSideRunDraw(void);

/* Draw pass over every table, in the order the map record, unit side and task sweeps run. */
void x3_battleRunDrawAll(void) {
    x3_battleMapRecordsDraw();
    x3_unitSideRunDraw();
    x3_battleTaskRunDraw();
}
