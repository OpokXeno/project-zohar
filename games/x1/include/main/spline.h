#ifndef INCLUDE_MAIN_SPLINE_H
#define INCLUDE_MAIN_SPLINE_H

#include "shared.h"
#include "main/jni.h"

/* Samples per component that the coefficient tables of a spline hold. */
#define SPLINE_COEFFICIENT_COUNT 96

/*
 * The record of a xeno/util/Spline object: Spline.create allocates it in the script heap
 * and writes the class word, and the spline functions of main/spl.c work on it (SplineState
 * in src/main/spl.h is the same record under that file's names).
 *
 * The first word is the class word of a script object, a 32-bit reference. The rest is
 * read by natives only and holds a real pointer, so the record is larger than the 0x494
 * bytes of the original.
 */
typedef struct Spline {
    zref class_pointer;    /* +0x00 */
    s16 order;             /* +0x04: the interpolation mode SPL_init2 stores */
    u16 weight_mode;       /* +0x06: how the control points get their weights */
    s16 duration;          /* +0x08: frames of a run over the whole spline */
    u16 point_count;       /* +0x0a */
    u32 component_count;   /* +0x0c */
    float *control_points; /* +0x10: the elements of the script's float array */
    float coefficients[3][SPLINE_COEFFICIENT_COUNT]; /* +0x14 */
} Spline;

/*
 * A xeno/util/Vector4f object as natives hand it to scripts: the class word, then the
 * fields z, y, x and w at +0x04..+0x10. 0x18 bytes in the original.
 */
typedef struct SplineValueVector4f {
    zref class_ref; /* +0x00 */
    float z;        /* +0x04 */
    float y;        /* +0x08 */
    float x;        /* +0x0c */
    float w;        /* +0x10 */
    u8 unmodeled_14[4];
} SplineValueVector4f;

_Static_assert(sizeof(SplineValueVector4f) == 0x18, "layout visible to scripts");
_Static_assert(offsetof(SplineValueVector4f, w) == 0x10, "layout visible to scripts");

#endif /* INCLUDE_MAIN_SPLINE_H */
