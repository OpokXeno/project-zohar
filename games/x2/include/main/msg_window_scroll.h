#ifndef INCLUDE_MAIN_MSG_WINDOW_SCROLL_H
#define INCLUDE_MAIN_MSG_WINDOW_SCROLL_H

#include "main/msg_slot_core.h"

/* Functions of src/main/msg_window_scroll.c that other files call. */

void x2_msgWindowStartScan(MsgWindow *window);
void x2_msgWindowSeekToWindowEnd(MsgWindow *window);
int x2_msgWindowGetCurrentItemIndex(MsgWindow *window);
void x2_msgWindowMoveSelection(MsgWindow *window, int value);
int x2_msgWindowTestCurrentFlags(MsgWindow *window, int mask);
int x2_msgWindowCurrentStatus(MsgWindow *window);
void x2_msgEntryClear(MsgSlot *entry);
void x2_msgQueueEntry(MsgSlot *slot);

#endif /* INCLUDE_MAIN_MSG_WINDOW_SCROLL_H */
