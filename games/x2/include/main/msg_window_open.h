#ifndef INCLUDE_MAIN_MSG_WINDOW_OPEN_H
#define INCLUDE_MAIN_MSG_WINDOW_OPEN_H

#include "main/msg_slot_core.h"

/* Functions of src/main/msg_window_open.c that other files call. */

int x2_msgWindowOpenNextSlot(MsgWindow *window);
void x2_msgWindowSetCurrentText(MsgWindow *window, char *text);
void x2_msgWindowBindCurrentItems(MsgWindow *window, char **source, int *costs, int *counts, int *debt);

#endif /* INCLUDE_MAIN_MSG_WINDOW_OPEN_H */
