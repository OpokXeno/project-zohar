#ifndef INCLUDE_MAIN_TALK_TEXT_BOX_H
#define INCLUDE_MAIN_TALK_TEXT_BOX_H

#include "main/msg_slot_core.h"

/* Functions of src/main/talk_text_box.c. The talk text box is a MsgSlot (msg_slot_core.h): x/y/z are the slot origin
 * and depth, u.text.start the panel height test, u.text.reveal the text, u.text.speaker_name the name plate and
 * u.text.args the text arguments. talkGetBoxLayoutX reads u.timecode.cursor_x (its caller draws a timecode slot). */

int x2_talkGetBoxLayoutX(MsgSlot *box);
int x2_talkGetBoxLayoutY(MsgSlot *box);
void x2_talkDrawTextBox(MsgSlot *box);

#endif /* INCLUDE_MAIN_TALK_TEXT_BOX_H */
