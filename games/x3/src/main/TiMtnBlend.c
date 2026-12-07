#include "common.h"
#include "shared.h"

void x3_tiMtnBlendLerpMatrix(Matrix4 outMatrix, Matrix4 startMatrix, Matrix4 endMatrix, float t);

/* TiMRState.motionFlags of a state block: 0x4 selects the local slot (clear: global). */
#define TI_MTN_BLEND_RUNNING 0x2
#define TI_MTN_BLEND_LOCAL 0x4
#define TI_MTN_BLEND_REQUEST 0x40
/* Set in the state flags of state A: the first joint table skips its second matrix (the loop index 1). */
#define TI_MTN_BLEND_SKIP_MATRIX1 0x800
#include "main/TiMRPackage.h"

void x3_assertFailed(const char *message, const char *file, int line);
void x3_tiWordClearBits(int *word, int bits);
void x3_XrgMatrixToQuaternion(float quat[4], Matrix4 matrix);
void x3_XrgQuaternionToMatrix(Matrix4 matrix, const Vector4 *quaternion);
void x3_XrgQuaternionSlerp(Vector4 *result, Vector4 *from, Vector4 *to, float t);

/* Swaps the global and blend matrix arrays when flag 0x4 is clear, then copies copySrc114/copySrc124 into
 * copyDst110/copyDst120. */
void x3_tiMtnBlendSwapGlobal(TiMRPackage *package, int *blendStateFlags) {
    Matrix4 *oldGlobalMat;

    if (!(*blendStateFlags & TI_MTN_BLEND_LOCAL)) {
        if (package == 0) {
            x3_assertFailed("pPack", "TiMtnBlend.euc.c", 14);
        }
        if (package->globalMat == 0) {
            x3_assertFailed("pPack->pGlobalMat", "TiMtnBlend.euc.c", 15);
        }
        if (package->blendMat == 0) {
            x3_assertFailed("pPack->pBlendMat", "TiMtnBlend.euc.c", 16);
        }
        oldGlobalMat = package->globalMat;
        package->globalMat = package->blendMat;
        package->blendMat = oldGlobalMat;
        package->copyDst110 = package->copySrc114;
        package->copyDst120 = package->copySrc124;
    }
}

/* Swaps the local and blend matrix arrays when flag 0x4 is set, with the same copy of the two copy fields. */
void x3_tiMtnBlendSwapLocal(TiMRPackage *package, int *blendStateFlags) {
    Matrix4 *oldLocalMat;

    if (*blendStateFlags & TI_MTN_BLEND_LOCAL) {
        if (package == 0) {
            x3_assertFailed("pPack", "TiMtnBlend.euc.c", 38);
        }
        if (package->localMat == 0) {
            x3_assertFailed("pPack->pLocalMat", "TiMtnBlend.euc.c", 39);
        }
        if (package->blendMat == 0) {
            x3_assertFailed("pPack->pBlendMat", "TiMtnBlend.euc.c", 40);
        }
        oldLocalMat = package->localMat;
        package->localMat = package->blendMat;
        package->blendMat = oldLocalMat;
        package->copyDst110 = package->copySrc114;
        package->copyDst120 = package->copySrc124;
    }
}

void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source);
void x3_tiMtnBlendNormalizeRows(Matrix4 *outMatrix, Matrix4 *inMatrix);

/* Normalises the xyz part of each of the first three rows of *inMatrix into the same row of *outMatrix; the w column
 * of *outMatrix is left as it was. */
void x3_tiMtnBlendNormalizeRows(Matrix4 *outMatrix, Matrix4 *inMatrix) {
    int row;
    int col;
    DoublewordAlignedVector4 normalizedRow;
    DoublewordAlignedVector4 rowVector;

    for (row = 0; row < 3; row++) {
        rowVector.x = (*inMatrix)[row][0];
        rowVector.y = (*inMatrix)[row][1];
        rowVector.z = (*inMatrix)[row][2];
        rowVector.w = 1.0f;
        normalizedRow = rowVector;
        x3_xglVectorNormal(&normalizedRow, &normalizedRow);
        for (col = 0; col < 3; col++) {
            (*outMatrix)[row][col] = ((float *)&normalizedRow)[col];
        }
    }
}

/* Blends two 4x4 matrices cell by cell: outMatrix = startMatrix * (1 - t) + endMatrix * t. */
void x3_tiMtnBlendLerpMatrix(Matrix4 outMatrix, Matrix4 startMatrix, Matrix4 endMatrix, float t) {
    int row;
    int col;
    int matrixCellIndex;
    float *outCell;
    float *startCell;
    float *endCell;

    for (row = 0; row < 4; row++) {
        for (col = 0; col < 4; col++) {
            matrixCellIndex = row * 4 + col;
            outCell = outMatrix[0] + matrixCellIndex;
            startCell = startMatrix[0] + matrixCellIndex;
            endCell = endMatrix[0] + matrixCellIndex;
            *outCell = *startCell * (1.0f - t) + *endCell * t;
        }
    }
}

