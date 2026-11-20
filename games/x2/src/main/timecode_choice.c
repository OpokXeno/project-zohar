#include "common.h"
#include "shared.h"
#include "main/timecode_choice.h"
#include "main/timecode_window.h"
#include "main/timecode_frames.h"
#include "main/msg_slot_center.h"

/* Starts a 4-digit number entry in a timecode slot at a frame count (30 per second); returns 0 while the slot is
 * active. */
int x2_timecodeStartAtFrame(MsgSlot *state, int frame) {
    if (state->flags & MSG_SLOT_ACTIVE) {
        return 0;
    }
    x2_timecodeInit(state);
    x2_timecodeSetGeometry(state, 0xB8, 0xB6, 0x90, 0x54);
    x2_msgSlotSetZ(state, MSG_SLOT_FRONT_Z);
    x2_timecodeSetFrames(state, frame);
    x2_timecodeStartOpening(state);
    x2_timecodeSetMode(state, 0);
    x2_timecodeSetDigits(state, 4);
    x2_timecodeSetEditable(state, 2);
    return 1;
}

void x2_msgChoiceSetIndex(MsgSlot *slot, int index) {
    x2_timecodeSetDigits(slot, index);
}

/* Forwarders of msg_state.c's msgChoice (step is +1 or -1; see timecode_frames.c for the callees). */
void x2_msgChoiceStepSelection(MsgSlot *choice, int step) {
    x2_timecodeStepPhase(choice, step);
}

void x2_msgChoiceStepValue(MsgSlot *choice, int step) {
    x2_timecodeStart(choice, step);
}

long long x2_msgChoiceGetFrames(MsgSlot *choice) {
    return x2_timecodeGetFrames(choice);
}
