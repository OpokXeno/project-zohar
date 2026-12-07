#ifndef INCLUDE_MAIN_VU0_VECTOR_H
#define INCLUDE_MAIN_VU0_VECTOR_H

#include "shared.h"

/* Functions of src/main/vu0_vector.c that other files call. */

void x3_vu0CopyVectorSetW(Vector4 *destinationVector, Vector4 *sourceVector, float w);
/* Normalizes x, y and z of vector in place and sets w to 1 (the original's vu0NormalizeVf20, which
 * worked on a register its callers loaded and stored). */
void x3_vu0NormalizeInPlace(Vector4 *vector);
void x3_vu0NormalizeVector(Vector4 *result, const Vector4 *vector);
/* Current matrix = matrix * current matrix. */
void x3_vu0CurMatrixMul(Matrix4 matrix);
/* Current matrix = current matrix * the four rows. */
void x3_vu0CurMatrixMulRight(Vector4 *rows);

#endif /* INCLUDE_MAIN_VU0_VECTOR_H */
