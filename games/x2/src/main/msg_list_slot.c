#include "common.h"
#include "main/msg_list_slot.h"
#include "main/msg_window_layout.h"
#include "main/msg_slot_core.h"
#include "main/ease_step.h"

#define BODY_MARGIN 0x20       /* inset above and below the rows */
#define BODY_HEADER_INSET 0x48 /* top inset when a header band is present */
#define BODY_MIN_WIDTH 100
#define BODY_ROW_PITCH 0x1E /* row height divided into the range by msgListRowsBetween */
#define BODY_PULSE_START 0x10
#define BODY_PULSE_STEP 3

/*
 * Initialises the slot as a list window (slot type 2): msgSlotInit clears it and stores the slot type
 * (main/msg_window_move.c calls msgListSlotSetGeometry for slot type 2), then starts the highlight pulse at its
 * minimum, rising (BODY_PULSE_START, BODY_PULSE_STEP: MSG_PULSE_MIN and MSG_PULSE_STEP of main/msg_window_update.c).
 */
void x2_msgListSlotInit(MsgSlot *slot) {
    x2_msgSlotInit(slot, MSG_SLOT_TYPE_WINDOW);
    slot->u.list.pulse_value = BODY_PULSE_START;
    slot->u.list.pulse_step = BODY_PULSE_STEP;
}

/*
 * List window (slot type 2) update: re-applies the slot geometry, raises the width to at least BODY_MIN_WIDTH, then
 * stores in visible_rows the rows msgListRowsBetween fits below y (inset BODY_MARGIN, or BODY_HEADER_INSET when
 * the item list is bound and adds its header band).
 */
void x2_msgListSlotSetGeometry(MsgSlot *slot, int x, int y, int width, int height) {
    if (slot->slot_type == MSG_SLOT_TYPE_WINDOW) {
        x2_msgSlotSetGeometry(slot, x, y, width, height);
        if (slot->extent_x < BODY_MIN_WIDTH) {
            slot->extent_x = BODY_MIN_WIDTH;
        }
        if (slot->u.list.list_active == 0) {
            slot->u.list.visible_rows =
                x2_msgListRowsBetween(slot->y + BODY_MARGIN, slot->y + slot->extent_y - BODY_MARGIN);
        } else {
            slot->u.list.visible_rows =
                x2_msgListRowsBetween(slot->y + BODY_HEADER_INSET, slot->y + slot->extent_y - BODY_MARGIN);
        }
    }
}

/* Forwards its two arguments to deltaPerStep with a fixed third argument BODY_ROW_PITCH. */
int x2_msgListRowsBetween(int first, int second) {
    return x2_deltaPerStep(first, second, BODY_ROW_PITCH);
}
