#ifndef INCLUDE_MAIN_XGL_2_H
#define INCLUDE_MAIN_XGL_2_H

#include "shared.h"

typedef unsigned int XglQuadword __attribute__((mode(TI)));

typedef union Matrix {
    float elements[16];
    Matrix4 rows;
    XglQuadword quadwords[4];
} Matrix;

/*
 * The matrix stack of xglMatrixStack*: the current matrix and a ring of 32 saved matrices.
 * top is the entry the next push writes. A push past the last entry wraps to the first.
 */
enum { XGL_MATRIX_STACK_DEPTH = 32 };

typedef struct XglMatrixStack {
    Matrix4 current;
    Matrix4 entries[XGL_MATRIX_STACK_DEPTH];
    unsigned int top;
} XglMatrixStack;

extern XglMatrixStack x1_xglMatrixStack;

extern void x1_xglVectorLength(float *destination, const Vector4 *vector);
extern void x1_xglMatrixUnit(float matrix[4][4]);
void x1_xglMatrixInverse(Matrix4 destination, Matrix4 source);

void x1_xglMatrixReverse(Matrix4 destination, Matrix4 source);
void x1_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);

void x1_xglMatrixScale(Matrix4 destination, Matrix4 source, const float scale[4]);

extern void x1_xglMatrixStackUnit(void);
void x1_xglMatrixStackMul(Matrix4 matrix);
void x1_xglMatrixStackReverse(void);
void x1_xglMatrixStackInverse(void);
void x1_xglMatrixStackScale(const float scale[4]);
void x1_xglMatrixStackTrans(const float translation[4]);
extern void x1_xglMatrixStackRotX(float angle);
extern void x1_xglMatrixStackRotY(float angle);
extern void x1_xglMatrixStackRotZ(float angle);
extern void x1_xglMatrixStackSave(float matrix[4][4]);
unsigned short x1_xglSRand(void);
float x1_xglSin(float angle);
float x1_xglCos(float angle);
void x1_xglVectorScale(Vector4 *destination, const Vector4 *source, float scale);

/* Functions and data used by other translation units. */
float x1_I2F(int value);
void x1_xglMatrixStackMulVector(Vector4 *out, const Vector4 *vector);
int x1_F2I(float value);
void x1_xglVectorOuter(Vector4 *destination, const Vector4 *left, const Vector4 *right);
void x1_xglVectorScaleXYZ(Vector4 *destination, const Vector4 *source, float scale);
extern float x1_xglAtan2(float y, float x);
void x1_xglVectorNormal(Vector4 *destination, const Vector4 *source);
void x1_xglMatrixStackLoad(float matrix[4][4]);
float x1_xglFRand(void);
void x1_xglVectorInner(float *result, const Vector4 *left, const Vector4 *right);
unsigned int x1_xglLRand(void);
void x1_xglVectorScaleAddXYZ(float scale, Vector4 *destination, const Vector4 *source, const Vector4 *other);
void x1_xglVectorInter(float fraction, Vector4 *destination, const Vector4 *x1_start, const Vector4 *end);
void x1_xglMatrixStackPush(void);
void x1_xglMatrixStackPop(int count);
void x1_xglVectorMulAdd(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *addend);
void x1_xglMatrixStackFrustum(float left, float right, float bottom, float top, float nearPlane, float farPlane);

#endif /* INCLUDE_MAIN_XGL_2_H */
