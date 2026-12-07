#ifndef INCLUDE_MAIN_VU0_MATRIX_H
#define INCLUDE_MAIN_VU0_MATRIX_H

#include "shared.h"

/* Functions of src/main/vu0_matrix.c that other files call. */

/* The identity matrix the rotation functions start from (seft.c defines it). */
extern const Matrix4 x3_vu0IdentityMatrix;

/*
 * The current matrix the vu0 helpers of vu0_matrix.c, vu0_rotate.c and vu0_vector.c work on. The
 * original kept it in four registers of its vector unit between the calls, and the effect library
 * loaded and read the same registers. Defined in vu0_matrix.c.
 */
extern Matrix4 x3_vu0CurrentMatrix;

/* The current matrix = the identity. */
void x3_vu0SetCurrentIdentity(void);
/* The current matrix = matrix, and matrix = the current matrix. */
void x3_vu0SetCurrentMatrix(const Matrix4 matrix);
void x3_vu0GetCurrentMatrix(Matrix4 matrix);
void x3_vu0CurMatrixMulRightAffine(Vector4 *rows);
void x3_vu0SetCurrentRotationX(float angle);
void x3_vu0SetCurrentRotationY(float angle);
void x3_vu0SetCurrentRotationZ(float angle);

#endif /* INCLUDE_MAIN_VU0_MATRIX_H */
