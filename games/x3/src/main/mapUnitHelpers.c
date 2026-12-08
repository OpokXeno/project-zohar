#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "quadword.h"
#include "main/runtime.h"

typedef int s32;
#include "main/mapProbeCollision.h"
#include "main/rg_dispmodel.h"
#include "main/xenoActor.h"
#include "main/stageState.h"
#include "main/gameLoop.h"
#include "main/sv_get_image_item.h"

typedef signed char s8;

typedef short s16;

typedef float f32;

/* The flags of a unit (RgDispModel.modelFlags) that these helpers use. */
#define SLOT_FLAG_LARGE 0x100           /* large variant (x5 scale, also x5 gravity step in mapUnitFollowGround) */
#define SLOT_FLAG_MODE_ACTIVE 0x200     /* a blink is running (mapUnitModeSet) */
#define SLOT_FLAG_BOUNCING 0x1000       /* height follower is bouncing */
#define SLOT_FLAG_EFFECT_STARTED 0x2000 /* the stun effect was started once */
#define SLOT_FLAG_FOLLOW_HEIGHT 0x10000 /* the model follows the target height */
#define SLOT_FLAG_SNAP_HEIGHT 0x20000   /* the model jumps straight to the target height */

#define MODEL_DRAW_FLAG_MODE 0x10000 /* draw flag set while a mode value is active */

/* Starts the blink of a unit (called for the player when the field resumes after a battle): mode > 0 sets flag 0x200,
 * the frame count and draw flag 0x10000 of the actor; a count of 0 or less stops the blink at once. */
void x3_mapUnitModeSet(RgDispModel *slot, s32 mode) {
    XenoActor *model = slot->actor;
    if (model == 0) {
        return;
    }
    if (mode <= 0) {
        slot->modelFlags &= ~SLOT_FLAG_MODE_ACTIVE;
        slot->effectFramesLeft = 0;
        slot->blinkFramesLeft = 0;
        model->drawFlags &= ~MODEL_DRAW_FLAG_MODE;
        model->alpha = 1.0f;
    } else {
        slot->modelFlags |= SLOT_FLAG_MODE_ACTIVE;
        slot->effectFramesLeft = mode;
        slot->blinkFramesLeft = 1;
        model->drawFlags |= MODEL_DRAW_FLAG_MODE;
        model->alpha = 1.0f;
    }
}

/* Starts the break countdown of a breakable (kinds 0x10, 0x40) or the fuse of a trap (kind 0x10000): stores the fourth
 * value of the kind block, the countdown in frames, and sets flag 0x20. */
void x3_breakableCountdownStart(RgDispModel *slot, s32 value) {
    switch (slot->spawnKind) {
    case 16:
        slot->block.breakablePart.countdown = value;
        slot->modelFlags |= 0x20;
        break;
    case 64:
        slot->block.breakableObject.countdown = value;
        slot->modelFlags |= 0x20;
        break;
    case 0x10000:
        slot->block.trap.hitCount = value;
        slot->modelFlags |= 0x20;
        break;
    default: return;
    }
}

/* Keeps the unit on the ground (map-units.md Following the ground): stores the ground height and, with flag 0x10000,
 * snaps (0x20000), falls and bounces (0x1000) or lets characters step down; returns 1 while it is still moving. */
