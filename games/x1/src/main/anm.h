#ifndef SRC_MAIN_ANM_H
#define SRC_MAIN_ANM_H

#include "main/anm.h"

void *x1_PACK_getAttr(FpkFcvPack *pack, int index);
void *x1_PACK_unlink(FpkFcvPack *pack, int base_address);
u32 x1_PACK_getSize(FpkFcvPack *pack);
FpkAnimationEntry *x1_ANM_resetTime(AnmClock *clock);
FpkAnimationEntry *x1_ANM_resetPack(AnmClock *clock);
FpkAnimationEntry *x1_ANM_resetTimeInterp(AnmClock *clock);
void x1_ANM_updateTime(AnmClock *clock, float elapsed);

#endif /* SRC_MAIN_ANM_H */
