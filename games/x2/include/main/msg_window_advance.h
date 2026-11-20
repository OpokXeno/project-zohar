#ifndef INCLUDE_MAIN_MSG_WINDOW_ADVANCE_H
#define INCLUDE_MAIN_MSG_WINDOW_ADVANCE_H

#include "main/msg_slot_core.h"

/* Functions of src/main/msg_window_advance.c that other files call. */

int x2_msgWindowAdvanceCurrent(MsgWindow *window, int value);
int x2_msgWindowPollMoreText(MsgWindow *window);

#endif /* INCLUDE_MAIN_MSG_WINDOW_ADVANCE_H */
