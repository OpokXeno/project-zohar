#include "common.h"
#include "shared.h"
#include "quadword.h"
#include "main/sv_get_image_item.h"
#include "main/xgl_pad.h"
#include "main/xenoActor.h"
#include "main/gifState.h"
#include "main/xgl_2.h"
#include "main/assert_fail.h"
#include "main/undulate.h"

#include "main/xgl_cd.h"
#include "main/xgl_render.h"
#include "main/xeno_actor_motion.h"
#include "x3_memory.h"

#include <stdint.h>
#include <string.h>
#include "main/filter.h"

typedef int s32;

/* File names of one test actor: pxy, txy, xhr and xap. An entry equal to gtestEmptyName skips that file. */
typedef struct GtestPaths {
    const char *pxy;
    const char *txy;
    const char *xhr;
    const char *xap;
} GtestPaths;

/* The scene record of the main actor (Amuro or Gundam): the destination, the pad-driven angles and the studio
 * camera values. The collision object of the probe follows the transform, as the probe of the original read it. */
typedef struct GtestTransform {
    XenoActor *actor;        /* the test actor, then its four child actors */
    XenoActor *children[4];
    s32 mode;
    Vector4 destination;
    Vector4 rotation;        /* radians, w = 1 */
    DoublewordVector4 scale; /* y is the target heading */
    Vector4 vector50;        /* the step of the move */
    Vector4 vector60;
    float scalar70;
    Vector4 vector80; /* the camera offset */
    Vector4 vector90; /* the camera angles: x yaw, y pitch */
    float scalarB0;
    float scalarB4;
    s32 tail; /* the motion state: 0 and 1 move, 2 attack */
    MapCollisionObject collision;
} GtestTransform;

/* The record of one Zaku: the position, the heading and its target, the velocity, the actor with its child and the
 * state of its random walk. */
typedef struct GtestActorRecord {
    AlignedVector4 position; /* +0x00 */
    Vector4 rotation;        /* +0x10: y is the heading */
    Vector4 vectorA;         /* +0x20: y is the target heading */
    Vector4 vectorB;         /* +0x30: x, y and z are the velocity */
    Vector4 vector40;
    XenoActor *actor;       /* the primary actor */
    XenoActor *children[1]; /* the secondary actor */
    s32 mode;               /* 0 stands, 1 walks, 2 stands without the ground height */
    MapCollisionObject collision;
} GtestActorRecord;

/* Enables the primary actor's channel and sets both actors of the pair to one mode. */
void x3_gtestActorPairSetMode(GtestActorRecord *actorPair, s32 actorMode) {
    x3_XenoActorRequestLocalBlend(actorPair->actor);
    x3_XenoActorSetMode(actorPair->actor, actorMode);
    if (actorPair->children[0] != 0) {
        x3_XenoActorSetMode(actorPair->children[0], actorMode);
    }
}

/* Gives the record the state of its start: the five vectors and a walking mode. */
static void x3_gtestActorRecordReset(GtestActorRecord *rec) {
    Vector4 *vectors[5] = {&rec->position, &rec->rotation, &rec->vectorA, &rec->vectorB, &rec->vector40};
    s32 i;

    for (i = 0; i < 5; i++) {
        vectors[i]->x = 0.0f;
        vectors[i]->y = 0.0f;
        vectors[i]->z = 0.0f;
        vectors[i]->w = 1.0f;
    }
    rec->vectorB.x = 1.0f;
    rec->actor = 0;
    rec->mode = 1;
}

float x3_tiWaterVectorAngle(float x, float z);

float x3_tiWaterVectorAngle(float x, float z);

/* Turns the Zaku toward the Gundam when the Gundam is within 15 units on both axes: the target heading is written to
 * vectorA.y and the velocity and the mode are cleared. */
void x3_gtestZakuAimAtGundam(GtestActorRecord *zaku, GtestTransform *gundam) {
    float deltaX;
    float deltaZ;
    float distance;
    float heading;
    float aim;
    double angularGap;

    deltaX = gundam->destination.x - zaku->position.x;
    deltaZ = gundam->destination.z - zaku->position.z;

    angularGap = deltaX;
    if (angularGap < 0.0) {
        angularGap = -angularGap;
    }
    if (angularGap >= 15.0) {
        return;
    }

    angularGap = deltaZ;
    if (angularGap < 0.0) {
        angularGap = -angularGap;
    }
    if (angularGap >= 15.0) {
        return;
    }

    distance = __builtin_sqrtf(deltaX * deltaX + deltaZ * deltaZ);
    if (!(distance < 15.0f)) {
        return;
    }

    heading = zaku->rotation.y;
    aim = 1.5707964f - x3_tiWaterVectorAngle(deltaX, deltaZ);

    while (heading < 0.0f) {
        heading += 6.2831855f;
    }
    if (aim < 0.0f) {
        aim += 6.2831855f;
        while (aim < 0.0f) {
            aim += 6.2831855f;
        }
    }
    while (heading >= 6.2831855f) {
        heading -= 6.2831855f;
    }
    if (aim >= 6.2831855f) {
        aim -= 6.2831855f;
        while (aim >= 6.2831855f) {
            aim -= 6.2831855f;
        }
    }

    angularGap = heading - aim;
    if (angularGap < 0.0) {
        angularGap = -angularGap;
    }
    zaku->vectorA.y = aim;
    zaku->mode = 0;
    zaku->vectorB.x = 0.0f;
    zaku->vectorB.y = 0.0f;
    zaku->vectorB.z = 0.0f;
}

/* The same for the Gundam toward the Zaku: the target heading is written to scale.y. */
void x3_gtestGundamAimAtZaku(GtestTransform *gundam, GtestActorRecord *zaku) {
    float deltaX;
    float deltaZ;
    float distance;
    float heading;
    float aim;
    double angularGap;

    deltaX = zaku->position.x - gundam->destination.x;
    deltaZ = zaku->position.z - gundam->destination.z;

    angularGap = deltaX;
    if (angularGap < 0.0) {
        angularGap = -angularGap;
    }
    if (angularGap >= 15.0) {
        return;
    }

    angularGap = deltaZ;
    if (angularGap < 0.0) {
        angularGap = -angularGap;
    }
    if (angularGap >= 15.0) {
        return;
    }

    distance = __builtin_sqrtf(deltaX * deltaX + deltaZ * deltaZ);
    if (!(distance < 15.0f)) {
        return;
    }

    heading = gundam->rotation.y;
    aim = 1.5707964f - x3_tiWaterVectorAngle(deltaX, deltaZ);
    while (heading < 0.0f) {
        heading += 6.2831855f;
    }
    if (aim < 0.0f) {
        aim += 6.2831855f;
        while (aim < 0.0f) {
            aim += 6.2831855f;
        }
    }
    while (heading >= 6.2831855f) {
        heading -= 6.2831855f;
    }
    if (aim >= 6.2831855f) {
        aim -= 6.2831855f;
        while (aim >= 6.2831855f) {
            aim -= 6.2831855f;
        }
    }

    angularGap = heading - aim;
    if (angularGap < 0.0) {
        angularGap = -angularGap;
    }
    gundam->scale.vector.y = aim;
}

unsigned short x3_xglSRand(void);
void x3_xglRenderClearDepth(void);
void x3_GtestRandomYawVector(Vector4 *offsetVector, Vector4 *randomRotation, float distance);
void x3_AngleStateBlendShortestWay(Vector4 *angleState, const Vector4 *targetAngle, float fraction);
extern int x3_gGtestEffectFrames;
/* The state frame callback is slot 17 of the final packet callbacks of the render state block (the original named it
 * gStateFrameCallbacks, 0x004C83F0). */
#define STATE_FRAME_HOOK_SLOT 17
#define gStateFrameCallback (x3_gRenderStateBlock.finalPacketCallbacks[STATE_FRAME_HOOK_SLOT])

