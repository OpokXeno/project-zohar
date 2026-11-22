#include "common.h"
#include "main/talk_script.h"
#include "main/msg_window_run.h"
#include "main/msg_window_close.h"
#include "main/interp_update.h"
#include "main/text_tag.h"
#include "main/msg_slot_core.h"
#include "main/msg_window_update.h"
#include "main/timecode_window.h"
#include "main/xgl_thread.h"
#include "x2_step_audit.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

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

/*
 * PORT: the slots between two logic frames. A frame shorter than a logic frame (zstep.h) runs the
 * slots' updates once per logic frame, in the render step of the picture that holds its start, and
 * draws the slots in every picture of it. A picture at the part r below 1 of the logic frame
 * (x2_StepShown) shows what moves on its way from the value that the logic frame before drew to
 * the logic frame's: the open and close of the frame (open_counter, the scale of
 * x2_msgSlotOpenScale) and the fade of an item slot (x2_msgSlotFadeScale), the scroll of a text
 * slot, the slide of a list, the sweep of its cursor bar and the pulse of the bar's alpha, the roll of
 * the digit that a number entry box turns and the glide of its cursor between two digits. Across
 * the end of an opening or a closing the pictures keep the phase that the logic frame before drew,
 * so the frame grows to its full size or shrinks to nothing on the way. A slot that the logic frame
 * before did not draw, or whose values other code wrote since, shows the logic frame's values. The
 * revealed text, the page cursor's bob, the entry boxes' digit values and blinks change by whole
 * steps and stay with the logic frame. The values are put in for the draw and given back after it, each
 * only while it still holds the value put in. A draw run (x2_StepDrawRun) draws the slots that the
 * logic frame ran again (x2_msgSlotsDrawAgain).
 */
#define MSG_SHOW_SLOTS (2 * MSG_SLOT_COUNT)
#define MSG_SHOW_FIELDS 3
#define MSG_SHOW_PHASES (MSG_SLOT_OPENING | MSG_SLOT_CLOSING | MSG_SLOT_OPEN)

typedef struct MsgSlotShow {
    MsgSlot *slot;
    int type;
    int started;              /* the values have a start in the logic frame before */
    int active;               /* the draw in progress shows values between two logic frames */
    unsigned int flagsBefore; /* the flags before the update */
    unsigned int flagsAfter;  /* the flags the update left */
    unsigned int flagsPut;    /* the flags put in for the draw */
    float counterFrom;        /* open_counter */
    float counterLogic;
    float counterShown; /* what the last picture showed */
    float fadeFrom;     /* u.item.pending */
    float fadeLogic;
    float fadeShown;
    int fieldFrom[MSG_SHOW_FIELDS];
    int fieldLogic[MSG_SHOW_FIELDS];
    int fieldPut[MSG_SHOW_FIELDS];
    int fieldShown[MSG_SHOW_FIELDS];
    float shownPart;
} MsgSlotShow;

static MsgSlotShow msgShows[MSG_SHOW_SLOTS];
static MsgSlotShow msgShowsBefore[MSG_SHOW_SLOTS];
static int msgShowCount;
static int msgShowCountBefore;
static uint64_t msgShowFrame;       /* the logic frame, plus one, whose flush ran the slots of msgShows */
static uint64_t msgShowFrameBefore; /* the same for msgShowsBefore */
static const MsgSlotShow *msgShowDrawing;
static int msgShowTalkActive;
static unsigned int msgShowChecks;

/* The values of a slot type that move between two logic frames, besides the open counter. */
static int msgShowFieldCount(const MsgSlot *slot) {
    switch (slot->slot_type) {
    case MSG_SLOT_TYPE_TEXT: return 1;
    case MSG_SLOT_TYPE_WINDOW: return 3;
    case MSG_SLOT_TYPE_TIMECODE: return 2;
    default: return 0;
    }
}

static int *msgShowField(MsgSlot *slot, int index) {
    if (slot->slot_type == MSG_SLOT_TYPE_TEXT) {
        return &slot->u.text.scroll_y;
    }
    if (slot->slot_type == MSG_SLOT_TYPE_TIMECODE) {
        return index == 0 ? &slot->u.timecode.roll_angle : &slot->u.timecode.cursor_x;
    }
    switch (index) {
    case 0: return &slot->u.list.slide_pos;
    case 1: return &slot->u.list.sweep_value;
    default: return &slot->u.list.pulse_value;
    }
}

