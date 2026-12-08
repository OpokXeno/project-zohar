/* header_harvest: hand-maintained (the damage marker slots of battleMarkerData.c). */
#ifndef INCLUDE_MAIN_BATTLEMARKERDATA_H
#define INCLUDE_MAIN_BATTLEMARKERDATA_H

#include "shared.h"
#include "main/xenoActor.h"

/* One damage marker slot of the first table (0x40 bytes): the actor and the point of its joint, the screen position and
 * the three channels with a fade level and a step count each. */
typedef struct AuxSlot {
    XenoActor *actor; /* 0x00 */
    u8 unk_08[0x08];
    AlignedVector4 position; /* 0x10 */
    f32 screenX;             /* 0x20 */
    f32 screenY;             /* 0x24 */
    f32 timer[3];            /* 0x28: per-channel fade level */
    s32 active;              /* 0x34 */
    s8 count[3];             /* 0x38: per-channel step count */
    s8 flags;                /* 0x3B: channel mask */
    u8 unk_3C[4];
} AuxSlot;

/* One slot of the second table, the same 0x40 bytes with the word at +0x34 read as a flag or as a fade level. */
typedef struct MarkerSlot {
    XenoActor *actor; /* +0x00 */
    u8 unk_08[0x08];
    AlignedVector4 position; /* +0x10: filled by XenoActorMulVector */
    f32 screenX;             /* +0x20 */
    f32 screenY;             /* +0x24 */
    f32 timer[3];            /* +0x28 */
    union {
        f32 timer3;
        s32 active; /* non-zero while the slot is in use */
    } last;         /* +0x34 */
    s8 count[3];    /* +0x38 */
    s8 flags;       /* +0x3B */
    u8 unk_3C[4];
} MarkerSlot;

_Static_assert(sizeof(AuxSlot) == 0x40, "a damage marker slot is 0x40 bytes");
_Static_assert(sizeof(MarkerSlot) == 0x40, "a damage marker slot is 0x40 bytes");

extern AuxSlot x3_gDamageMarkerTableA[5];
extern MarkerSlot x3_gDamageMarkerSetB[5];

#endif /* INCLUDE_MAIN_BATTLEMARKERDATA_H */