/*
 * Per-frame update of one Zaku record: samples the ground height under it (position.y), runs its random walk state
 * machine (mode 0 stands and has 1 chance in 160 per frame to start walking in a random direction; mode 1 walks, and
 * when blocked either turns or stops, otherwise stops with 1 chance in 120; mode 2 stands like mode 0 without the
 * ground height) and blends its heading toward the aim angle. Returns 1 when the scene must restart (the Gundam
 * is in its CIRCLE action at frame 25..30 and the Zaku is closer than 15 units).
 */
int x3_gtestZakuStep(GtestActorRecord *rec, GtestTransform *info) {
    DoublewordVector4 offsetPoint;
    float sample;
    float distSquared;
    u32 mode;

    offsetPoint = (DoublewordVector4){{rec->vectorB.x, rec->vectorB.y, rec->vectorB.z, 1.0f}};
    sample = x3_UnduCheck(&rec->position, &offsetPoint.vector, &rec->collision);
    if (sample <= -1000.0f) {
        sample = 0.0f;
    }

    mode = rec->mode;
    switch (mode) {
    case 0:
        if (x3_xglSRand() % 160 == 0) {
            rec->mode = 1;
            x3_gtestActorPairSetMode(rec, 1);
            x3_GtestRandomYawVector(&rec->vectorB, &rec->vectorA, 0.2f);
        }
        rec->position.y = sample;
        break;
    case 1:
        /* The collision hit edge, bits 0x3: the collision blocked the actor, so a coin toss picks a new direction
         * or stops it. When clear, it stops with 1 chance in 120. */
        if ((rec->collision.hitEdge & 3) != 0) {
            if ((unsigned short)(x3_xglSRand() & 1) != 0) {
                x3_GtestRandomYawVector(&rec->vectorB, &rec->vectorA, 0.2f);
            } else {
                rec->mode = 0;
                rec->vectorB.x = 0.0f;
                rec->vectorB.y = 0.0f;
                rec->vectorB.z = 0.0f;
                x3_gtestActorPairSetMode(rec, 0);
            }
        } else if (x3_xglSRand() % 120 == 0) {
            rec->mode = 0;
            rec->vectorB.x = 0.0f;
            rec->vectorB.y = 0.0f;
            rec->vectorB.z = 0.0f;
            x3_gtestActorPairSetMode(rec, 0);
        }
        rec->position.y = sample;
        break;
    case 2:
        if (x3_xglSRand() % 160 == 0) {
            rec->mode = 1;
            x3_gtestActorPairSetMode(rec, 1);
            x3_GtestRandomYawVector(&rec->vectorB, &rec->vectorA, 0.2f);
        }
        break;
    default: break;
    }

    x3_AngleStateBlendShortestWay(&rec->rotation, &rec->vectorA, 0.2f);
    QuadwordCopy(&rec->actor->position, &rec->position);
    QuadwordCopy(&rec->actor->rotation, &rec->rotation);

    if (info == 0) {
        return 0;
    }
    if (info->tail == 2) {
        x3_gtestZakuAimAtGundam(rec, info);
        x3_gtestGundamAimAtZaku(info, rec);

        if (25.0f <= info->actor->frame && info->actor->frame <= 30.0f) {
            DoublewordVector4 targetOffset =
                (DoublewordVector4){{rec->position.x - info->destination.x, rec->position.y - info->destination.y,
                                     rec->position.z - info->destination.z, 1.0f}};
            distSquared = targetOffset.vector.x * targetOffset.vector.x +
                          targetOffset.vector.y * targetOffset.vector.y + targetOffset.vector.z * targetOffset.vector.z;
            if (distSquared < 225.0f) {
                x3_xglRenderClearDepth();
                gStateFrameCallback = x3_gifFadeFrameCallback;
                x3_gGtestEffectFrames = 150;
                return 1;
            }
        }
    }
    return 0;
}

s32 x3_xglCdServiceIfPending(void);

/* Reads the file NAME into the buffer at *bufferCursor, waits until the CD service is idle, advances the cursor by
 * the bytes read and returns the address the file was read to (0 when the read failed). */
void *x3_xglCdReadFileAtCursor(unsigned char **bufferCursor, const char *name) {
    s32 loadedBytes;
    unsigned char *loadedTo;

    loadedBytes = x3_xglCdReadFile(name, *bufferCursor, 0, 0);
    if (loadedBytes <= 0) {
        return 0;
    }
    while (x3_xglCdServiceIfPending() != 0) {
    }
    loadedTo = *bufferCursor;
    *bufferCursor = loadedTo + loadedBytes;
    return loadedTo;
}

void x3_cfeDirectionFromAngles(float *direction, const float *angles);
void x3_pxyModelRenderStateLoadLight(const void *lightSet);

/* Sets the default light set (colours, ambient, six direction angles, no point lights) and loads it into the renderer.
 */
void x3_gtestLightSetDefault(void) {
    XglLightSet lightSet;
    XglLightSet *lightView;
    Vector4 *directionVector;
    s32 i;

    lightSet.colors[0][0] = 0.22f;
    lightSet.colors[0][1] = 0.2f;
    lightSet.colors[1][0] = 1.0f;
    lightSet.colors[0][2] = 0.2f;
    lightSet.colors[1][1] = 0.8f;
    lightSet.colors[1][2] = 0.8f;
    lightSet.colors[2][0] = 0.11f;
    lightSet.colors[2][1] = 0.11f;
    lightSet.colors[2][2] = 0.11f;
    lightSet.ambientColor.y = 0.6f;
    lightSet.ambientColor.x = 0.65999996f;
    lightSet.ambientColor.z = 0.6f;
    lightSet.viewDirection.x = 0.0f;
    lightSet.directions[0][0] = -5.36f;
    lightSet.directions[0][1] = 0.77f;
    lightSet.directions[0][3] = 1.0f;
    lightSet.directions[1][0] = 2.1f;
    lightSet.directions[1][1] = 1.83f;
    lightSet.directions[1][3] = 1.0f;
    lightSet.directions[2][0] = 0.349f;
    lightSet.directions[2][1] = 3.7861f;
    lightSet.directions[2][3] = 1.0f;
    lightSet.ambientColorLower.z = 0.25f;
    lightSet.ambientColorLower.y = 0.25f;
    lightSet.ambientColorLower.x = 0.25f;
    lightSet.directions[3][0] = lightSet.directions[4][0] = lightSet.directions[5][0] = 1.5707964f;
    lightView = &lightSet;
    directionVector = (Vector4 *)lightSet.directions;
    i = 6;
    for (; i >= 0; i--, directionVector++) {
        x3_cfeDirectionFromAngles((float *)directionVector, (float *)directionVector);
    }
    lightView->pointPositions[0][0] = lightView->pointPositions[0][1] = lightView->pointPositions[0][2] =
        lightView->pointPositions[0][3] = 0.0f;
    lightView->pointPositions[1][0] = lightView->pointPositions[1][1] = lightView->pointPositions[1][2] =
        lightView->pointPositions[1][3] = 0.0f;
    lightView->pointPositions[2][0] = lightView->pointPositions[2][1] = lightView->pointPositions[2][2] =
        lightView->pointPositions[2][3] = 0.0f;
    lightView->pointColors[0][0] = lightView->pointColors[0][1] = lightView->pointColors[0][2] =
        lightView->pointColors[0][3] = 0.0f;
    lightView->pointColors[1][0] = lightView->pointColors[1][1] = lightView->pointColors[1][2] =
        lightView->pointColors[1][3] = 0.0f;
    lightView->pointColors[2][0] = lightView->pointColors[2][1] = lightView->pointColors[2][2] =
        lightView->pointColors[2][3] = 0.0f;
    x3_pxyModelRenderStateLoadLight(lightView);
}

