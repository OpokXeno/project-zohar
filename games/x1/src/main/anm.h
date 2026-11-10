#ifndef SRC_MAIN_ANM_H
#define SRC_MAIN_ANM_H

typedef struct FpkFcvPack FpkFcvPack;

typedef struct FpkAnimationEntry FpkAnimationEntry;

typedef struct AnmClock AnmClock;

typedef struct AnmDefaultState AnmDefaultState;

FpkAnimationEntry *x1_ANM_getEntry(AnmClock *clock, FpkFcvPack *pack);
void *x1_PACK_getEntry(FpkFcvPack *pack, int index);
void *x1_PACK_getAttr(FpkFcvPack *pack, int index);
void *x1_PACK_unlink(FpkFcvPack *pack, int base_address);
u32 x1_PACK_getSize(FpkFcvPack *pack);
FpkAnimationEntry *x1_ANM_resetDefault(AnmDefaultState *state, FpkFcvPack *pack);
FpkAnimationEntry *x1_ANM_resetTime(AnmClock *clock);
FpkAnimationEntry *x1_ANM_resetPack(AnmClock *clock);
FpkAnimationEntry *x1_ANM_resetTimeInterp(AnmClock *clock);
FpkAnimationEntry *x1_ANM_reset(AnmClock *clock, FpkFcvPack *pack);
void x1_ANM_update(AnmClock *clock);
void x1_ANM_updateTime(AnmClock *clock, float elapsed);

#endif /* SRC_MAIN_ANM_H */
