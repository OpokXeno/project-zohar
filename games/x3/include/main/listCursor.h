/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_LISTCURSOR_H
#define INCLUDE_MAIN_LISTCURSOR_H

#include "shared.h"

/* The cursor of a list with a window of rows: the position in the list, the first row of the window and the row of
 * the cursor inside it. */
typedef struct ListCursor {
    /* 0x00 */ s32 movedPending; /* set while a step moves the cursor; system sound 1 plays when still set at the end of
                                    the step */
    /* 0x04 */ s32 position;
    /* 0x08 */ s32 lastItemIndex;
    /* 0x0C */ s32 windowStart;
    /* 0x10 */ s32 cursorRow;
    /* 0x14 */ s32 lastRowIndex;
    /* 0x18 */ s32 positionSaved;
    /* 0x1C */ s32 buttonPair;
    /* 0x20 */ s32 pageJumpSource;
    /* 0x24 */ s8 wrapMode;
} ListCursor;

void x3_listCursorClear(ListCursor *cursor);
void x3_listCursorSetWrapMode(ListCursor *cursor, s8 value);
s32 x3_listCursorGetPosition(ListCursor *cursor);
s32 x3_listCursorGetRow(ListCursor *cursor);
s32 x3_listCursorGetWindowStart(ListCursor *cursor);
void x3_listCursorSetButtonPair(ListCursor *cursor, s8 value);
void x3_listCursorSetPageJumpSource(ListCursor *cursor, s8 value);
void x3_listCursorSetPosition(ListCursor *cursor, s32 newPosition);
void x3_listCursorSetItemCount(ListCursor *cursor, s32 newItemCount);
void x3_listCursorSet(ListCursor *cursor, s32 newWindowStart, s32 newRow, s32 newWindowSize);
void x3_listCursorSetWindowStart(ListCursor *cursor, s32 newWindowStart);
void x3_listCursorSetRow(ListCursor *cursor, s32 newRow);
void x3_listCursorSetWindowSize(ListCursor *cursor, s32 newWindowSize);
s32 x3_listCursorUpdate(ListCursor *cursor);
void x3_listCursorStep(ListCursor *counter);

#endif /* INCLUDE_MAIN_LISTCURSOR_H */
