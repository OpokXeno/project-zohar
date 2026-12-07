/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_LISTCURSOR_H
#define INCLUDE_MAIN_LISTCURSOR_H

s32 x3_listCursorGetRow(ListCursor *decodeCounter);

void x3_listCursorSetWindowStart(ListCursor *decodeCounter, s32 newDecodeStart);

void x3_listCursorSetRow(ListCursor *decodeCounter, s32 newDecodeEnd);

#endif /* INCLUDE_MAIN_LISTCURSOR_H */
