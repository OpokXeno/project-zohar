#ifndef INCLUDE_MAIN_MSG_SLOT_CENTER_H
#define INCLUDE_MAIN_MSG_SLOT_CENTER_H

/* Functions of src/main/msg_slot_center.c that other files call. */

#include "main/msg_slot_core.h"

int x2_msgSlotCenterX(MsgSlot *record);
int x2_msgSlotCenterY(MsgSlot *record);
void x2_msgSlotSetZ(MsgSlot *record, int value);
void x2_grControlPointBlend(int *out_x, int *out_y, float fraction);
void x2_grControlPointSet(int index, int x, int y);
int x2_textIsValueEscape(const char *text);
int x2_textIsSpace(const char *text);
int x2_textIsLineBreak(const char *text);
const char *x2_textSkipLineBreak(const char *text);

#endif /* INCLUDE_MAIN_MSG_SLOT_CENTER_H */
