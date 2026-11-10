#ifndef INCLUDE_OV12_XRG_RAND_INT_H
#define INCLUDE_OV12_XRG_RAND_INT_H

#include "shared.h"

/* Angles are radians; the literals keep the original float spelling. */
#define XRG_PI 3.1415927f
#define XRG_TWO_PI 6.2831855f
#define XRG_HALF_PI 1.5707964f
#define XRG_QUARTER_PI 0.7853982f
#define XRG_THREE_QUARTER_PI 2.3561945f
#define XRG_EIGHTH_PI 0.3926991f
#define XRG_THREE_EIGHTH_PI 1.1780972f
#define XRG_FIVE_EIGHTH_PI 1.9634955f
#define XRG_SEVEN_EIGHTH_PI 2.7488937f

/* XrgRand scales rand() by 1 / 2^31 into [0, 1). */
#define XRG_RAND_UNIT 4.656613e-10f

/* Floats in one RgMatrix, and in one RgVector row of it. */
#define XRG_MATRIX_FLOATS 16
#define XRG_VECTOR_FLOATS 4

/* Functions and data used by other translation units. */
int x1_XrgRandInt(void);
float x1_XrgRand(float lower, float upper);
int x1_XrgRandIntRange(int lower, int upper);

float *x1_XrgVectorZero(void);
float *x1_XrgVectorX(void);
float *x1_XrgVectorY(void);
float *x1_XrgVectorZ(void);

void x1_XrgUnitVector(RgVector vector);
void x1_XrgSetVector(RgVector destination, float x, float y, float z, float w);
void x1_XrgSetIVector(int destination[4], int x, int y, int z, int w);
void x1_XrgSetIVectorXYZ(int destination[4], int x, int y, int z);
void x1_XrgSetVectorXYZ(RgVector destination, float x, float y, float z);
void x1_XrgClearVector(RgVector destination);
void x1_XrgAddVector(RgVector destination, RgVector first, RgVector second);
void x1_XrgAddVectorXYZ(RgVector destination, RgVector first, RgVector second);
void x1_XrgSubVector(RgVector destination, RgVector first, RgVector second);
void x1_XrgSubVectorXYZ(RgVector destination, RgVector first, RgVector second);
void x1_XrgScaleVector(RgVector destination, RgVector source, float scale);
void x1_XrgScaleVectorXYZ(RgVector destination, RgVector source, float scale);
void x1_XrgCopyVectorXYZ(RgVector destination, RgVector source);
void x1_XrgCopyVector(RgVector destination, RgVector source);
void x1_XrgLinearIntpVector(RgVector destination, RgVector first, RgVector second, float weight);
void x1_XrgNegateVector(RgVector destination, RgVector source);
float x1_XrgLengthVector(RgVector source);
float x1_XrgNormalizeVector(RgVector destination, RgVector source);
void x1_XrgOuterVector(RgVector destination, RgVector first, RgVector second);
float x1_XrgInnerVector(RgVector first, RgVector second);
float x1_XrgInnerVectorXYZW(RgVector first, RgVector second);
void x1_XrgRandVector(RgVector destination);
void x1_XrgRandVectorRange(RgVector destination, float pitchRange, float yawRange);
void x1_XrgApplyVector(RgVector destination, RgMatrix matrix, RgVector vector);
void x1_XrgRotVector(RgVector destination, RgMatrix matrix, RgVector vector);

void x1_clearRgMatrix(RgMatrix matrix);
void x1_XrgCopyMatrix(RgMatrix destination, const RgMatrix source);
void x1_XrgUnitMatrix(RgMatrix destination);
void x1_XrgMulMatrix(RgMatrix destination, RgMatrix left, RgMatrix right);
void x1_XrgTransMatrix(RgMatrix destination, RgMatrix source, RgVector translation);
void x1_XrgRotMatrixX(RgMatrix destination, RgMatrix source, float angle);
void x1_XrgRotMatrixY(RgMatrix destination, RgMatrix source, float angle);
void x1_XrgRotMatrixZ(RgMatrix destination, RgMatrix source, float angle);
void x1_XrgInvMatrix(RgMatrix destination, const RgMatrix source);
void x1_XrgCalcMatrixYtoZ(RgMatrix matrix, RgVector zAxis, RgVector yAxis);
void x1_XrgCalcMatrixZtoY(RgMatrix matrix, RgVector zAxis, RgVector yAxis);
void x1_XrgCalcMatrixXtoY(RgMatrix matrix, RgVector xAxis, RgVector yAxis);
void x1_XrgCalcMatrixXtoZ(RgMatrix matrix, RgVector xAxis, RgVector zAxis);
float x1_XrgCalcRotY(RgVector vector);

void x1_XrgClearMatStack(void);
void x1_XrgPushMatStack(void);
void x1_XrgSetTopMatStack(const RgMatrix source);
void x1_XrgPopMatStack(void);
void x1_XrgMulMatStack(RgMatrix matrix);
void x1_XrgTransMatStack(float x, float y, float z);
void x1_XrgRotMatStack(float angle_x, float angle_y, float angle_z);
float *x1_XrgTopMatStack(void);
void x1_XrgCopyMatStack(RgMatrix destination);

void x1_XrgCalcPlaneNorm(RgVector normal, RgVector p0, RgVector p1, RgVector p2);
void x1_XrgCalcPlane(RgVector plane, RgVector p0, RgVector p1, RgVector p2);
int x1_XrgIsTriIntersectedByRay(RgVector origin, RgVector direction, RgVector triangle[3], float *distance);
int x1_XrgQuantAngle(float angle);
int x1_XrgQuantAngle4(float angle);

#endif /* INCLUDE_OV12_XRG_RAND_INT_H */