/* Same as gtestLightSetDefault with the light set of the second scene (grey colours, lower ambient). */
void x3_gtestLightSetGrey(void) {
    XglLightSet lightSet;
    XglLightSet *lightView;
    Vector4 *directionVector;
    s32 i;

    lightSet.colors[0][0] = 0.2f;
    lightSet.colors[0][1] = 0.2f;
    lightSet.colors[0][2] = 0.2f;
    lightSet.colors[1][0] = 1.0f;
    lightSet.colors[1][1] = 1.0f;
    lightSet.colors[1][2] = 1.0f;
    lightSet.colors[2][0] = 0.1f;
    lightSet.colors[2][1] = 0.1f;
    lightSet.colors[2][2] = 0.1f;
    lightSet.ambientColor.x = 0.2f;
    lightSet.ambientColor.y = 0.2f;
    lightSet.ambientColor.z = 0.2f;
    lightSet.viewDirection.x = 0.0f;
    lightSet.directions[0][0] = -5.36f;
    lightSet.directions[0][1] = 0.77f;
    lightSet.directions[0][3] = 1.0f;
    lightSet.directions[1][0] = 2.1f;
    lightSet.directions[1][1] = 1.83f;
    lightSet.directions[1][3] = 1.0f;
    lightSet.directions[2][0] = 0.349f;
    lightSet.directions[2][1] = 3.7861f;
    lightSet.directions[2][3] = 1.0f;
    lightSet.ambientColorLower.z = 0.25f;
    lightSet.ambientColorLower.y = 0.25f;
    lightSet.directions[5][0] = 1.5707964f;
    lightSet.directions[4][0] = 1.5707964f;
    lightSet.ambientColorLower.x = 0.25f;
    lightSet.directions[3][0] = 1.5707964f;
    lightView = &lightSet;
    directionVector = (Vector4 *)lightSet.directions;
    i = 6;
    for (; i >= 0; i--, directionVector++) {
        x3_cfeDirectionFromAngles((float *)directionVector, (float *)directionVector);
    }
    lightView->pointPositions[0][0] = lightView->pointPositions[0][1] = lightView->pointPositions[0][2] =
        lightView->pointPositions[0][3] = 0.0f;
    lightView->pointPositions[1][0] = lightView->pointPositions[1][1] = lightView->pointPositions[1][2] =
        lightView->pointPositions[1][3] = 0.0f;
    lightView->pointPositions[2][0] = lightView->pointPositions[2][1] = lightView->pointPositions[2][2] =
        lightView->pointPositions[2][3] = 0.0f;
    lightView->pointColors[0][0] = lightView->pointColors[0][1] = lightView->pointColors[0][2] =
        lightView->pointColors[0][3] = 0.0f;
    lightView->pointColors[1][0] = lightView->pointColors[1][1] = lightView->pointColors[1][2] =
        lightView->pointColors[1][3] = 0.0f;
    lightView->pointColors[2][0] = lightView->pointColors[2][1] = lightView->pointColors[2][2] =
        lightView->pointColors[2][3] = 0.0f;
    x3_pxyModelRenderStateLoadLight(lightView);
}

/* Enables the channel of the group's first actor and sets it to actorMode, then sets the same mode on each of the four
 * entries after it that is not zero. */
void x3_gtestActorGroupSetMode(GtestTransform *actorGroup, s32 actorMode) {
    s32 i;

    x3_XenoActorRequestLocalBlend(actorGroup->actor);
    x3_XenoActorSetMode(actorGroup->actor, actorMode);
    for (i = 0; i < 4; i++) {
        if (actorGroup->children[i] != 0) {
            x3_XenoActorSetMode(actorGroup->children[i], actorMode);
        }
    }
}

/* Clears the record for the first test actor: zero vectors, w = 1, scalars 6.0, 1.7 and 0.0015, words cleared. */
void x3_GtestActorBlockInitFirst(GtestTransform *actorBlock) {
    f32 zeroComponent = 0.0f;
    f32 oneComponent = 1.0f;
    f32 initScalarFirst = 6.0f;
    f32 initScalarSecond = 1.7f;
    f32 initScalarThird = 0.0015f;
    s32 i = 3;

    actorBlock->mode = 0;
    actorBlock->destination.x = zeroComponent;
    actorBlock->vector60.x = zeroComponent;
    actorBlock->destination.y = zeroComponent;
    actorBlock->vector60.y = zeroComponent;
    actorBlock->destination.z = zeroComponent;
    actorBlock->vector60.z = zeroComponent;
    actorBlock->destination.w = oneComponent;
    actorBlock->vector60.w = oneComponent;
    actorBlock->rotation.x = zeroComponent;
    actorBlock->scale.vector.x = zeroComponent;
    actorBlock->rotation.y = zeroComponent;
    actorBlock->scale.vector.y = zeroComponent;
    actorBlock->rotation.z = zeroComponent;
    actorBlock->scale.vector.z = zeroComponent;
    actorBlock->rotation.w = oneComponent;
    actorBlock->scale.vector.w = oneComponent;
    actorBlock->vector50.x = zeroComponent;
    actorBlock->vector50.y = zeroComponent;
    actorBlock->vector50.z = zeroComponent;
    actorBlock->vector50.w = oneComponent;
    actorBlock->vector80.x = zeroComponent;
    actorBlock->vector80.y = zeroComponent;
    actorBlock->vector80.z = zeroComponent;
    actorBlock->vector80.w = oneComponent;
    actorBlock->vector90.x = zeroComponent;
    actorBlock->vector90.y = zeroComponent;
    actorBlock->vector90.z = zeroComponent;
    actorBlock->vector90.w = oneComponent;
    actorBlock->scalarB0 = initScalarFirst;
    actorBlock->scalarB4 = initScalarSecond;
    actorBlock->scalar70 = initScalarThird;
    actorBlock->tail = 0;
    actorBlock->actor = 0;
    for (; i >= 0; i--) {
        actorBlock->children[i] = 0;
    }
}

/* Same as GtestActorBlockInitFirst with scalars 4.0, 2.0 and 0.0015 (the second test actor). */
void x3_GtestActorBlockInitSecond(GtestTransform *actorBlock) {
    f32 zeroComponent = 0.0f;
    f32 oneComponent = 1.0f;
    f32 initScalarFirst = 4.0f;
    f32 initScalarSecond = 2.0f;
    f32 initScalarThird = 0.0015f;
    s32 i = 3;

    actorBlock->mode = 0;
    actorBlock->destination.x = zeroComponent;
    actorBlock->vector60.x = zeroComponent;
    actorBlock->destination.y = zeroComponent;
    actorBlock->vector60.y = zeroComponent;
    actorBlock->destination.z = zeroComponent;
    actorBlock->vector60.z = zeroComponent;
    actorBlock->destination.w = oneComponent;
    actorBlock->vector60.w = oneComponent;
    actorBlock->rotation.x = zeroComponent;
    actorBlock->scale.vector.x = zeroComponent;
    actorBlock->rotation.y = zeroComponent;
    actorBlock->scale.vector.y = zeroComponent;
    actorBlock->rotation.z = zeroComponent;
    actorBlock->scale.vector.z = zeroComponent;
    actorBlock->rotation.w = oneComponent;
    actorBlock->scale.vector.w = oneComponent;
    actorBlock->vector50.x = zeroComponent;
    actorBlock->vector50.y = zeroComponent;
    actorBlock->vector50.z = zeroComponent;
    actorBlock->vector50.w = oneComponent;
    actorBlock->vector80.x = zeroComponent;
    actorBlock->vector80.y = zeroComponent;
    actorBlock->vector80.z = zeroComponent;
    actorBlock->vector80.w = oneComponent;
    actorBlock->vector90.x = zeroComponent;
    actorBlock->vector90.y = zeroComponent;
    actorBlock->vector90.z = zeroComponent;
    actorBlock->vector90.w = oneComponent;
    actorBlock->scalarB0 = initScalarFirst;
    actorBlock->scalarB4 = initScalarSecond;
    actorBlock->scalar70 = initScalarThird;
    actorBlock->tail = 0;
    actorBlock->actor = 0;
    for (; i >= 0; i--) {
        actorBlock->children[i] = 0;
    }
}

/* Initialises the transform of the test actor: default destination, rotation and scale, the mode and a cleared word
 * table. kept: the empty do/while(0) blocks between the stores are the scheduling barriers the match needs (removing
 * them is NOTSTRICT). */
