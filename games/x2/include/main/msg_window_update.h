#ifndef INCLUDE_MAIN_MSG_WINDOW_UPDATE_H
#define INCLUDE_MAIN_MSG_WINDOW_UPDATE_H

/* Functions of src/main/msg_window_update.c that other files call. */

struct MsgSlot;

/* Each function takes a list window slot (MsgSlot of msg_slot_core.h, slot type 2). */
int x2_msgWindowUpdate(struct MsgSlot *window); /* int only for the original's codegen; the result is never set */
void x2_msgWindowPulseStep(struct MsgSlot *window);
void x2_msgWindowDraw(struct MsgSlot *window);
void x2_msgWindowClose(struct MsgSlot *window);
int x2_msgWindowGetItemIndex(struct MsgSlot *window);
int x2_msgWindowScrollBy(struct MsgSlot *window, int delta);
int x2_msgWindowSlideStep(struct MsgSlot *window);
int x2_msgWindowSweepStep(struct MsgSlot *window);
int x2_msgWindowSweepValue(struct MsgSlot *window);
void x2_msgWindowCountItems(struct MsgSlot *window);
void x2_msgWindowUpdateList(struct MsgSlot *window);
void x2_msgWindowSkipEmptyItem(struct MsgSlot *window);
int x2_msgWindowNearestItemOffset(int *unused_table, int index);
int x2_msgWindowNearestFilledIndex(int *counts, int index);
int *x2_msgWindowFindFilledEntry(int *from, int *bound);
void x2_msgWindowSetItemIndex(struct MsgSlot *window, int index);
int x2_msgWindowGetScroll(struct MsgSlot *window);
int x2_msgWindowGetScrollEnd(struct MsgSlot *window);
int x2_msgWindowGetVisibleRows(struct MsgSlot *window);
int x2_msgWindowMoveCursor(struct MsgSlot *window, int delta);
void x2_msgWindowStepCursor(struct MsgSlot *window, int delta);
void x2_msgWindowStepCursorSkipEmpty(struct MsgSlot *window, int delta);

#endif /* INCLUDE_MAIN_MSG_WINDOW_UPDATE_H */
