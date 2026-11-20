#include "common.h"
#include "ov01/ov01_slot.h"
#include "ov01/mons_slot_run.h"

/* Entries in the two-entry monsSlotTable. */
#define MONS_SLOT_COUNT 2

static MonsSlot monsSlotTable[MONS_SLOT_COUNT];

/* Clears both slots of monsSlotTable (ov01ClearTables calls it). */
void x2_monsSlotClearAll(void) {
    int i;

    for (i = 0; i < MONS_SLOT_COUNT; i++) {
        x2_ov01SlotClear(&monsSlotTable[i]);
    }
}

/* Update sweep over the two slots (monsSlotRunUpdate). */
void x2_monsSlotRunUpdate(void) {
    int (*update)(MonsSlot *slot);
    MonsSlot *slot;
    int i;

    slot = monsSlotTable;
    for (i = 0; i < MONS_SLOT_COUNT; i++) {
        update = slot->update;
        if (update != 0 && !(slot->flags & OV01_SLOT_SKIP_UPDATE)) {
            update(slot);
        }
        slot++;
    }
}

/* Draw sweep over the two slots (monsSlotRunDraw). */
void x2_monsSlotRunDraw(void) {
    int (*draw)(MonsSlot *slot);
    MonsSlot *slot;
    int i;

    slot = monsSlotTable;
    for (i = 0; i < MONS_SLOT_COUNT; i++) {
        draw = slot->draw;
        if (draw != 0 && !(slot->flags & OV01_SLOT_SKIP_DRAW)) {
            draw(slot);
        }
        slot++;
    }
}

/* Claims the first free slot of monsSlotTable: returns it, or 0 when both slots are claimed. */
MonsSlot *x2_monsSlotClaim(void) {
    int i;

    for (i = 0; i < MONS_SLOT_COUNT; i++) {
        if (x2_ov01SlotClaim(&monsSlotTable[i].flags)) {
            return &monsSlotTable[i];
        }
    }
    return 0;
}
