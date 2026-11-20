#ifndef INCLUDE_MAIN_MSG_SLOT_START_H
#define INCLUDE_MAIN_MSG_SLOT_START_H

#include "main/msg_slot_core.h"

/* Functions of src/main/msg_slot_start.c that other files call. */

/* Sets the geometry of a state 1 (text) slot and the text rows and wrap width that follow from it. */
void x2_msgTextSlotFit(MsgSlot *slot, int x, int y, int width, int height);
/* Feeds one text input (a text pointer) into a state 1 (text) slot. */
void x2_msgEntryFeedText(MsgSlot *slot, const char *input);
/* Starts a type 1 text slot. */
void x2_msgTextSlotStart(MsgSlot *slot);
/* Starts a choice slot; returns 0 when the slot was left alone, 1 otherwise. */
int x2_msgItemSlotStart(MsgSlot *slot, char *name, int count);
int x2_msgChoiceShowSingle(MsgSlot *first, char *name);
void x2_msgChoiceCloseByState(MsgSlot *slot);
void x2_msgSlotPlaceByState(MsgSlot *slot, int x, int y);
int x2_msgSlotStatus(MsgSlot *slot);
int x2_textRowsBetween(int start, int end);
/* Nonzero when any bit of mask is set in *flags. */
int x2_msgChoiceTestFlags(unsigned int *flags, int mask);

#endif /* INCLUDE_MAIN_MSG_SLOT_START_H */
