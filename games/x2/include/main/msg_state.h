#ifndef INCLUDE_MAIN_MSG_STATE_H
#define INCLUDE_MAIN_MSG_STATE_H

/* Functions of src/main/msg_state.c that other files call. */

/* Flag bits of a message slot (msgSlotFlags, msgSlotTestCurrent). */
#define MSG_SLOT_NO_CIRCLE 0x1      /* CIRCLE does not advance the window */
#define MSG_SLOT_KEEP_GAME_FLAG 0x4 /* closing the slot leaves the game flag set (msgGameFlagClearUnlessKept) */
#define MSG_SLOT_CROSS_CLOSES 0x40  /* CROSS closes the slot */

/* Flag bits of the message window (msgWindowTestCurrentFlags). */
#define MSG_WINDOW_OPENING 0x4   /* the window is opening (the MSG_SLOT_OPENING bit); CROSS cannot close it */
#define MSG_WINDOW_SCANNING 0x10 /* the text is still being scanned (INTERP_FLAG_SCAN); CIRCLE shows the rest at once  \
                                  */
/* msgWindowBusy's mask: the closing bit (0x2, MSG_SLOT_CLOSING), opening or scanning. */
#define MSG_WINDOW_BUSY (0x2 | MSG_WINDOW_OPENING | MSG_WINDOW_SCANNING)

/* Flag bit of the choice object (msgChoiceTestFlags): a choice is open. */
#define MSG_CHOICE_OPEN 0x8

unsigned int x2_msgWindowInUse(void);
void x2_msgChoiceOpen(int frame, int second);
int x2_msgChoicePoll(void);
int x2_msgPollSelect(void);
void x2_msgPanelShow(int first, int second);
void x2_msgResetAll(void);
void x2_msgStateReset(void);
int x2_msgWindowBusy(void);
void x2_msgWindowCloseForTalk(void);
int x2_msgSlotTestCurrent(int mask);
int x2_msgSlotCurrent(void);
void x2_msgGameFlagClearUnlessKept(void);
int x2_msgWindowHasMore(void);
void x2_msgUpdateTimed(void);
void x2_msgQueueClose(void);
void x2_msgPanelSetTimecode(int hours, int minutes, int seconds, int frames);
void x2_msgPanelOpen(void);
void x2_msgPanelClear(void);
void x2_msgPanelShowDefault(void);
void x2_msgBegin(void);
void x2_msgChoiceShowPair(char *name, int count);
void x2_msgSetCurrentText(char *text);
void x2_msgSlotSet(int index, int value);
void x2_msgWindowOpenText(char *text);
void x2_msgWindowSetScriptText(const char *text);
void x2_msgWindowSetSlot(int slot, int value);

#endif /* INCLUDE_MAIN_MSG_STATE_H */
