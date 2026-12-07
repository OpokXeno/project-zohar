#ifndef INCLUDE_MAIN_STEPMOVE_H
#define INCLUDE_MAIN_STEPMOVE_H

#include "shared.h"
#include "main/rg_dispmodel.h"

/* Natives of the timed moves of a map unit (stepMove.c). Each starts the move of one channel of the unit's moveState
 * over frameCount frames, at least one. */
void x3_mapUnitMoveStart(RgDispModel *model, int frameCount, const Vector4 *target);
void x3_mapUnitRotateStart(RgDispModel *model, int frameCount, const Vector4 *target);
void x3_mapUnitScaleStart(RgDispModel *model, int frameCount, const Vector4 *target);

/* Starts the alpha move toward ratio (clamped to 0..1) over frameCount frames. */
void x3_mapUnitFadeStart(RgDispModel *model, int frameCount, float ratio);

/* Binds a unit to a ground mesh through the binder of its kind. */
void x3_mapUnitBindGround(RgDispModel *model, int arg);

#endif /* INCLUDE_MAIN_STEPMOVE_H */
