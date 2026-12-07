#include "common.h"
#include "main/xenoActor.h"
#include "main/xgl_camera.h"

typedef int s32;

void x3_xglMatrixMul(Matrix4 destination, Matrix4 left, Matrix4 right);
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);

/* Multiplies the actor local matrix by the matrix of joint jointIndex and maps gDefaultSpringOffset through the product
 * into jointPosition (tu362.c calls it with joint 1). */
void x3_xenoActorTransformJointPoint(XenoActor *actor, s32 jointIndex, Vector4 *jointPosition) {
    Matrix4 matrix;

    x3_xglMatrixMul(matrix, actor->localMatrix, actor->jointMatrices[jointIndex].m);
    x3_xglVectorMulMat(jointPosition, matrix, &x3_gDefaultSpringOffset);
}

extern XenoActor **x3_XenoActorActiveTable;
extern s32 x3_XenoActorPoolCount;

/* Sets attribute bit 0x8 (bitIsSet != 0) or clears it on every live actor of the active table (null slots skipped). */
void x3_xenoActorFreezeAll(s32 bitIsSet) {
    s32 remaining;
    XenoActor **activeSlot;
    XenoActor *activeActor;

    if (x3_XenoActorPoolCount > 0) {
        activeSlot = x3_XenoActorActiveTable;
        remaining = x3_XenoActorPoolCount;
        do {
            activeActor = *activeSlot;
            activeSlot += 1;
            if (activeActor != 0) {
                if (bitIsSet != 0) {
                    activeActor->attr |= 8;
                } else {
                    activeActor->attr &= 0xFFF7;
                }
            }
            remaining -= 1;
        } while (remaining != 0);
    }
}

void x3_xrgPartsResetStates(TiMRPackage *pPack);

/* Resets the parts states of the actor motion package (motionPack, +0x560) through xrgPartsResetStates. */
void x3_xenoActorResetParts(XenoActor *actor) {
    x3_xrgPartsResetStates(&actor->motionPack);
}