void x3_GtestTransformInit(GtestTransform *transform) {
    s32 transformMode;
    float zeroComponent;
    float oneComponent;
    float defaultX;
    float defaultY;
    float defaultZ;
    float defaultScalarFirst;
    float defaultScalarSecond;
    float defaultScalarThird;
    s32 i;

    transformMode = 1;
    i = 3;
    zeroComponent = 0.0f;
    oneComponent = 1.0f;
    defaultX = 14.0f;
    defaultY = 27.0f;
    defaultZ = -39.0f;
    defaultScalarFirst = 15.0f;
    defaultScalarSecond = 7.0f;
    do {
    } while (0);
    do {
    } while (0);
    defaultScalarThird = 0.002f;
    transform->mode = transformMode;
    do {
    } while (0);
    transform->vector60.x = defaultX;
    transform->vector60.y = defaultY;
    transform->vector60.z = defaultZ;
    do {
    } while (0);
    transform->vector90.z = zeroComponent;
    transform->vector90.w = oneComponent;
    do {
    } while (0);
    transform->scalarB0 = defaultScalarFirst;
    transform->scalarB4 = defaultScalarSecond;
    do {
    } while (0);
    transform->destination.x = defaultX;
    transform->destination.y = defaultY;
    transform->destination.z = defaultZ;
    transform->destination.w = oneComponent;
    do {
    } while (0);
    transform->vector60.w = oneComponent;
    do {
    } while (0);
    transform->rotation.x = zeroComponent;
    transform->scale.vector.x = zeroComponent;
    transform->rotation.y = zeroComponent;
    transform->scale.vector.y = zeroComponent;
    transform->rotation.z = zeroComponent;
    transform->scale.vector.z = zeroComponent;
    transform->rotation.w = oneComponent;
    transform->scale.vector.w = oneComponent;
    do {
    } while (0);
    transform->vector50.x = zeroComponent;
    transform->vector50.y = zeroComponent;
    transform->vector50.z = zeroComponent;
    transform->vector50.w = oneComponent;
    do {
    } while (0);
    transform->vector80.x = zeroComponent;
    transform->vector80.y = zeroComponent;
    do {
    } while (0);
    transform->vector80.z = zeroComponent;
    transform->vector80.w = oneComponent;
    do {
    } while (0);
    transform->vector90.x = zeroComponent;
    transform->vector90.y = zeroComponent;
    do {
    } while (0);
    transform->tail = 0;
    transform->actor = 0;
    do {
    } while (0);
    transform->scalar70 = defaultScalarThird;
    do {
    } while (0);
    for (; i >= 0; i--) {
        transform->children[i] = 0;
    }
}

/* Blends the angle (the y of angleState) toward the angle of targetAngle by fraction along the shorter way (angles in
 * radians, wrapped at 2 pi). */
void x3_AngleStateBlendShortestWay(Vector4 *angleState, const Vector4 *targetAngle, float fraction) {
    float fromAngle;
    float toAngle;
    float oneMinusFraction;
    float wrappedAngle;
    float nextAngle;

    oneMinusFraction = 1.0f - fraction;
    fromAngle = angleState->y;
    wrappedAngle = fromAngle;
    if (6.2831855f < fromAngle) {
        do {
            nextAngle = wrappedAngle - 6.2831855f;
            wrappedAngle = nextAngle;
        } while (6.2831855f < nextAngle);
        angleState->y = nextAngle;
        fromAngle = nextAngle;
    }
    toAngle = targetAngle->y;
    if (__builtin_fabsf(fromAngle - toAngle) < 3.1415927f) {
        angleState->y = fromAngle * oneMinusFraction + toAngle * fraction;
    } else if (toAngle < fromAngle) {
        angleState->y = fromAngle * oneMinusFraction + (toAngle + 6.2831855f) * fraction;
    } else {
        angleState->y = (fromAngle + 6.2831855f) * oneMinusFraction + toAngle * fraction;
    }
}

extern PadRecord x3_PadData[2];
float x3_xglSin(float angle);
float x3_xglCos(float angle);

/* Per-frame pad update of the main actor (Amuro or Gundam): the right stick turns the yaw, the left stick moves the
 * destination, and the tail word selects the motion state (0, 1 or 2). The result is copied to the actor. */
void x3_GtestTransformUpdateFromPad(GtestTransform *transform) {
    XenoActor *actor;
    float savedY[2];
    DoublewordVector4 stick;
    float sinYaw;
    float cosYaw;
    float zeroLength;
    float dirX;
    float dirY;
    float length;

    zeroLength = 0.0f;
    length = 0.0f;
    transform->vector90.x = transform->vector90.x + (float)x3_PadData[0].rightX * 0.001f;
    transform->vector90.y = transform->vector90.y + (float)x3_PadData[0].rightY * 0.001f;
    sinYaw = x3_xglSin(-transform->vector90.x);
    cosYaw = x3_xglCos(-transform->vector90.x);
    dirY = (float)x3_PadData[0].leftX * cosYaw - (float)x3_PadData[0].leftY * sinYaw;
    dirX = (float)x3_PadData[0].leftX * sinYaw + (float)x3_PadData[0].leftY * cosYaw;
    savedY[0] = transform->destination.y + transform->vector50.y;
    savedY[1] = transform->vector50.y;
    transform->vector50.y = 0.0f;
    stick = (DoublewordVector4){{transform->vector50.x, 0.0f, transform->vector50.z, 1.0f}};
    if ((x3_PadData[0].held & 0x8) != 0) {
        transform->destination.x = transform->destination.x + stick.vector.x;
        transform->destination.y = transform->destination.y + stick.vector.y;
        transform->destination.z = transform->destination.z + stick.vector.z;
    } else {
        length = x3_UnduCheck(&transform->destination, &stick.vector, &transform->collision);
        if (-1000.0f >= length) {
            length = zeroLength;
        }
    }
    transform->destination.y = savedY[0];
    transform->vector50.y = savedY[1];
    switch ((u32)transform->tail) {
    case 0:
    case 1:
        transform->vector50.x = dirY * transform->scalar70;
        transform->vector50.z = dirX * transform->scalar70;
        transform->destination.y = length;
        if (dirY != 0.0f || dirX != 0.0f) {
            transform->scale.vector.y = x3_tiWaterVectorAngle(dirX, dirY);
            actor = transform->actor;
            if (actor->currentMotionSlot != 1) {
                x3_gtestActorGroupSetMode(transform, 1);
                (transform->actor)->resetFlags &= ~2;
            }
        } else {
            if ((transform->actor)->currentMotionSlot != 0) {
                x3_gtestActorGroupSetMode(transform, 0);
                (transform->actor)->resetFlags &= ~2;
            }
        }
        if ((x3_PadData[0].pressed & 0x20) && transform->mode == 1) {
            transform->vector50.x = 0.0f;
            transform->vector50.y = 0.0f;
            transform->vector50.z = 0.0f;
            transform->tail = 2;
            x3_gtestActorGroupSetMode(transform, 2);
        }
        break;
    case 2:
        if (x3_XenoActorIsDone(transform->actor)) {
            transform->tail = 0;
        }
        transform->destination.y = length;
        if (20.0f < (transform->actor)->frame) {
            if (dirY > 0.1f || dirX > 0.1f) {
                transform->tail = 1;
            }
        }
        break;
    default: break;
    }
    x3_AngleStateBlendShortestWay(&transform->rotation, &transform->scale.vector, 0.2f);
    QuadwordCopy(&(transform->actor)->position, &transform->destination);
    QuadwordCopy(&(transform->actor)->rotation, &transform->rotation);
}

void x3_xglCurSetRotateY(float angle);
void x3_xglCurApplyVector(Vector4 *destination, const Vector4 *vector);

/* Picks a random yaw in radians into randomRotation->y, sets offsetVector x to 0 and z to distance and rotates it by
 * that yaw. */
