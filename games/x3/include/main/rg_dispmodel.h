/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_RG_DISPMODEL_H
#define INCLUDE_MAIN_RG_DISPMODEL_H

/* Declarations owned by rg_dispmodel.c, the table of map units (map-units.md). */

#include "shared.h"
#include "main/xenoActor.h"

#define RG_DISPMODEL_SLOT_COUNT 255

/* The timed moves block of a unit at +0xD0: each move (position, rotation, scale, alpha) runs a frame counter. */
typedef struct RgDispModelState {
    u32 moveFlags;     /* +0x00: bits 0, 2, 4 and 6 each run a counter */
    u16 framesLeft[4]; /* +0x04: frames left of the position, rotation, scale and alpha moves */
    unsigned char unmodeled_0C[0x10 - 0xC];
    Vector4 offsetPosition; /* +0x10 */
    Vector4 offsetRotation; /* +0x20: the release handler of the kind */
    Vector4 offsetScale;    /* +0x30 */
    float alphaStep;        /* +0x40 */
    float alphaTarget;      /* +0x44 */
    unsigned char unmodeled_48[0x50 - 0x48];
} RgDispModelState;

/* Start of the kind block at +0x150 of a unit; each kind lays its own block over the space up to the end of the slot.
 */
typedef struct RgDispPlayback {
    s32 effectHandleId; /* +0x00: passed to stagePartAlphaSet for the effect kinds */
    unsigned char unmodeled_04[4];
    void *playbackObject; /* +0x08: a matrix for kinds 0x10 and 0x20000, an effect for 0x4000 */
} RgDispPlayback;

/* One map unit slot, 0x230 bytes, in the table at gMapUnitTable (255 slots), allocated by RgDispModelAlloc. */
typedef struct RgDispModel {
    s32 modelFlags;                       /* +0x00: bit 0 live, 2 updated this frame, 4 released */
    s32 previousModelFlags;               /* +0x04: modelFlags of the previous frame */
    s32 stateBits;                        /* +0x08 */
    s32 previousStateBits;                /* +0x0C */
    u32 spawnKind;                        /* +0x10: one bit per spawner kind, searched by RgDispModelNextByKind */
    struct RgDispModel *ownerModel;       /* +0x14: the parent unit: a child follows it and is released with it */
    struct RgDispModel *partnerModel;     /* +0x18: the partner unit (the other leaf of a double door) */
    void (*update)(struct RgDispModel *); /* +0x1C: the update handler of the kind */
    void (*release)(void);                /* +0x20 */
    XenoActor *actor;                     /* +0x24 */
    s32 lookupKey;                        /* +0x28: lookup key of RgDispModelAlloc / RgDispModelFindByKey */
    s32 id;                               /* +0x2C: the keep id of the ground mesh, -1 for none */
    s32 modelId;                          /* +0x30: the binding id in the stream table (channel), -1 when unset */
    unsigned char unmodeled_34[0xC];
    AlignedVector4 position;     /* +0x40 */
    AlignedVector4 prevPosition; /* +0x50 */
    AlignedVector4 rotation;     /* +0x60 */
    AlignedVector4 prevRotation; /* +0x70 */
    AlignedVector4 scale;        /* +0x80 */
    AlignedVector4 prevScale;    /* +0x90 */
    AlignedVector4 linkedOffset; /* +0xA0 */
    AlignedVector4 vectorB0;     /* +0xB0 */
    AlignedVector4 effectOffset; /* +0xC0 */
    RgDispModelState moveState;  /* +0xD0 */
    s32 effectHandle;            /* +0x120: the marker effect over a unit that can be examined */
    s32 auxEffectHandle;         /* +0x124 */
    float alpha;                 /* +0x128 */
    unsigned char unmodeled_12C[4];
    float unk_130;        /* +0x130: the bounce damping when a falling unit lands, from the stage state */
    float halfScale0;     /* +0x134: the range (reach) of the unit, from the stage state times the game scale */
    float halfScale1;     /* +0x138: the height band of the examine test */
    s32 unk_13C;          /* +0x13C: the sector mask of the examine test, 0x11111111 allows all sides */
    s16 effectFramesLeft; /* +0x140: frames left of the blink, signed in the update */
    s16 blinkFramesLeft;  /* +0x142: frames left until the next dim frame of the blink */
    unsigned char unmodeled_144[2];
    s16 unk_146; /* +0x146 */
    unsigned char unmodeled_148[8];
    RgDispPlayback playback; /* +0x150 */
    unsigned char unmodeled_15C[4];
    AlignedVector4 modelAngles; /* +0x160 */
    unsigned char unmodeled_170[0x230 - 0x170];
} RgDispModel;

/* Model iterator: returns the next model of the given kind after previous (0 = from the first), or 0 at the end. */
RgDispModel *x3_RgDispModelNextByKind(s32 kindMask, RgDispModel *previousModel);

#endif
