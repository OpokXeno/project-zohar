#include "common.h"
#include "shared.h"
#include "quadword.h"
#include "main/vu0_vector.h"
#include "main/vu0_matrix.h"
#include "engine/zgs_vec.h"

/* A variadic no-op like LOG (sef_print.c): it spills its arguments and returns. */
void x2_LOG_00251F78(const void *data, const char *format, ...) {}

/* A variadic no-op like LOG (sef_print.c): it spills its arguments and returns. */
void x2_LOG_00251FC0(const void *data, const char *format, ...) {}

/* Copies the vector at source to destination and sets its w to the float argument. */
void x2_vu0CopyVectorSetW(Vector4 *destination, Vector4 *source, float w) {
    QuadwordCopyT0(destination, source);
    destination->w = w;
}

/* Normalizes vector in place: x, y and z times 1 / sqrt(x * x + y * y + z * z), summed as (x + y) + z,
 * and w = 1. The original worked on a register of its vector unit that its callers loaded and stored. */
void x2_vu0NormalizeInPlace(Vector4 *vector) {
    Vector4 value = zgs_vec_load(vector);
    float sum = value.x * value.x;
    float scale;

    sum = sum + value.y * value.y;
    sum = sum + value.z * value.z;
    scale = zgs_vec_quotient_root(1.0f, sum);
    value.w = 1.0f;
    value.x = value.x * scale;
    value.y = value.y * scale;
    value.z = value.z * scale;
    zgs_vec_store(vector, value);
}

/* result = vector normalized as x2_vu0NormalizeInPlace does it. The original left the result in a
 * register of its vector unit; it has no caller. */
void x2_vu0NormalizeVector(Vector4 *result, const Vector4 *vector) {
    zgs_vec_store(result, zgs_vec_load(vector));
    x2_vu0NormalizeInPlace(result);
}

/* Current matrix = matrix * current matrix: each row of matrix goes through the current matrix, and
 * the four products become the current matrix. */
void x2_vu0CurMatrixMul(Matrix4 matrix) {
    Matrix4 product;
    int row;

    for (row = 0; row < 4; row++) {
        zgs_vec_set_row(product, row, zgs_vec_apply(x2_vu0CurrentMatrix, zgs_vec_row(matrix, row)));
    }
    memcpy(x2_vu0CurrentMatrix, product, sizeof(Matrix4));
}
