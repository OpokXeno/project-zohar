#include "common.h"
#include "main/talk_script.h"
#include "main/msg_window_run.h"
#include "main/msg_window_close.h"
#include "main/interp_update.h"
#include "main/text_tag.h"
#include "main/msg_slot_core.h"
#include "main/msg_window_update.h"
#include "main/timecode_window.h"

/* Runs the window's five slots: an active slot goes to msgSlotRun, an inactive current slot re-seeks the last active
 * one. */
void x2_msgWindowRunSlots(MsgWindow *window) {
    MsgSlot *slots = window->slots;
    int index;

    x2_msgWindowCompact(window);
    for (index = 0; index < MSG_SLOT_COUNT; index++) {
        MsgSlot *slot = &slots[index];

        if (!(slot->flags & MSG_SLOT_ACTIVE)) {
            if (index == window->current_index) {
                x2_msgWindowFindLastActive(window);
            }
        } else {
            x2_msgSlotRun(slot);
        }
    }
}

/* Runs one active slot's update and draw pair, chosen by the slot's type. */
void x2_msgSlotRun(MsgSlot *slot) {
    if (!(slot->flags & MSG_SLOT_ACTIVE)) {
        return;
    }
    switch (slot->slot_type) {
    case MSG_SLOT_TYPE_TEXT:
        x2_interpUpdate(slot);
        x2_interpDrawTextSlot(slot);
        break;
    case MSG_SLOT_TYPE_WINDOW:
        x2_msgWindowUpdate(slot);
        x2_msgWindowDraw(slot);
        break;
    case MSG_SLOT_TYPE_TIMECODE:
        x2_timecodeUpdate(slot);
        x2_timecodeSlotDraw(slot);
        break;
    case MSG_SLOT_TYPE_ITEM:
        x2_msgSlotItemTick(slot);
        x2_msgSlotDraw(slot);
        break;
    }
}

void x2_talkEnd(void) {
    x2_msgWindowUnloadBotanXtx();
    x2_talkEndTexture();
}
