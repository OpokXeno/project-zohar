#ifndef INCLUDE_MAIN_RUNTIME_ENEPC_H
#define INCLUDE_MAIN_RUNTIME_ENEPC_H

#include "ov01/sb_vm.h"

/* Functions of src/main/runtime_enepc.c that other files call: the natives of the "enepc" script module, listed in
 * enepcNativeTable. */

int x2_enepcSetParams(SbThread *thread);
int x2_enepcSetParamsAll(SbThread *thread);
int x2_enepcMotion(SbThread *thread);
int x2_motionFace(SbThread *thread);
int x2_enepcExtra(SbThread *thread);
int x2_enepcExMotion(SbThread *thread);
int x2_enepcLookAt(SbThread *thread);
int x2_enepcEncount(SbThread *thread);
int x2_Resigne(SbThread *thread);
int x2_setGroup(SbThread *thread);
int x2_enepcSetBattle(SbThread *thread);
int x2_enepcSetSe(SbThread *thread);
int x2_enepcDefaultMotion(SbThread *thread);
int x2_enepcSetTogether(SbThread *thread);
int x2_enepcAlgorithm(SbThread *thread);
int x2_enepcReadyEnepcData(SbThread *thread);
int x2_enepcEnableDrawFlags(SbThread *thread);
int x2_disableDrawFlags(SbThread *thread);

void x2_enepcRegisterNatives(void);

#endif /* INCLUDE_MAIN_RUNTIME_ENEPC_H */
