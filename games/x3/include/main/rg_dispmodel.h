/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_RG_DISPMODEL_H
#define INCLUDE_MAIN_RG_DISPMODEL_H

/* Declarations owned by rg_dispmodel.c, the table of map units (map-units.md). */

#include "shared.h"
#include <stddef.h>
#include "main/xenoActor.h"
#include "main/mapUnitKinds.h"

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
    void (*release)(struct RgDispModel *); /* +0x20: the release handler of the kind */
    XenoActor *actor;                     /* +0x24 */
    s32 lookupKey;                        /* +0x28: lookup key of RgDispModelAlloc / RgDispModelFindByKey */
    s32 id;                               /* +0x2C: the keep id of the ground mesh, -1 for none */
    s32 modelId;                          /* +0x30: the binding id in the stream table (channel), -1 when unset */
    s32 linkedKey;                        /* +0x34: the key of a linked unit (a box keeps the key of its item here) */
    unsigned char unmodeled_38[8];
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
    struct SefEffectObject *effectHandle;    /* +0x120: the marker effect over a unit that can be examined */
    struct SefEffectObject *auxEffectHandle; /* +0x124 */
    float alpha;                 /* +0x128 */
    float bounceVelocity; /* +0x12C: the vertical velocity of a falling or bouncing unit */
    float unk_130;        /* +0x130: the bounce damping when a falling unit lands, from the stage state */
    float halfScale0;     /* +0x134: the range (reach) of the unit, from the stage state times the game scale */
    float halfScale1;     /* +0x138: the height band of the examine test */
    s32 unk_13C;          /* +0x13C: the sector mask of the examine test, 0x11111111 allows all sides */
    s16 effectFramesLeft; /* +0x140: frames left of the blink, signed in the update */
    s16 blinkFramesLeft;  /* +0x142: frames left until the next dim frame of the blink */
    s16 footId;  /* +0x144: the foot effect number of the unit (native objx.setFootID) */
    s16 unk_146; /* +0x146 */
    unsigned char unmodeled_148[8];
    /* From +0x150 of the console's record the space belongs to the kind: the map part kinds keep their playback and base
     * matrix, every other kind its block (mapUnitKinds.h). The three views share the place. */
    union {
        struct {
            RgDispPlayback playback; /* +0x150 */
            unsigned char unmodeled_15C[4];
            AlignedVector4 modelAngles; /* +0x160 */
            unsigned char unmodeled_170[0x80];
        };
        MapUnitKindBlock block; /* +0x150 */
        struct {
            unsigned char unmodeled_playerHead[offsetof(PlayerKindBlock, talkEntry)];
            s32 talkEntry;      /* +0x210: the examine entry of the chosen talk target (bit 0x20000000: one is chosen) */
            s32 turnFramesLeft; /* +0x214: set to 300 by rgDispModelSetTurnToward */
        };
    };
} RgDispModel;
_Static_assert(offsetof(RgDispModel, talkEntry) == offsetof(RgDispModel, block.player.talkEntry), "player block");
_Static_assert(sizeof(PlayerKindBlock) <= sizeof(MapUnitKindBlock), "player block");

/* Model iterator: returns the next model of the given kind after previous (0 = from the first), or 0 at the end. */
RgDispModel *x3_RgDispModelNextByKind(s32 kindMask, RgDispModel *previousModel);
/* Returns the live unit with the lookup key, or 0. */
RgDispModel *x3_RgDispModelFindByKey(s32 key);

/* First step of releasing a unit: marks the unit released through mapUnitReleaseLinked; the effects pass frees it at
 * the end of the frame. A null unit is ignored. */
void x3_mapUnitRelease(RgDispModel *model);

/* Empties the unit table: sets the unit count gMapUnitCount to 0 and clears all 255 slots (called when the field starts
 * and when a scene is set up or left, so units never survive a change of place). */
void x3_mapUnitTableClear(void);

/* PORT: the parts of the stage's sub-scene model between two logic frames (doors, elevators, breakable and child map
 * parts). Each logic frame keeps the sub-scene part matrices; a picture at r < 1 interpolates moving parts in place
 * before XenoActorDisp and x3_mapUnitPartsStepRestore gives back the logic frame's matrices after the render step. */
void x3_mapUnitPartsStepKeep(unsigned long long logic);
void x3_mapUnitPartsStepShow(float r);
void x3_mapUnitPartsStepRestore(void);
void x3_mapUnitPartsStepAudit(unsigned long long logic, float reached);

#endif
