#ifndef INCLUDE_MAIN_TALK_SPEAKER_NAME_H
#define INCLUDE_MAIN_TALK_SPEAKER_NAME_H

#include "main/msg_slot_core.h"

/* Functions of src/main/talk_speaker_name.c that other files call. */

void x2_talkStashPrefix(MsgSlot *box);
void x2_talkRestorePrefix(MsgSlot *box);
void x2_talkCopySpeakerName(unsigned char *buffer, MsgSlot *box);

#endif /* INCLUDE_MAIN_TALK_SPEAKER_NAME_H */
