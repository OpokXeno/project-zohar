/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_BATTLECAMSHOTLISTS_H
#define INCLUDE_MAIN_BATTLECAMSHOTLISTS_H

/* The camera shot lists of the battle camera director (main/battleCamShotLists.c). */

void x3_camShotIdle(void);

void x3_camShotSubmitDefault(void);

void x3_camShotSubmitListA(s32 actorSlot);

void x3_camShotSubmitListB(s32 actorSlot);

void x3_camShotSubmitListC(s32 actorSlot);

void x3_camShotSubmitListD(s32 actorSlot);

void x3_camShotSubmitListE(s32 actorSlot);

void x3_camShotSubmitListF(s32 actorSlot);

void x3_camShotSubmitModeAndMark(s32 actorSlot);

void x3_camShotSubmitSelectedActors(void);

void x3_camShotSubmitValueList(s32 actorSlot);

#endif
