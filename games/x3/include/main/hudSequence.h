#ifndef INCLUDE_MAIN_HUDSEQUENCE_H
#define INCLUDE_MAIN_HUDSEQUENCE_H

typedef struct SlotSetRecord {
    int field00;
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

#endif /* INCLUDE_MAIN_HUDSEQUENCE_H */
