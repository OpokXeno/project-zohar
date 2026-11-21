#ifndef INCLUDE_MAIN_INTERP_UPDATE_H
#define INCLUDE_MAIN_INTERP_UPDATE_H

#include "shared.h"
#include "main/msg_slot_core.h"

/* Functions of src/main/interp_update.c: the slot type 1 (text) slot (MsgSlot of msg_slot_core.h, body MsgSlotText). */

/* Flag bits of MsgSlot.flags of a text slot beyond the phase bits shared with MSG_SLOT_* (msg_slot_core.h). */
#define INTERP_OPEN_FRAMES 12 /* frames the opening phase (flag 0x4) lasts before the slot is open */
#define INTERP_ANGLE_END 180  /* degrees at which the cosine ease reaches its end value */

void x2_interpUpdate(MsgSlot *slot);
int x2_interpAdvanceCursor(MsgSlot *slot);
void x2_interpDrawTextSlot(MsgSlot *slot);
void x2_interpRewind(MsgSlot *slot);
void x2_interpSetPending(MsgSlot *slot, int value);
int x2_interpScrollBy(MsgSlot *slot, int advance);
int x2_interpStepCosine(MsgSlot *slot);

#endif /* INCLUDE_MAIN_INTERP_UPDATE_H */
