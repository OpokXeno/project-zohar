#include "common.h"

#include "shared.h"
#include "main/actorMotionLength.h"
#include "main/xgl_2.h"
void x3_xglMatrixMul(Matrix4 productMatrix, Matrix4 left, Matrix4 right);

typedef struct MotionSet {
    u8 unmodeled_00[0x8];
    u32 motionCount;
    int entryOffset[1]; /* self-relative offsets of the entries, from the start of the set */
} MotionSet;

typedef struct MotionEntry {
    u8 unmodeled_00[0xC];
    float lengthFrames; /* +0x0C */
} MotionEntry;

typedef struct PlayRateBlock {
    AlignedVector4 unmodeled_00; /* +0x00 */
    float unmodeled_10;          /* +0x10 */
    float playRate;              /* +0x14 */
} PlayRateBlock;

typedef struct ActorMotionView {
    u8 unmodeled_000[0xB0];
    Matrix4 localMatrix;
    u8 unmodeled_0F0[0x514 - 0xF0];
    MotionSet *ownMotionSet;   /* +0x514: own set, motion numbers below 50 */
    MotionSet *extraMotionSet; /* +0x518: extra set, motion numbers 50 and up */
    u8 unmodeled_51C[0x544 - 0x51C];
    Matrix4 *jointMatrixTable; /* +0x544 */
    u8 unmodeled_548[0x560 - 0x548];
    PlayRateBlock playRateBlock; /* +0x560 */
} ActorMotionView;

/* Writes the world position of joint `index` (translation of localMatrix * jointMatrixTable[index + 1]) into position,
 * with w = 1. */
void x3_actorJointPosition(Vector4 *position, ActorMotionView *actor, int index) {
    Matrix4 productMatrix;

    x3_xglMatrixMul(productMatrix, actor->localMatrix, actor->jointMatrixTable[index + 1]);
    position->x = productMatrix[3][0];
    position->y = productMatrix[3][1];
    position->z = productMatrix[3][2];
    position->w = 1.0f;
}

/* Length in frames of motion `index` minus 3, as a whole number; the set is chosen by the number (50 and up: extra
   set). 0 when the set is missing or the number is beyond its count. */
int x3_actorMotionLength(ActorMotionView *actor, unsigned int index) {
    MotionSet *motionSet;

    if (index >= 50) {
        motionSet = actor->extraMotionSet;
        index -= 50;
    } else {
        motionSet = actor->ownMotionSet;
    }
    if (motionSet == 0) {
        return 0;
    }
    if (index >= motionSet->motionCount) {
        return 0;
    }
    /* kept: the entry table is addressed from +12 so the address add keeps its operand order */
    return (int)((MotionEntry *)((u8 *)motionSet + ((int *)((u8 *)motionSet + 12))[index]))->lengthFrames - 3;
}

/* Blend time of motion `index`: its length over the play rate and the default scale of camera 0, times 0.5, at most
   10.0f. Returns 10.0f when the motion or the rate is missing. */
f32 x3_actorMotionBlendTime(ActorMotionView *actor, u32 index) {
    MotionSet *motionSet;
    XglCamera *camera;
    MotionEntry *motionEntry;
    PlayRateBlock *playRateBlock;
    f32 playRate;
    f32 blendTime;

    playRateBlock = &actor->playRateBlock;
    if (index >= 50) {
        motionSet = actor->extraMotionSet;
        index -= 50;
    } else {
        motionSet = actor->ownMotionSet;
    }
    if (motionSet == 0) {
        return 10.0f;
    }
    if (index >= motionSet->motionCount) {
        return 10.0f;
    }
    camera = x3_xglStudioGetCamera2(0);
    playRate = playRateBlock->playRate * camera->defaultScale;
    if (playRate != 0.0f) {
        /* kept: same address spelling as the length function above */
        motionEntry = (MotionEntry *)((u8 *)motionSet + ((int *)((u8 *)motionSet + 12))[index]);
        blendTime = motionEntry->lengthFrames / playRate * 0.5f;
        if (!(blendTime < 10.0f)) {
            blendTime = 10.0f;
        }
        return blendTime;
    }
    return 10.0f;
}