static float msgShowFade(const MsgSlot *slot) {
    return slot->slot_type == MSG_SLOT_TYPE_ITEM ? (float)slot->u.item.pending : 0.0f;
}

/* The pose check (X2_STEP_POSE): the last picture of a logic frame shows the slots as the logic frame left them. */
static void msgShowAudit(void) {
    int i;
    int f;

    for (i = 0; i < msgShowCountBefore; i++) {
        const MsgSlotShow *show = &msgShowsBefore[i];
        float apart = fabsf(show->counterShown - show->counterLogic) + fabsf(show->fadeShown - show->fadeLogic);

        for (f = 0; f < MSG_SHOW_FIELDS; f++) {
            apart += (float)abs(show->fieldShown[f] - show->fieldLogic[f]);
        }
        if (apart != 0.0f) {
            x2_step_pose_mismatch(X2_STEP_POSE_INTERFACE, 1000 + i, msgShowFrameBefore - 1, show->shownPart, apart,
                                  0.0f);
        }
        x2_step_pose_count(X2_STEP_POSE_INTERFACE, ++msgShowChecks);
    }
}

/* Before a slot's update in the logic frame's flush: the slot's record and the start of its values. */
static MsgSlotShow *msgShowBegin(MsgSlot *slot) {
    const uint64_t frame = x2_xglStepPictureLogicFrame() + 1;
    const MsgSlotShow *before = 0;
    MsgSlotShow *show;
    int i;

    if (frame != msgShowFrame) {
        memcpy(msgShowsBefore, msgShows, sizeof(msgShows));
        msgShowCountBefore = msgShowCount;
        msgShowFrameBefore = msgShowFrame;
        msgShowCount = 0;
        msgShowFrame = frame;
        if (x2_step_pose() && !x2_step_freeze() && msgShowFrameBefore + 1 == frame) {
            msgShowAudit();
        }
    }
    if (msgShowCount >= MSG_SHOW_SLOTS) {
        return 0;
    }
    show = &msgShows[msgShowCount++];
    memset(show, 0, sizeof(*show));
    show->slot = slot;
    show->type = slot->slot_type;
    show->flagsBefore = slot->flags;
    if (msgShowFrameBefore + 1 == frame) {
        for (i = 0; i < msgShowCountBefore; i++) {
            if (msgShowsBefore[i].slot == slot && msgShowsBefore[i].type == slot->slot_type) {
                before = &msgShowsBefore[i];
            }
        }
    }
    show->counterFrom = (float)slot->open_counter;
    show->fadeFrom = msgShowFade(slot);
    show->started = before != 0 && before->counterLogic == show->counterFrom && before->fadeLogic == show->fadeFrom;
    for (i = 0; i < msgShowFieldCount(slot); i++) {
        show->fieldFrom[i] = *msgShowField(slot, i);
        if (before == 0 || before->fieldLogic[i] != show->fieldFrom[i]) {
            show->started = 0;
        }
    }
    return show;
}

/* After the update: the logic frame's values. */
static void msgShowMoved(MsgSlotShow *show) {
    int i;

    if (show == 0) {
        return;
    }
    show->counterLogic = (float)show->slot->open_counter;
    show->fadeLogic = msgShowFade(show->slot);
    for (i = 0; i < msgShowFieldCount(show->slot); i++) {
        show->fieldLogic[i] = *msgShowField(show->slot, i);
    }
}

/* Puts in the values of the picture for the slot's draw. */
static void msgShowPut(MsgSlotShow *show) {
    const float r = x2_StepShown;
    MsgSlot *slot;
    int i;

    if (show == 0) {
        return;
    }
    slot = show->slot;
    show->active = show->started && r < 1.0f && zstep_active();
    show->shownPart = r;
    show->counterShown = show->counterLogic;
    show->fadeShown = show->fadeLogic;
    for (i = 0; i < MSG_SHOW_FIELDS; i++) {
        show->fieldShown[i] = show->fieldLogic[i];
    }
    msgShowDrawing = show;
    if (!show->active) {
        return;
    }
    show->counterShown = show->counterFrom + (show->counterLogic - show->counterFrom) * r;
    show->fadeShown = show->fadeFrom + (show->fadeLogic - show->fadeFrom) * r;
    for (i = 0; i < msgShowFieldCount(slot); i++) {
        show->fieldPut[i] =
            (int)floorf((float)show->fieldFrom[i] + (float)(show->fieldLogic[i] - show->fieldFrom[i]) * r + 0.5f);
        show->fieldShown[i] = show->fieldPut[i];
        *msgShowField(slot, i) = show->fieldPut[i];
    }
    /* An opening or a closing that ended in this logic frame: its last part is drawn in the phase it had. */
    show->flagsPut = slot->flags;
    if (((show->flagsBefore ^ slot->flags) & MSG_SHOW_PHASES) &&
        (show->flagsBefore & (MSG_SLOT_OPENING | MSG_SLOT_CLOSING))) {
        show->flagsPut = show->flagsBefore;
        slot->flags = show->flagsBefore;
    }
}

