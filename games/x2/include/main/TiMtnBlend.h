#ifndef INCLUDE_MAIN_TIMTNBLEND_H
#define INCLUDE_MAIN_TIMTNBLEND_H

/* Functions of src/main/TiMtnBlend.c that other files call. */

#include "main/TiMRPackage.h"

void x2_tiMtnBlendSwapGlobal(TiMRPackage *ctx, int *flags);
void x2_tiMtnBlendSwapLocal(TiMRPackage *ctx, int *flags);
void x2_tiMtnBlendLerpMatrix(Matrix4 dst, Matrix4 a, Matrix4 b, float t);
void x2_tiMtnBlendUpdateGlobal(TiMRPackage *ctx);
void x2_tiMtnBlendUpdateLocal(TiMRPackage *ctx);

#endif /* INCLUDE_MAIN_TIMTNBLEND_H */