void x3_GtestRandomYawVector(Vector4 *offsetVector, Vector4 *randomRotation, float distance) {
    randomRotation->y = (float)(x3_xglSRand() % 360) / 180.0f * 3.1415927f;
    offsetVector->z = distance;
    offsetVector->x = 0.0f;
    x3_xglCurSetRotateY(randomRotation->y);
    x3_xglCurApplyVector(offsetVector, offsetVector);
}

void x3_xglStudioMove(void);

/* Updates the studio camera from the transform: clamps the pitch in vector90.y to [-0.26, 1.22], computes the offset in
 * vector80 from scalarB0 and scalarB4, writes the position and the angles of the camera and calls xglStudioMove. */
void x3_GtestStudioUpdate(GtestTransform *transform, XglCamera *camera) {
    float sinX;
    float cosY;
    float sinY;
    float cosX;
    float pitch;
    float pitchMin;

    pitch = transform->vector90.y;
    pitchMin = -0.2617994f;
    if (pitch < pitchMin) {
        transform->vector90.y = pitchMin;
        pitch = pitchMin;
    }
    if (1.2217306f < pitch) {
        transform->vector90.y = 1.2217306f;
    }
    sinX = x3_xglSin(transform->vector90.x);
    cosY = x3_xglCos(transform->vector90.y);
    transform->vector80.x = sinX * transform->scalarB0 * cosY;
    sinY = x3_xglSin(transform->vector90.y);
    transform->vector80.y = sinY * transform->scalarB0 + transform->scalarB4;
    cosX = x3_xglCos(transform->vector90.x);
    transform->vector80.z = cosX * transform->scalarB0 * x3_xglCos(transform->vector90.y);
    camera->travel.position.x = transform->destination.x + transform->vector80.x;
    camera->travel.position.y = transform->destination.y + transform->vector80.y;
    camera->travel.position.z = transform->destination.z + transform->vector80.z;
    camera->travel.rotation.x = -transform->vector90.y;
    camera->travel.rotation.y = transform->vector90.x;
    camera->travel.fov = 1.0471976f;
    x3_xglStudioMove();
}

extern const char x3_gtestEmptyName[];

const char x3_gXenoActorMdlAssertText[40] = "pAct->rsrc[XAct_Rsrc_MDL] != NULL";

const char x3_gtestSourceFileName[16] = "Gtest.euc.c";

const char x3_gXenoActorTexAssertText[40] = "pAct->rsrc[XAct_Rsrc_TEX] != NULL";

const char x3_gXenoActorXhrAssertText[40] = "pAct->rsrc[XAct_Rsrc_XHR] != NULL";

const char x3_gXenoActorXapAssertText[40] = "pAct->rsrc[XAct_Rsrc_XAP] != NULL";

const char x3_gtestAmuroPxyPath[24] = "_prog\\zaku\\cf\\amuro.pxy";

const char x3_gtestAmuroTxyPath[24] = "_prog\\zaku\\cf\\amuro.txy";

const char x3_gtestAmuroXhrPath[24] = "_prog\\zaku\\cf\\amuro.xhr";

const char x3_gtestAmuroXapPath[32] = "_prog\\zaku\\cf\\wataru.xap";

const GtestPaths x3_gtestAmuroNameTable = {x3_gtestAmuroPxyPath, x3_gtestAmuroTxyPath, x3_gtestAmuroXhrPath, x3_gtestAmuroXapPath};

const char x3_gtestMapAssertText[8] = "pMap";

const char x3_gtestMapPxyPath[32] = "_prog\\zaku\\cf\\E3_SYU08.pxy";

const char x3_gtestMapTxyPath[32] = "_prog\\zaku\\cf\\E3_SYU08.txy";

const char x3_gtestMapCollisionPath[32] = "_prog\\zaku\\cf\\E3_SYU08.id";

const char x3_gtestMapMdlAssertText[32] = "pMap->rsrc[XAct_Rsrc_MDL]";

const char x3_gtestMapTexAssertText[32] = "pMap->rsrc[XAct_Rsrc_TEX]";

const char x3_gtestUnduDataAssertText[16] = "undu_data";

const DoublewordAlignedVector4 x3_gtestMulColorDefault = {0.0f, 0.0f, -1.0f, 1.0f};

const char x3_gtestZakuAPxyPath[32] = "_prog\\zaku\\cf\\ms06\\ms06_a.pxy";

const char x3_gtestZakuATxyPath[32] = "_prog\\zaku\\cf\\ms06\\ms06_a.txy";

const char x3_gtestZakuAXhrPath[32] = "_prog\\zaku\\cf\\ms06\\ms06_a.xhr";

const char x3_gtestZakuAXapPath[32] = "_prog\\zaku\\cf\\ms06\\ms06_a.xap";

const char x3_gtestZakuBPxyPath[32] = "_prog\\zaku\\cf\\ms06\\ms06_b.pxy";

const char x3_gtestZakuBTxyPath[32] = "_prog\\zaku\\cf\\ms06\\ms06_b.txy";

const char x3_gtestZakuBXhrPath[32] = "_prog\\zaku\\cf\\ms06\\ms06_b.xhr";

const char x3_gtestZakuBXapPath[32] = "_prog\\zaku\\cf\\ms06\\ms06_b.xap";

const char x3_gtestZakuMgPxyPath[32] = "_prog\\zaku\\cf\\ms06\\ms06_mg.pxy";

const char x3_gtestZakuMgTxyPath[32] = "_prog\\zaku\\cf\\ms06\\ms06_mg.txy";

const char x3_gtestZakuMgXhrPath[32] = "_prog\\zaku\\cf\\ms06\\ms06_mg.xhr";

const char x3_gtestZakuMgXapPath[32] = "_prog\\zaku\\cf\\ms06\\ms06_mg.xap";

const char x3_gtestKmlMapPxyPath[32] = "_prog\\zaku\\cf\\E2_KML02.pxy";

const char x3_gtestKmlMapTxyPath[32] = "_prog\\zaku\\cf\\E2_KML02.txy";

const char x3_gtestKmlMapUnduPath[32] = "_prog\\zaku\\cf\\E2_KML02.id";

const char x3_gtestGundamPxyPath[32] = "_prog\\zaku\\cf\\rx78\\rx78.pxy";

const char x3_gtestGundamTxyPath[32] = "_prog\\zaku\\cf\\rx78\\rx78.txy";

const char x3_gtestGundamXhrPath[32] = "_prog\\zaku\\cf\\rx78\\rx78.xhr";

const char x3_gtestGundamXapPath[32] = "_prog\\zaku\\cf\\rx78\\rx78.xap";

const GtestPaths x3_gtestAmuroPaths = {x3_gtestGundamPxyPath, x3_gtestGundamTxyPath, x3_gtestGundamXhrPath,
                                       x3_gtestGundamXapPath};

const char x3_gtestGundamRiflePxyPath[40] = "_prog\\zaku\\cf\\rx78\\rx78_rifle.pxy";

const char x3_gtestGundamRifleTxyPath[40] = "_prog\\zaku\\cf\\rx78\\rx78_rifle.txy";

const char x3_gtestGundamRifleXhrPath[40] = "_prog\\zaku\\cf\\rx78\\rx78_rifle.xhr";

const char x3_gtestGundamSerbelPxyPath[40] = "_prog\\zaku\\cf\\rx78\\rx78_serbel.pxy";

const char x3_gtestGundamSerbelTxyPath[40] = "_prog\\zaku\\cf\\rx78\\rx78_serbel.txy";

const char x3_gtestGundamSerbelXhrPath[40] = "_prog\\zaku\\cf\\rx78\\rx78_serbel.xhr";

const char x3_gtestGundamSerbelLXapPath[40] = "_prog\\zaku\\cf\\rx78\\rx78_serbel_l.xap";

const char x3_gtestGundamShieldPxyPath[40] = "_prog\\zaku\\cf\\rx78\\rx78_shield.pxy";

const char x3_gtestGundamShieldTxyPath[40] = "_prog\\zaku\\cf\\rx78\\rx78_shield.txy";

