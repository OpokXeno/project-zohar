#ifndef INCLUDE_MAIN_VU0_ROTATE_H
#define INCLUDE_MAIN_VU0_ROTATE_H

#include "shared.h"

/* Functions of src/main/vu0_rotate.c that other files call. */

void x2_vu0RotateCurrentX(float angle);
void x2_vu0RotateCurrentY(float angle);
void x2_vu0RotateCurrentZ(float angle);
void x2_vu0RotateCurrentXYZ(Vector4 *angles);
void x2_vu0RotateCurrentYXZ(Vector4 *angles);
void x2_vu0RotateCurrentZYX(Vector4 *angles);
void x2_vu0SetCurrentRotationYXZ(Vector4 *angles);
void x2_vu0TransformPoint(Vector4 *point);
void x2_vu0TranslateCurrent(Vector4 *offset);
int x2_vu0SetRotationFromDirection(Matrix4 matrix, Vector4 *to, Vector4 *from);
float x2_vu0CopyMatrixWithTranslationDist(Vector4 *dst, Matrix4 src, Vector4 *aux, Vector4 *direction);

#endif /* INCLUDE_MAIN_VU0_ROTATE_H */