/* Blends the rotation of two matrices by quaternion slerp and their translation by lerp. When a row of startMatrix
 * is (near) zero the function returns before writing outMatrix. */
void x3_tiMtnBlendMatrix(Matrix4 *outMatrix, Matrix4 *startMatrix, Matrix4 *endMatrix, float t) {
    float oneMinusT = 1.0f - t;
    Vector4 startQuat;
    Vector4 endQuat;
    Vector4 blendQuat;
    float translation[3];
    int row;
    int col;
    float rowAbsSum;

    if (outMatrix == 0) {
        x3_assertFailed("pDest", "TiMtnBlend.euc.c", 99);
    }
    if (startMatrix == 0) {
        x3_assertFailed("pMat1", "TiMtnBlend.euc.c", 100);
    }
    if (endMatrix == 0) {
        x3_assertFailed("pMat2", "TiMtnBlend.euc.c", 101);
    }

    translation[0] = (*startMatrix)[3][0] * oneMinusT + (*endMatrix)[3][0] * t;
    translation[1] = (*startMatrix)[3][1] * oneMinusT + (*endMatrix)[3][1] * t;
    translation[2] = (*startMatrix)[3][2] * oneMinusT + (*endMatrix)[3][2] * t;

    for (row = 0; row < 3; row++) {
        rowAbsSum = 0.0f;
        for (col = 0; col < 3; col++) {
            rowAbsSum += __builtin_fabsf((*startMatrix)[row][col]);
        }
        if (rowAbsSum < 1.0e-5f) {
            return;
        }
    }

    x3_XrgMatrixToQuaternion(&startQuat.x, *startMatrix);
    x3_XrgMatrixToQuaternion(&endQuat.x, *endMatrix);
    x3_XrgQuaternionSlerp(&blendQuat, &startQuat, &endQuat, t);
    x3_XrgQuaternionToMatrix(*outMatrix, &blendQuat);
    (*outMatrix)[3][0] = translation[0];
    (*outMatrix)[3][1] = translation[1];
    (*outMatrix)[3][2] = translation[2];
}

/* Advances the global blend window of each state block (body, then face): every global matrix is blended with the blend
 * set, weight progress = remaining / channelValue clamped to [0, 1], on the global side. */