const char x3_gtestGundamShieldXhrPath[40] = "_prog\\zaku\\cf\\rx78\\rx78_shield.xhr";

const GtestPaths x3_gtestChildPaths[4] = {
    {x3_gtestGundamRiflePxyPath, x3_gtestGundamRifleTxyPath, x3_gtestGundamRifleXhrPath, x3_gtestEmptyName},
    {x3_gtestGundamSerbelPxyPath, x3_gtestGundamSerbelTxyPath, x3_gtestGundamSerbelXhrPath, x3_gtestGundamSerbelLXapPath},
    {x3_gtestGundamSerbelPxyPath, x3_gtestGundamSerbelTxyPath, x3_gtestGundamSerbelXhrPath, x3_gtestGundamSerbelLXapPath},
    {x3_gtestGundamShieldPxyPath, x3_gtestGundamShieldTxyPath, x3_gtestGundamShieldXhrPath, x3_gtestEmptyName}};

const GtestPaths x3_gtestZakuPathPairs[2] = {
    {x3_gtestZakuAPxyPath, x3_gtestZakuATxyPath, x3_gtestZakuAXhrPath, x3_gtestZakuAXapPath},
    {x3_gtestZakuBPxyPath, x3_gtestZakuBTxyPath, x3_gtestZakuBXhrPath, x3_gtestZakuBXapPath}};

const GtestPaths x3_gtestZakuMgPaths = {x3_gtestZakuMgPxyPath, x3_gtestZakuMgTxyPath, x3_gtestZakuMgXhrPath,
                                        x3_gtestZakuMgXapPath};

const DoublewordAlignedVector4 x3_gtestStartPositions[2] = {{5.36999989f, 26.0f, -84.0f, 1.0f},
                                                            {82.0f, 23.0f, -114.0f, 1.0f}};

const char x3_gtestSuiMapPxyPath[32] = "_prog\\zaku\\cf\\E2_SUI02.pxy";

const char x3_gtestSuiMapTxyPath[32] = "_prog\\zaku\\cf\\E2_SUI02.txy";

const char x3_gtestSuiMapUnduPath[32] = "_prog\\zaku\\cf\\E2_SUI02.id";

const DoublewordAlignedVector4 x3_gtestFogColorDefault = {186.149994f, 100.521004f, 100.521004f, 1.0f};

/* JP: ブレンド開始
 * EN: Blend start */
const char x3_gtestBlendStartMenuText[16] = "\245\326\245\354\245\363\245\311\263\253\273\317\000\000\000\000";

/* JP: モーション
 * EN: Motion */
const char x3_gtestMotionMenuText[16] = "\245\342\241\274\245\267\245\347\245\363\000\000\000\000\000\000";

/* JP: アクター
 * EN: Actor */
const char x3_gtestActorMenuText[16] = "\245\242\245\257\245\277\241\274\000\000\000\000\000\000\000\000";

/* JP: マップ host0:/home/xeno/work/
 * EN: Map (host0:/home/xeno/work/) */
const char x3_gtestMapMenuHostPathText[32] = "\245\336\245\303\245\327\000\000\150\157\163\164\060\072\057\150\157\155\145"
                                          "\057\170\145\156\157\057\167\157\162\153\057\000\000";

/* Loads the files named in paths (pxy, txy, xhr, xap) into the actor's resource slots from the CD buffer at
 * bufferCursor, asserting each load that is not the empty name; rebuilds the buffers, sets the channel value to 5.0 and
 * returns the advanced cursor. */
unsigned char *x3_GtestLoadActorFiles(XenoActor *actor, const GtestPaths *paths, unsigned char *bufferCursor) {
    void *loadedAddress;

    if (strcmp(paths->pxy, x3_gtestEmptyName) != 0) {
        loadedAddress = x3_xglCdReadFileAtCursor(&bufferCursor, paths->pxy);
        actor->rsrc[XAct_Rsrc_MDL] = loadedAddress;
        if (loadedAddress == 0) {
            x3_assertFailed(x3_gXenoActorMdlAssertText, x3_gtestSourceFileName, 890);
        }
    }
    if (strcmp(paths->txy, x3_gtestEmptyName) != 0) {
        loadedAddress = x3_xglCdReadFileAtCursor(&bufferCursor, paths->txy);
        actor->rsrc[XAct_Rsrc_TEX] = loadedAddress;
        if (loadedAddress == 0) {
            x3_assertFailed(x3_gXenoActorTexAssertText, x3_gtestSourceFileName, 894);
        }
    }
    if (strcmp(paths->xhr, x3_gtestEmptyName) != 0) {
        loadedAddress = x3_xglCdReadFileAtCursor(&bufferCursor, paths->xhr);
        actor->rsrc[XAct_Rsrc_XHR] = loadedAddress;
        if (loadedAddress == 0) {
            x3_assertFailed(x3_gXenoActorXhrAssertText, x3_gtestSourceFileName, 898);
        }
    }
    if (strcmp(paths->xap, x3_gtestEmptyName) != 0) {
        loadedAddress = x3_xglCdReadFileAtCursor(&bufferCursor, paths->xap);
        actor->rsrc[XAct_Rsrc_XAP] = loadedAddress;
        if (loadedAddress == 0) {
            x3_assertFailed(x3_gXenoActorXapAssertText, x3_gtestSourceFileName, 902);
        }
    }
    x3_XenoActorRebuildBuffers(actor);
    x3_XenoActorSetBlendFrames(actor, 5.0f);
    return bufferCursor;
}

extern GifStatusBlock x3_gifStatus;
XenoActor *x3_XenoActorAlloc(void);
void x3_XenoActorDoit(void);
void x3_XenoActorDisp(void);
void x3_pxyEnableFlag8(void);
void x3_pxySetFieldMode(int enabled);
void x3_XenoActorSetHoldFlag(void);
void x3_XenoActorClearHoldFlag(void);
unsigned char *x3_XenoActorPoolInitDefault(void);
void x3_XenoActorReleaseAll(void);
void x3_xglStudioReset(void);
void x3_xglStudioMainCameraInit(void);
void x3_xglCameraSetPadPort(XglCamera *camera, int port);
void x3_setCurrentStudio(s32 studio_index);
void x3_studioCameraAt(XglCamera **camera, int index);
void x3_xglSleep(void);
void x3_xglRenderClearFrame(void);
void x3_gifStateClearModeHook(void);
void x3_gifStateSetEffectAlpha(s32 alphaType, s32 alpha);
void x3_gifStateSetDecrease(float step);
void x3_gifStateSetDepth(s32 depth);
void x3_gifStateSetFbp(s32 fbp);
void x3_gifStateSetBlur(s32 blur);
void x3_gifStateSetMode(s32 mode);
void x3_gifStateSetBlurDirection(Vector4 *color);

void x3_xglCurSetRotateY(float angle);
void x3_xglCurApplyVector(Vector4 *destination, const Vector4 *vector);
void x3_xglCdLoadOverlay(int overlay);
void x3_pxySetShadowUploadFlag(void);
void x3_nmlModelSetFogFarDist(float nearDist, float farDist, float density, float ratio);
void x3_nmlModelSetGlobalFogCol(Vector4 *color);
int x3_XenoActorAttachChildToJoint(XenoActor *parent, XenoActor *child, int joint);

/* Starts the blur effect of the pad button 1 with the direction of a look along the yaw of the main actor. */
static void x3_gtestBlurEffectStart(const GtestTransform *transform) {
    DoublewordAlignedVector4 mulColor = x3_gtestMulColorDefault;

    x3_gifStateClearModeHook();
    x3_xglCurSetRotateY(transform->rotation.y);
    x3_xglCurApplyVector(&mulColor, &mulColor);
    x3_gifStateSetBlurDirection(&mulColor);
    x3_gifStateSetEffectAlpha(0, 64);
    x3_gifStateSetDecrease(0.05f);
    x3_gifStateSetDepth(0x00FFFFFF);
    x3_gifStateSetFbp(0);
    x3_gifStateSetBlur(15);
    x3_gifStateSetMode(2);
}

