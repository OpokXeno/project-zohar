/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_BATTLEMODE_H
#define INCLUDE_MAIN_BATTLEMODE_H

typedef int s32;

typedef signed char s8;

void x3_battleCameraSetPhase(s32 nextBattlePhase);

void x3_battleSetActorSlots(s8 firstActorSlot, s8 secondActorSlot);

void x3_battleActorSlotsClearFlags(void);

void x3_battleCameraSuspend(s8 isPending);

void x3_battleCameraUpdate(void);

#endif /* INCLUDE_MAIN_BATTLEMODE_H */
