#ifndef INCLUDE_MAIN_MSG_WINDOW_CLOSE_H
#define INCLUDE_MAIN_MSG_WINDOW_CLOSE_H

#include "main/msg_slot_core.h"

/* Functions of src/main/msg_window_close.c that other files call. */

int x2_msgWindowGetFirstWord(MsgWindow *window);
void x2_msgWindowCloseCurrent(MsgWindow *window);
void x2_msgWindowFindLastActive(MsgWindow *window);
void x2_msgWindowCompact(MsgWindow *window);
void x2_msgWindowStartClosingSlot(MsgWindow *window, int index);
void x2_msgWindowCloseAll(MsgWindow *window);

#endif /* INCLUDE_MAIN_MSG_WINDOW_CLOSE_H */