void x3_tiMtnBlendUpdateGlobal(TiMRPackage *package) {
    float progress;
    float remaining;

    if (package == 0) {
        x3_assertFailed("pPack", "TiMtnBlend.euc.c", 155);
    }
    if (package->bodyAnimEntry != 0) {
        unsigned int hrcEntryIndex;
        int matrixIndex;

        if ((package->bodyAnimBlend.motionFlags & TI_MTN_BLEND_REQUEST) == 0) {
            x3_tiWordClearBits(&package->bodyAnimBlend.motionFlags, TI_MTN_BLEND_RUNNING);
        } else if ((package->bodyAnimBlend.flagsAndSpeed & (TI_MTN_BLEND_RUNNING | TI_MTN_BLEND_LOCAL)) ==
                   TI_MTN_BLEND_RUNNING) {
            remaining = package->bodyAnimBlend.position - package->bodyAnimBlend.rangeMin;
            if (package->bodyAnimBlend.channelValue == 0.0f || package->bodyAnimBlend.channelValue <= remaining ||
                remaining < 0.0f) {
                x3_tiWordClearBits(&package->bodyAnimBlend.motionFlags, TI_MTN_BLEND_RUNNING);
                x3_tiWordClearBits(&package->bodyAnimBlend.motionFlags, TI_MTN_BLEND_REQUEST);
                return;
            }
            if (package->blendMat == 0) {
                x3_assertFailed("pPack->pBlendMat", "TiMtnBlend.euc.c", 179);
            }
            if (package->globalMat == 0) {
                x3_assertFailed("pPack->pGlobalMat", "TiMtnBlend.euc.c", 180);
            }
            progress = remaining / package->bodyAnimBlend.channelValue;
            matrixIndex = 0;
            if (progress < 0.0f) {
                progress = 0.0f;
            } else if (1.0f < progress) {
                progress = 1.0f;
            }
            for (hrcEntryIndex = 0; hrcEntryIndex < package->hrcData->jointCount; hrcEntryIndex++) {
                if (!((package->bodyAnimBlend.motionFlags & TI_MTN_BLEND_SKIP_MATRIX1) && matrixIndex == 1)) {
                    x3_tiMtnBlendMatrix(package->globalMat + matrixIndex, package->blendMat + matrixIndex,
                                     package->globalMat + matrixIndex, progress);
                }
                matrixIndex++;
            }
            for (hrcEntryIndex = 0; hrcEntryIndex < package->hrcData->joint2Count; hrcEntryIndex++) {
                x3_tiMtnBlendMatrix(package->globalMat + matrixIndex, package->blendMat + matrixIndex,
                                 package->globalMat + matrixIndex, progress);
                matrixIndex++;
            }
            for (hrcEntryIndex = 0; hrcEntryIndex < package->hrcData->joint3Count; hrcEntryIndex++) {
                x3_tiMtnBlendMatrix(package->globalMat + matrixIndex, package->blendMat + matrixIndex,
                                 package->globalMat + matrixIndex, progress);
                matrixIndex++;
            }
            for (hrcEntryIndex = 0; hrcEntryIndex < package->hrcData->dynamicsCount; hrcEntryIndex++) {
                x3_tiMtnBlendMatrix(package->globalMat + matrixIndex, package->blendMat + matrixIndex,
                                 package->globalMat + matrixIndex, progress);
                matrixIndex++;
            }
        }
    }
    if (package->faceAnimEntry != 0) {
        unsigned int hrcEntryIndex;
        int matrixIndex;

        if ((package->faceAnimBlend.motionFlags & TI_MTN_BLEND_REQUEST) == 0) {
            x3_tiWordClearBits(&package->faceAnimBlend.motionFlags, TI_MTN_BLEND_RUNNING);
        } else if ((package->faceAnimBlend.flagsAndSpeed & (TI_MTN_BLEND_RUNNING | TI_MTN_BLEND_LOCAL)) ==
                   TI_MTN_BLEND_RUNNING) {
            remaining = package->faceAnimBlend.position - package->faceAnimBlend.rangeMin;
            if (package->faceAnimBlend.channelValue == 0.0f || package->faceAnimBlend.channelValue <= remaining ||
                remaining < 0.0f) {
                x3_tiWordClearBits(&package->faceAnimBlend.motionFlags, TI_MTN_BLEND_RUNNING);
                x3_tiWordClearBits(&package->faceAnimBlend.motionFlags, TI_MTN_BLEND_REQUEST);
                return;
            }
            if (package->blendMat == 0) {
                x3_assertFailed("pPack->pBlendMat", "TiMtnBlend.euc.c", 235);
            }
            if (package->globalMat == 0) {
                x3_assertFailed("pPack->pGlobalMat", "TiMtnBlend.euc.c", 236);
            }
            progress = remaining / package->faceAnimBlend.channelValue;
            matrixIndex = package->hrcData->jointCount + package->hrcData->joint2Count + package->hrcData->joint3Count;
            if (progress < 0.0f) {
                progress = 0.0f;
            } else if (1.0f < progress) {
                progress = 1.0f;
            }
            for (hrcEntryIndex = 0; hrcEntryIndex < package->hrcData->skipCount; hrcEntryIndex++) {
                x3_tiMtnBlendMatrix(package->globalMat + matrixIndex, package->blendMat + matrixIndex,
                                 package->globalMat + matrixIndex, progress);
                matrixIndex++;
            }
        }
    }
}


/* Advances the local blend window of each state block (body, then face). The body eases its progress through sinf and
 * normalises the rows of matrix indexes 3, 7, 16 and 23 after the plain lerp. */
