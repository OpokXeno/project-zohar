#ifndef INCLUDE_MAIN_MSG_WINDOW_BIND_H
#define INCLUDE_MAIN_MSG_WINDOW_BIND_H

/* Functions of src/main/msg_window_bind.c that other files call. */

int x2_msgSaleUpdate(void);
void x2_msgWindowBindTables(void);
void x2_msgSetMode(int mode);
void x2_msgSetItemName(int index, char *name);
void x2_msgSetItemCost(int index, int value);
void x2_msgSetItemCount(int index, int value);
void x2_msgResetBalances(int unused_script_arg);

#endif /* INCLUDE_MAIN_MSG_WINDOW_BIND_H */
