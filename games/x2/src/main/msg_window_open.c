#include "common.h"
#include "main/msg_window_text.h"
#include "main/msg_window_move.h"
#include "main/msg_window_layout.h"
#include "main/msg_window_center.h"
#include "main/msg_slot_core.h"
#include "main/msg_list_slot.h"
#include "main/msg_slot_center.h"

/* Geometry of a newly opened window slot (x, y, width, height), forwarded to msgSlotSetGeometry. */
#define WINDOW_SLOT_X 0x96
#define WINDOW_SLOT_Y 0x9B
#define WINDOW_SLOT_WIDTH 0xE0
#define WINDOW_SLOT_HEIGHT 0xD6

/* Opens the next message slot (at most five): initialises it as a window and sizes it. */
int x2_msgWindowOpenNextSlot(MsgWindow *window) {
    int index;
    MsgSlot *slot;

    index = window->current_index + 1;
    if (index >= MSG_SLOT_COUNT) {
        return 0;
    }
    window->current_index = index;
    slot = &window->slots[index];
    x2_msgListSlotInit(slot);
    x2_msgListSlotSetGeometry(slot, WINDOW_SLOT_X, WINDOW_SLOT_Y, WINDOW_SLOT_WIDTH, WINDOW_SLOT_HEIGHT);
    x2_msgSlotSetZ(slot, window->current_index * MSG_SLOT_VALUE_STEP + MSG_SLOT_VALUE_BASE);
    x2_msgWindowOpen(slot);
    return 1;
}

/* Sets the text of the current slot, if one is open. */
void x2_msgWindowSetCurrentText(MsgWindow *window, char *text) {
    int index;
    MsgSlot *slot;

    index = window->current_index;
    slot = &window->slots[index];
    if (index >= 0) {
        x2_msgWindowSetText(slot, text);
    }
}

/* Binds the item list of the current slot, if one is open: forwards the list source, cost table, count table and debt
 * word (the arguments stay in their registers). */
void x2_msgWindowBindCurrentItems(MsgWindow *window, char **source, int *costs, int *counts, int *debt) {
    int index;
    MsgSlot *slot;

    index = window->current_index;
    slot = &window->slots[index];
    if (index >= 0) {
        x2_msgWindowBindItems(slot, source, costs, counts, debt);
    }
}
