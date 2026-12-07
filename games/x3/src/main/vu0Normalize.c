#include "common.h"
#include "shared.h"
#include "engine/zgs_vec.h"

/* The three normalisers of the effect code. Each sums the squared lanes from x onward, takes the reciprocal square
 * root of the sum and scales the vector by it. The result is written whole, so the lanes not scaled keep the value
 * they had in the input. */

/* inputVector made one unit long over x, y, z and w, in normalizedVector. */
void *x3_vu0NormalizeXyzwTo(void *normalizedVector, void *inputVector) {
    Vector4 v = zgs_vec_load(inputVector);
    float sum = ((v.x * v.x + v.y * v.y) + v.z * v.z) + v.w * v.w;
    float scale = zgs_vec_quotient_root(1.0f, sum);

    zgs_vec_store(normalizedVector, zgs_vec_scale(v, scale));
    return normalizedVector;
}

/* The xyz of inputVector made one unit long, in normalizedVector. The w passes through unchanged. */
void *x3_vu0NormalizeXyzTo(void *normalizedVector, void *inputVector) {
    Vector4 v = zgs_vec_load(inputVector);
    float sum = (v.x * v.x + v.y * v.y) + v.z * v.z;
    float scale = zgs_vec_quotient_root(1.0f, sum);

    zgs_vec_store(normalizedVector, zgs_vec_scale_xyz(v, scale));
    return normalizedVector;
}

/* inputVector with x, y and z negated, made one unit long over x, y, z and w, in normalizedVector. */
void *x3_vu0NormalizeNegatedXyzTo(void *normalizedVector, void *inputVector) {
    Vector4 v = zgs_vec_load(inputVector);
    float sum;

    v.x = 0.0f - v.x;
    v.y = 0.0f - v.y;
    v.z = 0.0f - v.z;
    sum = ((v.x * v.x + v.y * v.y) + v.z * v.z) + v.w * v.w;
    zgs_vec_store(normalizedVector, zgs_vec_scale(v, zgs_vec_quotient_root(1.0f, sum)));
    return normalizedVector;
}
