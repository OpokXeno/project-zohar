#include "common.h"
#include "main/TiMtnBlend.h"
#include "main/TiMRPackage.h"
#include "main/ti_dynamics_node.h"
#include "main/assert_fail.h"
#include "shared.h"

#include "main/xrg_rand_int.h"
/* TiMRState.flags of a state block: 0x2 the blend window runs, 0x4 selects the local slot (clear: global), 0x40 the
 * blend request. */
#define TI_MTN_BLEND_RUNNING 0x2
#define TI_MTN_BLEND_LOCAL 0x4
#define TI_MTN_BLEND_REQUEST 0x40

extern const char x2_tiMtnBlendPackAssertExpr[];
extern const char x2_tiMtnBlendSourceFile[];
extern const char x2_tiMtnBlendPackGlobalMatAssertExpr[];
extern const char x2_tiMtnBlendPackBlendMatAssertExpr[];
extern const char x2_tiMtnBlendPackLocalMatAssertExpr[];

/* Swaps the global and blend matrix arrays when flag 0x4 is clear. */
void x2_tiMtnBlendSwapGlobal(TiMRPackage *ctx, int *flags) {
    Matrix4 *swap;

    if (!(*flags & TI_MTN_BLEND_LOCAL)) {
        if (ctx == 0) {
            x2_assertFailed(x2_tiMtnBlendPackAssertExpr, x2_tiMtnBlendSourceFile, 14);
        }
        if (ctx->globalMat == 0) {
            x2_assertFailed(x2_tiMtnBlendPackGlobalMatAssertExpr, x2_tiMtnBlendSourceFile, 15);
        }
        if (ctx->blendMat == 0) {
            x2_assertFailed(x2_tiMtnBlendPackBlendMatAssertExpr, x2_tiMtnBlendSourceFile, 16);
        }
        swap = ctx->globalMat;
        ctx->globalMat = ctx->blendMat;
        ctx->blendMat = swap;
    }
}

/* Swaps the local and blend matrix arrays when flag 0x4 is set. */
void x2_tiMtnBlendSwapLocal(TiMRPackage *ctx, int *flags) {
    Matrix4 *swap;

    if (*flags & TI_MTN_BLEND_LOCAL) {
        if (ctx == 0) {
            x2_assertFailed(x2_tiMtnBlendPackAssertExpr, x2_tiMtnBlendSourceFile, 34);
        }
        if (ctx->localMat == 0) {
            x2_assertFailed(x2_tiMtnBlendPackLocalMatAssertExpr, x2_tiMtnBlendSourceFile, 35);
        }
        if (ctx->blendMat == 0) {
            x2_assertFailed(x2_tiMtnBlendPackBlendMatAssertExpr, x2_tiMtnBlendSourceFile, 36);
        }
        swap = ctx->localMat;
        ctx->localMat = ctx->blendMat;
        ctx->blendMat = swap;
    }
}

/* Blends two 4x4 matrices: dst = a * (1 - t) + b * t. The elements are addressed by byte offset: the typed [row][col]
 * form changed the code. */
void x2_tiMtnBlendLerpMatrix(Matrix4 dst, Matrix4 a, Matrix4 b, float t) {
    int byteOffset;
    int row;
    int col;
    float *dstElem;
    float *aElem;
    float *bElem;

    for (row = 0; row < 4; row++) {
        for (col = 0; col < 4; col++) {
            byteOffset = row * 16 + col * 4;
            dstElem = (float *)((char *)dst + byteOffset);
            aElem = (float *)((char *)a + byteOffset);
            bElem = (float *)((char *)b + byteOffset);
            *dstElem = *aElem * (1.0f - t) + *bElem * t;
        }
    }
}

extern const char x2_tiMtnBlendDestAssertExpr[];
extern const char x2_tiMtnBlendMat1AssertExpr[];
extern const char x2_tiMtnBlendMat2AssertExpr[];

