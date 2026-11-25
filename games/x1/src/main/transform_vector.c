#include "common.h"
#include "shared.h"
#include "transform_vector.h"
#include "main/transform_vector.h"

/*
 * Transforms count vectors into destination by params->world times *params->local,
 * divides each result by its w, then applies screenScale and screenOffset.
 */
void x1_transformVector(Vector4 *destination, const Vector4 *vectors, int count, TransformParams *params) {
    Vector4 *offset = &params->screenOffset;
    Vector4 *scale = &params->screenScale;
    int remaining = count;
    float invW;

    x1_xglMatrixMul(params->matrix, params->world, *params->local);
    if (remaining > 0) {
        do {
            x1_xglVectorMulMat(destination, params->matrix, vectors);
            invW = zgs_console_div(1.0f, destination->w);
            destination->x *= invW;
            destination->y *= invW;
            destination->z *= invW;
            destination->w *= invW;
            x1_xglVectorMulAdd(destination, destination, scale, offset);
            vectors++;
            destination++;
        } while (--remaining);
    }
}

/*
 * Same as transformVector, but divides only x, y and w by w; z is not divided.
 */
void x1_transformVector2(Vector4 *destination, const Vector4 *vectors, int count, TransformParams *params) {
    Vector4 *offset = &params->screenOffset;
    Vector4 *scale = &params->screenScale;
    int remaining = count;
    float invW;

    x1_xglMatrixMul(params->matrix, params->world, *params->local);
    if (remaining > 0) {
        do {
            x1_xglVectorMulMat(destination, params->matrix, vectors);
            invW = zgs_console_div(1.0f, destination->w);
            destination->x *= invW;
            destination->y *= invW;
            destination->w *= invW;
            x1_xglVectorMulAdd(destination, destination, scale, offset);
            vectors++;
            destination++;
        } while (--remaining);
    }
}