void x3_tiMtnBlendUpdateLocal(TiMRPackage *package) {
    float progress;
    float remaining;

    if (package == 0) {
        x3_assertFailed("pPack", "TiMtnBlend.euc.c", 261);
    }
    if (package->bodyAnimEntry != 0) {
        unsigned int hrcEntryIndex;
        int matrixIndex;

        if ((package->bodyAnimBlend.motionFlags & TI_MTN_BLEND_REQUEST) == 0) {
            x3_tiWordClearBits(&package->bodyAnimBlend.motionFlags, TI_MTN_BLEND_RUNNING);
        } else if ((package->bodyAnimBlend.flagsAndSpeed & (TI_MTN_BLEND_RUNNING | TI_MTN_BLEND_LOCAL)) ==
                   (TI_MTN_BLEND_RUNNING | TI_MTN_BLEND_LOCAL)) {
            remaining = package->bodyAnimBlend.position - package->bodyAnimBlend.rangeMin;
            if (package->bodyAnimBlend.channelValue == 0.0f || package->bodyAnimBlend.channelValue <= remaining ||
                remaining < 0.0f) {
                x3_tiWordClearBits(&package->bodyAnimBlend.motionFlags, TI_MTN_BLEND_RUNNING);
                x3_tiWordClearBits(&package->bodyAnimBlend.motionFlags, TI_MTN_BLEND_REQUEST);
                return;
            }
            if (package->blendMat == 0) {
                x3_assertFailed("pPack->pBlendMat", "TiMtnBlend.euc.c", 285);
            }
            if (package->localMat == 0) {
                x3_assertFailed("pPack->pLocalMat", "TiMtnBlend.euc.c", 286);
            }
            progress = remaining / package->bodyAnimBlend.channelValue;
            matrixIndex = 0;
            if (progress < 0.0f) {
                progress = 0.0f;
            } else if (1.0f < progress) {
                progress = 1.0f;
            }
            progress = sinf(progress * 3.1415927f * 0.5f);
            for (hrcEntryIndex = 0; hrcEntryIndex < package->hrcData->jointCount; hrcEntryIndex++) {
                if (!((package->bodyAnimBlend.motionFlags & TI_MTN_BLEND_SKIP_MATRIX1) && matrixIndex == 1)) {
                    if (matrixIndex == 16 || matrixIndex == 23 || matrixIndex == 3 || matrixIndex == 7) {
                        x3_tiMtnBlendLerpMatrix(*(package->localMat + matrixIndex), *(package->blendMat + matrixIndex),
                                             *(package->localMat + matrixIndex), progress);
                        x3_tiMtnBlendNormalizeRows(package->localMat + matrixIndex, package->localMat + matrixIndex);
                    } else {
                        x3_tiMtnBlendMatrix(package->localMat + matrixIndex, package->blendMat + matrixIndex,
                                         package->localMat + matrixIndex, progress);
                    }
                }
                matrixIndex++;
            }
            for (hrcEntryIndex = 0; hrcEntryIndex < package->hrcData->joint2Count; hrcEntryIndex++) {
                x3_tiMtnBlendMatrix(package->localMat + matrixIndex, package->blendMat + matrixIndex,
                                 package->localMat + matrixIndex, progress);
                matrixIndex++;
            }
            for (hrcEntryIndex = 0; hrcEntryIndex < package->hrcData->joint3Count; hrcEntryIndex++) {
                x3_tiMtnBlendMatrix(package->localMat + matrixIndex, package->blendMat + matrixIndex,
                                 package->localMat + matrixIndex, progress);
                matrixIndex++;
            }
            for (hrcEntryIndex = 0; hrcEntryIndex < package->hrcData->dynamicsCount; hrcEntryIndex++) {
                x3_tiMtnBlendMatrix(package->localMat + matrixIndex, package->blendMat + matrixIndex,
                                 package->localMat + matrixIndex, progress);
                matrixIndex++;
            }
        }
    }
    if (package->faceAnimEntry != 0) {
        unsigned int hrcEntryIndex;
        int matrixIndex;

        if ((package->faceAnimBlend.motionFlags & TI_MTN_BLEND_REQUEST) == 0) {
            x3_tiWordClearBits(&package->faceAnimBlend.motionFlags, TI_MTN_BLEND_RUNNING);
        } else if ((package->faceAnimBlend.flagsAndSpeed & (TI_MTN_BLEND_RUNNING | TI_MTN_BLEND_LOCAL)) ==
                   (TI_MTN_BLEND_RUNNING | TI_MTN_BLEND_LOCAL)) {
            remaining = package->faceAnimBlend.position - package->faceAnimBlend.rangeMin;
            if (package->faceAnimBlend.channelValue == 0.0f || package->faceAnimBlend.channelValue <= remaining ||
                remaining < 0.0f) {
                x3_tiWordClearBits(&package->faceAnimBlend.motionFlags, TI_MTN_BLEND_RUNNING);
                x3_tiWordClearBits(&package->faceAnimBlend.motionFlags, TI_MTN_BLEND_REQUEST);
                return;
            }
            if (package->blendMat == 0) {
                x3_assertFailed("pPack->pBlendMat", "TiMtnBlend.euc.c", 380);
            }
            if (package->localMat == 0) {
                x3_assertFailed("pPack->pLocalMat", "TiMtnBlend.euc.c", 381);
            }
            progress = remaining / package->faceAnimBlend.channelValue;
            matrixIndex = package->hrcData->jointCount + package->hrcData->joint2Count + package->hrcData->joint3Count;
            if (progress < 0.0f) {
                progress = 0.0f;
            } else if (1.0f < progress) {
                progress = 1.0f;
            }
            for (hrcEntryIndex = 0; hrcEntryIndex < package->hrcData->skipCount; hrcEntryIndex++) {
                x3_tiMtnBlendMatrix(package->localMat + matrixIndex, package->blendMat + matrixIndex,
                                 package->localMat + matrixIndex, progress);
                matrixIndex++;
            }
        }
    }
}