/* Blends two matrices: the rotation by quaternion slerp, the translation by lerp. */
void x2_tiMtnBlendMatrix(Matrix4 *dst, Matrix4 *matA, Matrix4 *matB, float t) {
    float oneMinusT = 1.0f - t;
    Vector4 startQuat;
    Vector4 endQuat;
    Vector4 blendQuat;
    float translation[3];
    float rowLength[3];
    int row;
    float x;
    float y;
    float z;
    float length;

    if (dst == 0) {
        x2_assertFailed(x2_tiMtnBlendDestAssertExpr, x2_tiMtnBlendSourceFile, 71);
    }
    if (matA == 0) {
        x2_assertFailed(x2_tiMtnBlendMat1AssertExpr, x2_tiMtnBlendSourceFile, 72);
    }
    if (matB == 0) {
        x2_assertFailed(x2_tiMtnBlendMat2AssertExpr, x2_tiMtnBlendSourceFile, 73);
    }

    translation[0] = (*matA)[3][0] * oneMinusT + (*matB)[3][0] * t;
    translation[1] = (*matA)[3][1] * oneMinusT + (*matB)[3][1] * t;
    translation[2] = (*matA)[3][2] * oneMinusT + (*matB)[3][2] * t;

    for (row = 0; row < 3; row++) {
        x = (*matA)[row][0] * oneMinusT + (*matB)[row][0] * t;
        y = (*matA)[row][1] * oneMinusT + (*matB)[row][1] * t;
        z = (*matA)[row][2] * oneMinusT + (*matB)[row][2] * t;
        length = __builtin_sqrtf(x * x + y * y + z * z);
        rowLength[row] = length;
        if (length <= 1.0e-6f) {
            return;
        }
    }

    x2_XrgMatrixToQuaternion(&startQuat.x, *matA);
    x2_XrgMatrixToQuaternion(&endQuat.x, *matB);
    x2_XrgQuaternionSlerp(&blendQuat, &startQuat, &endQuat, t);
    x2_XrgQuaternionToMatrix(*dst, &blendQuat);
    (*dst)[3][0] = translation[0];
    (*dst)[3][1] = translation[1];
    (*dst)[3][2] = translation[2];
}

