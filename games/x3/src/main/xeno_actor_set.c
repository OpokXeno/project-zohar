#include "common.h"
#include "shared.h"

#include "main/xenoActor.h"

void x3_xglCurSetTranslate(const float *translation);
void x3_xglCurMulRotateZ(float angle);
void x3_xglCurMulRotateY(float angle);
void x3_xglCurMulRotateX(float angle);
void x3_xglCurMulScaleXYZ(const float *scale);
/* int: the tail jump forwards the callee's v0, which the function returns. */
int x3_xglCurApplyVector(Vector4 *destination, const Vector4 *vector);
/* Direction table at 0x4ADF80 (scaffold label gFocusDirectionOffsets): one float pair per direction. */
extern float x3_gFocusDirectionOffsets[][2];

/* Blends the focus point 10 percent toward gFocusDirectionOffsets[direction] for direction below 9; drawFlags bit 0x100
 * is set while the focus is non-zero and cleared when it is zero. */
void x3_xenoActorSetFocusDirection(struct XenoActor *actor, int direction) {
    if (direction < 9) {
        actor->focusX = actor->focusX * 0.9f + x3_gFocusDirectionOffsets[direction][0] * 0.1f;
        actor->focusY = actor->focusY * 0.9f + x3_gFocusDirectionOffsets[direction][1] * 0.1f;
        if (actor->focusX != 0.0f || actor->focusY != 0.0f) {
            actor->drawFlags |= 0x100;
        } else {
            actor->drawFlags &= ~0x100;
        }
    }
}

/* Transforms the origin of the actor HRC transform (translation, Z, Y, X rotation, scale) into worldPoint with w = 1.
 * Returns 0 when the actor has no HRC data, else the result of xglCurApplyVector. */
int x3_xenoActorTransformPoint(struct XenoActor *actor, Vector4 *worldPoint) {
    XenoHrc *hrc = actor->pHrcData;
    XenoTransform *transform;

    if (hrc == 0) {
        return 0;
    }
    transform = &hrc->transform;
    x3_xglCurSetTranslate(transform->translation);
    x3_xglCurMulRotateZ(transform->rotationZ);
    x3_xglCurMulRotateY(transform->rotationY);
    x3_xglCurMulRotateX(transform->rotationX);
    x3_xglCurMulScaleXYZ(transform->scale);
    worldPoint->x = transform->point[0];
    worldPoint->y = transform->point[1];
    worldPoint->z = transform->point[2];
    worldPoint->w = 1.0f;
    return x3_xglCurApplyVector(worldPoint, worldPoint);
}

/* Sets stateFlags bit 0x80 (state A of the motion package) of the actor; ov02/robo.c sets it on its motion actors. */
void x3_xenoActorSetMotionStateBit80(struct XenoActor *actor) {
    actor->stateFlags |= 0x80;
}

float x3_gFocusDirectionOffsets[][2] = {
    {0.0f, 0.0f},
    {0.0f, -0.100000001f},
    {0.0f, 0.150000006f},
    {0.100000001f, 0.0f},
    {-0.100000001f, 0.0f},
    {0.100000001f, -0.100000001f},
    {-0.100000001f, -0.100000001f},
    {0.100000001f, 0.150000006f},
    {-0.100000001f, 0.150000006f},
    {0.0f, 0.0f},
};
