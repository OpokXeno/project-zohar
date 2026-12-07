#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include <string.h>
#include "engine/zgs_vec.h"

/* The quaternion as four floats (components: x, y, z, w) or one Vector4. The union view is kept: the element
 * stores decide the emitted order (a struct view does not match). */
typedef union QuaternionView {
    float components[4];
    Vector4 vector;
} QuaternionView;

/* Rotation matrix of a quaternion: the four rows are stored into matrix, row 3 is (0, 0, 0, 1). Each product is
 * taken of the doubled component. */
Matrix *x3_vu0QuatToMatrix(Matrix *matrix, AlignedVector4 *quaternion) {
    Vector4 q = zgs_vec_load(quaternion);
    Vector4 twice = zgs_vec_add(q, q);
    Vector4 byZ = zgs_vec_scale(twice, q.z);
    Vector4 byY = zgs_vec_scale(twice, q.y);
    Vector4 byX = zgs_vec_scale(twice, q.x);
    float(*rows)[4] = matrix->rows;

    rows[3][0] = 0.0f;
    rows[3][1] = 0.0f;
    rows[3][2] = 0.0f;
    rows[3][3] = 1.0f;
    rows[2][0] = byZ.x + byY.w;
    rows[2][1] = byZ.y - byX.w;
    rows[2][2] = 1.0f - (byX.x + byY.y);
    rows[2][3] = 0.0f;
    rows[1][0] = byY.x - byZ.w;
    rows[1][1] = 1.0f - (byZ.z + byX.x);
    rows[1][2] = byY.z + byX.w;
    rows[1][3] = 0.0f;
    rows[0][0] = 1.0f - (byY.y + byZ.z);
    rows[0][1] = byX.y + byZ.w;
    rows[0][2] = byX.z - byY.w;
    rows[0][3] = 0.0f;
    return matrix;
}

/* Quaternion (x, y, z, w) of a rotation matrix, largest-component form: the diagonal decides which component comes
 * from the square root and the others from matrix differences. */
QuaternionView *x3_rotationMatrixToQuaternion(QuaternionView *quaternion, Matrix4 *rotationMatrix) {
    const float (*m)[4] = *rotationMatrix;
    float trace;
    float w;

    trace = m[0][0] + m[1][1] + m[2][2];
    if (trace > 0.0f) {
        w = __builtin_sqrtf(trace + 1.0f) * 0.5f;
        quaternion->components[3] = w;
        trace = 0.5f / (w + w);
        quaternion->components[0] = (m[1][2] - m[2][1]) * trace;
        quaternion->components[1] = (m[2][0] - m[0][2]) * trace;
        quaternion->components[2] = (m[0][1] - m[1][0]) * trace;
    } else {
        int nextAxisTable[3] = {1, 2, 0};
        int largestAxis = 0;
        int nextAxis;
        int lastAxis;
        float *largestComponent;

        if (m[0][0] < m[1][1]) {
            largestAxis = 1;
        }
        if (m[largestAxis][largestAxis] < m[2][2]) {
            largestAxis = 2;
        }
        nextAxis = nextAxisTable[largestAxis];
        lastAxis = nextAxisTable[nextAxis];
        largestComponent = quaternion->components + largestAxis;
        w = __builtin_sqrtf(m[largestAxis][largestAxis] -
                            (m[nextAxis][nextAxis] + m[lastAxis][lastAxis]) + 1.0f) *
            0.5f;
        *largestComponent = w;
        trace = 0.5f / (w + w);
        quaternion->components[3] =
            (m[nextAxis][lastAxis] - m[lastAxis][nextAxis]) *
            trace;
        quaternion->components[nextAxis] = (m[largestAxis][nextAxis] +
                                            m[nextAxis][largestAxis]) *
                                           trace;
        quaternion->components[lastAxis] = (m[largestAxis][lastAxis] +
                                            m[lastAxis][largestAxis]) *
                                           trace;
    }
    return quaternion;
}

/* Makes the xyz of the three rows of unnormalizedRows one unit long and converts them to a quaternion with
 * rotationMatrixToQuaternion. The lanes it does not read (w and row 3) are left zero. */
void x3_rotationMatrixNormalizedToQuaternion(QuaternionView *quaternion, Matrix *unnormalizedRows) {
    Matrix normalizedRows;
    int row;

    memset(&normalizedRows, 0, sizeof(normalizedRows));
    for (row = 0; row < 3; row++) {
        Vector4 v = zgs_vec_load(&unnormalizedRows->vectors[row]);
        float sum = (v.x * v.x + v.y * v.y) + v.z * v.z;
        float scale = zgs_vec_quotient_root(1.0f, sum);

        normalizedRows.vectors[row].x = v.x * scale;
        normalizedRows.vectors[row].y = v.y * scale;
        normalizedRows.vectors[row].z = v.z * scale;
    }
    x3_rotationMatrixToQuaternion(quaternion, (Matrix4 *)&normalizedRows);
}