void x2_tiMtnBlendUpdateGlobal(TiMRPackage *ctx) {
    float progress;
    float remaining;

    if (ctx == 0) {
        x2_assertFailed(x2_tiMtnBlendPackAssertExpr, x2_tiMtnBlendSourceFile, 121);
    }
    if (ctx->entryA != 0) {
        unsigned int item;
        int matrixIndex;

        if ((ctx->state_a.flags & TI_MTN_BLEND_REQUEST) == 0) {
            x2_tiWordClearBits(&ctx->state_a.flags, TI_MTN_BLEND_RUNNING);
        } else if ((*(long long *)&ctx->state_a.flags & (TI_MTN_BLEND_RUNNING | TI_MTN_BLEND_LOCAL)) ==
                   TI_MTN_BLEND_RUNNING) {
            remaining = ctx->state_a.position - (float)ctx->state_a.rangeMin;
            if (ctx->state_a.blendFrames == 0.0f || ctx->state_a.blendFrames <= remaining || remaining < 0.0f) {
                x2_tiWordClearBits(&ctx->state_a.flags, TI_MTN_BLEND_RUNNING);
                x2_tiWordClearBits(&ctx->state_a.flags, TI_MTN_BLEND_REQUEST);
                return;
            }
            if (ctx->blendMat == 0) {
                x2_assertFailed(x2_tiMtnBlendPackBlendMatAssertExpr, x2_tiMtnBlendSourceFile, 145);
            }
            if (ctx->globalMat == 0) {
                x2_assertFailed(x2_tiMtnBlendPackGlobalMatAssertExpr, x2_tiMtnBlendSourceFile, 146);
            }
            progress = zgs_console_div(remaining, ctx->state_a.blendFrames);
            matrixIndex = 0;
            if (progress < 0.0f) {
                progress = 0.0f;
            } else if (1.0f < progress) {
                progress = 1.0f;
            }
            for (item = 0; item < ctx->hrcData->jointCount; item++) {
                x2_tiMtnBlendMatrix(ctx->globalMat + matrixIndex, ctx->blendMat + matrixIndex,
                                 ctx->globalMat + matrixIndex, progress);
                matrixIndex++;
            }
            for (item = 0; item < ctx->hrcData->joint2Count; item++) {
                x2_tiMtnBlendMatrix(ctx->globalMat + matrixIndex, ctx->blendMat + matrixIndex,
                                 ctx->globalMat + matrixIndex, progress);
                matrixIndex++;
            }
            for (item = 0; item < ctx->hrcData->joint3Count; item++) {
                x2_tiMtnBlendMatrix(ctx->globalMat + matrixIndex, ctx->blendMat + matrixIndex,
                                 ctx->globalMat + matrixIndex, progress);
                matrixIndex++;
            }
        }
    }
    if (ctx->entryB != 0) {
        unsigned int item;
        int matrixIndex;

        if ((ctx->state_b.flags & TI_MTN_BLEND_REQUEST) == 0) {
            x2_tiWordClearBits(&ctx->state_b.flags, TI_MTN_BLEND_RUNNING);
        } else if ((*(long long *)&ctx->state_b.flags & (TI_MTN_BLEND_RUNNING | TI_MTN_BLEND_LOCAL)) ==
                   TI_MTN_BLEND_RUNNING) {
            remaining = ctx->state_b.position - (float)ctx->state_b.rangeMin;
            if (ctx->state_b.blendFrames == 0.0f || ctx->state_b.blendFrames <= remaining || remaining < 0.0f) {
                x2_tiWordClearBits(&ctx->state_b.flags, TI_MTN_BLEND_RUNNING);
                x2_tiWordClearBits(&ctx->state_b.flags, TI_MTN_BLEND_REQUEST);
                return;
            }
            if (ctx->blendMat == 0) {
                x2_assertFailed(x2_tiMtnBlendPackBlendMatAssertExpr, x2_tiMtnBlendSourceFile, 191);
            }
            if (ctx->globalMat == 0) {
                x2_assertFailed(x2_tiMtnBlendPackGlobalMatAssertExpr, x2_tiMtnBlendSourceFile, 192);
            }
            progress = zgs_console_div(remaining, ctx->state_b.blendFrames);
            matrixIndex = ctx->hrcData->jointCount + ctx->hrcData->joint2Count + ctx->hrcData->joint3Count;
            if (progress < 0.0f) {
                progress = 0.0f;
            } else if (1.0f < progress) {
                progress = 1.0f;
            }
            for (item = 0; item < ctx->hrcData->skipCount; item++) {
                x2_tiMtnBlendMatrix(ctx->globalMat + matrixIndex, ctx->blendMat + matrixIndex,
                                 ctx->globalMat + matrixIndex, progress);
                matrixIndex++;
            }
        }
    }
}

