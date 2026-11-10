/*
 * OV12 original TU 88: 0x00a4caf8..0x00a4e1e8 (60 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/xrg_rand_int.h"

/* rand() and libm come from the newlib runtime; this file only calls them. */

int x1_XrgRandInt(void) {
    return rand();
}

/* Returns a random float scaled to the range from lower to upper. */
float x1_XrgRand(float lower, float upper) {
    return (float)rand() * XRG_RAND_UNIT * (upper - lower) + lower;
}

/* Returns a random int from lower to upper - 1. */
int x1_XrgRandIntRange(int lower, int upper) {
    return (rand() % (upper - lower)) + lower;
}

static RgVector s_aRes_0 = {0.0f, 0.0f, 0.0f, 0.0f};

float *x1_XrgVectorZero(void) {
    return s_aRes_0;
}

void x1_XrgUnitVector(RgVector vector) {
    x1_XrgClearVector(vector);
    vector[3] = 1.0f;
}

static RgVector s_aRes_1 = {1.0f, 0.0f, 0.0f, 0.0f};

float *x1_XrgVectorX(void) {
    return s_aRes_1;
}

static RgVector s_aRes_2 = {0.0f, 1.0f, 0.0f, 0.0f};

float *x1_XrgVectorY(void) {
    return s_aRes_2;
}

static RgVector s_aRes_3 = {0.0f, 0.0f, 1.0f, 0.0f};

float *x1_XrgVectorZ(void) {
    return s_aRes_3;
}

void x1_XrgSetVector(RgVector destination, float x, float y, float z, float w) {
    destination[0] = x;
    destination[1] = y;
    destination[2] = z;
    destination[3] = w;
}

void x1_XrgSetIVector(int destination[4], int x, int y, int z, int w) {
    destination[0] = x;
    destination[1] = y;
    destination[2] = z;
    destination[3] = w;
}

void x1_XrgSetIVectorXYZ(int destination[4], int x, int y, int z) {
    destination[0] = x;
    destination[1] = y;
    destination[2] = z;
    destination[3] = 0;
}

void x1_XrgSetVectorXYZ(RgVector destination, float x, float y, float z) {
    destination[0] = x;
    destination[1] = y;
    destination[2] = z;
    destination[3] = 1.0f;
}

void x1_XrgClearVector(RgVector destination) {
    destination[0] = destination[1] = destination[2] = destination[3] = 0.0f;
}

void x1_XrgAddVector(RgVector destination, RgVector first, RgVector second) {
    destination[0] = first[0] + second[0];
    destination[1] = first[1] + second[1];
    destination[2] = first[2] + second[2];
    destination[3] = first[3] + second[3];
}

void x1_XrgAddVectorXYZ(RgVector destination, RgVector first, RgVector second) {
    destination[0] = first[0] + second[0];
    destination[1] = first[1] + second[1];
    destination[2] = first[2] + second[2];
}

void x1_XrgScaleVector(RgVector destination, RgVector source, float scale) {
    destination[0] = source[0] * scale;
    destination[1] = source[1] * scale;
    destination[2] = source[2] * scale;
    destination[3] = source[3] * scale;
}

void x1_XrgScaleVectorXYZ(RgVector destination, RgVector source, float scale) {
    destination[0] = source[0] * scale;
    destination[1] = source[1] * scale;
    destination[2] = source[2] * scale;
    destination[3] = source[3];
}

void x1_XrgCopyVectorXYZ(RgVector destination, RgVector source) {
    destination[0] = source[0];
    destination[1] = source[1];
    destination[2] = source[2];
}

void x1_XrgLinearIntpVector(RgVector destination, RgVector first, RgVector second, float weight) {
    float complement = 1.0f - weight;

    destination[0] = first[0] * weight + second[0] * complement;
    destination[1] = first[1] * weight + second[1] * complement;
    destination[2] = first[2] * weight + second[2] * complement;
    destination[3] = 1.0f;
}

void x1_XrgCopyVector(RgVector destination, RgVector source) {
    destination[0] = source[0];
    destination[1] = source[1];
    destination[2] = source[2];
    destination[3] = source[3];
}

