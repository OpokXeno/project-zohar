#include "common.h"
#include "shared.h"
#include "engine/zgs_vec.h"
#include <math.h>

int x3_MMathMatrixBetweenVectors(Matrix4 *rotation, const Vector4 *fromDirection, const Vector4 *toDirection);

/*
 * Builds in rotation the rotation that turns the unit vector fromDirection onto the unit vector
 * toDirection: the quaternion (cross(from, to) / s, s / 2) with s = sqrt(2 * (1 + dot(from, to))),
 * expanded to a 4x4 matrix. When s is below 0.01 (opposite vectors) it uses the half turn about y
 * instead and returns 0. Otherwise it returns 1.
 */
int x3_MMathMatrixBetweenVectors(Matrix4 *rotation, const Vector4 *fromDirection, const Vector4 *toDirection) {
    Vector4 from = zgs_vec_load(fromDirection);
    Vector4 to = zgs_vec_load(toDirection);
    Vector4 cross = zgs_vec_cross_xyz(from, to, 0.0f);
    Vector4 q = {0.0f, 1.0f, 0.0f, 0.0f};
    Vector4 twice, byX, byY, byZ;
    float sumX = (from.x * to.x + 1.0f) + from.x * to.x;
    float sumY = (from.y * to.y + 1.0f) + from.y * to.y;
    float sumZ = from.z * to.z + from.z * to.z;
    float squared = (sumX + sumY) + sumZ;
    float s = 0.0f + zgs_vec_root(squared);
    float reciprocal = zgs_vec_quotient_root(1.0f, squared);
    int isRotatedHalfTurn = 1;
    float(*rows)[4] = *rotation;

    if (fabsf(s) < 0.01f) {
        isRotatedHalfTurn = 0;
    } else {
        q.w = 0.5f * s;
        q.x = cross.x * reciprocal;
        q.y = cross.y * reciprocal;
        q.z = cross.z * reciprocal;
    }
    twice.x = q.x + q.x;
    twice.y = q.y + q.y;
    twice.z = q.z + q.z;
    twice.w = q.w + q.w;
    byZ = zgs_vec_scale(twice, q.z);
    byY = zgs_vec_scale(twice, q.y);
    byX = zgs_vec_scale(twice, q.x);

    rows[0][0] = 1.0f - (byY.y + byZ.z);
    rows[0][1] = byX.y + byZ.w;
    rows[0][2] = byX.z - byY.w;
    rows[0][3] = 0.0f;
    rows[1][0] = byY.x - byZ.w;
    rows[1][1] = 1.0f - (byZ.z + byX.x);
    rows[1][2] = byY.z + byX.w;
    rows[1][3] = 0.0f;
    rows[2][0] = byZ.x + byY.w;
    rows[2][1] = byZ.y - byX.w;
    rows[2][2] = 1.0f - (byX.x + byY.y);
    rows[2][3] = 0.0f;
    rows[3][0] = 0.0f;
    rows[3][1] = 0.0f;
    rows[3][2] = 0.0f;
    rows[3][3] = 1.0f;
    return isRotatedHalfTurn;
}

/* Release-build stub of the MatuzawaTest debug module: prints that the module has no debug code. */
void x3_matuzawaTestReportNoDebug(void) {
    printf("MatuzawaTest: NODEBUG\n");
}

extern void x3_battleTestLoop(void);

/* Entry of the MatuzawaTest module: forwards to battleTestLoop (the real body, outside this TU). */
void x3_matuzawaTestEntry(void) {
    x3_battleTestLoop();
}