#ifndef INCLUDE_MAIN_DAMAGENUMBERS_H
#define INCLUDE_MAIN_DAMAGENUMBERS_H

#include "shared.h"
#include "main/njPlane.h"

struct XenoActor;

/* One floating damage or heal number, 0x110 bytes. The table holds 5 groups of 32 slots, one group per owner actor. */
typedef struct DamageNumberSlot {
    struct XenoActor *actor; /* 0x00: owner actor, 0 when free */
    u8 unk_08[0x8];
    NjPlane plane; /* 0x10 */
    u8 planeTail[0x40]; /* 0x90 */
    DoublewordAlignedVector4 worldPosition; /* 0xD0 */
    f32 screenPos[2];                       /* 0xE0: cursor x and y */
    f32 level;                              /* 0xE8: opacity of the number, 0..128 */
    f32 markLevel[3];                       /* 0xEC: opacity of each of the three word marks, 128 at the start */
    s32 onScreen;                           /* 0xF8 */
    s32 amount;                             /* 0xFC: the number shown */
    s32 lifeFrames;                         /* 0x100: 30 at submit, counts down */
    s8 markFrames[3];                       /* 0x104: frames each mark has been shown */
    s8 markMask;  /* 0x107: which marks are shown: bit 2 the first, bit 1 the second, bit 0 the third */
    s8 style;     /* 0x108: 0..5, selects the tint and the offset */
    s8 liveState; /* 0x109: 0 free, 1 active, 2 emphasised */
    s8 animFrame; /* 0x10A: size of the digits in pixels, 34 at the start */
    u8 unk_10b[5];
} DamageNumberSlot;

_Static_assert(sizeof(DamageNumberSlot) == 0x110, "a damage number slot has 0x110 bytes");
_Static_assert(offsetof(DamageNumberSlot, worldPosition) == 0xD0, "the world position lies at +0xD0");

typedef struct DamageNumberTable {
    DamageNumberSlot groups[5][32];
} DamageNumberTable;

extern DamageNumberTable x3_gDamageNumbers;

void x3_damageNumberSubmit(struct XenoActor *actor, s32 amount, s8 style, s32 markMask);
f32 *x3_damageNumberGroupPositionGet(struct XenoActor *actor);
void x3_damageNumbersReset(void);
void x3_damageNumbersStep(s32 drawFrame);
void x3_damageNumbersDraw(void);

#endif /* INCLUDE_MAIN_DAMAGENUMBERS_H */