s32 x3_mapUnitFollowGround(RgDispModel *slot, f32 targetY) {
    XenoActor *model;
    DoublewordAlignedVector4 *position;
    f32 gravityScale;
    f32 gravityStep;

    model = slot->actor;
    if (model == 0) {
        return 0;
    }
    position = &model->position;
    gravityScale = (slot->modelFlags & SLOT_FLAG_LARGE) ? 5.0f : 1.0f;
    /* The ground height is kept in the actor's word at +0xF8. */
    if (targetY == -1000.0f) {
        if (GAME_LOOP_BLOCK->displayFlags & 8) {
            model->unmodeled_0f8 = model->position.y;
        }
        return 0;
    }
    model->unmodeled_0f8 = targetY;
    if (!(slot->modelFlags & SLOT_FLAG_FOLLOW_HEIGHT)) {
        return 0;
    }
    if (slot->modelFlags & SLOT_FLAG_SNAP_HEIGHT) {
        position->y = targetY;
        return 1;
    }
    if (slot->modelFlags & SLOT_FLAG_BOUNCING) {
        gravityStep = x3_stateBlockGet()->gravity * gravityScale;
        slot->bounceVelocity += gravityStep;
        position->y += slot->bounceVelocity;
        if (position->y < targetY) {
            position->y = targetY;
            slot->bounceVelocity = slot->bounceVelocity * -slot->unk_130;
            if (__builtin_fabsf(slot->bounceVelocity) < __builtin_fabsf(gravityStep * 0.5f)) {
                position->y = targetY;
                slot->modelFlags &= ~SLOT_FLAG_BOUNCING;
            }
        }
        return 1;
    }
    switch (slot->spawnKind) {
    case 1:
    case 2:
    case 4:
        if (gravityScale * -0.2f < targetY - position->y) {
            position->y = targetY;
            return 0;
        }
        break;
    default:
        if (position->y == targetY) {
            return 0;
        }
        break;
    }
    slot->bounceVelocity = 0;
    slot->modelFlags |= SLOT_FLAG_BOUNCING;
    return 1;
}

/* Native helper of the markers: sets origin to the top of the unit: the actor position raised by half the height of its
 * extents; returns 0 without a unit or actor. */
int x3_mapUnitTopPointGet(Vector4 *origin, RgDispModel *slot) {
    XenoActor *model;

    Vu0SetOrigin(origin);
    if (slot == 0) {
        return 0;
    }
    model = slot->actor;
    if (model == 0) {
        return 0;
    }
    *origin = model->position;
    origin->y += model->extents.y * 0.5f;
    return 1;
}

void x3_slotReclaimObstacle(s32);
void x3_slotMarkPending(s32);

/* Native setCollision: for the kinds 0x2, 0x4, 0x10, 0x40, 0x100 and 0x200 switches the collision child of the unit (a
 * nonzero useAlternate calls slotReclaimObstacle on its handle, zero calls slotMarkPending); returns 1 for those kinds
 * and 0 for the others. */
s32 x3_mapUnitCollisionSet(RgDispModel *slot, s32 useAlternate) {
    unsigned int kind;

    if (slot == 0) {
        return 0;
    }
    kind = slot->spawnKind;
    switch (kind) {
    case 2:
    case 4:
    case 16:
    case 64:
    case 256:
    case 512:
        if (useAlternate != 0) {
            x3_slotReclaimObstacle(slot->modelId);
        } else {
            x3_slotMarkPending(slot->modelId);
        }
        return 1;
    default: return 0;
    }
}

PointSlot *x3_floorLightRatioFind(s32 key);
XglLightSet *x3_slotLightFindNearest(const XenoActor *owner);

/* destination = source * factor on xyz (w kept from source): the blend weight applied to a point. */
static inline void vectorScaleXyz(XglFVector destination, const Vector4 *source, f32 factor) {
    destination[0] = source->x * factor;
    destination[1] = source->y * factor;
    destination[2] = source->z * factor;
    destination[3] = source->w;
}

/* destination = destination + addend on xyz (w kept): accumulates a light contribution. */
static inline void vectorAddXyz(float *destination, const XglFVector addend) {
    destination[0] = destination[0] + addend[0];
    destination[1] = destination[1] + addend[1];
    destination[2] = destination[2] + addend[2];
}

/* Clamps xyz between 0 and 2 (w kept): the original took the floor from the x lane of the vector unit's constant
 * register and the ceiling from its w lane added to itself. */
static inline void vectorClampLight(float *colour) {
    s32 lane;

    for (lane = 0; lane < 3; lane++) {
        colour[lane] = colour[lane] > 0.0f ? colour[lane] : 0.0f;
        colour[lane] = colour[lane] < 2.0f ? colour[lane] : 2.0f;
    }
}

