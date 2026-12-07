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

#endif /* INCLUDE_MAIN_BATTLECAMSHOT_H */
