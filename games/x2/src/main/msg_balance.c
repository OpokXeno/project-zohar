#include "common.h"
#include "shared.h"
#include "main/msg_balance.h"
#include "main/game_camera.h"
#include "main/game_data.h"

extern int x2_msgBalance;

/* Stores value in msgBalance, read back by msgBalanceGet. */
void x2_msgBalanceSet(int value) {
    x2_msgBalance = value;
}

/* Returns msgBalance. */
int x2_msgBalanceGet(void) {
    return x2_msgBalance;
}

/* Clears CONTROL_SCRIPTED in gameWork.control. */
void x2_msgGameFlagClear(void) {
    x2_gameWork.control &= ~CONTROL_SCRIPTED;
}

/* Sets CONTROL_SCRIPTED in gameWork.control. */
void x2_msgGameFlagSet(void) {
    x2_gameWork.control |= CONTROL_SCRIPTED;
}

/* Stores 10000000 (0x989680) in msgBalance. */
void x2_msgBalanceReset(void) {
    x2_msgBalanceSet(0x989680);
}