float x1_XrgLengthVector(RgVector source) {
    float z_squared = source[2] * source[2];
    float y_squared = source[1] * source[1];
    float x_squared = source[0] * source[0];

    return __builtin_sqrtf(x_squared + y_squared + z_squared);
}

/* Normalizes source into destination and returns its length; a zero-length source gives a zero destination. */
float x1_XrgNormalizeVector(RgVector destination, RgVector source) {
    float length = __builtin_sqrtf(source[0] * source[0] + source[1] * source[1] + source[2] * source[2]);

    if (length <= 0.0f) {
        destination[0] = 0.0f;
        destination[1] = 0.0f;
        destination[2] = 0.0f;
    } else {
        destination[0] = source[0] / length;
        destination[1] = source[1] / length;
        destination[2] = source[2] / length;
    }
    return length;
}

/* Writes the cross product of the xyz parts of first and second to destination; destination[3] is left unchanged. */
void x1_XrgOuterVector(RgVector destination, RgVector first, RgVector second) {
    destination[0] = first[1] * second[2] - first[2] * second[1];
    destination[1] = first[2] * second[0] - first[0] * second[2];
    destination[2] = first[0] * second[1] - first[1] * second[0];
}

float x1_XrgInnerVector(RgVector first, RgVector second) {
    return first[0] * second[0] + first[1] * second[1] + first[2] * second[2];
}

float x1_XrgInnerVectorXYZW(RgVector first, RgVector second) {
    return first[0] * second[0] + first[1] * second[1] + first[2] * second[2] + first[3] * second[3];
}

void x1_clearRgMatrix(RgMatrix matrix) {
    x1_XrgClearVector(matrix);
    x1_XrgClearVector(matrix + 4);
    x1_XrgClearVector(matrix + 8);
    x1_XrgClearVector(matrix + 12);
}

void x1_XrgCopyMatrix(RgMatrix destination, const RgMatrix source) {
    int row = 0;

    do {
        x1_XrgCopyVector(&destination[row * 4], (float *)&source[row * 4]);
        row++;
    } while (row < 4);
}

void x1_XrgUnitMatrix(RgMatrix destination) {
    float *diagonal;
    int row;

    x1_clearRgMatrix(destination);
    diagonal = &destination[15];
    row = 3;
    do {
        row -= 1;
        *diagonal = 1.0f;
        diagonal -= 5;
    } while (row >= 0);
}

/* Multiplies left and right on VU0 into destination, one row of right per pass. */
void x1_XrgMulMatrix(RgMatrix destination, RgMatrix left, RgMatrix right) {
    __asm__ __volatile__("lqc2 vf4,0(%2)\n\t"
                         "lqc2 vf5,16(%2)\n\t"
                         "lqc2 vf6,32(%2)\n\t"
                         "lqc2 vf7,48(%2)\n\t"
                         "addiu $7,$0,4\n"
                         "1:\n\t"
                         "lqc2 vf8,0(%1)\n\t"
                         "vmulax.xyzw ACCxyzw,vf4xyzw,vf8x\n\t"
                         "vmadday.xyzw ACCxyzw,vf5xyzw,vf8y\n\t"
                         "vmaddaz.xyzw ACCxyzw,vf6xyzw,vf8z\n\t"
                         "vmaddw.xyzw vf9xyzw,vf7xyzw,vf8w\n\t"
                         "sqc2 vf9,0(%0)\n\t"
                         "addi $7,$7,-1\n\t"
                         "addi %1,%1,16\n\t"
                         "addi %0,%0,16\n\t"
                         "bne $0,$7,1b"
                         : "+r"(destination), "+r"(right)
                         : "r"(left)
                         : "$7", "memory");
}

void x1_XrgTransMatrix(RgMatrix destination, RgMatrix source, RgVector translation) {
    RgVector translated;

    x1_XrgCopyVector(translated, translation);
    translated[3] = 0.0f;
    x1_XrgApplyVector(translated, source, translated);
    x1_XrgCopyMatrix(destination, source);
    x1_XrgAddVectorXYZ(destination + 12, destination + 12, translated);
}

void x1_XrgSubVector(RgVector destination, RgVector first, RgVector second) {
    destination[0] = first[0] - second[0];
    destination[1] = first[1] - second[1];
    destination[2] = first[2] - second[2];
}

