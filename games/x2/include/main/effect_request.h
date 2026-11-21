#ifndef INCLUDE_MAIN_EFFECT_REQUEST_H
#define INCLUDE_MAIN_EFFECT_REQUEST_H

#include "main/msg_slot_core.h"

/* Functions of src/main/effect_request.c that other files call. */

#define MSG_SLOT_QUEUE_SIZE MSG_SLOT_COUNT /* slots the queue holds, one per window slot */

/* msgFrameHooks (xgl_render.h): slot 0 holds msgWindowFlush while message slots are pending. */
extern MsgWindow *x2_msgPendingWindow; /* window whose slots msgWindowFlush runs first */
extern MsgSlot *x2_msgSlotQueue[];     /* MSG_SLOT_QUEUE_SIZE slots queued by msgQueueSlot */
extern int x2_msgSlotQueueCount;       /* filled entries of msgSlotQueue */

extern int x2_sellLabelTextOff; /* nonzero hides the sell list's label texts (msg_text_draw.c) */

void x2_msgWindowReset(MsgWindow *window);
void x2_recordUpdatesHold(void);
void x2_msgWindowRequestFlush(MsgWindow *window);
void x2_msgQueueSlot(MsgSlot *slot);
void x2_msgWindowFlush(void);
/* PORT: the flush again in a draw run between two logic frames (x2_StepDrawRun): the text the logic frame queued before
 * its flush, then the slots that it ran, at the part of the logic frame that the picture shows. */
void x2_msgWindowFlushAgain(void);
/* Sends an effect request to recordSetPreset: kind selects the command, value is its strength, arg is forwarded
 * (callers pass a float converted to unsigned). */
void x2_effectRequestToCommand(int bank, unsigned int kind, unsigned int arg, unsigned int value);

#endif /* INCLUDE_MAIN_EFFECT_REQUEST_H */
