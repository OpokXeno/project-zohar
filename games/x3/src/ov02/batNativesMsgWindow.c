/*
 * Battle overlay original TU 34: 0x00a8d0f8..0x00a8d218 (5 functions)
 */
#include "common.h"
#include "main/sb_natives.h"
#include "shared.h"
#include "main/battle_shared.h"

#include "main/pad_data.h"
#include "main/battleHudWidgets.h"

int x3_battleMessageIsOpen(void);

/* Script native msgWait: sets the busy flag while the tutorial message window is open and Circle is not pressed. */
int x3_batMsgWait(SbThread *thread, int *busyFlag) {
    if (x3_battleMessageIsOpen() != 0 && !(x3_PadData[0].directionPressed & PAD_CIRCLE)) {
        *busyFlag = 1;
    }
    return 1;
}

void x3_battleMessageClose(void);

/* Script native msgClose: closes the tutorial message window (battleMessageClose) and returns 1. */
int x3_batMsgClose(SbThread *call, int *status) {
    x3_battleMessageClose();
    return 1;
}

/* Script native tutorial: returns the thread slot of the VM that was saved, or -1 when none is saved. */
int x3_batTutorial(SbThread *call, int *status) {
    if (!(x3_gBattleRequest.battleFlags & BATTLE_REQUEST_SLOT_SAVED)) {
        return -1;
    }
    return x3_gBattleRequest.enemySlot;
}


/* Script native showCursor: sets the cursor origin of the message window from arguments 1 (x) and 2 (y), then shows it
 * (current 1). */
int x3_batShowCursor(SbThread *thread, int *status) {
    PointerRingOrigin position;
    int x = x3_vmArgGet(thread, 1);
    int y = x3_vmArgGet(thread, 2);

    position.y = y;
    position.x = x;
    x3_pointerRingSetOrigin(position);
    x3_pointerRingSetActive(1);
    return 1;
}

/* Script native hideCursor: hides the message window cursor (current 0). */
int x3_batHideCursor(SbThread *call, int *status) {
    x3_pointerRingSetActive(0);
    return 1;
}