void x2_tiMtnBlendUpdateLocal(TiMRPackage *ctx) {
    float progress;
    float remaining;

    if (ctx == 0) {
        x2_assertFailed(x2_tiMtnBlendPackAssertExpr, x2_tiMtnBlendSourceFile, 217);
    }
    if (ctx->entryA != 0) {
        unsigned int item;
        int matrixIndex;

        if ((ctx->state_a.flags & TI_MTN_BLEND_REQUEST) == 0) {
            x2_tiWordClearBits(&ctx->state_a.flags, TI_MTN_BLEND_RUNNING);
        } else if ((*(long long *)&ctx->state_a.flags & (TI_MTN_BLEND_RUNNING | TI_MTN_BLEND_LOCAL)) ==
                   (TI_MTN_BLEND_RUNNING | TI_MTN_BLEND_LOCAL)) {
            remaining = ctx->state_a.position - (float)ctx->state_a.rangeMin;
            if (ctx->state_a.blendFrames == 0.0f || ctx->state_a.blendFrames <= remaining || remaining < 0.0f) {
                x2_tiWordClearBits(&ctx->state_a.flags, TI_MTN_BLEND_RUNNING);
                x2_tiWordClearBits(&ctx->state_a.flags, TI_MTN_BLEND_REQUEST);
                return;
            }
            if (ctx->blendMat == 0) {
                x2_assertFailed(x2_tiMtnBlendPackBlendMatAssertExpr, x2_tiMtnBlendSourceFile, 241);
            }
            if (ctx->localMat == 0) {
                x2_assertFailed(x2_tiMtnBlendPackLocalMatAssertExpr, x2_tiMtnBlendSourceFile, 242);
            }
            progress = zgs_console_div(remaining, ctx->state_a.blendFrames);
            matrixIndex = 0;
            if (progress < 0.0f) {
                progress = 0.0f;
            } else if (1.0f < progress) {
                progress = 1.0f;
            }
            for (item = 0; item < ctx->hrcData->jointCount; item++) {
                x2_tiMtnBlendMatrix(ctx->localMat + matrixIndex, ctx->blendMat + matrixIndex, ctx->localMat + matrixIndex,
                                 progress);
                matrixIndex++;
            }
            for (item = 0; item < ctx->hrcData->joint2Count; item++) {
                x2_tiMtnBlendMatrix(ctx->localMat + matrixIndex, ctx->blendMat + matrixIndex, ctx->localMat + matrixIndex,
                                 progress);
                matrixIndex++;
            }
            for (item = 0; item < ctx->hrcData->joint3Count; item++) {
                x2_tiMtnBlendMatrix(ctx->localMat + matrixIndex, ctx->blendMat + matrixIndex, ctx->localMat + matrixIndex,
                                 progress);
                matrixIndex++;
            }
        }
    }
    if (ctx->entryB != 0) {
        unsigned int item;
        int matrixIndex;

        if ((ctx->state_b.flags & TI_MTN_BLEND_REQUEST) == 0) {
            x2_tiWordClearBits(&ctx->state_b.flags, TI_MTN_BLEND_RUNNING);
        } else if ((*(long long *)&ctx->state_b.flags & (TI_MTN_BLEND_RUNNING | TI_MTN_BLEND_LOCAL)) ==
                   (TI_MTN_BLEND_RUNNING | TI_MTN_BLEND_LOCAL)) {
            remaining = ctx->state_b.position - (float)ctx->state_b.rangeMin;
            if (ctx->state_b.blendFrames == 0.0f || ctx->state_b.blendFrames <= remaining || remaining < 0.0f) {
                x2_tiWordClearBits(&ctx->state_b.flags, TI_MTN_BLEND_RUNNING);
                x2_tiWordClearBits(&ctx->state_b.flags, TI_MTN_BLEND_REQUEST);
                return;
            }
            if (ctx->blendMat == 0) {
                x2_assertFailed(x2_tiMtnBlendPackBlendMatAssertExpr, x2_tiMtnBlendSourceFile, 287);
            }
            if (ctx->localMat == 0) {
                x2_assertFailed(x2_tiMtnBlendPackLocalMatAssertExpr, x2_tiMtnBlendSourceFile, 288);
            }
            progress = zgs_console_div(remaining, ctx->state_b.blendFrames);
            matrixIndex = ctx->hrcData->jointCount + ctx->hrcData->joint2Count + ctx->hrcData->joint3Count;
            if (progress < 0.0f) {
                progress = 0.0f;
            } else if (1.0f < progress) {
                progress = 1.0f;
            }
            for (item = 0; item < ctx->hrcData->skipCount; item++) {
                x2_tiMtnBlendMatrix(ctx->localMat + matrixIndex, ctx->blendMat + matrixIndex, ctx->localMat + matrixIndex,
                                 progress);
                matrixIndex++;
            }
        }
    }
}

/* Assert strings: each one is shared by several routines, so each is one named array. */
const char x2_tiMtnBlendPackAssertExpr[] = "pPack";
const char x2_tiMtnBlendSourceFile[] = "../TiMtnBlend.euc.c";
const char x2_tiMtnBlendPackGlobalMatAssertExpr[] = "pPack->pGlobalMat";
const char x2_tiMtnBlendPackBlendMatAssertExpr[] = "pPack->pBlendMat";
const char x2_tiMtnBlendPackLocalMatAssertExpr[] = "pPack->pLocalMat";
const char x2_tiMtnBlendDestAssertExpr[] = "pDest";
const char x2_tiMtnBlendMat1AssertExpr[] = "pMat1";
const char x2_tiMtnBlendMat2AssertExpr[] = "pMat2";
