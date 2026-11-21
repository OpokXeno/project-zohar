#include "common.h"

#include "main/interp_update.h"
#include "main/msg_window_run.h"
#include "main/msg_window_update.h"
#include "main/msg_window_size.h"
#include "main/msg_slot_core.h"
#include "main/talk_scan.h"

/* Runs the current record by its state; text and window slots call a handler with value. */
int x2_msgWindowAdvanceCurrent(MsgWindow *window, int value) {
    int current;
    int state;
    int result;
    MsgSlot *slot;

    current = window->current_index;
    result = current * 4; /* the original returns this byte offset when there is no current slot */
    if (current >= 0) {
        slot = &window->slots[current];
        state = slot->slot_type;
        result = state < MSG_SLOT_TYPE_TIMECODE;
        if (state != MSG_SLOT_TYPE_WINDOW) {
            if (result != 0) {
                result = 1;
                if (state == MSG_SLOT_TYPE_TEXT) {
                    result = x2_interpScrollBy(slot, value);
                }
            }
        } else {
            result = x2_msgWindowScrollBy(slot, value);
        }
    }
    return result;
}

/* Polls the current record: a text slot asks whether the talk has more lines, a window slot whether the window
 * overflows. */
int x2_msgWindowPollMoreText(MsgWindow *window) {
    int pending = 0;
    int current = window->current_index;
    MsgSlot *slot;
    int state;

    if (current < 0) {
        return 0;
    }
    slot = &window->slots[current];
    state = slot->slot_type;
    if (state != MSG_SLOT_TYPE_WINDOW) {
        if (state < MSG_SLOT_TYPE_TIMECODE) {
            if (state == MSG_SLOT_TYPE_TEXT) {
                pending = x2_talkHasMoreLines(slot);
            }
        }
    } else {
        pending = x2_msgWindowOverflows(slot);
    }
    return pending;
}

/* Stores value in the current slot (its frame_color) and returns the slot address minus the offset of the slots in
 * the window (the window itself for slot 0). Without a current slot the original returns the number current * 4; the
 * host returns null there. No caller reads the result. */
void *x2_msgWindowSetFrameColor(MsgWindow *window, int value) {
    int current;
    void *result;

    current = window->current_index;
    result = 0;
    if (current >= 0) {
        MsgSlot *slot = &window->slots[current];
        slot->frame_color = value;
        result = (char *)slot - offsetof(MsgWindow, slots);
    }
    return result;
}
