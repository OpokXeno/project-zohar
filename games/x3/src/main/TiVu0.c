#include "common.h"

#include "shared.h"
extern f32 x3_gTiVu0ShearMatrix[];
void x3_xglCurMatrixMul(f32 *matrix);

/* Copies the vector (x, y, z) into cells 4, 8 and 9 of gTiVu0ShearMatrix, the shear cells [1][0], [2][0] and
   [2][1] below the diagonal, then multiplies the current matrix by it. */
void x3_tiVu0CurMatrixMulShear(f32 *vector) {
    x3_gTiVu0ShearMatrix[4] = vector[0];
    x3_gTiVu0ShearMatrix[8] = vector[1];
    x3_gTiVu0ShearMatrix[9] = vector[2];
    x3_xglCurMatrixMul(x3_gTiVu0ShearMatrix);
}

void x3_assertFailed(const char *message, const char *file, int line);

/* Unconditional assert(0) at TiVu0.euc.c line 802: the expression text is "0" and the file name is "TiVu0.euc.c". */
void x3_tiVu0AssertLine802(void) {
    x3_assertFailed("0", "TiVu0.euc.c", 802);
}

/* Unconditional assert(0) at TiVu0.euc.c line 821: the expression text is "0" and the file name is "TiVu0.euc.c". */
void x3_tiVu0AssertLine821(void) {
    x3_assertFailed("0", "TiVu0.euc.c", 821);
}

/* The identity matrix whose shear cells (4, 8 and 9) tiVu0CurMatrixMulShear overwrites. */
f32 x3_gTiVu0ShearMatrix[16] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                             0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};

/* The end point of a capsule, at the origin with w = 1 (used by tiDynamicsCollPushOutCapsule). */
f32 x3_gCapsuleEndCenter[4] = {0.0f, 0.0f, 0.0f, 1.0f};