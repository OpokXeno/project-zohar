#ifndef INCLUDE_MAIN_XGL_CUR_MUL_H
#define INCLUDE_MAIN_XGL_CUR_MUL_H

#include "shared.h"

/* Functions of src/main/xgl_cur_mul.c that other files call. */

void x2_xglCurMulRotateX(float angle);
void x2_xglCurMulRotateY(float angle);
void x2_xglCurMulRotateZ(float angle);
void x2_xglCurMulTranslate(float *translation);
void x2_xglCurMulScale(f32 scale);
void x2_xglCurMulScaleXYZ(const f32 scale[3]);
void x2_xglCurMulInvScaleXYZ(f32 scale[3]);

#endif /* INCLUDE_MAIN_XGL_CUR_MUL_H */