void x1_XrgSubVectorXYZ(RgVector destination, RgVector first, RgVector second) {
    destination[0] = first[0] - second[0];
    destination[1] = first[1] - second[1];
    destination[2] = first[2] - second[2];
}

void x1_XrgNegateVector(RgVector destination, RgVector source) {
    destination[0] = -source[0];
    destination[1] = -source[1];
    destination[2] = -source[2];
    destination[3] = source[3];
}

/* Writes a random direction, +Z rotated by a random yaw and pitch, into destination. */
void x1_XrgRandVector(RgVector destination) {
    float pitch;
    float yaw;
    RgMatrix rotation;

    pitch = (float)rand() * XRG_RAND_UNIT;
    yaw = (float)rand() * XRG_RAND_UNIT;
    yaw = yaw * XRG_TWO_PI - XRG_PI;
    pitch = pitch * XRG_PI - XRG_HALF_PI;
    x1_XrgUnitMatrix(rotation);
    x1_XrgRotMatrixY(rotation, rotation, yaw);
    x1_XrgRotMatrixX(rotation, rotation, pitch);
    x1_XrgApplyVector(destination, rotation, x1_XrgVectorZ());
}

/*
 * Writes a direction from +Z tilted by a random pitch within pitchRange and
 * a random yaw within yawRange, both centred on zero.
 */
void x1_XrgRandVectorRange(RgVector destination, float pitchRange, float yawRange) {
    float pitch;
    float yaw;
    RgMatrix rotation;

    pitch = (float)rand() * XRG_RAND_UNIT;
    yaw = (float)rand() * XRG_RAND_UNIT;
    pitch = pitch * pitchRange - 0.5f * pitchRange;
    yaw = yaw * yawRange - 0.5f * yawRange;
    x1_XrgUnitMatrix(rotation);
    x1_XrgRotMatrixY(rotation, rotation, yaw);
    x1_XrgRotMatrixX(rotation, rotation, pitch);
    x1_XrgApplyVector(destination, rotation, x1_XrgVectorZ());
}

/* ACC accumulates the transformed vector one row at a time: row 0 times x,
 * then rows 1-3 times y, z and the source vector's own w, the same shape as
 * xglVectorMulMat (src/main/xgl_2.c). */
void x1_XrgApplyVector(RgVector destination, RgMatrix matrix, RgVector vector) {
    __asm__ __volatile__("lqc2 vf31, 0(%0)\n\t"
                         "lqc2 vf27, 0(%1)\n\t"
                         "lqc2 vf28, 16(%1)\n\t"
                         "lqc2 vf29, 32(%1)\n\t"
                         "lqc2 vf30, 48(%1)\n\t"
                         "vmulax.xyzw ACC, vf27, vf31x\n\t"
                         "vmadday.xyzw ACC, vf28, vf31y\n\t"
                         "vmaddaz.xyzw ACC, vf29, vf31z\n\t"
                         "vmaddw.xyzw vf31, vf30, vf31w\n\t"
                         "sqc2 vf31, 0(%2)"
                         :
                         : "r"(vector), "r"(matrix), "r"(destination)
                         : "memory");
}

/* Unlike XrgApplyVector, the final vmaddw writes only vf31's xyz lanes, so
 * the result keeps the source vector's own w component unchanged. */
void x1_XrgRotVector(RgVector destination, RgMatrix matrix, RgVector vector) {
    __asm__ __volatile__("lqc2 vf31, 0(%0)\n\t"
                         "lqc2 vf27, 0(%1)\n\t"
                         "lqc2 vf28, 16(%1)\n\t"
                         "lqc2 vf29, 32(%1)\n\t"
                         "lqc2 vf30, 48(%1)\n\t"
                         "vmulax.xyz ACC, vf27, vf31x\n\t"
                         "vmadday.xyz ACC, vf28, vf31y\n\t"
                         "vmaddaz.xyz ACC, vf29, vf31z\n\t"
                         "vmaddw.xyz vf31, vf30, vf0w\n\t"
                         "sqc2 vf31, 0(%2)"
                         :
                         : "r"(vector), "r"(matrix), "r"(destination)
                         : "memory");
}