/* Builds the light set of a unit each frame: copies the light set of the stage to a work set, adds the floor colour
 * under the unit (mapFloorLightColourAt, weighted by the three weights of its point slot) to light colours 0 and 1 and
 * the ambient colour, takes the nearest point light as the third light, then copies the result to the actor. The work
 * set was the global gLightSetBuffer, which nothing else reads. */
s32 x3_mapUnitLightBuild(RgDispModel *slot) {
    Vector4 modelPoint;
    XglFVector contribution;
    XglLightSet lightSet;
    XenoActor *model;
    PointSlot *blend;
    XglLightSet *light;
    GameStateBlock *stateBlock;

    _Static_assert(sizeof(XglLightSet) == sizeof(stateBlock->light), "the light set of the stage");
    _Static_assert(sizeof(XglLightSet) == sizeof(model->light), "the light set of an actor");
    if (slot == 0) {
        return 0;
    }
    if (slot->actor == 0) {
        return 0;
    }
    stateBlock = x3_stateBlockGet();
    model = slot->actor;
    memcpy(&lightSet, stateBlock->light, sizeof(lightSet));
    blend = x3_floorLightRatioFind(x3_mapFloorLightColourAt(&modelPoint, &model->position));
    if (blend != 0) {
        vectorScaleXyz(contribution, &modelPoint, blend->x);
        vectorAddXyz(lightSet.colors[0], contribution);
        vectorClampLight(lightSet.colors[0]);
        vectorScaleXyz(contribution, &modelPoint, blend->y);
        vectorAddXyz(lightSet.colors[1], contribution);
        vectorClampLight(lightSet.colors[1]);
        vectorScaleXyz(contribution, &modelPoint, blend->z);
        vectorAddXyz(&lightSet.ambientColor.x, contribution);
        vectorClampLight(&lightSet.ambientColor.x);
    }
    light = x3_slotLightFindNearest(model);
    if (light == 0) {
        /* (0, 0, 0, 1), the constant register the original stored. */
        lightSet.colors[2][0] = 0.0f;
        lightSet.colors[2][1] = 0.0f;
        lightSet.colors[2][2] = 0.0f;
        lightSet.colors[2][3] = 1.0f;
    } else {
        memcpy(lightSet.directions[2], light->directions[2], sizeof(lightSet.directions[2]));
        memcpy(lightSet.colors[2], light->colors[2], sizeof(lightSet.colors[2]));
    }
    memcpy(&model->light, &lightSet, sizeof(model->light));
    return 1;
}

/* Says on which side of unit box another unit (point) stands: box is a square in the X/Z plane centred on its position
 * with the half size of the W extent of its actor (0.5 without an actor); returns 0 inside (sector 0 at or above the
 * centre z, 4 below) and 1..7 for the surrounding sectors along the world axes. The examine test uses it to allow
 * examining from chosen sides only. */
s32 x3_mapUnitSectorClassify(RgDispModel *box, RgDispModel *point) {
    f32 halfSize;
    f32 minX;
    f32 maxX;
    f32 minZ;
    f32 maxZ;

    halfSize = 0.5f;
    if (box->actor != 0) {
        halfSize = box->actor->extents.w;
    }
    minX = box->position.x - halfSize;
    maxX = box->position.x + halfSize;
    minZ = box->position.z - halfSize;
    maxZ = box->position.z + halfSize;
    if (point->position.x < minX) {
        if (point->position.z < minZ) {
            return 5;
        }
        if (maxZ < point->position.z) {
            return 7;
        }
        return 6;
    }
    if (maxX < point->position.x) {
        if (point->position.z < minZ) {
            return 3;
        }
        if (maxZ < point->position.z) {
            return 1;
        }
        return 2;
    }
    if (point->position.z < box->position.z) {
        return 4;
    }
    return 0;
}

/* The shake class (value 0) of a breakable (kinds 0x10 and 0x40); 3 for other kinds. */
int x3_breakableShakeClassGet(RgDispModel *slot) {
    int value;

    value = 3;
    switch (slot->spawnKind) {
    case 16: value = slot->block.breakablePart.shakeClass; break;
    case 64: value = slot->block.breakableObject.shakeClass; break;
    }
    return value;
}