/* Reads the map of a scene (model, texture and collision file) from the CD at the cursor into a new actor, scales it to
 * 1.0 and sets up the collision. sourceLine is the first line of the asserts in the original's file. */
static XenoActor *x3_gtestMapLoad(unsigned char **loadCursor, const char *pxyPath, const char *txyPath,
                                  const char *unduPath, int sourceLine) {
    XenoActor *mapActor;
    void *collisionLoaded;

    mapActor = x3_XenoActorAlloc();
    if (mapActor == 0) {
        x3_assertFailed(x3_gtestMapAssertText, x3_gtestSourceFileName, sourceLine);
    }
    mapActor->rsrc[XAct_Rsrc_MDL] = x3_xglCdReadFileAtCursor(loadCursor, pxyPath);
    mapActor->rsrc[XAct_Rsrc_TEX] = x3_xglCdReadFileAtCursor(loadCursor, txyPath);
    collisionLoaded = x3_xglCdReadFileAtCursor(loadCursor, unduPath);
    if (mapActor->rsrc[XAct_Rsrc_MDL] == 0) {
        x3_assertFailed(x3_gtestMapMdlAssertText, x3_gtestSourceFileName, sourceLine + 11);
    }
    if (mapActor->rsrc[XAct_Rsrc_TEX] == 0) {
        x3_assertFailed(x3_gtestMapTexAssertText, x3_gtestSourceFileName, sourceLine + 12);
    }
    if (collisionLoaded == 0) {
        x3_assertFailed(x3_gtestUnduDataAssertText, x3_gtestSourceFileName, sourceLine + 13);
    }
    mapActor->scale.x = 1.0f;
    mapActor->scale.y = 1.0f;
    mapActor->scale.z = 1.0f;
    x3_XenoActorRebuildBuffers(mapActor);
    x3_mapCollisionInit((MapFixupBlock *)collisionLoaded);
    return mapActor;
}

/* AMURO scene (debug menu row 11): loads the map and the amuro actor files, then runs the pad loop until the 0x08000100
 * buttons are all held. */
void x3_gtestAmuroScene(void) {
    GtestPaths pathTable = x3_gtestAmuroNameTable;
    GtestTransform transformRecord;
    unsigned char *fileCursor;
    XglCamera *camera;
    XenoActor *actor;
    s32 holdState;

    fileCursor = x3_memUpperAt(X3_UPPER_POOL);
    x3_XenoActorPoolInitDefault();
    holdState = 0;
    x3_xglStudioReset();
    x3_setCurrentStudio(0);
    x3_xglStudioMainCameraInit();
    camera = x3_xglStudioGetCamera2(0);
    camera->cameraState = 1;
    x3_xglCameraSetPadPort(camera, 1);
    x3_gtestMapLoad(&fileCursor, x3_gtestMapPxyPath, x3_gtestMapTxyPath, x3_gtestMapCollisionPath, 952);
    x3_mapCollisionObjectInit(&transformRecord.collision);
    transformRecord.collision.bits = 2;
    x3_GtestActorBlockInitFirst(&transformRecord);
    actor = x3_XenoActorAlloc();
    transformRecord.actor = actor;
    fileCursor = x3_GtestLoadActorFiles(actor, &pathTable, fileCursor);
    transformRecord.actor->scale.x = 1.0f;
    transformRecord.actor->shadowKind = 9;
    transformRecord.actor->scale.y = 1.0f;
    transformRecord.actor->scale.z = 1.0f;
    while ((x3_PadData[0].heldAndPressed & 0x08000100) != 0x08000100) {
        x3_pxyEnableFlag8();
        x3_pxySetFieldMode(1);
        x3_gtestLightSetGrey();
        if (holdState == 1) {
            x3_XenoActorSetHoldFlag();
        } else {
            x3_XenoActorClearHoldFlag();
        }
        {
            holdState = (holdState == 2) ? 1 : holdState;
            if (x3_PadData[0].pressed & 0x1000) {
                holdState = !(holdState == 1);
            }
            if (x3_PadData[0].repeated & 0x4000) {
                holdState = 2;
            }
            if (holdState != 1) {
                x3_gifStatus.decreaseGate = 0;
                x3_GtestTransformUpdateFromPad(&transformRecord);
            } else {
                x3_gifStatus.decreaseGate = holdState;
            }
        }
        if (x3_PadData[0].pressed & 1) {
            x3_gtestBlurEffectStart(&transformRecord);
        }
        x3_studioCameraAt(&camera, 0);
        x3_GtestStudioUpdate(&transformRecord, camera);
        x3_XenoActorDoit();
        x3_XenoActorDisp();
        x3_xglSleep();
    }
    gStateFrameCallback = 0;
    x3_XenoActorReleaseAll();
    x3_xglRenderClearFrame();
}

/* Sets up one Zaku record of a scene: its actor with the files of paths, the random heading, the collision object
 * and the start position. */
static void x3_gtestZakuSetup(GtestActorRecord *rec, const GtestPaths *paths, const Vector4 *startPosition,
                              float scale, unsigned char **loadCursor) {
    x3_gtestActorRecordReset(rec);
    rec->actor = x3_XenoActorAlloc();
    if (scale != 0.0f) {
        rec->actor->scale.x = scale;
        rec->actor->scale.y = scale;
        rec->actor->scale.z = scale;
    }
    *loadCursor = x3_GtestLoadActorFiles(rec->actor, paths, *loadCursor);
    x3_GtestRandomYawVector(&rec->vectorB, &rec->vectorA, 0.2f);
    x3_mapCollisionObjectInit(&rec->collision);
    rec->collision.bits = 2;
    QuadwordCopy(&rec->position, startPosition);
}

/* Attaches the machine gun actor to the first joint of the Zaku, with the files of paths, and starts the walk. */
static void x3_gtestZakuChildAttach(GtestActorRecord *rec, const GtestPaths *paths, unsigned char **loadCursor) {
    XenoActor *child;

    child = x3_XenoActorAlloc();
    rec->children[0] = child;
    *loadCursor = x3_GtestLoadActorFiles(child, paths, *loadCursor);
    x3_XenoActorAttachChildToJoint(rec->actor, rec->children[0], 1);
    x3_gtestActorPairSetMode(rec, 1);
}

/* AMURO 2 scene (row 12): loads the Amuro actor and the map E2_KML02, then four ms06 (Zaku) actors with one child each,
 * attached to joints; the same pad loop as gtestAmuroScene runs afterwards. */
