#include "common.h"
#include "main/msg_window_slot.h"
#include "main/msg_slot_core.h"
#include "main/talk_scan.h"
#include "main/interp_text.h"

/* Sets text argument `first` (1 to 10) of the current slot to the value `second`, if there is a current slot. */
void x2_msgWindowSetCurrentSlot(MsgWindow *window, int first, int second) {
    int current;

    current = window->current_index;
    if (current >= 0) {
        x2_interpSetTextArg(&window->slots[current], first, second);
    }
}

/* Sets the speaker name of the current text slot, if any. */
void x2_msgWindowSetCurrentFirstSlot(MsgWindow *window, const char *name) {
    int current;
    MsgSlot *slot;

    current = window->current_index;
    if (current >= 0) {
        slot = &window->slots[current];
        x2_interpSetSpeakerName(slot, name);
    }
}

/* Close step of the message window, called from msgQueueClose (main/msg_state.c). */
void x2_msgWindowActivateTalk(void) {
    x2_talkActivate();
}
