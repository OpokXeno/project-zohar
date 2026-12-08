/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_SCRIPT_H
#define INCLUDE_OV02_ROBO_SCRIPT_H

/* ov02/robo_script. */

#include "ov02/robo.h"

struct SbThread;
struct SbImageHeader;

/* void: roboDeadseqUpdateEnemy matches only with it (with int its first state store takes v1); no caller reads a
 * result. */
void x3_roboScriptEnqueueRequest(const char *name, int mode, BattleActor *actor, int arg3, int arg4);

/* Functions of ov02/robo_script. */
struct SbImageHeader *x3_roboScriptLoadImage(void);
void x3_roboScriptStart(void);
void x3_roboScriptRunThreads(void);
void x3_roboScriptReleaseThreads(void);
void x3_roboScriptWeaponCommandFlags(s32 battleSlot, s32 commandIndex, s32 *hasTechOut, s32 *affordableOut);
s32 x3_roboThinkForUnit(struct BattleUnit *unit);
s32 x3_roboActorIsAlive(BattleActor *actor);
s32 x3_roboActorCompareHp(const void *firstSlotPointer, const void *secondSlotPointer);
s32 x3_roboActorCompareActiveMode(const void *firstSlotPointer, const void *secondSlotPointer);
s32 x3_roboActorCompareRank(const void *firstSlotPointer, const void *secondSlotPointer);
s32 x3_roboActorCompareHitRate(const void *firstSlotPointer, const void *secondSlotPointer);
s32 x3_roboActorComparePhysAttack(const void *firstSlotPointer, const void *secondSlotPointer);
int x3_roboVmObjectSetValue(struct SbThread *thread, int *status);
int x3_roboVmObjectReset(struct SbThread *thread, int *status);
int x3_roboScriptNativeNoOp(struct SbThread *thread, int *status);
int x3_roboScriptNativeAddPoints(struct SbThread *thread, int *status);
int x3_roboScriptNativeStopWait(struct SbThread *thread, int *status);
int x3_roboScriptNativeEventEndWait(struct SbThread *thread, int *done);
int x3_roboVmDispatchFourArgs(struct SbThread *thread, int *status);
int x3_roboVmDispatchKeyed(struct SbThread *thread, int *status);
int x3_roboScriptNativeFaceCutInsWait(struct SbThread *thread, int *done);
int x3_roboScriptNativeFindByKey(struct SbThread *thread, int *status);
int x3_roboMethodSearchTarget(struct SbThread *thread, int *status);
int x3_roboVmUnitStoreResult(struct SbThread *thread, int *status);
int x3_roboScriptNativeSetUnitIndex(struct SbThread *thread, int *status);
int x3_roboVmUnitGetValue(struct SbThread *thread, int *status);
int x3_roboScriptNativeCanStartMode(struct SbThread *thread, int *status);
int x3_roboScriptNativeModeActive(struct SbThread *thread, int *status);
int x3_roboVmUnitAddFlags(struct SbThread *thread, int *status);
int x3_roboVmStartEntry(struct SbThread *thread, int *status);
int x3_roboVmMessageWindowStart(struct SbThread *thread, int *status);
int x3_roboWaitMessageWindowEnabled(struct SbThread *thread, int *done);
int x3_roboVmMessageWindowStop(struct SbThread *thread, int *status);
int x3_roboScriptFirstLivingPartyIndex(struct SbThread *thread, int *status);

#endif
