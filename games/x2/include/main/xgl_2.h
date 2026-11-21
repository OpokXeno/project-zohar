#ifndef INCLUDE_MAIN_XGL_2_H
#define INCLUDE_MAIN_XGL_2_H

#include "shared.h"
#include "main/cur_matrix_asm.h"

/* Functions of src/main/xgl_2.c that other files call. */

/* A 4x4 matrix as xgl_2.c and nml_model_set.c read it: floats, rows, words or quadwords. */
typedef unsigned int XglMatrixQuadword __attribute__((mode(TI)));

typedef union Matrix {
    float elements[16];
    Matrix4 rows;
    int words[4][4];
    XglMatrixQuadword quadwords[4];
    Vector4 vectors[4];
} Matrix;

/* Functions of src/main/xgl_2.c (the whole xgl_2 file) that other files call. */

/* Random numbers and number conversions. */
unsigned short x2_xglSRand(void);
/* PORT: reads and sets the state of the generator of x2_xglSRand, for a draw that runs again
 * between two logic frames with the numbers that its logic frame took. */
unsigned long long x2_xglRandStateGet(void);
void x2_xglRandStateSet(unsigned long long state);
float x2_xglFRand(void);
int x2_F2I(float value);
float x2_I2F(int value);

/* Trigonometry. */
float x2_xglSin(float angle);
float x2_xglCos(float angle);
float x2_xglAtan2(float y, float x);
void x2_xglEulerFromRotation(Vector4 *euler, Vector4 *rotation);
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

extern XglMatrixStack x2_xglMatrixStack;

void x2_xglGeometryInit(void);

/* Memory copies. */
void x2_xglMemCopy64(void *destination, const void *source, int count);
void x2_xglMemCopy16(void *destination, const void *source, int count);

/* Vector helpers. */
void x2_xglRandSeedInit(void);
void x2_xglFSrand(float seed);
void x2_xglVectorDiv(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor);
void x2_xglVectorDivXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor);
void x2_xglVectorMulAddXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *addend);
void x2_xglVectorMulSub(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *subtrahend);
void x2_xglVectorMulSubXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *subtrahend);
void x2_xglVectorDivAdd(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor, const Vector4 *addend);
void x2_xglVectorDivAddXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor, const Vector4 *addend);
void x2_xglVectorDivSub(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor, const Vector4 *subtrahend);
void x2_xglVectorDivSubXYZ(Vector4 *destination, const Vector4 *numerator, const Vector4 *divisor,
                        const Vector4 *subtrahend);
void x2_xglVectorSubXYZ(Vector4 *destination, const Vector4 *left, const Vector4 *right);
void x2_xglVectorMulAdd(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *addend);
void x2_xglVectorScale(Vector4 *destination, const Vector4 *source, float scale);
void x2_xglVectorScaleXYZ(Vector4 *destination, const Vector4 *source, float scale);
void x2_xglVectorScaleAddXYZ(Vector4 *destination, const Vector4 *source, float scale, const Vector4 *addend);
void x2_xglVectorInner(float *destination, const Vector4 *left, const Vector4 *right);
void x2_xglVectorOuter(Vector4 *destination, const Vector4 *first, const Vector4 *second);
void x2_xglVectorLength(float *destination, const Vector4 *vector);
float x2_xglPointLength(Vector4 *from, Vector4 *to);
float x2_xglPointLengthXZ(Vector4 *from, Vector4 *to);
void x2_xglVectorNormal(Vector4 *destination, const Vector4 *source);
void x2_xglPlaneParameter(Vector4 *plane, const Vector4 *a, const Vector4 *b, const Vector4 *c);
void x2_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);
void x2_xglRotTransPersN(ScreenVector4 *destination, Matrix4 matrix, const Vector4 *source, int count, int cameraId);

/* Matrix helpers. */
extern Matrix4 x2_xglIdentityMatrix;
extern Matrix4 x2_xglUnit4sMatrix;
void x2_xglMatrixUnit(Matrix4 destination);
void x2_xglMatrixMul(Matrix4 destination, Matrix4 left, Matrix4 right);
void x2_xglMatrixInverse(Matrix *destination, Matrix *source);
void x2_xglMatrixScale(Matrix *destination, Matrix *source, const Vector4 *scale);
void x2_xglMatrixTrans(Matrix *destination, Matrix *source, const Vector4 *translation);
void x2_xglMatrixRotX(Matrix4 destination, Matrix4 source, float angle);
void x2_xglMatrixRotY(Matrix4 destination, Matrix4 source, float angle);
void x2_xglMatrixRotZ(Matrix4 destination, Matrix4 source, float angle);

/* The VU0 matrix stack. */
void x2_xglMatrixStackUnit(void);
void x2_xglMatrixStackMul(Matrix4 matrix);
void x2_xglMatrixStackInverse(void);
void x2_xglMatrixStackScale(const Vector4 *vector);
void x2_xglMatrixStackTrans(const Vector4 *vector);
void x2_xglMatrixStackRotX(float angle);
void x2_xglMatrixStackRotY(float angle);
void x2_xglMatrixStackRotZ(float angle);
void x2_xglMatrixStackFrustum(float left, float right, float bottom, float top, float nearPlane, float farPlane);
void x2_xglMatrixStackSave(Matrix4 matrix);
void x2_xglMatrixStackLoad(Matrix4 matrix);
void x2_xglMatrixStackPush(void);
void x2_xglMatrixStackPop(u32 value);
void x2_xglMatrixStackMulVector(Vector4 *destination, const Vector4 *source);
void x2_xglMatrixStackRTPS(ScreenVector4 *destination, const Vector4 *point, Vector4 *screenScale, Vector4 *screenOffset);

#endif /* INCLUDE_MAIN_XGL_2_H */
