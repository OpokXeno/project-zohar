#ifndef INCLUDE_MAIN_TEXT_BOX_H
#define INCLUDE_MAIN_TEXT_BOX_H

#include "main/cursor_buffer.h"

/* Functions of src/main/text_box.c that other files call. */

/* Element count of a list buffer: capacity bytes in unit_size-byte elements, rounded up; 0 when either is 0. */
int x2_menuListPageCount(ListCursor *cursor);
CursorTextRecord *x2_cursorBufferGetCurrent(void);
void x2_cursorBufferPush(unsigned char *text);
void x2_cursorBufferDeactivateCurrent(void);
int x2_textBoxAnyActive(void);
int x2_textBoxShowPending(void);

#endif /* INCLUDE_MAIN_TEXT_BOX_H */
