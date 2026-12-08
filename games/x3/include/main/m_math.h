#ifndef INCLUDE_MAIN_M_MATH_H
#define INCLUDE_MAIN_M_MATH_H

#include "shared.h"
#include "main/xgl_2.h"

/* Functions and data of src/main/m_math.c that other files call. */

/* A point or a tangent of a Hermite curve. */
typedef Vector4 HermiteVector;

extern const AlignedVector4 x3_MMathUnitVector; /* (0, 0, 0, 1) */
extern const Matrix4 x3_MMathUnitMatrix;

void x3_MMathRandomSeed(int seed);
u32 x3_MMathRandomNext(void);
u32 x3_MMathMakeRandomInt(void);
f32 x3_MMathMakeRandom(void);
f32 x3_MMathMakeRandomSigned(void);
f32 x3_MMathMakeRandom2PI(void);
f32 x3_MMathMakeRandomPI(void);
f32 x3_MMathCalcRotNear(f32 fromAngle, f32 toAngle);
f32 x3_MMathCalcRotFar(f32 fromAngle, f32 toAngle);
Vector4 *x3_MMathLerpKeyPoint(Vector4 *outVector, const Vector4 *lhs, const Vector4 *rhs, float scale);
float *x3_MMathCalcHermite(float *destination, HermiteVector *tangent_first, HermiteVector *tangent_second,
                        HermiteVector *endpoint_first, HermiteVector *endpoint_second, float parameter);
void x3_MMathCalcHermitePrm(HermiteVector *tangent_start, HermiteVector *tangent_end, const HermiteVector *point_prev,
                         const HermiteVector *point_start, const HermiteVector *point_end,
                         const HermiteVector *point_next);
Vector4 *x3_MMathEvalCatmullRom(Vector4 *outVector, const Vector4 *previousPoint, const Vector4 *startPoint,
                             const Vector4 *endPoint, const Vector4 *nextPoint, float parameter);
Vector4 *x3_MMathEvalCatmullRomXYZ(Vector4 *outVector, const Vector4 *previousPoint, const Vector4 *startPoint,
                                const Vector4 *endPoint, const Vector4 *nextPoint, float parameter);
Vector4 *x3_MMathEvalBezier(Vector4 *outVector, const Vector4 *startPoint, const Vector4 *controlPoint1,
                         const Vector4 *controlPoint2, const Vector4 *endPoint, float parameter);
Vector4 *x3_MMathEvalBezierXYZ(Vector4 *outVector, const Vector4 *startPoint, const Vector4 *controlPoint1,
                            const Vector4 *controlPoint2, const Vector4 *endPoint, float parameter);
Vector4 *x3_MMathCubicBSplinePoint(Vector4 *outVector, const Vector4 *pointBefore, const Vector4 *segmentStart,
                                const Vector4 *segmentEnd, const Vector4 *pointAfter, f32 parameter);
