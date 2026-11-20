#ifndef INCLUDE_MAIN_TIMECODE_WINDOW_H
#define INCLUDE_MAIN_TIMECODE_WINDOW_H

#include "shared.h"
#include "main/msg_slot_core.h"

/* Functions of src/main/timecode_window.c that other files call. */

#define TIMECODE_OPEN_FRAMES 12 /* frames of the opening and closing animation */
#define TIMECODE_ANGLE_END 180  /* the cursor and roll angles run 0..180 degrees */
#define TIMECODE_COUNTER_WRAP 20
#define TIMECODE_COLOR_INIT 0xA8A8A8
/* Modes of the stepper (same numbering as the TextEntry kinds of main/msg_text_draw.c). */
/* Field codes of MsgSlotTimecode.selected: see TIMECODE_PHASE_* in msg_slot_core.h. */
#define TIMECODE_INDEX_MAX 9     /* digits runs 1..9 */
#define TIMECODE_FIELD_PIXELS 75 /* pixels per field step in modes 1 and 2 */
#define TIMECODE_WIDTH_BASE 0x54 /* mode 0 box width: base plus TIMECODE_PHASE_PIXELS per digit after the first */
#define TIMECODE_WIDTH_MIN 0xAA
#define TIMECODE_WIDTH_TIME 150 /* box width of modes 1 and 2 */

/* Each function takes a timecode slot (MsgSlot of msg_slot_core.h, state 3; its body is MsgSlotTimecode). */
void x2_timecodeInit(MsgSlot *slot);
void x2_timecodeSetGeometry(MsgSlot *slot, int first_value, int second_value, int third_value, int fourth_value);
void x2_timecodeStartOpening(MsgSlot *slot);
int x2_timecodeUpdate(
    MsgSlot *slot); /* int only to keep the last call from becoming a tail jump; the result is never set */
void x2_timecodeAdvance(MsgSlot *slot);
void x2_timecodeUpdateSelection(MsgSlot *slot);
int x2_timecodeStepRollAngle(MsgSlot *slot);
int x2_timecodeStepCursorAngle(MsgSlot *slot);
void x2_timecodeValidateSelection(MsgSlot *slot);
void x2_timecodeStepCounter(MsgSlot *slot);
int x2_timecodeCursorX(MsgSlot *slot);
void x2_timecodeCursorEnds(MsgSlot *slot, int *low,
                        int *high);  /* pixel range of the cursor between the previous and selected digit */
int x2_timecodeSlotDraw(MsgSlot *slot); /* flag-driven draw dispatch; the result is never used */
void x2_timecodeBeginClose(MsgSlot *slot);
void x2_timecodeSetEditable(MsgSlot *slot, int value);
void x2_timecodeSetMode(MsgSlot *slot, int mode);
void x2_timecodeSetDigits(MsgSlot *slot, int index);
void x2_timecodeFitBoxWidth(MsgSlot *slot);
void x2_timecodeCenterSlot(MsgSlot *slot);
void x2_timecodeEnableSelection(MsgSlot *slot);

#endif /* INCLUDE_MAIN_TIMECODE_WINDOW_H */
