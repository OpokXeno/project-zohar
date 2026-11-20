#ifndef INCLUDE_MAIN_RUNTIME_H
#define INCLUDE_MAIN_RUNTIME_H

#include "shared.h"
#include "ov01/sb_vm.h"

/* Functions of src/main/runtime.c that other files call: the natives of the "runtime" script module, listed in
 * runtimeNativeTable, and the helpers they share with other files. */

int x2_uwamonoCreateRecord(int key, int kind, int entry, int fourth, int fifth);
int x2_runtimeSetNumber(struct SbThread *thread);
int x2_runtimeSetLocater(struct SbThread *thread);
int x2_runtimeSetLastDan(void);
int x2_runtimeSetPlayer(struct SbThread *thread);

int x2_runtimeItem(struct SbThread *thread);
int x2_runtimeTimeAttack(struct SbThread *thread);
int x2_runtimeGetAnalogR(struct SbThread *thread);

/* call is the script call. */

int x2_changeRobo(SbThread *call);
int x2_runtimeFade(SbThread *call);
int x2_runtimeGetFlag(SbThread *call);
int x2_runtimeJumpCf(SbThread *call);
int x2_runtimeMapChange(SbThread *call);
int x2_runtimeMessage(SbThread *call);
int x2_runtimeProgEffect(SbThread *call);
int x2_runtimeSetElevator(SbThread *call);
int x2_runtimeSetFlag(SbThread *call);
int x2_runtimeSetItai(SbThread *call);
int x2_runtimeSetMapFog(SbThread *call);
int x2_runtimeSetMapLight(SbThread *call);
int x2_runtimeSystem(SbThread *call);
int x2_setMapColor(SbThread *call);

void x2_uwamonoSetTransition(signed char mode, int state, int stateArg, int timer);

/* mpeg2 plays a movie, adx gives slot 0 an ADX file, adxLoad does the same paused and adxPlay unpauses slot 0. */
int x2_mpeg2(struct SbThread *call);
int x2_adx(struct SbThread *call);
int x2_adxLoad(struct SbThread *call);
int x2_adxPlay(void);

/* Sound effects ("se", "sePos", "seVol"), background music sound effects ("bgmse", "bgmsePos") and the BGM control
 * natives. */
int x2_runtimeSe(struct SbThread *call);
int x2_seVol(struct SbThread *call);
int x2_sePos(struct SbThread *call);
int x2_bgmSe(struct SbThread *call);
int x2_bgmSePos(struct SbThread *call);
int x2_bgmFade(struct SbThread *call);
int x2_nextBgm(struct SbThread *call);
int x2_runtimeBgm(struct SbThread *call);

void x2_runtimeRegisterNatives(void);

#endif /* INCLUDE_MAIN_RUNTIME_H */