/* Size of the debris cloud of a breakable: writes the actor extents enlarged by 1.1 to out and returns the number of
 * debris pieces (volume / the scale of the place + 3, clamped to 4..12; 1 without an actor). The original read the
 * scale (scale16C of the game loop block) through a label of its own. */
s32 x3_breakableDebrisCount(AlignedVector4 *out, RgDispModel *slot) {
    XenoActor *model;
    f32 volume;
    f32 divisor;
    f32 scale;
    s32 count;

    count = 1;
    Vu0SetOrigin(out);
    if (slot == 0) {
        return count;
    }
    model = slot->actor;
    if (model == 0) {
        return count;
    }
    switch (model->shape) {
    case 0:
        out->x = model->extents.x;
        out->y = model->extents.y;
        out->z = model->extents.x;
        break;
    case 1:
        out->x = model->extents.x;
        out->y = model->extents.y;
        out->z = model->extents.z;
        break;
    default: return count;
    }
    scale = 1.1f;
    volume = out->x * out->y * out->z;
    divisor = GAME_LOOP_BLOCK->scale16C;
    out->x = out->x * scale;
    out->y = out->y * scale;
    out->z = out->z * scale;
    count = (s32)(zgs_console_div(volume, divisor)) + 3;
    count = (count < 4) ? 4 : count;
    return (count < 13) ? count : 12;
}

typedef struct SceneTickRequest {
    s32 tickParam;                /* +0x00 */
    s32 spawnCount;               /* +0x04 */
    s32 spawnTotal;               /* +0x08 */
    f32 angleY;                   /* +0x0C */
    AlignedVector4 entryPosition; /* +0x10 */
    unsigned char unk_20[0x30 - 0x20];
    AlignedVector4 shapeExtents; /* +0x30 */
} SceneTickRequest;

void *x3_sefBurstRequestInit(void *quadStorage);
s32 x3_MMathMakeRandomInt(void);
/* The request and the piece count (the original's wrapper passed both on to sefSpawnBurst). */
void x3_sefSpawnDebris(SceneTickRequest *request, s32 spawnTotal);

/* Starts the debris cloud of a breakable: submits a scene tick request of the break effect for the extents of the actor
 * at the unit position. */
void x3_breakableDebrisStart(RgDispModel *slot, s32 tickParam) {
    s32 spawnCount;
    AlignedVector4 shapeExtents;
    SceneTickRequest tickRequest;
    s32 spawnTotal;

    spawnCount = x3_breakableDebrisCount(&shapeExtents, slot);
    if (spawnCount != 0) {
        x3_sefBurstRequestInit(&tickRequest);
        tickRequest.tickParam = tickParam;
        tickRequest.spawnCount = spawnCount;
        spawnTotal = spawnCount + x3_MMathMakeRandomInt() % spawnCount / 2;
        tickRequest.angleY = slot->rotation.y;
        tickRequest.spawnTotal = spawnTotal;
        QuadwordCopyT0(&tickRequest.entryPosition, &slot->position);
        QuadwordCopyT0(&tickRequest.shapeExtents, &shapeExtents);
        x3_sefSpawnDebris(&tickRequest, spawnTotal);
    }
}

/* Native setParam selector 3: sets the shake class (value 0) of a breakable (kinds 0x10 and 0x40); returns 0 for other
 * kinds. */
int x3_breakableShakeClassSet(RgDispModel *slot, int value) {
    switch (slot->spawnKind) {
    case 16: slot->block.breakablePart.shakeClass = value; break;
    case 64: slot->block.breakableObject.shakeClass = value; break;
    default: return 0;
    }
    return 1;
}

/* Native setParam selector 4: sets the break effect (value 1) of a breakable (kinds 0x10 and 0x40); returns 0 for other
 * kinds. */
