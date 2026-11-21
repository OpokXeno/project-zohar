#ifndef INCLUDE_MAIN_VU0_VECTOR_H
#define INCLUDE_MAIN_VU0_VECTOR_H

#include "shared.h"

/* Functions of src/main/vu0_vector.c that other files call. */

/* Normalizes x, y and z of vector in place and sets w to 1. */
void x2_vu0NormalizeInPlace(Vector4 *vector);
void x2_vu0NormalizeVector(Vector4 *result, const Vector4 *vector);
void x2_vu0CurMatrixMul(Matrix4 matrix);

#endif /* INCLUDE_MAIN_VU0_VECTOR_H */