/*
 * Each XrgCalcMatrix<From>to<To> builds an orthonormal frame in matrix rows 0/1/2
 * (X/Y/Z axes). One axis is normalized from its input vector, the next is the cross
 * product of that axis with the other input, and the last closes the frame.
 */
void x1_XrgCalcMatrixYtoZ(RgMatrix matrix, RgVector zAxis, RgVector yAxis) {
    float *rowZ;

    rowZ = matrix + 8;
    x1_XrgUnitMatrix(matrix);
    x1_XrgNormalizeVector(rowZ, zAxis);
    x1_XrgOuterVector(matrix, yAxis, rowZ);
    x1_XrgNormalizeVector(matrix, matrix);
    x1_XrgOuterVector(matrix + 4, rowZ, matrix);
}

void x1_XrgCalcMatrixZtoY(RgMatrix matrix, RgVector zAxis, RgVector yAxis) {
    float *rowY;

    rowY = matrix + 4;
    x1_XrgUnitMatrix(matrix);
    x1_XrgNormalizeVector(rowY, yAxis);
    x1_XrgOuterVector(matrix, rowY, zAxis);
    x1_XrgNormalizeVector(matrix, matrix);
    x1_XrgOuterVector(matrix + 8, matrix, rowY);
}

void x1_XrgCalcMatrixXtoY(RgMatrix matrix, RgVector xAxis, RgVector yAxis) {
    float *rowZ;

    x1_XrgUnitMatrix(matrix);
    x1_XrgNormalizeVector(matrix, xAxis);
    rowZ = matrix + 8;
    x1_XrgOuterVector(rowZ, xAxis, yAxis);
    x1_XrgNormalizeVector(rowZ, rowZ);
    x1_XrgOuterVector(matrix + 4, rowZ, matrix);
}

void x1_XrgCalcMatrixXtoZ(RgMatrix matrix, RgVector xAxis, RgVector zAxis) {
    float *rowY;

    x1_XrgUnitMatrix(matrix);
    x1_XrgNormalizeVector(matrix, xAxis);
    rowY = matrix + 4;
    x1_XrgOuterVector(rowY, zAxis, xAxis);
    x1_XrgNormalizeVector(rowY, rowY);
    x1_XrgOuterVector(matrix + 8, matrix, rowY);
}

/*
 * Each XrgRotMatrix<Axis> multiplies source by a rotation of angle radians
 * about that axis: a unit matrix with the cosine/sine block written in,
 * then XrgMulMatrix(destination, source, rotation). The store order is the
 * original's.
 */
void x1_XrgRotMatrixX(RgMatrix destination, RgMatrix source, float angle) {
    RgMatrix rotation;
    float sine;
    float cosine;

    sine = sinf(angle);
    cosine = cosf(angle);
    x1_XrgUnitMatrix(rotation);
    rotation[5] = cosine;
    rotation[9] = -sine;
    rotation[6] = sine;
    rotation[10] = cosine;
    x1_XrgMulMatrix(destination, source, rotation);
}

void x1_XrgRotMatrixY(RgMatrix destination, RgMatrix source, float angle) {
    RgMatrix rotation;
    float sine;
    float cosine;

    sine = sinf(angle);
    cosine = cosf(angle);
    x1_XrgUnitMatrix(rotation);
    rotation[2] = -sine;
    rotation[8] = sine;
    rotation[10] = cosine;
    rotation[0] = cosine;
    x1_XrgMulMatrix(destination, source, rotation);
}

void x1_XrgRotMatrixZ(RgMatrix destination, RgMatrix source, float angle) {
    RgMatrix rotation;
    float sine;
    float cosine;

    sine = sinf(angle);
    cosine = cosf(angle);
    x1_XrgUnitMatrix(rotation);
    rotation[0] = cosine;
    rotation[4] = -sine;
    rotation[1] = sine;
    rotation[5] = cosine;
    x1_XrgMulMatrix(destination, source, rotation);
}

/*
 * Inverts a rigid transform: the transposed 3x3 rotation times a
 * translation by the negated source position.
 */