/* Gives back the logic frame's values after the draw. */
static void msgShowTake(MsgSlotShow *show) {
    MsgSlot *slot;
    int i;

    msgShowDrawing = 0;
    if (show == 0 || !show->active) {
        return;
    }
    show->active = 0;
    slot = show->slot;
    for (i = 0; i < msgShowFieldCount(slot); i++) {
        if (*msgShowField(slot, i) == show->fieldPut[i]) {
            *msgShowField(slot, i) = show->fieldLogic[i];
        }
    }
    if (slot->flags == show->flagsPut && show->flagsPut == show->flagsBefore) {
        slot->flags = show->flagsAfter;
    }
}

float x2_msgSlotOpenScale(const MsgSlot *slot) {
    if (msgShowDrawing != 0 && msgShowDrawing->active && msgShowDrawing->slot == slot) {
        return msgShowDrawing->counterShown * 0.08f;
    }
    return slot->open_counter * 0.08f;
}

float x2_msgSlotFadeScale(const MsgSlot *slot) {
    if (msgShowDrawing != 0 && msgShowDrawing->active && msgShowDrawing->slot == slot) {
        return msgShowDrawing->fadeShown * 0.08f;
    }
    return slot->u.item.pending * 0.08f;
}

/* The draw of a slot, chosen by its type. */
static void msgSlotDraw(MsgSlot *slot) {
    switch (slot->slot_type) {
    case MSG_SLOT_TYPE_TEXT: x2_interpDrawTextSlot(slot); break;
    case MSG_SLOT_TYPE_WINDOW: x2_msgWindowDraw(slot); break;
    case MSG_SLOT_TYPE_TIMECODE: x2_timecodeSlotDraw(slot); break;
    case MSG_SLOT_TYPE_ITEM: x2_msgSlotDraw(slot); break;
    }
}

void x2_msgSlotsKeepTalk(void) {
    msgShowTalkActive = x2_talkActive;
}

void x2_msgSlotsDrawAgain(void) {
    const uint64_t frame = x2_xglStepPictureLogicFrame() + 1;
    const int talkActive = x2_talkActive;
    int i;

    if (frame != msgShowFrame) {
        return;
    }
    x2_talkActive = msgShowTalkActive;
    for (i = 0; i < msgShowCount; i++) {
        MsgSlotShow *show = &msgShows[i];

        if (show->slot->slot_type != show->type) {
            continue;
        }
        msgShowPut(show);
        msgSlotDraw(show->slot);
        msgShowTake(show);
    }
    x2_talkActive = talkActive;
}

/* Runs one active slot's update and draw pair, chosen by the slot's type.
 * PORT: the update and the draw of the original's pair run one after the other here, with the slot's values of the
 * picture put in for the draw. */
void x2_msgSlotRun(MsgSlot *slot) {
    MsgSlotShow *show;

    if (!(slot->flags & MSG_SLOT_ACTIVE)) {
        return;
    }
    show = msgShowBegin(slot);
    switch (slot->slot_type) {
    case MSG_SLOT_TYPE_TEXT: x2_interpUpdate(slot); break;
    case MSG_SLOT_TYPE_WINDOW: x2_msgWindowUpdate(slot); break;
    case MSG_SLOT_TYPE_TIMECODE: x2_timecodeUpdate(slot); break;
    case MSG_SLOT_TYPE_ITEM: x2_msgSlotItemTick(slot); break;
    }
    msgShowMoved(show);
    if (show != 0) {
        show->flagsAfter = slot->flags;
    }
    msgShowPut(show);
    msgSlotDraw(slot);
    msgShowTake(show);
}

void x2_talkEnd(void) {
    x2_msgWindowUnloadBotanXtx();
    x2_talkEndTexture();
}