Vector4 *x3_MMathDeg2RadVector(Vector4 *destination, const Vector4 *source);
Vector4 *x3_MMathDeg2RadVectorI(Vector4 *destination, const Vector4 *source);
Vector4 *x3_MMathRad2DegVector(Vector4 *destination, const Vector4 *source);
Vector4 *x3_MMathRad2DegVectorI(Vector4 *destination, const Vector4 *source);
Vector4 *x3_MMathNormalizeVector2(Vector4 *destination, const Vector4 *source);
float x3_MMathCalcLength(const Vector4 *vector);
float x3_MMathCalcLengthSquared(const Vector4 *vector);
float x3_MMathCalcLengthXY(const Vector4 *vector);
float x3_MMathCalcLengthXZ(const Vector4 *vector);
float x3_MMathCalcLengthYZ(const Vector4 *vector);
float x3_MMathCalcDist(const Vector4 *first, const Vector4 *second);
float x3_MMathCalcDistSquared(const Vector4 *fromPoint, const Vector4 *toPoint);
float x3_MMathCalcDistXZ(const Vector4 *first, const Vector4 *second);
Vector4 *x3_MMathCalcDirVector(Vector4 *destination, const Vector4 *source, const Vector4 *target);
float x3_MMathCalcDir(const Vector4 *first, const Vector4 *second);
Vector4 *x3_MMathCalcAngle(Vector4 *out, const Vector4 *source, const Vector4 *target);
Vector4 *x3_MMathCalcOffset(Vector4 *destination, const Vector4 *first, const Vector4 *second);
Vector4 *x3_MMathCalcOffsetXYZ(Vector4 *destination, const Vector4 *first, const Vector4 *second);
Vector4 *x3_MMathSubVectorMulS(Vector4 *destination, const Vector4 *first, const Vector4 *second, float scale);
Vector4 *x3_MMathSubVectorDivS(Vector4 *destination, const Vector4 *first, const Vector4 *second, float scale);
Vector4 *x3_MMathDivVector(Vector4 *destination, const Vector4 *first, const Vector4 *second);
Vector4 *x3_MMathDivVectorS(Vector4 *destination, const Vector4 *source, float scale);
Vector4 *x3_MMathDivVector4(Vector4 *destination, const Vector4 *first, const Vector4 *second);
Vector4 *x3_MMathDivVectorS4(Vector4 *destination, const Vector4 *source, float scale);
int x3_MMathIsVectorEqual(const Vector4 *first, const Vector4 *second);
int x3_MMathIsVectorEqual4(const Vector4 *first, const Vector4 *second);
float x3_MMathVectorDotProduct(const Vector4 *first, const Vector4 *second);
Vector4 *x3_MMathVectorCrossProduct(Vector4 *destination, const Vector4 *first, const Vector4 *second);
Vector4 *x3_MMathVectorInterpolation(Vector4 *destination, const Vector4 *first, const Vector4 *second, float parameter);
Vector4 *x3_MMathClampVectorXYZ(Vector4 *outVector, const Vector4 *inputVector, float minimum, float maximum);
Matrix4 *x3_MMathRotateMatrixX(Matrix4 *out, Matrix4 *matrix, float angle);
Matrix4 *x3_MMathRotateMatrixY(Matrix4 *out, Matrix4 *matrix, float angle);
Matrix4 *x3_MMathRotateMatrixZ(Matrix4 *out, Matrix4 *matrix, float angle);
Matrix4 *x3_MMathRotateMatrixXY(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles);
Matrix4 *x3_MMathRotateMatrixYX(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles);
Matrix4 *x3_MMathRotateMatrixXYZ(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles);
Matrix4 *x3_MMathRotateMatrixYXZ(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles);
Matrix4 *x3_MMathRotateMatrixZXY(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles);
Matrix4 *x3_MMathRotateMatrixZYX(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles);
Vector4 *x3_MMathApplyMatrix(Vector4 *out, Matrix4 *matrix, const Vector4 *vector);
Matrix4 *x3_MMathMulMatrix(Matrix4 *out, Matrix4 *rhs, Matrix4 *lhs);
Matrix4 *x3_MMathScaleMatrix(Matrix4 *out, Matrix4 *matrix, const Vector4 *scale);
Matrix4 *x3_MMathScaleMatrixRotS(Matrix4 *out, Matrix4 *matrix, float scale);
Matrix4 *x3_MMathScaleMatrixS(Matrix4 *out, const Matrix4 *matrix, float scale);
Matrix4 *x3_MMathTranslateMatrix(Matrix4 *out, Matrix4 *matrix, const Vector4 *translation);
Matrix4 *x3_MMathCalcLookAtMatrix(Matrix4 *out, const Vector4 *source, const Vector4 *target, const Vector4 *position,
                               float roll);
Matrix4 *x3_MMathTransposeMatrix3(Matrix4 *out, const Matrix4 *matrix);
Matrix4 *x3_MMathTransposeMatrix(Matrix4 *out, const Matrix4 *matrix);
Matrix4 *x3_MMathInvertAffineMatrix(Matrix4 *outMatrix, float *inputMatrix);
Matrix4 *x3_MMathCalcMatrixVector(Matrix4 *out, const Vector4 *target);
Vector4 *x3_MMathCalcVectorMatrixZ(Vector4 *outVector, Matrix4 *matrix);
Vector4 *x3_MMathCalcAngleMatrixZ(Vector4 *out, Matrix4 *matrix);
void x3_MMathRotTransPers(Vector4 *destination, const XglCamera *camera, const Matrix4 *matrix, const Vector4 *point);
int x3_MMathRotTransPersClip(Vector4 *destination, const XglCamera *camera, Matrix4 *matrix, const Vector4 *point);
int x3_MMathQuatBetweenVectors(Vector4 *destination, const Vector4 *from, const Vector4 *to);
Vector4 *x3_MMathQuatToMatrix(Vector4 *destination, const Vector4 *source);
Vector4 *x3_MMathQuatToMatrixReordered(Vector4 *destination, const Vector4 *source);

#endif /* INCLUDE_MAIN_M_MATH_H */
