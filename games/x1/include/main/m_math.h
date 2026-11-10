#ifndef INCLUDE_MAIN_M_MATH_H
#define INCLUDE_MAIN_M_MATH_H

#include "shared.h"

/*
 * MMathCalcHermite: four-component cubic Hermite/Catmull-Rom evaluation at
 * parameter t: tangent_first*h1 + tangent_second*h2 + endpoint_first*h3 +
 * endpoint_second*h4 on x, y and z, and lane w of the result is 1. Returns
 * destination, as the original did (the prototype shared.h once declared
 * returned nothing; no caller reads the value).
 */
float *x1_MMathCalcHermite(float *destination, float parameter, HermiteVector *tangent_first,
                        HermiteVector *tangent_second, HermiteVector *endpoint_first, HermiteVector *endpoint_second);

void x1_MMathCalcHermitePrm(HermiteVector *tangent_start, HermiteVector *tangent_end, const HermiteVector *point_prev,
                         const HermiteVector *point_start, const HermiteVector *point_end,
                         const HermiteVector *point_next);

Matrix4 *x1_MMathScaleMatrix(Matrix4 *out, Matrix4 *matrix, const Vector4 *scale);

/* Functions and data used by other translation units. */
Matrix4 *x1_MMathRotateMatrixYXZ(Matrix4 *out, Matrix4 *matrix, const Vector4 *angles);
Matrix4 *x1_MMathMulMatrix(Matrix4 *out, Matrix4 *left, Matrix4 *right);

#endif /* INCLUDE_MAIN_M_MATH_H */
