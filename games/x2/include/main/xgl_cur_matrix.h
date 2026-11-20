#ifndef INCLUDE_MAIN_XGL_CUR_MATRIX_H
#define INCLUDE_MAIN_XGL_CUR_MATRIX_H

#include "shared.h"

/* Functions of src/main/xgl_cur_matrix.c that other files call. */

void x2_xglCurMatrixSet(Matrix4 matrix);
void x2_xglCurMatrixGet(Matrix4 matrix);
void x2_xglCurApplyVector(Vector4 *destination, const Vector4 *vector);
void x2_xglCurSetRotateX(float value);
void x2_xglCurSetRotateY(float angle);
void x2_xglCurSetRotateZ(f32 angle);
void x2_xglCurSetTranslate(const Vector4 *vector);
void x2_xglCurSetScale(f32 scale);
void x2_xglCurSetScaleXYZ(const Vector4 *scale);
void x2_xglCurMatrixMul(Matrix4 matrix);

/* The current matrix and the view's scale and translation, for the files that compute with them. */
extern Matrix4 x2_xglCurMatrix;
extern Vector4 x2_xglCurViewScale;
extern Vector4 x2_xglCurViewTranslation;
void x2_xglCurTransform(float out[4], float x, float y, float z, float w);

#endif /* INCLUDE_MAIN_XGL_CUR_MATRIX_H */
