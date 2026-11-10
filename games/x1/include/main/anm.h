#ifndef INCLUDE_MAIN_ANM_H
#define INCLUDE_MAIN_ANM_H

#include "shared.h"

/* Functions and data used by other translation units. */
void *x1_PACK_getEntry(FpkFcvPack *pack, int index);
FpkAnimationEntry *x1_ANM_getEntry(AnmClock *clock, FpkFcvPack *pack);
FpkAnimationEntry *x1_ANM_reset(AnmClock *clock, FpkFcvPack *pack);
void x1_ANM_update(AnmClock *clock);
FpkAnimationEntry *x1_ANM_resetDefault(AnmDefaultState *state, FpkFcvPack *pack);

#endif /* INCLUDE_MAIN_ANM_H */
