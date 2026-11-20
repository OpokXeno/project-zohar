#ifndef INCLUDE_MAIN_TIMECODE_CHOICE_H
#define INCLUDE_MAIN_TIMECODE_CHOICE_H

#include "main/msg_slot_core.h"

/* Functions of src/main/timecode_choice.c that other files call. */

/* Starts a 4-digit number entry in a timecode slot at a frame count (30 per second); returns 0 while the slot is
 * active. */
int x2_timecodeStartAtFrame(MsgSlot *state, int frame);
/* Stores the choice index (forwards to timecodeSetDigits). */
void x2_msgChoiceSetIndex(MsgSlot *slot, int index);
long long x2_msgChoiceGetFrames(MsgSlot *choice);
void x2_msgChoiceStepSelection(MsgSlot *choice, int step);
void x2_msgChoiceStepValue(MsgSlot *choice, int step);

#endif /* INCLUDE_MAIN_TIMECODE_CHOICE_H */
