/*
 * TU-local declarations of main/tu100 (src/main/xgl_2.c).
 */

#ifndef SRC_MAIN_XGL_2_H
#define SRC_MAIN_XGL_2_H

#include "shared.h"
#include "main/xgl_2.h"

typedef unsigned int XglQuadword __attribute__((mode(TI)));

void x1_xglMatrix2Quaternion(float quaternion[4], const Matrix *matrix);

void x1_xglVectorClamp(Vector4 *destination, const Vector4 *source, float minimum, float maximum);

void x1_xglVectorClampXYZ(Vector4 *destination, const Vector4 *source, float minimum, float maximum);

void x1_xglMatrixTrans(Matrix4 destination, const Matrix4 source, const float translation[4]);

void x1_xglRandSeedInit(void);
void x1_xglFSrand(float seed);
void x1_xglVectorDiv(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor);

void x1_xglVectorDivXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor);

void x1_xglVectorMulAddXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *addend);

void x1_xglVectorMulSub(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *subtrahend);

void x1_xglVectorMulSubXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *subtrahend);

void x1_xglVectorDivAdd(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor, const Vector4 *addend);

void x1_xglVectorDivAddXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor, const Vector4 *addend);

void x1_xglVectorDivSub(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor, const Vector4 *subtrahend);

void x1_xglVectorDivSubXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor,
                        const Vector4 *subtrahend);

extern void x1_xglMatrixMul(Matrix *destination, Matrix *left, Matrix *right);
void x1_xglVectorScaleAdd(float scale, Vector4 *destination, const Vector4 *source, const Vector4 *other);

void x1_xglVectorScaleSub(float scale, Vector4 *destination, const Vector4 *source, const Vector4 *other);

void x1_xglVectorScaleSubXYZ(float scale, Vector4 *destination, const Vector4 *source, const Vector4 *other);

void x1_xglVectorInterXYZ(float fraction, Vector4 *destination, const Vector4 *x1_start, const Vector4 *end);

float x1_xglVectorInner4(const Vector4 *left, const Vector4 *right);

/*
 * xglMatrixStack*: the thin wrappers of the matrix stack routines of the resident VU0
 * microprogram. Each one passes its arguments in the registers of the unit and starts the
 * routine at its entry address, one of the X1_VU0_MICRO_ values of x1_vecmath.h.
 */
void x1_xglMatrixStackRotV(const float axis[4], float angle);
void x1_xglMatrixStackPushUnit(void);
void x1_xglMatrixStackRTPS(Vector4 *out, const Vector4 *point, const Vector4 *scale, const Vector4 *offset);

#endif /* SRC_MAIN_XGL_2_H */
