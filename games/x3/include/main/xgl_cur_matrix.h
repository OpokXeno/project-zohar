#ifndef INCLUDE_MAIN_XGL_CUR_MATRIX_H
#define INCLUDE_MAIN_XGL_CUR_MATRIX_H

#include "shared.h"

/* Functions of src/main/xgl_cur_matrix.c that other files call. */

void x3_xglVectorCopy(Vector4 *outVector, const Vector4 *inVector);
void x3_xglVectorAddXYZ(Vector4 *outVector, const Vector4 *left, const Vector4 *right);
void x3_xglVectorSubXYZ(Vector4 *outVector, const Vector4 *minuend, const Vector4 *subtrahend);
void x3_xglVectorMul(Vector4 *outVector, const Vector4 *left, const Vector4 *right);
void x3_xglVectorNormalXyz(Vector4 *outVector, const Vector4 *inVector);
void x3_xglMatrixCopy(Vector4 *outMatrix, const Vector4 *inMatrix);
void x3_tiVu0LoadIdentityMatrix(void);
void x3_xglCurMatrixSet(Matrix4 matrix);
void x3_xglCurMatrixGet(Matrix4 matrix);
void x3_xglCurApplyVector(Vector4 *outVector, const Vector4 *vector);
void x3_xglCurApplyVectorXYZ(Vector4 *outVector, const Vector4 *inVector);
void x3_xglCurSetRotateX(float value);
void x3_xglCurSetRotateY(float angle);
void x3_xglCurSetRotateZ(f32 angle);
void x3_xglCurSetTranslate(const Vector4 *vector);
void x3_xglCurSetScale(f32 scale);
void x3_xglCurSetScaleXYZ(const Vector4 *scale);
void x3_xglCurMatrixSetLowerLeft(const f32 *lowerLeft);
void x3_xglCurMatrixMul(Matrix4 matrix);
void x3_xglCurMulRotateX(float angle);
void x3_xglCurMulRotateY(float angle);
void x3_xglCurMulRotateZ(float angle);
void x3_xglCurMulTranslate(float *translation);
void x3_xglCurMulScale(f32 scale);
void x3_xglCurMulScaleXYZ(const f32 scale[3]);
void x3_xglCurMulInvScaleXYZ(f32 scale[3]);
void x3_XrgMatrixToQuaternion(float quat[4], Matrix4 matrix);
int x3_XrgQuaternionFromVectors(Vector4 *quaternion, const Vector4 *left, const Vector4 *right);

/*
 * The current matrix and the view's scale and translation, for the files that compute with them
 * (cur_matrix_asm.c, model_calc_clip.c and the libraries that loaded the same registers of the
 * original's vector unit). Defined in xgl_cur_matrix.c.
 */
extern Matrix4 x3_xglCurMatrix;
extern Vector4 x3_xglCurViewScale;
extern Vector4 x3_xglCurViewTranslation;
/* out = the current matrix applied to (x, y, z, w), lane by lane in the original's order. */
void x3_xglCurTransform(float out[4], float x, float y, float z, float w);

#endif /* INCLUDE_MAIN_XGL_CUR_MATRIX_H */
