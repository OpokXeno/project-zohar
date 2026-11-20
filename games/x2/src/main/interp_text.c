#include "common.h"
#include "main/interp_text.h"

/* Sets text argument index (1 to 10) of a slot type 1 (text) slot. */
void x2_interpSetTextArg(MsgSlot *slot, int index, int value) {
    if (slot->slot_type == MSG_SLOT_TYPE_TEXT && (unsigned int)(index - 1) < 10) {
        slot->u.text.args[index - 1] = value;
    }
}

/* Sets the speaker name of a slot type 1 (text) slot. */
void x2_interpSetSpeakerName(MsgSlot *slot, const char *name) {
    if (slot->slot_type == MSG_SLOT_TYPE_TEXT) {
        slot->u.text.speaker_name = name;
    }
}

/* Marks a slot type 1 (text) slot as opening: clears the closing bit, sets the opening bit. */
void x2_interpSetOpening(MsgSlot *slot) {
    if (slot->slot_type == MSG_SLOT_TYPE_TEXT) {
        slot->flags = (slot->flags & ~MSG_SLOT_CLOSING) | MSG_SLOT_OPENING;
    }
}
