#ifndef INCLUDE_MAIN_VU0_ROTATE_H
#define INCLUDE_MAIN_VU0_ROTATE_H

#include "shared.h"

/* Functions of src/main/vu0_rotate.c that other files call. They work on x3_vu0CurrentMatrix
 * (main/vu0_matrix.h). */

void x3_vu0RotateCurrentX(float angle);
void x3_vu0RotateCurrentY(float angle);
void x3_vu0RotateCurrentZ(float angle);
void x3_vu0RotateCurrentXYZ(Vector4 *angles);
void x3_vu0RotateCurrentYXZ(Vector4 *angles);
void x3_vu0RotateCurrentZYX(Vector4 *angles);
void x3_vu0SetCurrentRotationYXZ(Vector4 *angles);
/* Row 3 of the current matrix = the current matrix applied to point (all four lanes). The original
 * left the result in the register that holds row 3. */
void x3_vu0TransformPoint(Vector4 *point);
void x3_vu0TranslateCurrent(Vector4 *offset);
int x3_vu0SetRotationFromDirection(Matrix4 matrix, Vector4 *targetPoint, Vector4 *sourcePoint);

#endif /* INCLUDE_MAIN_VU0_ROTATE_H */
