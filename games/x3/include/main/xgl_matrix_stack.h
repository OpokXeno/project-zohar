/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_XGL_MATRIX_STACK_H
#define INCLUDE_MAIN_XGL_MATRIX_STACK_H

/* The matrix stack, vector and studio camera calls of main's xgl library that ov02 uses. Not in main/xgl_2.h:
 * main/pxy_packet_state calls xglStudioSelectGetActiveCamera without its argument. */

#include "shared.h"
#include "main/xgl_2.h"

void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackMul(Matrix4 matrix);
void x3_xglMatrixStackSave(float matrix[4][4]);
void x3_xglMatrixStackTrans(const Vector4 *vector);
void x3_xglMatrixStackRotX(float angle);
void x3_xglMatrixStackRotY(float angle);
void x3_xglMatrixStackMulVector(Vector4 *destination, const Vector4 *source);
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);
void x3_xglVectorLookRotation(Vector4 *rotation, const Vector4 *from, const Vector4 *to);
XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);

#endif
