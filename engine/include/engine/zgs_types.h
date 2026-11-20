/* The vector and matrix types that the games' code and the vector library share. Each game's
 * shared.h includes this file, so the types have one definition. */
#ifndef ZGS_TYPES_H
#define ZGS_TYPES_H

/* Four floats: x, y, z and w. */
typedef struct Vector4 {
    float x;
    float y;
    float z;
    float w;
} Vector4;

/* Four rows of four floats. */
typedef float Matrix4[4][4];

#endif
