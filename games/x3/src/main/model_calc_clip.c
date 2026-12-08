#include "common.h"

#include "shared.h"
#include <math.h>
#include <string.h>
#include "main/model_calc_clip.h"
#include "engine/zgs_console_float.h"
#include "engine/zgs_vec.h"
#include "main/xgl_cur_matrix.h"

/*
 * Transforms in by the current matrix and writes it to out with w replaced by the fog value:
 * fog.z + fog.w * (1 / w), clamped to [fog.x, fog.y].
 */
void x3__CurRotTransPersFog(Vector4 *out, const Vector4 *in, const Vector4 *fog) {
    float v[4], q, value;

    x3_xglCurTransform(v, in->x, in->y, in->z, 1.0f);
    q = zgs_console_div(1.0f, v[3]);
    value = fog->z + fog->w * q;
    if (value < fog->x)
        value = fog->x;
    if (value > fog->y)
        value = fog->y;
    out->x = v[0];
    out->y = v[1];
    out->z = v[2];
    out->w = value;
}

/* The point through the current matrix, divided by its w, scaled and moved by the view's scale
 * and translation, with 1 / w in w. Returns the six clip flags of the point. */
int x3__CurRotTransPersClipFloat(Vector4 *out, const Vector4 *in) {
    float v[4], limit, q;
    int flags = 0, axis;

    x3_xglCurTransform(v, in->x, in->y, in->z, 1.0f);
    limit = fabsf(v[3]);
    for (axis = 0; axis < 3; axis++) {
        if (v[axis] > limit)
            flags |= 1 << (axis * 2);
        if (v[axis] < -limit)
            flags |= 2 << (axis * 2);
    }
    q = zgs_console_div(1.0f, v[3]);
    out->x = x3_xglCurViewTranslation.x + (v[0] * q) * x3_xglCurViewScale.x;
    out->y = x3_xglCurViewTranslation.y + (v[1] * q) * x3_xglCurViewScale.y;
    out->z = x3_xglCurViewTranslation.z + (v[2] * q) * x3_xglCurViewScale.z;
    out->w = q;
    return flags;
}

/* The matrices of the sphere test: the two sets of clip planes (eight rows) and the matrix that
 * takes a model's sphere to the space of the planes. The original loaded them into registers
 * of its vector unit. */
static Matrix4 clipPlanes[2];
static Matrix4 clipModel;

void x3__ModelCalcClipInitMat1(Matrix4 clip, Matrix4 matrix) {
    memcpy(clipPlanes, clip, sizeof(clipPlanes));
    memcpy(clipModel, matrix, sizeof(clipModel));
}

/* rows applied to (x, y, z, 1). */
static void rows_apply(float out[4], Matrix4 rows, const float p[3]) {
    int lane;

    for (lane = 0; lane < 4; lane++) {
        float sum = rows[0][lane] * p[0];

        sum = sum + rows[1][lane] * p[1];
        sum = sum + rows[2][lane] * p[2];
        out[lane] = sum + rows[3][lane];
    }
}

/* The sphere's centre through the model matrix and the first lanes values of the planes of both
 * sets compared with limit: 1 when every one of them is below it. */
static int sphere_test(const Vector4 *model, float limit, int lanes) {
    const float centre[3] = {model->x, model->y, model->z};
    float p[4], distance[4];
    int set, lane;

    rows_apply(p, clipModel, centre);
    for (set = 1; set >= 0; set--) {
        rows_apply(distance, clipPlanes[set], p);
        for (lane = 0; lane < lanes; lane++)
            if (!(distance[lane] < limit))
                return 0;
    }
    return 1;
}

/* 1 when the sphere (centre in x, y, z, radius in w) reaches inside all six planes. */
int x3__ModelCalcClipMat1(const Vector4 *model) {
    return sphere_test(model, 0.0f + model->w, 3);
}

/* The same against the four side planes, for a sphere that must lie inside them by its radius. */
int x3__ModelCalcClipMat1Xy(const Vector4 *model) {
    return sphere_test(model, 0.0f - model->w, 2);
}

/*
 * The y value between two keys at time, with x the key's time. A blend that is not negative
 * gives the curve that leaves keyA with the slope in keyA.w and reaches keyB with the slope in
 * keyB.z. A negative blend gives the straight line between the two y values.
 */
float x3_pxyKeyInterpolate(const Vector4 *keyA, const Vector4 *keyB, float time, float blend) {
    float span = keyB->x - keyA->x;

    if (!(blend < 0.0f)) {
        float into = time - keyA->x;
        float t = zgs_console_div(into, span);
        float rise = keyA->y - keyB->y;
        float back = t - 1.0f;
        float slope = keyB->z * t;
        float bend, curve;

        slope = slope + keyA->w * back;
        bend = back * into;
        curve = (back + back) - 1.0f;
        curve = curve * (t * t);
        curve = curve * rise;
        bend = bend * slope;
        bend = bend + keyA->y;
        bend = bend + curve;
        return 0.0f + bend;
    } else {
        float q = zgs_console_div(1.0f, span);
        float t = (0.0f + (time - keyA->x)) * q;
        float rest = 1.0f - t;

        return t * keyB->y + rest * keyA->y;
    }
}

/*
 * The xyz of the four vectors at vertices (16 floats) through rows 0 to 2 of the current
 * matrix, each made one unit long, stored as three rows: x of the four in normalizedVertices[0..3],
 * y in [4..7] and z in [8..11].
 */
void x3__CurMatrixMul33normXYZW(float *normalizedVertices, const float *vertices) {
    float lanes[3][4];
    int i, lane;

    for (i = 0; i < 4; i++) {
        const float *v = vertices + i * 4;

        for (lane = 0; lane < 3; lane++) {
            float sum = x3_xglCurMatrix[0][lane] * v[0];

            sum = sum + x3_xglCurMatrix[1][lane] * v[1];
            lanes[lane][i] = 0.0f + (sum + x3_xglCurMatrix[2][lane] * v[2]);
        }
    }
    for (i = 0; i < 4; i++) {
        float square = lanes[0][i] * lanes[0][i];
        float scale;

        square = square + lanes[1][i] * lanes[1][i];
        square = square + lanes[2][i] * lanes[2][i];
        scale = zgs_vec_quotient_root(1.0f, square);
        normalizedVertices[i] = lanes[0][i] * scale;
        normalizedVertices[4 + i] = lanes[1][i] * scale;
        normalizedVertices[8 + i] = lanes[2][i] * scale;
    }
}
