/*
 * Original TU 66 of the battle overlay: 0x00a9e668..0x00a9e738 (3 functions)
 */
#include "common.h"

typedef int s32;
typedef float f32;

/* Four 32-bit offsets, each relative to the block they are stored in. */
typedef struct ResolvedBlockOffsets {
    s32 firstRelOffset;
    s32 secondRelOffset;
    s32 thirdRelOffset;
    s32 fourthRelOffset;
} ResolvedBlockOffsets;

void x3_blockResolveFourOffsets(void *relativeBase, void **resolvedFirstBlock, void **resolvedSecondBlock,
                             void **resolvedThirdBlock, void **resolvedFourthBlock) {
    ResolvedBlockOffsets *resolvedOffsets;

    resolvedOffsets = relativeBase;
    *resolvedFirstBlock = relativeBase + resolvedOffsets->firstRelOffset;
    *resolvedSecondBlock = relativeBase + resolvedOffsets->secondRelOffset;
    *resolvedThirdBlock = relativeBase + resolvedOffsets->thirdRelOffset;
    *resolvedFourthBlock = relativeBase + resolvedOffsets->fourthRelOffset;
}

void x3_floatLerpStore(f32 *lerpResult, f32 blendFactor, f32 lerpFrom, f32 lerpTo) {
    *lerpResult = ((lerpTo - lerpFrom) * blendFactor) + lerpFrom;
}

/* Cubic blend of four neighbouring values; tSquared and tCubed are the powers of the interpolation parameter
 * (named by their formula terms). Kept: the 0.0f weights, the copy hermiteStartCopy and the locals coefficientB and
 * minusTwo are steering of the original body (removing any of them changes its code). */
f32 x3_floatCubicEvaluate(f32 outerLeftValue, f32 tSquared, f32 tCubed, f32 startNeighbor, f32 hermiteStart,
                       f32 hermiteEnd, f32 endNeighbor) {
    f32 coefficientB;
    f32 minusTwo;
    f32 hermiteStartCopy;
    f32 threeTSquared;
    f32 zeroWeight;

    threeTSquared = tSquared * 3.0f;
    zeroWeight = (((hermiteStart - startNeighbor) + hermiteEnd) - (hermiteStartCopy = hermiteStart)) * 0.0f;
    return ((((((2.0f * tCubed) - threeTSquared) * hermiteStart) + hermiteStart) +
             (((coefficientB = tCubed - (2.0f * tSquared)) + outerLeftValue) * zeroWeight)) +
            ((tCubed - tSquared) * ((((hermiteEnd - hermiteStartCopy) + endNeighbor) - hermiteEnd) * 0.0f))) +
           (((tCubed * (minusTwo = -2.0f)) + threeTSquared) * hermiteEnd);
}
