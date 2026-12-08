#include "common.h"
#include "shared.h"
#include "main/rg_dispmodel.h"
#include "main/stepMove.h"

#include "main/breakablePart.h"
#include "main/doorSpawner.h"
#include "main/pickupCreate.h"
#include "main/terminalObject.h"
#include "main/trap.h"
#include "main/treasureBoxSpawn.h"
#include "main/playerSpawner.h"
Vector4 *x3_MMathSubVectorDivS(Vector4 *outVector, const Vector4 *lhs, const Vector4 *rhs, float scale);
float x3_MMathCalcRotNear(float fromAngle, float toAngle);

/* The timed moves of a unit live in its moveState block: bit 0 of moveFlags runs the position move, bit 2 the rotation
 * move, bit 4 the scale move and bit 6 the alpha move, each with its own frame counter in framesLeft. */

/* Native move and moveOffset: starts the position move of a unit: step = (target - present position) / frameCount, at
 * least one frame. */
void x3_mapUnitMoveStart(RgDispModel *model, int frameCount, const Vector4 *target) {
    if (frameCount <= 0) {
        frameCount = 1;
    }
    model->moveState.moveFlags |= 1;
    model->moveState.framesLeft[0] = frameCount;
    x3_MMathSubVectorDivS(&model->moveState.offsetPosition, target, &model->position, frameCount);
}

/* Native rotate: starts the rotation move: per-frame step of the shortest turn (MMathCalcRotNear) to the target on x, y
 * and z. */
void x3_mapUnitRotateStart(RgDispModel *model, int frameCount, const Vector4 *target) {
    RgDispModelState *moveState = &model->moveState;

    if (frameCount <= 0) {
        frameCount = 1;
    }
    moveState->moveFlags |= 4;
    moveState->framesLeft[1] = frameCount;
    moveState->offsetRotation.x = x3_MMathCalcRotNear(model->rotation.x, target->x) / frameCount;
    moveState->offsetRotation.y = x3_MMathCalcRotNear(model->rotation.y, target->y) / frameCount;
    moveState->offsetRotation.z = x3_MMathCalcRotNear(model->rotation.z, target->z) / frameCount;
    moveState->offsetRotation.w = 1.0f;
}

/* Native scale: starts the scale move: step = (target - present scale) / frameCount. */
void x3_mapUnitScaleStart(RgDispModel *model, int frameCount, const Vector4 *target) {
    if (frameCount <= 0) {
        frameCount = 1;
    }
    model->moveState.moveFlags |= 0x10;
    model->moveState.framesLeft[2] = frameCount;
    x3_MMathSubVectorDivS(&model->moveState.offsetScale, target, &model->scale, frameCount);
}

/* Native transparent: starts the alpha move: target alpha clamped to 0..1, step = (target - present alpha) /
 * frameCount. */
void x3_mapUnitFadeStart(RgDispModel *model, int frameCount, float ratio) {
    RgDispModelState *moveState = &model->moveState;
    float delta;

    ratio = ratio < 0.0f ? 0.0f : (ratio > 1.0f ? 1.0f : ratio);
    delta = ratio - model->alpha;
    if (frameCount <= 0) {
        frameCount = 1;
    }
    moveState->alphaStep = delta / frameCount;
    moveState->framesLeft[3] = frameCount;
    moveState->moveFlags |= 0x40;
    moveState->alphaTarget = ratio;
}

void x3_invisibleActorBindGround(RgDispModel *self, s32 handleId);

/* Native setUnduID: binds a unit to a ground mesh by calling the ground binder of its kind (see map-units.md Ground
 * binding). The binders' results are not used: the callers take nothing back. */
void x3_mapUnitBindGround(RgDispModel *model, int arg) {

    switch (model->spawnKind) {
    case 0x1: x3_playerBindGround(model, arg); break;
    case 0x2: x3_personBindGround(model, arg); break;
    case 0x4: x3_castCharacterBindGround(model, arg); break;
    case 0x10: x3_breakablePartBindGround(model, arg); break;
    case 0x40: x3_breakableObjectBindGround(model, arg); break;
    case 0x80: x3_invisibleActorBindGround(model, arg); break;
    case 0x100: x3_doorBindGround(model, arg); break;
    case 0x200: x3_treasureBoxBindGround(model, arg); break;
    case 0x400: x3_pickupBindGround(model, arg); break;
    case 0x8000: x3_terminalRestartEffect(model, arg); break;
    case 0x10000: x3_trapBindGround(model, arg); break;
    }
}
