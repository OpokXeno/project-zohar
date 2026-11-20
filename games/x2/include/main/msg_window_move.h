#ifndef INCLUDE_MAIN_MSG_WINDOW_MOVE_H
#define INCLUDE_MAIN_MSG_WINDOW_MOVE_H

/* Functions of src/main/msg_window_move.c. */

#include "main/msg_slot_core.h"

void x2_msgWindowMoveCurrent(MsgWindow *window, int x, int y);
void x2_msgWindowResizeCurrent(MsgWindow *window, int x, int y);
void x2_msgWindowResizeCurrentCells(MsgWindow *window, int x, int y);

#endif /* INCLUDE_MAIN_MSG_WINDOW_MOVE_H */
