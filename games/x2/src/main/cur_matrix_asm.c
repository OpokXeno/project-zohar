#include "common.h"
#include "engine/zgs_vec.h"
#include "shared.h"
#include "main/cur_matrix_asm.h"
#include "main/xgl_cur_matrix.h"

/*
 * Projection through the current matrix: the point goes through the matrix with a w of 1, is
 * tested against the clip volume, divided by its w, scaled and moved by the view's scale and
 * translation. The clip flags are six bits: x above w, x below -w, then the same for y and z.
 */

void x2__CurSetViewScaleTrans(Vector4 *scale, Vector4 *translation) {
    x2_xglCurViewScale = *scale;
    x2_xglCurViewTranslation = *translation;
}

/* Scales the first three rows of the current matrix (their x, y and z) by scale.x, .y and .z. */
void x2__CurMatrixScale(Vector4 *scale) {
    const float factor[3] = {scale->x, scale->y, scale->z};
    int row, lane;

    for (row = 0; row < 3; row++)
        for (lane = 0; lane < 3; lane++)
            x2_xglCurMatrix[row][lane] = x2_xglCurMatrix[row][lane] * factor[row];
}

static int clip_flags(const float v[4]) {
    float limit = fabsf(v[3]);
    int flags = 0, axis;

    for (axis = 0; axis < 3; axis++) {
        if (v[axis] > limit)
            flags |= 1 << (axis * 2);
        if (v[axis] < -limit)
            flags |= 2 << (axis * 2);
    }
    return flags;
}

/* The projected point as the picture's coordinates: x and y with four fraction bits, z whole,
 * and 1 / w. Returns the clip flags. */
int x2__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point) {
    float v[4], q;
    int flags;

    x2_xglCurTransform(v, point->x, point->y, point->z, 1.0f);
    flags = clip_flags(v);
    /* A point on the camera's plane divides by zero, and a point near it leaves the range of an
     * integer: the original's vector unit gave the largest finite value and the nearest end of
     * the range there. */
    q = zgs_vec_quotient(1.0f, v[3]);
    v[0] = x2_xglCurViewTranslation.x + (v[0] * q) * x2_xglCurViewScale.x;
    v[1] = x2_xglCurViewTranslation.y + (v[1] * q) * x2_xglCurViewScale.y;
    v[2] = x2_xglCurViewTranslation.z + (v[2] * q) * x2_xglCurViewScale.z;
    screenOut->x = zgs_vec_to_fixed(v[0], 4);
    screenOut->y = zgs_vec_to_fixed(v[1], 4);
    screenOut->z = zgs_vec_to_fixed(v[2], 0);
    screenOut->w = q;
    return flags;
}

/*
 * Whether the box between boxMin and boxMax can be seen: its eight corners go through the
 * current matrix and are divided by their w, and the box is out when all of them lie on one
 * side of the limits (0.125 in x and y, 0 in z).
 */
int x2__CurBoxVisible(Vector4 *boxMin, Vector4 *boxMax) {
    float low[3] = {0, 0, 0}, high[3] = {0, 0, 0};
    int corner, axis;

    for (corner = 0; corner < 8; corner++) {
        float v[4], q;

        x2_xglCurTransform(v, (corner & 1) ? boxMax->x : boxMin->x, (corner & 2) ? boxMax->y : boxMin->y,
                           (corner & 4) ? boxMax->z : boxMin->z, 1.0f);
        q = zgs_console_div(1.0f, v[3]);
        for (axis = 0; axis < 3; axis++) {
            float value = v[axis] * q;

            if (corner == 0 || value < low[axis])
                low[axis] = value;
            if (corner == 0 || value > high[axis])
                high[axis] = value;
        }
    }
    if (0.125f < low[0] || 0.125f < low[1])
        return 0;
    if (high[0] < -0.125f || high[1] < -0.125f)
        return 0;
    if (high[2] < 0.0f)
        return 0;
    return 1;
}