void x1_XrgInvMatrix(RgMatrix destination, const RgMatrix source) {
    RgMatrix rotation;
    RgMatrix translation;
    int row;
    int column;

    x1_XrgUnitMatrix(rotation);
    for (row = 0; row < 3; row++) {
        for (column = 0; column < 3; column++) {
            rotation[column * 4 + row] = source[row * 4 + column];
        }
    }
    x1_XrgUnitMatrix(translation);
    /* XrgNegateVector only reads its source; its prototype is not const. */
    x1_XrgNegateVector(translation + 12, (float *)source + 12);
    x1_XrgMulMatrix(destination, rotation, translation);
}

/* Returns the angle of the vector's xz direction from +Z, as atan2(x, z). */
float x1_XrgCalcRotY(RgVector vector) {
    return (float)atan2((double)vector[0], (double)vector[2]);
}

#define XRG_MAT_STACK_DEPTH 16

static float s_aStack[XRG_MAT_STACK_DEPTH * XRG_MATRIX_FLOATS];
static float *s_paTop;

/* Resets the matrix stack to a single identity matrix. */
void x1_XrgClearMatStack(void) {
    s_paTop = (float *)s_aStack;
    x1_XrgUnitMatrix((float *)s_aStack);
}

/* Pushes a copy of the top matrix. */
void x1_XrgPushMatStack(void) {
    float *previous_top = s_paTop;

    s_paTop = previous_top + XRG_MATRIX_FLOATS;
    x1_XrgCopyMatrix(s_paTop, previous_top);
}

void x1_XrgSetTopMatStack(const RgMatrix source) {
    x1_XrgCopyMatrix(s_paTop, source);
}

void x1_XrgPopMatStack(void) {
    s_paTop -= XRG_MATRIX_FLOATS;
}

void x1_XrgMulMatStack(RgMatrix matrix) {
    x1_XrgMulMatrix(s_paTop, s_paTop, matrix);
}

/* Sets the top matrix's translation to its transform of (x, y, z). */
void x1_XrgTransMatStack(float x, float y, float z) {
    RgVector translation;

    x1_XrgSetVectorXYZ(translation, x, y, z);
    x1_XrgApplyVector(translation, s_paTop, translation);
    x1_XrgCopyVector(s_paTop + 12, translation);
}

/* Rotates the top matrix about Y, then X, then Z. */
void x1_XrgRotMatStack(float angle_x, float angle_y, float angle_z) {
    x1_XrgRotMatrixY(s_paTop, s_paTop, angle_y);
    x1_XrgRotMatrixX(s_paTop, s_paTop, angle_x);
    x1_XrgRotMatrixZ(s_paTop, s_paTop, angle_z);
}

float *x1_XrgTopMatStack(void) {
    return s_paTop;
}

void x1_XrgCopyMatStack(RgMatrix destination) {
    x1_XrgCopyMatrix(destination, s_paTop);
}

/* normal = (p1 - p0) x (p2 - p1), via XrgSubVector and XrgOuterVector. */
void x1_XrgCalcPlaneNorm(RgVector normal, RgVector p0, RgVector p1, RgVector p2) {
    RgVector edge0;
    RgVector edge1;

    x1_XrgSubVector(edge0, p1, p0);
    x1_XrgSubVector(edge1, p2, p1);
    x1_XrgOuterVector(normal, edge0, edge1);
    x1_XrgNormalizeVector(normal, normal);
    normal[3] = 1.0f;
}

/* The plane through three points is stored as a 4-component vector:
 * XrgCalcPlaneNorm fills the first three floats with the plane normal, and
 * this function stores the negated dot product of that normal with the first
 * point in the fourth float (offset 0xC), the plane distance. */
void x1_XrgCalcPlane(RgVector plane, RgVector p0, RgVector p1, RgVector p2) {
    x1_XrgCalcPlaneNorm(plane, p0, p1, p2);
    plane[3] = -x1_XrgInnerVector(plane, p0);
}

/*
 * Returns 1 when the ray from origin along direction hits the triangle, with *distance
 * set to the hit parameter t. Hits need 0 <= t < 1.
 */
