#ifndef INCLUDE_MAIN_MODEL_CALC_CLIP_H
#define INCLUDE_MAIN_MODEL_CALC_CLIP_H

#include "shared.h"

/* Functions of src/main/model_calc_clip.c that other files call. */

void x3__CurRotTransPersFog(Vector4 *out, const Vector4 *in, const Vector4 *fog);
int x3__CurRotTransPersClipFloat(Vector4 *out, const Vector4 *in);
/* clip points at two consecutive matrices (eight rows). */
void x3__ModelCalcClipInitMat1(Matrix4 clip, Matrix4 matrix);
int x3__ModelCalcClipMat1(const Vector4 *model);
int x3__ModelCalcClipMat1Xy(const Vector4 *model);
float x3_pxyKeyInterpolate(const Vector4 *keyA, const Vector4 *keyB, float time, float blend);
void x3__CurMatrixMul33normXYZW(float *normalizedVertices, const float *vertices);

#endif /* INCLUDE_MAIN_MODEL_CALC_CLIP_H */
