#ifndef INCLUDE_MAIN_BATTLEACTORSLOTS_H
#define INCLUDE_MAIN_BATTLEACTORSLOTS_H

typedef int s32;

s32 x3_actorSlotGetLevel(s32 actorSlotIndex);

void x3_actorSlotsClearFlags(void);
void x3_actorSlotsInit(void);
void x3_actorSlotsLoadAll(void);
void x3_actorSlotsSetReady(void);

#endif /* INCLUDE_MAIN_BATTLEACTORSLOTS_H */
