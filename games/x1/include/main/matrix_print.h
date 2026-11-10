#ifndef INCLUDE_MAIN_MATRIX_PRINT_H
#define INCLUDE_MAIN_MATRIX_PRINT_H

#include "shared.h"

void x1_CUR_MATRIX_Unit4s(void);
void x1_CUR_MATRIX_Get(Matrix4 matrix);
void x1_CUR_MATRIX_SetT(const Vector4 *translation);
void x1_CUR_MATRIX_Sxyz4s(const Vector4 *scale);

/* Functions and data used by other translation units. */
void x1_CUR_MATRIX_Rx4s(const int *angle);
void x1_CUR_MATRIX_Ry4s(const int *angle);
void x1_CUR_MATRIX_Rz4s(const int *angle);
void x1_MATRIX_convert4(f32 (*dst)[4], f32 (*src)[4]);
void x1_MATRIX_transpose3(Matrix4 matrix);
void x1_MATRIX_translate4s(Matrix4 matrix, float x, float y, float z);
void x1_MATRIX_rotX4s(Matrix4 matrix, float angle);
void x1_MATRIX_rotY4s(Matrix4 matrix, float angle);
void x1_MATRIX_rotZ4s(Matrix4 matrix, float angle);
/*
 * The matrix_print current-matrix API transfers native 64-byte matrices,
 * loads a 16-byte translation payload, and transports rotation words into
 * VU0 without a numerical integer conversion.
 */
void x1_CUR_MATRIX_Set(Matrix4 matrix);
void x1_CUR_MATRIX_Txyz4s(const Vector4 *displacement);
void x1_CUR_MATRIX_Rzyx4s(const int *angles);

#endif /* INCLUDE_MAIN_MATRIX_PRINT_H */
