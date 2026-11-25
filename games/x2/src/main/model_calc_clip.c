#include "common.h"

#include "shared.h"
#include "main/model_calc_clip.h"
#include "main/xgl_cur_matrix.h"

/*
 * Transforms in by the current matrix and writes it to out with w replaced by the fog value:
 * fog.z + fog.w * (1 / w), clamped to [fog.x, fog.y].
 */
void x2__CurRotTransPersFog(Vector4 *out, const Vector4 *in, const Vector4 *fog) {
    float v[4], q, value;

    x2_xglCurTransform(v, in->x, in->y, in->z, 1.0f);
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
int x2__CurRotTransPersClipFloat(Vector4 *out, const Vector4 *in) {
    float v[4], limit, q;
    int flags = 0, axis;

    x2_xglCurTransform(v, in->x, in->y, in->z, 1.0f);
    limit = fabsf(v[3]);
    for (axis = 0; axis < 3; axis++) {
        if (v[axis] > limit)
            flags |= 1 << (axis * 2);
        if (v[axis] < -limit)
            flags |= 2 << (axis * 2);
    }
    q = zgs_console_div(1.0f, v[3]);
    out->x = x2_xglCurViewTranslation.x + (v[0] * q) * x2_xglCurViewScale.x;
    out->y = x2_xglCurViewTranslation.y + (v[1] * q) * x2_xglCurViewScale.y;
    out->z = x2_xglCurViewTranslation.z + (v[2] * q) * x2_xglCurViewScale.z;
    out->w = q;
    return flags;
}

/* The matrices of the sphere test: the two sets of clip planes (eight rows) and the matrix that
 * takes a model's sphere to the space of the planes. The original loaded them into registers
 * of its vector unit. */
static Matrix4 clipPlanes[2];
static Matrix4 clipModel;

void x2__ModelCalcClipInitMat1(Matrix4 clip, Matrix4 matrix) {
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
int x2__ModelCalcClipMat1(const Vector4 *model) {
    return sphere_test(model, 0.0f + model->w, 3);
}

/* The same against the four side planes, for a sphere that must lie inside them by its radius. */
int x2__ModelCalcClipMat1Xy(const Vector4 *model) {
    return sphere_test(model, 0.0f - model->w, 2);
}
