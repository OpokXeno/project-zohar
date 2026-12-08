/* header_harvest: hand-maintained (the camera shot functions of the battle camera director, main/battleText). */
#ifndef INCLUDE_MAIN_BATTLECAMSHOT_H
#define INCLUDE_MAIN_BATTLECAMSHOT_H

#include "shared.h"

void x3_camShotSubmitSlotPairByLevel(s32 actorSlotA, s32 actorSlotB);
void x3_camShotSubmitIndexEntry(s32 actorSlotA, s32 actorSlotB);
void x3_camShotSubmitIndexOrRandomEntry(s32 actorSlotA, s32 actorSlotB);
void x3_camShotSubmitScoredEntry(s32 actorSlotA, s32 actorSlotB);
void x3_camShotSubmitTierA(s32 actorSlot);
void x3_camShotSubmitTierB(s32 actorSlot);
void x3_camShotSubmitTierAWithFallback(s32 actorSlot);
void x3_camShotSubmitTierBWithFallback(s32 actorSlot);
void x3_battleCameraSetupSpecialMove(void);

void x3_battleCamShotControlReset(void);
void x3_battleCameraRecordReset(void);
void x3_camShotReset(void);
void x3_camShotResume(void);
void x3_camShotSuspend(void);

void x3_camShotFinishScene(void);

void x3_camShotPlayRandomLine(s32 firstActorSlot, s32 secondActorSlot);

void x3_camShotSetupPair(s32 actorSlotA, s32 actorSlotB);

void x3_camShotSubmitAllFlagged(void);

void x3_camShotSubmitFixedClearA(s32 firstActorSlot, s32 secondActorSlot);

void x3_camShotSubmitFixedSetB(s32 firstActorSlot, s32 secondActorSlot);

void x3_camShotSubmitModeShot(void);

void x3_camShotSubmitNotAllFlagged(void);

void x3_camShotSubmitRandomClearA(s32 firstActorSlot, s32 secondActorSlot);

void x3_camShotSubmitRandomClearB(s32 firstActorSlot, s32 secondActorSlot);

void x3_camShotSubmitRandomR70(s32 actorSlot);

void x3_camShotSubmitRandomR80(s32 actorSlot);

void x3_camShotSubmitRandomSetC(s32 firstActorSlot, s32 secondActorSlot);

void x3_camShotSubmitScaled(void);

void x3_camShotSubmitTargetIfSet(s32 targetId);

void x3_camShotSubmitTargetLatched(s32 targetId);

void x3_camShotSubmitTargetLatchedSecond(s32 targetId);

void x3_camShotSubmitTargetPrimary(s32 targetId);

void x3_camShotSubmitTargetSecondary(s32 targetId);

void x3_camShotSubmitTargetTertiary(s32 targetId);

#endif /* INCLUDE_MAIN_BATTLECAMSHOT_H */
