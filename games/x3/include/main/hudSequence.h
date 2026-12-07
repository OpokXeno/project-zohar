#ifndef INCLUDE_MAIN_HUDSEQUENCE_H
#define INCLUDE_MAIN_HUDSEQUENCE_H

/* One entry of a command list: the label and the sheet text are pointers to texts, the rest are plain words. */
typedef struct PackCall {
    const char *text;
    const char *sheetText;
    int w8;
    int w12;
    int w16;
    int index;
} PackCall;

/* One line of the action menu: a VPadMenuSlot with the level added (filled by battle_menu.c). */
typedef struct BattleSlotLevelRecord {
    char *name;   /* +0x00 */
    char *help;   /* +0x04 */
    int cost;     /* +0x08 */
    int level;    /* +0x0C */
    int isUsable; /* +0x10 */
} BattleSlotLevelRecord;

typedef struct SlotTail {
    int field00;
    int field04;
} SlotTail;

typedef struct SlotSetRecord {
    const char *field00; /* the text of the slot (the original held its address in a word) */
    int field04;
    int field08;
    int field0C;
    int field10;
    int field14;
    int field18;
    int field1C;
    int field20;
    int field24;
    int field28;
    int field2C;
    int field30;
    int field34;
    SlotTail tail;
} SlotSetRecord;

void x3_mainSequenceStart(void);

int x3_mainGetStatusB(void);

/* Clears the pending flag, then appends callCount pack calls to mode A. */
void x3_packAppendCallsModeA(PackCall *calls, int callCount);

/* Clears the status latch, then appends callCount pack calls to mode B. */
void x3_packAppendCallsModeB(PackCall *calls, int callCount);

/* Copies slotNumber-set record rec into slotNumber 0..3 for modes 1, 2, 3 and 5 and returns 1; other modes return 0. */
int x3_sceneSlotRecordApply(int packMode, SlotSetRecord *rec);

void x3_mainClearPackStateA(void);

/* The state of the battle screen sequence. The original kept it inside a larger block of main globals at +0x5044. The port
 * owns it in hudSequence.c. The E.S. gauge code names two of its words the publish mask (sequenceEnable) and the
 * published count (counterValue). */
typedef struct MainGlobals {
    int sequenceEnable;
    int sequenceFlags;
    int counterValue;
    float counterBoxX;
    float counterBoxY;
    int counterBoxFade;
    int slideInActive;
    int slideInDone;
    int running;
    int listSlideResult;
    int slideInFrames;
    int listSlideFrames;
    int textAlpha;
} MainGlobals;

extern MainGlobals x3_gMainGlobals[1];

#endif /* INCLUDE_MAIN_HUDSEQUENCE_H */
