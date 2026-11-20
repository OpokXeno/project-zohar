#ifndef INCLUDE_MAIN_RUNTIME_MENU_H
#define INCLUDE_MAIN_RUNTIME_MENU_H

#include "ov01/sb_vm.h"

/* Functions of src/main/runtime_menu.c that other files call: the natives of the "menu" script module, listed in
 * menuNativeTable. */

int x2_ptInit(SbThread *context);
int x2_ptClear(SbThread *context);

/* The party member natives. */

int x2_ptJoin(SbThread *context);
int x2_ptLeave(SbThread *context);
int x2_ptChangeMode(SbThread *context);
int x2_ptSet(SbThread *context);

/* The pilot, leader and tent natives. */

int x2_ptSetPilot(SbThread *context);
int x2_ptGetLeader(SbThread *context);
int x2_umnReturn(SbThread *context);
int x2_ptSetArray(SbThread *context);
int x2_ptTent(SbThread *context);

void x2_menuRegisterNatives(void);

#endif /* INCLUDE_MAIN_RUNTIME_MENU_H */
