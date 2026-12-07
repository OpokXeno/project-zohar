#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/xgl_render.h"
#include "main/pxy_packet_state.h"
#include "gs.h"
#include "main/xgl_pad.h"
#include "main/cur_matrix_asm.h"

void x3__CurSetViewScaleTrans(Vector4 *scale, Vector4 *translation);
void x3__CurMatrixScale(Vector4 *scale);
int x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point);
int x3__CurBoxVisible(Vector4 *boxMin, Vector4 *boxMax);

#include "main/xgl_cur_matrix.h"
#include "engine/zgs_vec.h"

/* Row-major 4x4 float matrix. */
void x3__CurMatrixSet(Matrix4 *matrix);
void x3__CurMatrixMul(Matrix4 matrix);

/* The packet builders of this module (the circle shadow's texture and the screen-sampled parts' state) are drawn
 * through the render services in pxy_packet_state.c. */

typedef int s32;

extern s32 x3_gPxyBlackFogFlag;

/* Stores the black fog flag (draw flag 0x80, which pxyFlush passes as drawFlags & 0x80) in gPxyBlackFogFlag.
 * pxy_packet_state sets the draw's flag 0x800 from it. Nothing to do with the current matrix. */
void x3_pxySetBlackFogFlag(s32 drawFlag) {
    x3_gPxyBlackFogFlag = drawFlag;
}

/*
 * The current matrix functions of the model and effect libraries. They work on the current matrix of
 * xgl_cur_matrix.c (x3_xglCurMatrix) and on the view's scale and translation there: the original kept all of
 * them in registers of its vector unit. Projection: the point goes through the matrix with a w of 1, is tested
 * against the clip volume, divided by its w, scaled and moved by the view's scale and translation. The clip
 * flags are six bits: x above w, x below -w, then the same for y and z.
 */

/* Makes matrix the current matrix. */
void x3__CurMatrixSet(Matrix4 *matrix) {
    x3_xglCurMatrixSet(*matrix);
}

/* Transforms inPoint by the current matrix with a w of 1 (the w of inPoint is not read) into outPoint, all four
 * lanes, without a perspective divide. */
void x3__CurTransformPoint(Vector4 *outPoint, const Vector4 *inPoint) {
    float result[4];

    x3_xglCurTransform(result, inPoint->x, inPoint->y, inPoint->z, 1.0f);
    memcpy(outPoint, result, sizeof(result));
}

/* Transforms inDirection by rows 0 to 2 of the current matrix, with no translation term, into outDirection (all
 * four lanes). */
void x3__CurTransformDirection(Vector4 *outDirection, const Vector4 *inDirection) {
    float result[4];
    int lane;

    for (lane = 0; lane < 4; lane++) {
        float sum = x3_xglCurMatrix[0][lane] * inDirection->x;

        sum = sum + x3_xglCurMatrix[1][lane] * inDirection->y;
        result[lane] = sum + x3_xglCurMatrix[2][lane] * inDirection->z;
    }
    memcpy(outDirection, result, sizeof(result));
}

/* Current matrix = matrix * current matrix. The original then multiplied rows 0 to 2 by 1, which changes no
 * value. */
void x3__CurMatrixMul(Matrix4 matrix) {
    x3_xglCurMatrixMul(matrix);
}

void x3__CurSetViewScaleTrans(Vector4 *scale, Vector4 *translation) {
    x3_xglCurViewScale = *scale;
    x3_xglCurViewTranslation = *translation;
}

/* Scales the first three rows of the current matrix (their x, y and z) by scale.x, .y and .z. */
void x3__CurMatrixScale(Vector4 *scale) {
    const float factor[3] = {scale->x, scale->y, scale->z};
    int row, lane;

    for (row = 0; row < 3; row++)
        for (lane = 0; lane < 3; lane++)
            x3_xglCurMatrix[row][lane] = x3_xglCurMatrix[row][lane] * factor[row];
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
int x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point) {
    float v[4], q;
    int flags;

    x3_xglCurTransform(v, point->x, point->y, point->z, 1.0f);
    flags = clip_flags(v);
    /* A point on the camera's plane divides by zero, and a point near it leaves the range of an
     * integer: the original's vector unit gave the largest finite value and the nearest end of
     * the range there. */
    q = zgs_vec_quotient(1.0f, v[3]);
    v[0] = x3_xglCurViewTranslation.x + (v[0] * q) * x3_xglCurViewScale.x;
    v[1] = x3_xglCurViewTranslation.y + (v[1] * q) * x3_xglCurViewScale.y;
    v[2] = x3_xglCurViewTranslation.z + (v[2] * q) * x3_xglCurViewScale.z;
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
int x3__CurBoxVisible(Vector4 *boxMin, Vector4 *boxMax) {
    float low[3] = {0, 0, 0}, high[3] = {0, 0, 0};
    int corner, axis;

    for (corner = 0; corner < 8; corner++) {
        float v[4], q;

        x3_xglCurTransform(v, (corner & 1) ? boxMax->x : boxMin->x, (corner & 2) ? boxMax->y : boxMin->y,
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