int x1_XrgIsTriIntersectedByRay(RgVector origin, RgVector direction, RgVector triangle[3], float *distance) {
    RgVector edge0;
    RgVector edge1;
    RgVector edge2;
    RgVector normal;
    RgVector offset;
    float facing;
    float t;

    x1_XrgSubVector(edge0, triangle[1], triangle[0]);
    x1_XrgSubVector(edge1, triangle[2], triangle[1]);
    x1_XrgSubVector(edge2, triangle[0], triangle[2]);

    x1_XrgOuterVector(normal, edge0, direction);
    x1_XrgSubVector(offset, origin, triangle[0]);
    if (x1_XrgInnerVector(offset, normal) <= -0.0001f) {
        return 0;
    }
    x1_XrgOuterVector(normal, edge1, direction);
    x1_XrgSubVector(offset, origin, triangle[1]);
    if (x1_XrgInnerVector(offset, normal) <= -0.0001f) {
        return 0;
    }
    x1_XrgOuterVector(normal, edge2, direction);
    x1_XrgSubVector(offset, origin, triangle[2]);
    if (x1_XrgInnerVector(offset, normal) <= -0.0001f) {
        return 0;
    }

    x1_XrgOuterVector(normal, edge0, edge1);
    normal[3] = -x1_XrgInnerVector(normal, triangle[0]);
    facing = x1_XrgInnerVector(normal, direction);
    if (facing >= -0.0001f) {
        return 0;
    }
    t = -(x1_XrgInnerVector(normal, origin) + normal[3]) / facing;
    *distance = t;
    if (0.0f <= t && t < 1.0f) {
        return 1;
    }
    return 0;
}

/* Wraps angle into [-pi, pi] and returns its eighth-turn sector, 0 to 7; sector 0 is centred on angle 0 and sector 4 on
 * pi. */
int x1_XrgQuantAngle(float angle) {
    if (XRG_PI < angle) {
        do {
            angle -= XRG_TWO_PI;
        } while (XRG_PI < angle);
    }
    if (angle < -XRG_PI) {
        do {
            angle += XRG_TWO_PI;
        } while (angle < -XRG_PI);
    }
    if (-XRG_EIGHTH_PI <= angle && angle < XRG_EIGHTH_PI) {
        return 0;
    }
    if (XRG_EIGHTH_PI <= angle && angle < XRG_THREE_EIGHTH_PI) {
        return 1;
    }
    if (XRG_THREE_EIGHTH_PI <= angle && angle < XRG_FIVE_EIGHTH_PI) {
        return 2;
    }
    if (XRG_FIVE_EIGHTH_PI <= angle && angle < XRG_SEVEN_EIGHTH_PI) {
        return 3;
    }
    if (XRG_SEVEN_EIGHTH_PI <= angle || angle < -XRG_SEVEN_EIGHTH_PI) {
        return 4;
    }
    if (-XRG_SEVEN_EIGHTH_PI <= angle && angle < -XRG_FIVE_EIGHTH_PI) {
        return 5;
    }
    if (-XRG_FIVE_EIGHTH_PI <= angle && angle < -XRG_THREE_EIGHTH_PI) {
        return 6;
    }
    return 7;
}

/*
 * Wraps angle into [-pi, pi] and returns its quadrant around the forward
 * direction: 0 for [-pi/4, pi/4), 1 for [pi/4, 3pi/4), 2 behind (|angle| >= 3pi/4),
 * 3 for [-3pi/4, -pi/4); -1 is unreachable after the wrap.
 */
int x1_XrgQuantAngle4(float angle) {
    while (angle > XRG_PI) {
        angle -= XRG_TWO_PI;
    }
    while (angle < -XRG_PI) {
        angle += XRG_TWO_PI;
    }
    if (-XRG_QUARTER_PI <= angle && angle < XRG_QUARTER_PI) {
        return 0;
    }
    if (XRG_QUARTER_PI <= angle && angle < XRG_THREE_QUARTER_PI) {
        return 1;
    }
    if (XRG_THREE_QUARTER_PI <= angle || angle < -XRG_THREE_QUARTER_PI) {
        return 2;
    }
    if (-XRG_THREE_QUARTER_PI <= angle && angle < -XRG_QUARTER_PI) {
        return 3;
    }
    return -1;
}
