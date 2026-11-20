#ifndef INCLUDE_MAIN_TALK_SCAN_H
#define INCLUDE_MAIN_TALK_SCAN_H

/* Functions of src/main/talk_scan.c that other files call. */

#include "main/msg_slot_core.h"

void x2_talkActivate(void);
/* Helpers of a state 1 (text) slot; they do nothing for another state. */
void x2_talkAdvanceCounter(MsgSlot *slot);
int x2_talkHasMoreLines(MsgSlot *slot);
void x2_talkSetScanFlag(MsgSlot *slot);
void x2_talkScrollLines(MsgSlot *slot, int amount);
void x2_talkSeekToLimit(MsgSlot *slot);
void x2_talkSeekToWindowEnd(MsgSlot *slot);
void x2_talkSetSetting(MsgSlot *slot, int width_limit);
const char *x2_textSkipTwoUnits(const char *text);

#endif /* INCLUDE_MAIN_TALK_SCAN_H */
