#include "common.h"
#include "main/messageRuntime.h"
#include "main/textStep.h"

typedef signed char s8;

typedef int s32;

typedef float f32;

typedef unsigned char u8;

/* Starts the closing animation of a text step: the open timer becomes 1.0 and status bit 0x4 is set. */
void x3_textStepBeginClosing(TextStep *step) {
    step->openTimer = 1.0f;
    step->statusBits |= 4;
}

/* Sets the face picture: the corner (sideA) and the texture (textureRef). The previous corner and texture are kept as
 * sideB and textureRefB and the darkening (colorMode) is cleared. */
void x3_facePictureSet(EventFace *face, u8 sideA, void **textureRef) {
    face->textureRefB = face->textureRefA;
    face->sideB = face->sideA;
    face->textureRefA = textureRef;
    face->sideA = sideA;
    face->colorMode = 0;
}

/* Progress of position past startPosition over travel: 0 before startPosition, otherwise
 * (position - startPosition) / travel clamped to 1. */
f32 x3_clampedRamp(f32 position, f32 startPosition, f32 travel) {
    f32 difference;
    f32 ratio;
    f32 quotient;

    difference = startPosition;
    difference = position - difference;
    ratio = 0.0f;
    if (!(difference < 0.0f)) {
        ratio = 1.0f;
        quotient = zgs_console_div(difference, travel);
        if (quotient > ratio) {
            quotient = ratio;
        }
        ratio = quotient;
    }
    return ratio;
}

/* Steps a face picture one frame: fadeLevel falls by 0.058 while shown is set and
   rises otherwise; tailLevel decays by 0.05 to zero. */
void x3_facePictureStep(EventFace *facePicture) {
    if (facePicture->shown != 0) {
        if (facePicture->fadeLevel != 0.0f) {
            facePicture->fadeLevel -= 0.058f;
            if (facePicture->fadeLevel <= 0.0f) {
                facePicture->fadeLevel = 0.0f;
            }
        }
    }
    if (facePicture->shown == 0 && facePicture->fadeLevel < 1.0f) {
        facePicture->fadeLevel += 0.058f;
        if (1.0f <= facePicture->fadeLevel) {
            facePicture->fadeLevel = 1.0f;
        }
    }
    if (facePicture->tailLevel != 0.0f) {
        facePicture->tailLevel -= 0.05f;
        if (facePicture->tailLevel <= 0.0f) {
            facePicture->tailLevel = 0.0f;
        }
    }
}

typedef struct ScreenOffset {
    s32 x; /* +0x00 */
    s32 y; /* +0x04 */
    u8 unmodeled_08[8];
} ScreenOffset;

void x3_facePictureSlideOffset(ScreenOffset *screenOffset, s32 side, f32 progress);
void x3_facePictureBatchEmit(void **textureRef, ScreenOffset *quadOrigin, f32 intensity, s32 sideParity, s32 colorMode);

/* Draws the face picture: computes the two side weights from the fade and tail
   levels, then emits one or two texture batchQuads through facePictureBatchEmit. */
void x3_facePictureDraw(EventFace *facePicture) {
    ScreenOffset sideOffsetA;
    f32 firstWeight;
    f32 sideWeight[2];
    ScreenOffset sideOffsetB;
    f32 fadeRatio;
    f32 tailStart;
    f32 tailTravel;
    f32 tailLevel;

    fadeRatio = x3_clampedRamp(1.0f - facePicture->fadeLevel, 0.53f, 0.47f);
    if (fadeRatio == 0.0f) {
        return;
    }
    if (facePicture->textureRefA != 0 && facePicture->tailLevel == 0.0f) {
        x3_facePictureSlideOffset(&sideOffsetA, facePicture->sideA, fadeRatio);
        x3_facePictureBatchEmit(facePicture->textureRefA, &sideOffsetA, fadeRatio, facePicture->sideA & 1,
                                facePicture->colorMode);
        return;
    }
    if (facePicture->textureRefA == 0 && facePicture->textureRefB == 0) {
        return;
    }
    tailLevel = facePicture->tailLevel;
    tailStart = 0.6f;
    tailTravel = 0.4f;
    firstWeight = x3_clampedRamp(1.0f - tailLevel, tailStart, tailTravel);
    sideWeight[0] = firstWeight;
    if (facePicture->sideA == facePicture->sideB) {
        sideWeight[1] = 1.0f - firstWeight;
        x3_facePictureSlideOffset(&sideOffsetA, facePicture->sideA, 1.0f);
        sideOffsetB = sideOffsetA;
    } else {
        sideWeight[1] = x3_clampedRamp(tailLevel, tailStart, tailTravel);
        x3_facePictureSlideOffset(&sideOffsetA, facePicture->sideA, firstWeight);
        x3_facePictureSlideOffset(&sideOffsetB, facePicture->sideB, sideWeight[1]);
    }
    x3_facePictureBatchEmit(facePicture->textureRefA, &sideOffsetA, sideWeight[0], facePicture->sideA & 1,
                            facePicture->colorMode);
    x3_facePictureBatchEmit(facePicture->textureRefB, &sideOffsetB, sideWeight[1], facePicture->sideB & 1,
                            facePicture->colorMode);
}

extern unsigned char x3_gFaceCornerTable[64];

/* Loads the screen offset of side `side` from gFaceCornerTable. While the progress is
   below 0.99 it moves x by (1 - progress)^2 * 15, left or right by the side parity. */
void x3_facePictureSlideOffset(ScreenOffset *screenOffset, s32 side, f32 progress) {
    *screenOffset = ((ScreenOffset *)x3_gFaceCornerTable)[side];
    if (!(0.99f <= progress)) {
        progress = 1.0f - progress;
        progress = progress * progress;
        progress = progress * 15.0f;
        if (side & 1) {
            screenOffset->x += (s32)progress;
        } else {
            screenOffset->x -= (s32)progress;
        }
    }
}

void x3_facePictureQuadDraw(void *textureSet, s32 originX, s32 originY, f32 intensity, s32 sideParity, s32 colorMode);

/* Draws one face picture strip (main/facePictureDraw.c): textureRef is the cache cell that holds the picture. */
void x3_facePictureBatchEmit(void **textureRef, ScreenOffset *quadOrigin, f32 intensity, s32 sideParity,
                             s32 colorMode) {
    if (textureRef == 0) {
        return;
    }
    x3_facePictureQuadDraw(*textureRef, quadOrigin->x, quadOrigin->y, intensity, sideParity, colorMode);
}

unsigned char x3_gFaceCornerTable[64] = {20, 0, 0, 0, 10, 0, 0, 0, 0,  0, 0,  0, 0, 0, 0,  0, 76, 1, 0, 0, 10, 0,
                                         0,  0, 0, 0, 0,  0, 0, 0, 0,  0, 20, 0, 0, 0, 22, 1, 0,  0, 0, 0, 0,  0,
                                         0,  0, 0, 0, 76, 1, 0, 0, 22, 1, 0,  0, 0, 0, 0,  0, 0,  0, 0, 0};
