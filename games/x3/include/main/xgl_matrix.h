#ifndef INCLUDE_MAIN_XGL_MATRIX_H
#define INCLUDE_MAIN_XGL_MATRIX_H

#include "shared.h"

/* The 4x4 matrix product and the affine inverse of xgl_2.c. Each output may be one of the inputs. */

/* productMatrix = left * right (rows of left through right). */
void x3_xglMatrixMul(Matrix4 productMatrix, Matrix4 left, Matrix4 right);
/* inverseMatrix = the inverse of the affine matrix: the 3x3 part inverted, the translation moved through it and
 * negated. */
void x3_xglMatrixInverse(Matrix4 inverseMatrix, Matrix4 matrix);

#endif /* INCLUDE_MAIN_XGL_MATRIX_H */
