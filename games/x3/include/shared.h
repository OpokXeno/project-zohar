#ifndef INCLUDE_SHARED_H
#define INCLUDE_SHARED_H

typedef unsigned char u8;

typedef signed char s8;

typedef unsigned short u16;

typedef unsigned int u32;

typedef unsigned long long u64;

typedef signed short s16;

typedef int s32;

typedef float f32;

#define PI_F 3.1415927f
#define HALF_PI_F 1.5707964f

/* Vector4 (x, y, z, w) and Matrix4 (four rows of four floats) come from the engine's types. */
#include "engine/zgs_types.h"

/* Quadword-aligned like sceVu0FVECTOR: whole-vector copies compile to ld/sd. */
typedef Vector4 AlignedVector4 __attribute__((aligned(16)));

/* A vector the original keeps only 8-aligned but copies with ld/sd. */
typedef Vector4 DoublewordAlignedVector4 __attribute__((aligned(8)));

/* Only where the original genuinely accesses the vector through a union. */
typedef union DoublewordVector4 {
    Vector4 vector;
    u64 words[2];
} DoublewordVector4;

typedef float XglFVector[4];

/* A word inside a record that is only halfword aligned: reads compile to lwl/lwr. */
typedef unsigned int UnalignedU32 __attribute__((aligned(1)));

/* Start of the EE scratchpad RAM. */
#define SCRATCHPAD_BASE 0x70000000

#endif /* INCLUDE_SHARED_H */
