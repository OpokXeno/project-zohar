#ifndef INCLUDE_MAIN_MSG_BALANCE_H
#define INCLUDE_MAIN_MSG_BALANCE_H

/* Functions of src/main/msg_balance.c that other files call. */

void x2_msgBalanceReset(void);
void x2_msgGameFlagClear(void);
void x2_msgGameFlagSet(void);

void x2_msgBalanceSet(int value);
int x2_msgBalanceGet(void);

#endif /* INCLUDE_MAIN_MSG_BALANCE_H */
