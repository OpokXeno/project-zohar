#ifndef INCLUDE_MAIN_INTERP_TEXT_H
#define INCLUDE_MAIN_INTERP_TEXT_H

#include "main/msg_slot_core.h"

/* Setters of a slot type 1 (text) slot, from src/main/interp_text.c; they do nothing for another slot type. */

void x2_interpSetTextArg(MsgSlot *slot, int index, int value);
void x2_interpSetSpeakerName(MsgSlot *slot, const char *name);
void x2_interpSetOpening(MsgSlot *slot);

#endif /* INCLUDE_MAIN_INTERP_TEXT_H */
