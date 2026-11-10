#ifndef INCLUDE_MAIN_MATRIX_PRINT_H
#define INCLUDE_MAIN_MATRIX_PRINT_H

#include "shared.h"

/*
 * Matrices in memory: four rows of four floats, one basis vector per row and the translation
 * in row 3. The functions named 4s work on the scaled form, in which rows 0 to 2 hold a
 * rotation in their first three entries and the scale of the row in the fourth.
 */
int x1_MATRIX_print(const float matrix[4][4]);
void x1_MATRIX_identity(float destination[4][4]);
void x1_MATRIX_identity4s(float destination[4][4]);
void x1_MATRIX_convert4(f32 (*dst)[4], f32 (*src)[4]);
void x1_MATRIX_convert4s(Matrix4 destination, const Matrix4 source);
void x1_MATRIX_convert4MulMatrix(Matrix4 destination, Matrix4 matrix, Matrix4 other);
void x1_MATRIX_convert4MulMatrixRev(Matrix4 destination, Matrix4 matrix, Matrix4 other);
void x1_MATRIX_mul4sx3(Matrix4 destination, Matrix4 source, Matrix4 rotation);
void x1_MATRIX_transpose4(Matrix4 destination, const Matrix4 source);
void x1_MATRIX_transpose3(Matrix4 matrix);
void x1_MATRIX_rotate4(Matrix4 rotation, float angle, float axisX, float axisY, float axisZ);
void x1_MATRIX_rotXYZ(void);
void x1_MATRIX_rotZYX(void);
void x1_MATRIX_rotX4(Matrix4 matrix, float angle);
void x1_MATRIX_rotY4(Matrix4 matrix, float angle);
void x1_MATRIX_rotZ4(Matrix4 matrix, float angle);
void x1_MATRIX_rotX4s(Matrix4 matrix, float angle);
void x1_MATRIX_rotY4s(Matrix4 matrix, float angle);
void x1_MATRIX_rotZ4s(Matrix4 matrix, float angle);
void x1_MATRIX_translate4(Matrix4 matrix, float x, float y, float z);
void x1_MATRIX_scale4(Matrix4 matrix, float x, float y, float z);
void x1_MATRIX_translate4s(Matrix4 matrix, float x, float y, float z);
void x1_MATRIX_scale4s(Matrix4 matrix, float x, float y, float z);
void x1_MATRIX_toQuat4(const float matrix[16], float quaternion[4]);

/* Quaternions are stored as x, y, z, w. */
void x1_QUAT_toAxis(const float quaternion[4], float axisAngle[4]);
void x1_QUAT_toMatrix4(const float quaternion[4], Matrix4 matrix);
void x1_QUAT_interpS(float firstWeight, float secondWeight, Vector4 *destination, const Vector4 *first,
                     const Vector4 *second);
void x1_QUAT_interpL(float destination[4], const float first[4], const float second[4], float first_weight,
                     float second_weight);

/*
 * The current matrix of the CUR_MATRIX functions, held in the scaled form between calls.
 * The angles are radians, passed as the address of the bits of a float. Rzyx4s takes three
 * angles: the first about Z, the second about Y, the third about X.
 */
extern Matrix4 x1_CurMatrix;
void x1_CUR_MATRIX_Unit(void);
void x1_CUR_MATRIX_Unit4s(void);
void x1_CUR_MATRIX_Set(Matrix4 matrix);
void x1_CUR_MATRIX_Get(Matrix4 matrix);
void x1_CUR_MATRIX_GetT(Vector4 *translation);
void x1_CUR_MATRIX_SetT(const Vector4 *translation);
void x1_CUR_MATRIX_SetR(Matrix4 rotation);
void x1_CUR_MATRIX_4s3(Matrix4 local);
void x1_CUR_MATRIX_Txyz4s(const Vector4 *displacement);
void x1_CUR_MATRIX_Rx4s(const int *angle);
void x1_CUR_MATRIX_Ry4s(const int *angle);
void x1_CUR_MATRIX_Rz4s(const int *angle);
void x1_CUR_MATRIX_Rzyx4s(const int *angles);
void x1_CUR_MATRIX_Sxyz4s(const Vector4 *scale);

#endif /* INCLUDE_MAIN_MATRIX_PRINT_H */
