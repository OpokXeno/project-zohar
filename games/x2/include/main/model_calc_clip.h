#ifndef INCLUDE_MAIN_MODEL_CALC_CLIP_H
#define INCLUDE_MAIN_MODEL_CALC_CLIP_H

#include "shared.h"

/* Functions of src/main/model_calc_clip.c that other files call. */

void x2__CurRotTransPersFog(Vector4 *out, const Vector4 *in, const Vector4 *fog);
int x2__CurRotTransPersClipFloat(Vector4 *out, const Vector4 *in);
/* clip points at two consecutive matrices (eight rows). */
void x2__ModelCalcClipInitMat1(Matrix4 clip, Matrix4 matrix);
int x2__ModelCalcClipMat1(const Vector4 *model);
int x2__ModelCalcClipMat1Xy(const Vector4 *model);

#endif /* INCLUDE_MAIN_MODEL_CALC_CLIP_H */
