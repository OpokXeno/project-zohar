#include "common.h"
#include "main/timecode_choice.h"
#include "main/timecode_hms.h"
#include "main/timecode_window.h"
#include "main/timecode_frames.h"
#include "main/msg_slot_core.h"
#include "main/msg_slot_center.h"

/* Timecode helpers of timecode_frames.c and msg_slot_core.c. */

/* Time units, as in timecode_frames.c. */

/* Setup of a timecode started by timecodeStartAtHms (values as timecode_frames.c's TIMECODE_* names). */
#define TIMECODE_BOX_X 0x151 /* x, y, width and height passed to timecodeSetGeometry */
#define TIMECODE_BOX_Y 0x14
#define TIMECODE_BOX_WIDTH 0x96
#define TIMECODE_BOX_HEIGHT 0x23

/* Sets up the editable hours/minutes/seconds timecode panel at its box position, counting from hours/minutes/seconds
 * (30 frames per second); returns 0 while the in-use bit (MSG_SLOT_ACTIVE) is set. */
int x2_timecodeStartAtHms(MsgSlot *state, int hours, int minutes, int seconds) {
    long long frames = (long long)hours * FRAMES_PER_HOUR + (long long)minutes * FRAMES_PER_MINUTE +
                       (long long)seconds * FRAMES_PER_SECOND;

    if (state->flags & MSG_SLOT_ACTIVE) {
        return 0;
    }
    if (!x2_timecodeStartAtFrame(state, frames)) {
        return 0;
    }
    x2_timecodeInit(state);
    x2_timecodeSetGeometry(state, TIMECODE_BOX_X, TIMECODE_BOX_Y, TIMECODE_BOX_WIDTH, TIMECODE_BOX_HEIGHT);
    x2_msgSlotSetZ(state, MSG_SLOT_FRONT_Z);
    x2_timecodeSetFrames(state, frames);
    x2_timecodeStartOpening(state);
    x2_timecodeSetMode(state, TIMECODE_MODE_MSF);
    x2_timecodeSetEditable(state, 1);
    x2_timecodeSetPhase(state, TIMECODE_PHASE_SECONDS);
    return 1;
}

/* Sets the frame count from hours/minutes/seconds/frames at 30 frames per second. */
void x2_timecodeSetHmsf(MsgSlot *state, int hours, int minutes, int seconds, int frames) {
    x2_timecodeSetFrames(state, (long long)hours * FRAMES_PER_HOUR + (long long)minutes * FRAMES_PER_MINUTE +
                                 (long long)seconds * FRAMES_PER_SECOND + frames);
}

/* Forwards its arguments to timecodeSetMode. */
void x2_timecodeSetModeForward(MsgSlot *timecode, int mode) {
    x2_timecodeSetMode(timecode, mode);
}

/* Stores two frame counts: the first from hours/minutes/seconds at 30 frames per second, the second from
 * hours60/minutes60/seconds60 as plain seconds (the per-frame increment). */
void x2_timecodeSetFramePairFromHms(MsgSlot *state, int hours, int minutes, int seconds, int hours60, int minutes60,
                                 int seconds60) {
    x2_timecodeSetFramePair(state,
                         (long long)hours * FRAMES_PER_HOUR + (long long)minutes * FRAMES_PER_MINUTE +
                             (long long)seconds * FRAMES_PER_SECOND,
                         seconds60 + (long long)hours60 * SECONDS_PER_HOUR + (long long)minutes60 * SECONDS_PER_MINUTE);
}
