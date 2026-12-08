/* header_harvest: hand-maintained (tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_CUR_MATRIX_ASM_H
#define INCLUDE_MAIN_CUR_MATRIX_ASM_H

/* Functions of src/main/cur_matrix_asm.c used by other TUs. */

#include "main/xgl_2.h"

/* Stores the black fog flag of the model draw flags (not a matrix function). */
void x3_pxySetBlackFogFlag(int value);
void x3__CurMatrixSet(Matrix4 *matrix);
void x3__CurSetViewScaleTrans(Vector4 *scale, Vector4 *translation);
int x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point);
void x3_nmlPacketSendCircleTexture(const void *indices, void *palette);

#endif
