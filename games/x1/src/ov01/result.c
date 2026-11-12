/*
 * OV01 original TU 12: 0x00a2c9b8..0x00a2c9f8 (4 functions)
 */
#include "common.h"
#include "x1_run_report.h"

extern void x1_SeisanInit(void);
/* src/ov01/cmd.c: ends a battle message that is still open. */
extern void x1_battleMsgEnd(void);
/*
 * Returns nonzero while the settlement (seisan) screen is still running
 * (SeisanWork byte +0x01 is not 0xff).
 */
extern int x1_SeisanMain(void);

void x1_resultProcInit(void) {
    x1_run_report_battle_event(X1_BATTLE_EVENT_SETTLEMENT, 0, 0, 0);
    /* The settlement lays its records over the battle windows' (see x1_battleMsgEnd). */
    x1_battleMsgEnd();
    x1_SeisanInit();
}

/* Runs the settlement screen and returns nonzero while it runs; entryPhase90 advances to entryPhase100 once this
 * returns 0. */
int x1_resultProc(void) {
    return x1_SeisanMain();
}

void x1_resultDisp(void) {}

void x1_resultBackDisp(void) {}
