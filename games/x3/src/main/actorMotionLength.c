#include "common.h"

#include "shared.h"
#include "main/actorMotionLength.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"
void x3_xglMatrixMul(Matrix4 productMatrix, Matrix4 left, Matrix4 right);

/* Port: these functions read the actor record through its members. The original reached the record through a view of
 * fixed offsets (the local matrix at +0xB0, motion tables 0 and 1 at +0x514 and +0x518, the global joint matrices at
 * +0x544 and the speed of motion state A at +0x574), which do not hold once the record keeps real pointers. */

typedef struct MotionSet {
    u8 unmodeled_00[0x8];
    u32 motionCount;
    int entryOffset[1]; /* self-relative offsets of the entries, from the start of the set */
} MotionSet;

typedef struct MotionEntry {
    u8 unmodeled_00[0xC];
    float lengthFrames; /* +0x0C */
} MotionEntry;

/* Motion table 0 (own set, motion numbers below 50) and motion table 1 (extra set, 50 and up) of the actor. */
#define ACTOR_OWN_MOTION_SET(actor) ((MotionSet *)(actor)->rsrc[XAct_Rsrc_XAP])
#define ACTOR_EXTRA_MOTION_SET(actor) ((MotionSet *)(actor)->rsrc[XAct_Rsrc_XAP + 1])

/* Writes the world position of joint `index` (translation of localMatrix * the global joint matrix index + 1) into
 * position, with w = 1. */
void x3_actorJointPosition(Vector4 *position, XenoActor *actor, int index) {
    Matrix4 productMatrix;

    x3_xglMatrixMul(productMatrix, actor->localMatrix, ((Matrix4 *)actor->pGlobalMat)[index + 1]);
    position->x = productMatrix[3][0];
    position->y = productMatrix[3][1];
    position->z = productMatrix[3][2];
    position->w = 1.0f;
}

/* Length in frames of motion `index` minus 3, as a whole number; the set is chosen by the number (50 and up: extra
   set). 0 when the set is missing or the number is beyond its count. */
int x3_actorMotionLength(XenoActor *actor, unsigned int index) {
    MotionSet *motionSet;

    if (index >= 50) {
        motionSet = ACTOR_EXTRA_MOTION_SET(actor);
        index -= 50;
    } else {
        motionSet = ACTOR_OWN_MOTION_SET(actor);
    }
    if (motionSet == 0) {
        return 0;
    }
    if (index >= motionSet->motionCount) {
        return 0;
    }
    return (int)((MotionEntry *)((u8 *)motionSet + motionSet->entryOffset[index]))->lengthFrames - 3;
}

/* Blend time of motion `index`: its length over the play rate (the speed of motion state A) and the default scale
   of camera 0, times 0.5, at most 10.0f. Returns 10.0f when the motion or the rate is missing. */
f32 x3_actorMotionBlendTime(XenoActor *actor, u32 index) {
    MotionSet *motionSet;
    XglCamera *camera;
    MotionEntry *motionEntry;
    f32 playRate;
    f32 blendTime;

    if (index >= 50) {
        motionSet = ACTOR_EXTRA_MOTION_SET(actor);
        index -= 50;
    } else {
        motionSet = ACTOR_OWN_MOTION_SET(actor);
    }
    if (motionSet == 0) {
        return 10.0f;
    }
    if (index >= motionSet->motionCount) {
        return 10.0f;
    }
    camera = x3_xglStudioGetCamera2(0);
    playRate = actor->stateSpeed * camera->defaultScale;
    if (playRate != 0.0f) {
        motionEntry = (MotionEntry *)((u8 *)motionSet + motionSet->entryOffset[index]);
        blendTime = motionEntry->lengthFrames / playRate * 0.5f;
        if (!(blendTime < 10.0f)) {
            blendTime = 10.0f;
        }
        return blendTime;
    }
    return 10.0f;
}
