#ifndef INCLUDE_MAIN_MSG_WINDOW_RUN_H
#define INCLUDE_MAIN_MSG_WINDOW_RUN_H

#include "main/msg_slot_core.h"

/* Functions of src/main/msg_window_run.c that other files call. */

/* Status codes msgWindowCurrentStatus (msg_window_scroll.c) and msgSlotStatus (msg_slot_start.c)
 * report for a slot. */
#define MSG_STATUS_NONE 0
#define MSG_STATUS_TEXT 1
#define MSG_STATUS_WINDOW 2
#define MSG_STATUS_TIMECODE_IDLE 3
#define MSG_STATUS_TIMECODE_RUNNING 4
#define MSG_STATUS_ITEM 5
/* A timecode slot (slot type 3) reports idle at mode 0 (MsgSlotTimecode.mode) and running for modes 1 up to (not
 * including) this value. */
#define MSG_TIMECODE_SUB_RUNNING_END 3

void x2_msgWindowRunSlots(MsgWindow *window);
void x2_msgSlotRun(MsgSlot *slot);
/* PORT: the scale of a slot's frame while it opens or closes (open_counter * 0.08) and of an item slot's fade
 * (u.item.pending * 0.08), at the part of the logic frame that the picture shows (msg_window_run.c). */
float x2_msgSlotOpenScale(const MsgSlot *slot);
float x2_msgSlotFadeScale(const MsgSlot *slot);
/* PORT: keeps the page cursor's switch of the logic frame's flush, and draws the slots that the logic frame's flush
 * ran again in a draw run between two logic frames (x2_StepDrawRun). */
void x2_msgSlotsKeepTalk(void);
void x2_msgSlotsDrawAgain(void);
/* Unloads the botan XTX, then ends the talk script. */
void x2_talkEnd(void);

#endif /* INCLUDE_MAIN_MSG_WINDOW_RUN_H */
