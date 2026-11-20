#include "common.h"
#include "main/msg_window_run.h"
#include "main/msg_window_move.h"
#include "main/timecode_hms.h"
#include "main/timecode_frames.h"
#include "main/msg_slot_start.h"
#include "main/talk_script.h"
#include "main/msg_text_draw.h"
#include "main/msg_list_slot.h"
#include "main/msg_window_update.h"
#include "main/timecode_window.h"
#include "main/msg_slot_core.h"
#include "main/msg_slot_center.h"
#include "main/ease_step.h"

/* Forwards to timecodeClearAdvance. */
void x2_timecodeClearAdvanceForward(void *object) {
    x2_timecodeClearAdvance(object);
}

/* Forwards to timecodeSplit. */
void x2_timecodeSplitForward(MsgSlot *slot, int *hours, int *minutes, int *seconds, int *frames) {
    x2_timecodeSplit(slot, hours, minutes, seconds, frames);
}

void x2_timecodeSetColorForward(void *object, int value) {
    x2_timecodeSetColor(object, value);
}

void x2_timecodeStartCounterForward(void *record, int value) {
    x2_timecodeStartCounter(record, value);
}

int x2_msgChoiceShowSingle(MsgSlot *first, char *name) {
    return x2_msgItemSlotStart(first, name, 0);
}

/* Geometry (x, y, width, height) and timer of a (re)initialised item or choice slot. */
#define ITEM_SLOT_X 0
#define ITEM_SLOT_Y 30
#define ITEM_SLOT_WIDTH 200
#define ITEM_SLOT_HEIGHT 94
#define ITEM_SLOT_TIMER_FRAMES 0x78

/*
 * Starts a choice slot: unless the slot is already a slot type 4 slot with flag 0x1 set, it is
 * (re)initialised as slot type 4 with a fixed geometry; then the name is stored and the timer started.
 * Returns 0 when the slot was left alone, 1 otherwise.
 */
int x2_msgItemSlotStart(MsgSlot *slot, char *name, int count) {
    int reinit;
    int flag_set;

    flag_set = x2_msgChoiceTestFlags(&slot->flags, MSG_SLOT_ACTIVE);
    if (slot->slot_type != MSG_SLOT_TYPE_ITEM && (flag_set & MSG_SLOT_ACTIVE)) {
        return 0;
    }
    reinit = x2_msgChoiceTestFlags(&slot->flags, MSG_SLOT_CLOSING) | !x2_msgChoiceTestFlags(&slot->flags, MSG_SLOT_ACTIVE);
    if (reinit) {
        x2_msgSlotInitItem(slot);
        x2_msgSlotSetGeometryIfItem(slot, ITEM_SLOT_X, ITEM_SLOT_Y, ITEM_SLOT_WIDTH, ITEM_SLOT_HEIGHT);
        x2_msgSlotSetZ(slot, MSG_SLOT_FRONT_Z);
    }
    x2_msgSlotSetItem(slot, name, count);
    x2_msgSlotSetTimer(slot, ITEM_SLOT_TIMER_FRAMES);
    if (reinit) {
        x2_msgSlotStartOpening(slot);
    } else {
        x2_msgSlotResetCounters(slot);
    }
    return 1;
}

/* Per-state handler of a choice slot: a window slot is closed, a timecode slot runs its handler, an item slot gets flag
 * 0x02 (closing). */
void x2_msgChoiceCloseByState(MsgSlot *slot) {
    switch (slot->slot_type) {
    case MSG_SLOT_TYPE_WINDOW: x2_msgWindowClose(slot); break;
    case MSG_SLOT_TYPE_TIMECODE: x2_timecodeBeginClose(slot); break;
    case MSG_SLOT_TYPE_ITEM:
        x2_msgSlotStartClosing(slot);
        slot = 0; /* dead store: keeps the call from becoming a tail call, as in the original */
        break;
    }
}

/* Positions a slot by its state: sets up the text entry, the window, the timecode or the item geometry. */
void x2_msgSlotPlaceByState(MsgSlot *slot, int x, int y) {
    switch (slot->slot_type) {
    case MSG_SLOT_TYPE_TEXT: x2_msgTextSlotFit(slot, x, y, slot->extent_x, slot->extent_y); break;
    case MSG_SLOT_TYPE_WINDOW: x2_msgListSlotSetGeometry(slot, x, y, slot->extent_x, slot->extent_y); break;
    case MSG_SLOT_TYPE_TIMECODE: x2_timecodeSetGeometry(slot, x, y, slot->extent_x, slot->extent_y); break;
    case MSG_SLOT_TYPE_ITEM:
        x2_msgSlotSetGeometryIfItem(slot, x, y, slot->extent_x, slot->extent_y);
        slot = 0; /* dead store: keeps the call from becoming a tail call, as in the original */
        break;
    }
}