int x3_breakableEffectSet(RgDispModel *slot, int value) {
    switch (slot->spawnKind) {
    case 16: slot->block.breakablePart.breakEffect = value; break;
    case 64: slot->block.breakableObject.breakEffect = value; break;
    default: return 0;
    }
    return 1;
}

/* Native setParam selector 5: sets the voice (value 2) of a breakable (kinds 0x10 and 0x40); returns 0 for other kinds.
 */
int x3_breakableVoiceSet(RgDispModel *slot, int value) {
    switch (slot->spawnKind) {
    case 16: slot->block.breakablePart.breakVoice = value; break;
    case 64: slot->block.breakableObject.breakVoice = value; break;
    default: return 0;
    }
    return 1;
}

void x3_padVibrationSmallStart(s32 value);
void x3_Vibration_Stop(void);
void x3_Vibration_Set_Strong(unsigned char startValue, unsigned char endValue, int framesTotal);

/* Pad vibration of a breakable by mode: 0 stops the motor, 1 (shake class 3) latches pad value 12, 2 (class 4) latches
 * 6 and starts a 30-frame strong pulse. */
void x3_breakableVibrationSet(unsigned int mode) {
    switch (mode) {
    case 0: x3_Vibration_Stop(); return;
    case 1: x3_padVibrationSmallStart(12); return;
    case 2:
        x3_padVibrationSmallStart(6);
        x3_Vibration_Set_Strong(255, 0, 30);
        break;
    }
}

struct SefEffectObject *x3_mapUnitEffectSpawn(s32 effectId, AlignedVector4 *spawnPosition);
void x3_slotArmResetPath(s32 slotNumber);

/* Starts the stun effect 0x10064029 of a character at the unit position with the primary lifetime (endless, or 300
 * frames). */
static inline void slotStartPrimaryEffect(RgDispModel *slot, s32 endless) {
    PersonKindBlock *state = &slot->block.person;
    state->stunCountdown = endless ? 0x7FFFFFFF : 300;
    state->stunEffect = x3_mapUnitEffectSpawn(0x10064029, &slot->position);
}

/* Starts the stun effect 0x10064029 at the unit position into the aux handle with the aux lifetime (endless, or 300
 * frames). */
static inline void slotStartAuxEffect(RgDispModel *slot, s32 endless) {
    CastCharacterKindBlock *state = &slot->block.castCharacter;
    state->stunCountdown = endless ? 0x7FFFFFFF : 300;
    state->stunEffect = x3_mapUnitEffectSpawn(0x10064029, &slot->position);
}

/* Starts the stun effect of a character (kind 2 or 4) once (native trapEffect when endless); returns 1 if it is started
 * (or was) and 0 for other kinds. */
int x3_characterStunStart(RgDispModel *slot, s32 endless) {
    if (slot->modelFlags & SLOT_FLAG_EFFECT_STARTED) {
        return 1;
    }
    switch (slot->spawnKind) {
    case 2: slotStartPrimaryEffect(slot, endless); break;
    case 4: slotStartAuxEffect(slot, endless); break;
    default: return 0;
    }
    slot->modelFlags |= SLOT_FLAG_EFFECT_STARTED;
    x3_slotArmResetPath(slot->modelId);
    return 1;
}

/* Turns the edge of state flag 0x10000 into flag 0x40000 (rising) or 0x80000 (falling) and clears both old bits. */
void x3_mapUnitStateEdgeUpdate(RgDispModel *slot) {
    unsigned int flags;
    unsigned int previous;
    unsigned int masked;
    unsigned int curBit;
    unsigned int prevBit;
    unsigned int value;

    flags = slot->stateBits;
    previous = slot->previousStateBits;
    masked = flags & 0xfff3ffff;
    curBit = flags & 0x10000;
    prevBit = previous & 0x10000;
    slot->stateBits = masked;
    if (prevBit != 0) {
        if (curBit != 0) {
            return;
        }
        value = 0x80000;
        value = masked | value;
    } else {
        if (curBit == 0) {
            return;
        }
        value = 0x40000;
        value = masked | value;
    }
    slot->stateBits = value;
}