void x3_gtestAmuroTwoScene(void) {
    GtestPaths amuroPaths = {x3_gtestAmuroPxyPath, x3_gtestAmuroTxyPath, x3_gtestAmuroXhrPath, x3_gtestAmuroXapPath};
    GtestPaths ms06Paths[4] = {{x3_gtestZakuAPxyPath, x3_gtestZakuATxyPath, x3_gtestZakuAXhrPath, x3_gtestZakuAXapPath},
                               {x3_gtestZakuBPxyPath, x3_gtestZakuBTxyPath, x3_gtestZakuBXhrPath, x3_gtestZakuBXapPath},
                               {x3_gtestZakuBPxyPath, x3_gtestZakuBTxyPath, x3_gtestZakuBXhrPath, x3_gtestZakuBXapPath},
                               {x3_gtestZakuBPxyPath, x3_gtestZakuBTxyPath, x3_gtestZakuBXhrPath, x3_gtestZakuBXapPath}};
    GtestPaths mgPaths = {x3_gtestZakuMgPxyPath, x3_gtestZakuMgTxyPath, x3_gtestZakuMgXhrPath, x3_gtestZakuMgXapPath};
    Vector4 startPosition = {-19.37f, 3.0f, 4.0f, 1.0f};
    GtestActorRecord actorRecords[4];
    GtestTransform sceneInfo;
    unsigned char *loadCursor;
    XglCamera *camera;
    int holdState = 0;
    unsigned int i;

    loadCursor = x3_memUpperAt(X3_UPPER_POOL);
    x3_XenoActorPoolInitDefault();
    x3_xglStudioReset();
    x3_setCurrentStudio(0);
    x3_xglStudioMainCameraInit();
    camera = x3_xglStudioGetCamera2(0);
    camera->cameraState = 1;
    x3_xglCameraSetPadPort(camera, 1);

    x3_gtestMapLoad(&loadCursor, x3_gtestKmlMapPxyPath, x3_gtestKmlMapTxyPath, x3_gtestKmlMapUnduPath, 1164);
    x3_mapCollisionObjectInit(&sceneInfo.collision);
    sceneInfo.collision.bits = 2;

    x3_GtestActorBlockInitSecond(&sceneInfo);
    sceneInfo.actor = x3_XenoActorAlloc();
    loadCursor = x3_GtestLoadActorFiles(sceneInfo.actor, &amuroPaths, loadCursor);
    sceneInfo.actor->scale.x = 1.0f;
    sceneInfo.actor->shadowKind = 9;
    sceneInfo.actor->scale.y = 1.0f;
    sceneInfo.actor->scale.z = 1.0f;

    for (i = 0; i < 4; i++) {
        x3_gtestZakuSetup(&actorRecords[i], &ms06Paths[i], &startPosition, 1.8f, &loadCursor);
        x3_gtestZakuChildAttach(&actorRecords[i], &mgPaths, &loadCursor);
    }

    while ((x3_PadData[0].heldAndPressed & 0x08000100) != 0x08000100) {
        x3_pxyEnableFlag8();
        x3_pxySetFieldMode(1);
        x3_gtestLightSetGrey();
        if (holdState == 1) {
            x3_XenoActorSetHoldFlag();
        } else {
            x3_XenoActorClearHoldFlag();
        }
        if (holdState == 2) {
            holdState = 1;
        }
        if (x3_PadData[0].pressed & 0x1000) {
            holdState = (holdState != 1);
        }
        if (x3_PadData[0].repeated & 0x4000) {
            holdState = 2;
        }
        if (holdState != 1) {
            x3_gifStatus.decreaseGate = 0;
            x3_GtestTransformUpdateFromPad(&sceneInfo);
            for (i = 0; i < 4; i++) {
                x3_gtestZakuStep(&actorRecords[i], 0);
            }
        } else {
            x3_gifStatus.decreaseGate = 1;
        }
        if (x3_PadData[0].pressed & 1) {
            x3_gtestBlurEffectStart(&sceneInfo);
        }
        x3_studioCameraAt(&camera, 0);
        x3_GtestStudioUpdate(&sceneInfo, camera);
        x3_XenoActorDoit();
        x3_XenoActorDisp();
        x3_xglSleep();
    }
    gStateFrameCallback = 0;
    x3_XenoActorReleaseAll();
    x3_xglRenderClearFrame();
}

/*
 * GUNDAM scene (row 13): loads the map E2_SUI02 (rsrc[0], rsrc[1]) and the undulation file from the CD cursor, builds
 * the rx78 scene actor with its four children, then the two ms06 (Zaku) actor records with one child each, and runs the
 * pad loop until SELECT and START are held and pressed together (restart on a gtestZakuStep request).
 */
void x3_gtestGundamScene(void) {
    GtestPaths rx78Paths = x3_gtestAmuroPaths;
    GtestPaths childPaths[4];
    GtestTransform sceneInfo;
    GtestPaths ms06Paths[2];
    GtestPaths mgPaths = x3_gtestZakuMgPaths;
    DoublewordAlignedVector4 startPositions[2];
    GtestActorRecord actorRecords[2];
    DoublewordAlignedVector4 fogColor;
    unsigned char *loadCursor;
    XglCamera *camera;
    int holdState = 0;
    unsigned int i;

    memcpy(childPaths, x3_gtestChildPaths, sizeof(childPaths));
    memcpy(ms06Paths, x3_gtestZakuPathPairs, sizeof(ms06Paths));
    memcpy(startPositions, x3_gtestStartPositions, sizeof(startPositions));
    loadCursor = x3_memUpperAt(X3_UPPER_POOL);
    x3_xglCdLoadOverlay(2);
restart:
    x3_XenoActorPoolInitDefault();
    x3_xglStudioReset();
    x3_setCurrentStudio(0);
    x3_xglStudioMainCameraInit();
    camera = x3_xglStudioGetCamera2(0);
    camera->cameraState = 1;
    x3_xglCameraSetPadPort(camera, 1);

    x3_gtestMapLoad(&loadCursor, x3_gtestSuiMapPxyPath, x3_gtestSuiMapTxyPath, x3_gtestSuiMapUnduPath, 1409);
    x3_mapCollisionObjectInit(&sceneInfo.collision);
    sceneInfo.collision.bits = 2;

    x3_GtestTransformInit(&sceneInfo);
    sceneInfo.actor = x3_XenoActorAlloc();
    loadCursor = x3_GtestLoadActorFiles(sceneInfo.actor, &rx78Paths, loadCursor);
    sceneInfo.actor->position.z = 10.0f;
    sceneInfo.actor->shadowKind = 9;
    sceneInfo.actor->scale.x = 1.0f;
    sceneInfo.actor->scale.y = 1.0f;
    sceneInfo.actor->scale.z = 1.0f;

    for (i = 0; i < 4; i++) {
        sceneInfo.children[i] = x3_XenoActorAlloc();
        loadCursor = x3_GtestLoadActorFiles(sceneInfo.children[i], &childPaths[i], loadCursor);
        x3_XenoActorAttachChildToJoint(sceneInfo.actor, sceneInfo.children[i], i + 1);
    }
    x3_gtestActorGroupSetMode(&sceneInfo, 0);

    for (i = 0; i < 2; i++) {
        x3_gtestZakuSetup(&actorRecords[i], &ms06Paths[i], &startPositions[i], 0.0f, &loadCursor);
        x3_gtestZakuChildAttach(&actorRecords[i], &mgPaths, &loadCursor);
    }

    while ((x3_PadData[0].heldAndPressed & 0x08000100) != 0x08000100) {
        x3_pxyEnableFlag8();
        x3_pxySetFieldMode(1);
        gStateFrameCallback = x3_gifFadeFrameCallback;
        x3_gtestLightSetDefault();
        x3_pxySetShadowUploadFlag();
        fogColor = x3_gtestFogColorDefault;
        x3_nmlModelSetFogFarDist(16.0f, 150.0f, 0.1f, 0.25f);
        x3_nmlModelSetGlobalFogCol(&fogColor);
        if (holdState == 1) {
            x3_XenoActorSetHoldFlag();
        } else {
            x3_XenoActorClearHoldFlag();
        }
        if (holdState == 2) {
            holdState = 1;
        }
        if (x3_PadData[0].pressed & 0x1000) {
            holdState = (holdState != 1);
        }
        if (x3_PadData[0].repeated & 0x4000) {
            holdState = 2;
        }
        if (holdState != 1) {
            x3_gifStatus.decreaseGate = 0;
            x3_GtestTransformUpdateFromPad(&sceneInfo);
            for (i = 0; i < 2; i++) {
                if (x3_gtestZakuStep(&actorRecords[i], &sceneInfo)) {
                    goto restart;
                }
            }
        } else {
            x3_gifStatus.decreaseGate = 1;
        }
        if (x3_PadData[0].pressed & 1) {
            gStateFrameCallback = x3_gifFadeFrameCallback;
            x3_gGtestEffectFrames = 160;
        }
        x3_studioCameraAt(&camera, 0);
        x3_GtestStudioUpdate(&sceneInfo, camera);
        x3_XenoActorDoit();
        x3_XenoActorDisp();
        x3_xglSleep();
    }
    gStateFrameCallback = 0;
    x3_XenoActorReleaseAll();
    x3_xglRenderClearFrame();
}

/* .sdata: written by gtestGundamScene; the empty name the file-name tests compare with. */
int x3_gGtestEffectFrames = 0;

const char x3_gtestEmptyName[] = "";