/* Nonzero when any bit of mask is set in *flags; msgChoicePoll passes the choice object's first word. */
int x2_msgChoiceTestFlags(unsigned int *flags, int mask) {
    return (*flags & mask) != 0;
}

/* Maps the state of an active slot to a MSG_STATUS_ code (same classification as msgWindowCurrentStatus,
 * msg_window_scroll.c); a timecode slot also looks at its mode. */
int x2_msgSlotStatus(MsgSlot *slot) {
    int mode;

    if (!(slot->flags & MSG_SLOT_ACTIVE)) {
        return MSG_STATUS_NONE;
    }
    switch (slot->slot_type) {
    case MSG_SLOT_TYPE_TEXT: return MSG_STATUS_TEXT;
    case MSG_SLOT_TYPE_WINDOW: return MSG_STATUS_WINDOW;
    case MSG_SLOT_TYPE_TIMECODE:
        mode = slot->u.timecode.mode;
        if (mode == 0) {
            return MSG_STATUS_TIMECODE_IDLE;
        }
        /* nested ifs instead of one && condition: the original bytes branch twice */
        if (mode >= 0) {
            if (mode < MSG_TIMECODE_SUB_RUNNING_END) {
                return MSG_STATUS_TIMECODE_RUNNING;
            }
        }
        break;
    case MSG_SLOT_TYPE_ITEM: return MSG_STATUS_ITEM;
    }
    return 0;
}

/* The two tag strings formatted into a type 1 text slot (role from msgTextSlotStart). */
extern const char x2_textSlotStylePrefix[40];

/* Starts a type 1 text slot: two text output cursors, then two tag strings formatted into it. */
void x2_msgTextSlotStart(MsgSlot *slot) {
    x2_msgSlotInit(slot, MSG_SLOT_TYPE_TEXT);
    slot->u.text.reveal = slot->u.text.start = x2_textOutputAdvance();
    x2_textFormatWrapped(slot, x2_textSlotStylePrefix);
    slot->u.text.reveal +=
        0x22; /* moves the revealed end on by 0x22 bytes after the first tag string (constant of the original) */
    x2_textFormatWrapped(slot, "$prop1;");
    slot->u.text.reveal += 7;
}

/* Pixels between the slot edge and the text rows, above and below them; and the height of one text row. */
#define TEXT_BUFFER_MARGIN 0x20
#define TEXT_BUFFER_STEP 30

/*
 * In slot type 1: applies the geometry, shows the text from line 1, counts the rows that fit between
 * TEXT_BUFFER_MARGIN pixels below the top and above the bottom, and sets the wrap width (textSlotWrapWidth of the
 * width).
 */
void x2_msgTextSlotFit(MsgSlot *slot, int x, int y, int width, int height) {
    int state;
    int top;

    state = slot->slot_type;
    if (state == MSG_SLOT_TYPE_TEXT) {
        x2_msgSlotSetGeometry(slot, x, y, width, height);
        top = slot->y;
        slot->u.text.first_line = state; /* state is MSG_SLOT_TYPE_TEXT (1) here; the original stores that register */
        slot->u.text.visible_rows =
            x2_textRowsBetween(top + TEXT_BUFFER_MARGIN, top + slot->extent_y - TEXT_BUFFER_MARGIN);
        slot->u.text.width_limit = x2_textSlotWrapWidth(width);
    }
}

/* Forwards to deltaPerStep with the fixed step TEXT_BUFFER_STEP (the same 0x1E step as
 * msg_list_slot.c's msgListRowsBetween). */
int x2_textRowsBetween(int start, int end) {
    return x2_deltaPerStep(start, end, TEXT_BUFFER_STEP);
}

/*
 * In slot type 1: feeds one text input into the slot. A nonzero tag body is kept as the
 * speaker name, the input with its bracket tag skipped is formatted into the
 * slot, and the resulting line count is stored in line_count.
 */
void x2_msgEntryFeedText(MsgSlot *record, const char *input) {
    const char *lookup;
    const char *mapped;

    if (record->slot_type == MSG_SLOT_TYPE_TEXT) {
        lookup = x2_textTagBody(input);
        if (lookup != 0) {
            record->u.text.speaker_name = lookup;
        }
        mapped = x2_textSkipBracketTag(input);
        x2_textFormatWrapped(record, mapped);
        record->u.text.line_count = x2_textLineCount(record);
    }
}

const char x2_textSlotStylePrefix[40] = {11,  25,  2,   13,  2,   36, 120, 120, 48, 44, 51, 48, 59,  36,
                                      114, 117, 98,  121, 122, 50, 51,  44,  50, 49, 59, 36, 114, 117,
                                      98,  121, 121, 45,  50,  59, 0,   0,   0,  0,  0,  0};
