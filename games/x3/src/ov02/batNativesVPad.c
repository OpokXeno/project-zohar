#include "common.h"
#include "shared.h"
#include "ov02/battle_turn_order.h"

/* Script natives VPadEnable and VPadDisable: switch the battle virtual pad mode on (1) or off (0); they always
 * return 1. */
int x3_VPadEnable(void);
int x3_VPadDisable(void);

int x3_VPadEnable(void) {
    x3_dataVPadModeSet(1);
    return 1;
}

int x3_VPadDisable(void) {
    x3_dataVPadModeSet(0);
    return 1;
}

typedef int s32;
struct SbThread;
int x3_vmArgGet(struct SbThread *thread, int argIndex);

/* Script native VPadSet: sets the virtual pad from the first script argument (low 16 bits) and returns 1. */
s32 x3_VPadSet(struct SbThread *thread) {
    s32 virtualPad;

    virtualPad = x3_vmArgGet(thread, 1);
    x3_dataVPadSet(virtualPad & 0xFFFF);
    return 1;
}
