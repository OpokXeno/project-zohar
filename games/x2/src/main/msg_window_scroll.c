#include "common.h"
#include "shared.h"
#include "main/msg_window_run.h"
#include "main/interp_update.h"
#include "main/talk_script.h"
#include "main/talk_scan.h"
#include "main/effect_request.h"
#include "main/msg_window_update.h"
#include "main/msg_slot_core.h"


void x2_msgEntrySetTalkScanFlag(MsgSlot *entry);
void x2_msgEntryScrollLines(MsgSlot *entry, int value);
void x2_msgEntrySeekToLimit(MsgSlot *entry);

/* Forwards the current slot to msgEntrySetTalkScanFlag (talkSetScanFlag), if there is one. */
void x2_msgWindowStartScan(MsgWindow *window) {
    if (window->current_index >= 0) {
        x2_msgEntrySetTalkScanFlag(&window->slots[window->current_index]);
    }
}

void x2_msgWindowScrollLines(MsgWindow *window, int value) {
    if (window->current_index >= 0) {
        x2_msgEntryScrollLines(&window->slots[window->current_index], value);
    }
}

void x2_msgWindowSeekToLimit(MsgWindow *window) {
    if (window->current_index >= 0) {
        x2_msgEntrySeekToLimit(&window->slots[window->current_index]);
    }
}

void x2_msgWindowSeekToWindowEnd(MsgWindow *window) {
    if (window->current_index >= 0) {
        x2_talkSeekToWindowEnd(&window->slots[window->current_index]);
    }
}

void x2_msgWindowRewindLastTextSlot(MsgWindow *window) {
    int index;

    if (x2_msgWindowFindSlotByState(&index, window, MSG_SLOT_TYPE_TEXT) != 0) {
        x2_interpRewind(&window->slots[index]);
    }
}

void x2_msgWindowSetSetting(MsgWindow *window, int value) {
    if (window->current_index >= 0) {
        x2_talkSetSetting(&window->slots[window->current_index], value);
    }
}

int x2_msgWindowGetCurrentItemIndex(MsgWindow *window) {
    int current = window->current_index;
    if (current < 0) {
        return 0;
    }
    return x2_msgWindowGetItemIndex(&window->slots[current]);
}

void x2_msgWindowMoveSelection(MsgWindow *window, int value) {
    if (window->current_index >= 0) {
        x2_msgWindowMoveCursor(&window->slots[window->current_index], value);
    }
}

void x2_msgWindowCloseLastListSlot(MsgWindow *window) {
    int index;

    if (x2_msgWindowFindSlotByState(&index, window, MSG_SLOT_TYPE_WINDOW) != 0) {
        x2_msgWindowClose(&window->slots[index]);
    }
}

static int msgEntryTestFlags(MsgWindow *window, int index, int mask);

/* Tests mask against the flags of the current record, 0 without one. The helper is a separate function in the
 * original (msgEntryTestFlags, reached by a tail jump) and repeats the current_index test. */
int x2_msgWindowTestCurrentFlags(MsgWindow *window, int mask) {
    int current = window->current_index;

    if (current < 0) {
        return 0;
    }
    return msgEntryTestFlags(window, current, mask);
}

/* Repeats the current_index test of the caller: the original keeps this as its own function, reached by a tail jump. */
static int msgEntryTestFlags(MsgWindow *window, int index, int mask) {
    if (window->current_index < 0) {
        return 0;
    }
    return (window->slots[index].flags & mask) != 0;
}

/* Returns 1 when none of the window's slots is active, 0 otherwise. */
int x2_msgWindowAllInactive(MsgWindow *window) {
    int index;

    for (index = 0; index < MSG_SLOT_COUNT; index++) {
        if ((window->slots[index].flags & MSG_SLOT_ACTIVE) != 0) {
            return 0;
        }
    }
    return 1;
}

/* Classifies the current slot by its type (and, for a timecode, its mode); 0 when none is active. */
int x2_msgWindowCurrentStatus(MsgWindow *window) {
    MsgSlot *entry;
    int current = window->current_index;
    if (current < 0) {
        return MSG_STATUS_NONE;
    }
    entry = &window->slots[current];
    if ((entry->flags & MSG_SLOT_ACTIVE) == 0) {
        return MSG_STATUS_NONE;
    }
    switch (entry->slot_type) {
    case MSG_SLOT_TYPE_WINDOW: return MSG_STATUS_WINDOW;
    case MSG_SLOT_TYPE_TEXT: return MSG_STATUS_TEXT;
    case MSG_SLOT_TYPE_TIMECODE:
        if (entry->u.timecode.mode == 0) {
            return MSG_STATUS_TIMECODE_IDLE;
        }
        if (entry->u.timecode.mode < 0) {
            break;
        } /* negative mode: no status, falls to return 0 */
        if (entry->u.timecode.mode < MSG_TIMECODE_SUB_RUNNING_END) {
            return MSG_STATUS_TIMECODE_RUNNING;
        }
        break;
    case MSG_SLOT_TYPE_ITEM: return MSG_STATUS_ITEM;
    }
    return MSG_STATUS_NONE;
}

/* Sets flag 0x10 of the slot's talk state (talkSetScanFlag). */
void x2_msgEntrySetTalkScanFlag(MsgSlot *entry) {
    x2_talkSetScanFlag(entry);
}

void x2_msgEntryScrollLines(MsgSlot *entry, int value) {
    x2_talkScrollLines(entry, value);
}

void x2_msgEntrySeekToLimit(MsgSlot *entry) {
    x2_talkSeekToLimit(entry);
}

void x2_msgEntryClear(MsgSlot *entry) {
    memset(entry, 0, sizeof(MsgSlot));
    x2_talkStartTextureLoad();
}

/* Queues a slot (msg_state.c passes the slot pointer); forwards it to msgQueueSlot (effect_request.h). */
void x2_msgQueueEntry(MsgSlot *slot) {
    x2_msgQueueSlot(slot);
}

void x2_msgEntryClearEndScript(MsgSlot *entry) {
    memset(entry, 0, sizeof(MsgSlot));
    x2_talkEndTexture();
}
