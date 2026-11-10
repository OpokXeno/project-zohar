/*
 * Declarations of src/main/fcv2.c for the other animation files.
 */

#ifndef SRC_MAIN_FCV2_H
#define SRC_MAIN_FCV2_H

typedef signed short s16;

typedef int s32;

typedef float f32;

#include "main/fcv2.h"

/* Starts a cursor on a curve set. It is declared here and not in main/fcv2.h because
 * tcamera.c still carries a prototype of its own with untyped parameters. */
void x1_FCV2_resetPack(FCV2Pack *pack, FCV2CurveData *curve);

#endif /* SRC_MAIN_FCV2_H */
