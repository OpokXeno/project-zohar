#include "common.h"

typedef signed char s8;

typedef int s32;

typedef float f32;

typedef unsigned char u8;

/* The first word of a face picture entry (also the status word of a text step): read-modify-written as one s32 in
 * textStepBeginClosing. */
typedef union FacePictureHead {
    s32 word;
    struct {
        u8 sideA;     /* +0x00 */
        u8 sideB;     /* +0x01 */
        s8 colorMode; /* +0x02 */
        u8 unk_03;    /* +0x03 */
    } headBytes;
} FacePictureHead;

/* First half of the 0x14-byte face picture entry (FacePicture below) seen as the head and texture words;
 * textStepBeginClosing also applies it to text steps. */
typedef struct FacePictureView {
    FacePictureHead head; /* +0x00 */
    s32 textureRefA;      /* +0x04 */
    s32 textureRefB;      /* +0x08 */
    u8 unk_0C[0x38 - 0x0C];
    f32 unk_38; /* +0x38: 1.0 after init (the open timer of a text step) */
} FacePictureView;

/* Starts the closing animation of a text step: the timer at +0x38 becomes 1.0 and status bit 0x4 is set. */
void x3_textStepBeginClosing(FacePictureView *record) {
    record->unk_38 = 1.0f;
    record->head.word |= 4;
}

/* Sets the face picture: the corner (sideA) and the texture (textureRefA); the previous corner and texture are kept as
 * sideB and textureRefB and the darkening (colorMode) is cleared. */
void x3_facePictureSet(FacePictureView *record, u8 sideA, s32 textureRefA) {
    record->textureRefB = record->textureRefA;
    record->head.headBytes.sideB = record->head.headBytes.sideA;
    record->textureRefA = textureRefA;
    record->head.headBytes.sideA = sideA;
    record->head.headBytes.colorMode = 0;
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
        quotient = difference / travel;
        if (quotient > ratio) {
            quotient = ratio;
        }
        ratio = quotient;
    }
    return ratio;
}

typedef struct FacePicture {
    u8 sideA;                       /* +0x00 */
    u8 sideB;                       /* +0x01 */
    s8 colorMode;                   /* +0x02 */
    s8 shown;                       /* +0x03 */
    struct TextureRef *textureRefA; /* +0x04 */
    struct TextureRef *textureRefB; /* +0x08 */
    f32 tailLevel;                  /* +0x0C: cross-fade from the previous face, 1.0 down to 0 */
    f32 fadeLevel;                  /* +0x10: 1.0 hidden, 0 shown */
} FacePicture;

/* Steps a face picture one frame: fadeLevel falls by 0.058 while shown is set and
   rises otherwise; tailLevel decays by 0.05 to zero. */
void x3_facePictureStep(FacePicture *facePicture) {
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

typedef struct TextureRef {
    void *texture; /* +0x00 */
} TextureRef;

typedef struct ScreenOffset {
    s32 x; /* +0x00 */
    s32 y; /* +0x04 */
    u8 unmodeled_08[8];
} ScreenOffset;

void x3_facePictureSlideOffset(ScreenOffset *screenOffset, s32 side, f32 progress);
void x3_facePictureBatchEmit(TextureRef *textureRef, ScreenOffset *quadOrigin, f32 intensity, s32 sideParity,
                          s32 colorMode);

typedef struct FaceQuad2 {
    x3_u64 dwords[2];
} FaceQuad2;

/* Draws the face picture: computes the two side weights from the fade and tail
   levels, then emits one or two texture batchQuads through facePictureBatchEmit. */
void x3_facePictureDraw(FacePicture *facePicture) {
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
        *(FaceQuad2 *)&sideOffsetB = *(FaceQuad2 *)&sideOffsetA;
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

extern x3_u64 x3_gFacePacketTemplate[50];
extern unsigned short gFontClutBase[];
void x3_xglPacketTextureTrans(void *texture);
void x3_xglPacketScratchBegin(void);
void x3_xglPacketScratchGetBatch(void **quadsOut, s32 **countOut);
void x3_xglPacketScratchFlush(void);
x3_u64 __fixunssfdi(f32 value);

/* The 50-doubleword GIF packet template that facePictureBatchEmit patches and copies out. */
typedef struct FacePacket {
    x3_u64 dwords[50];
} FacePacket;

/* Emits one 25-quad batch that draws one face picture: the quad coordinates come from
   quadOrigin and the intensity; sideParity picks the x slot and quad shape, colorMode the colour. */
void x3_facePictureBatchEmit(TextureRef *textureRef, ScreenOffset *quadOrigin, f32 intensity, s32 sideParity,
                          s32 colorMode) {
    void *batchQuads;
    s32 *batchLength;
    x3_u64 quadCoords[6];
    x3_u64 tintWord;
    s32 xLeft;
    s32 xRight;
    s32 yTopOuter;
    s32 yTopInner;
    s32 yBottomInner;
    s32 yBottomOuter;
    s32 yOffset;
    x3_u64 alphaByte;

    if (intensity <= 0.01f) {
        return;
    }
    if (textureRef == 0 || textureRef->texture == 0) {
        return;
    }
    x3_xglPacketTextureTrans(textureRef->texture);
    x3_xglPacketScratchBegin();
    x3_xglPacketScratchGetBatch(&batchQuads, &batchLength);

    x3_gFacePacketTemplate[2] = 0x600000000UL | (x3_u64)(0x20010000 | (gFontClutBase[0] << 5));
    if (colorMode == 0) {
        x3_gFacePacketTemplate[12] = 0x808080UL;
    } else {
        x3_gFacePacketTemplate[12] = 0x404040UL;
    }
    tintWord = x3_gFacePacketTemplate[12];
    x3_gFacePacketTemplate[40] = tintWord;
    alphaByte = __fixunssfdi(intensity * 128.0f);
    x3_gFacePacketTemplate[22] = tintWord | (alphaByte << 24);

    memset(quadCoords, 0, 16);
    if (sideParity == 0) {
        quadCoords[1] = 160;
    } else {
        quadCoords[0] = 160;
    }

    xLeft = (((s32)quadCoords[0] + quadOrigin->x) << 4) + 0x7000;
    xRight = (((s32)quadCoords[1] + quadOrigin->x) << 4) + 0x7000;
    yOffset = quadOrigin->y << 4;
    yTopOuter = yOffset + 0x7200;
    yTopInner = yOffset + 0x72F0;
    yBottomInner = yOffset + 0x7B10;
    yBottomOuter = yOffset + 0x7C00;
    quadCoords[0] = xLeft;
    quadCoords[1] = xRight;
    quadCoords[2] = yTopOuter;
    quadCoords[3] = yTopInner;
    quadCoords[4] = yBottomInner;
    quadCoords[5] = yBottomOuter;

    x3_gFacePacketTemplate[16] = (x3_u64)xLeft | ((x3_u64)yTopOuter << 16) | 0xFFFFFFFF00000000UL;
    x3_gFacePacketTemplate[20] = (x3_u64)xRight | ((x3_u64)yTopOuter << 16) | 0xFFFFFFFF00000000UL;
    x3_gFacePacketTemplate[26] = (x3_u64)xLeft | ((x3_u64)yTopInner << 16) | 0xFFFFFFFF00000000UL;
    x3_gFacePacketTemplate[30] = (x3_u64)xRight | ((x3_u64)yTopInner << 16) | 0xFFFFFFFF00000000UL;
    x3_gFacePacketTemplate[34] = (x3_u64)xLeft | ((x3_u64)yBottomInner << 16) | 0xFFFFFFFF00000000UL;
    x3_gFacePacketTemplate[38] = (x3_u64)xRight | ((x3_u64)yBottomInner << 16) | 0xFFFFFFFF00000000UL;
    x3_gFacePacketTemplate[44] = (x3_u64)xLeft | ((x3_u64)yBottomOuter << 16) | 0xFFFFFFFF00000000UL;
    x3_gFacePacketTemplate[48] = (x3_u64)xRight | ((x3_u64)yBottomOuter << 16) | 0xFFFFFFFF00000000UL;

    if (sideParity == 0) {
        /* kept: the gifWord locals are assigned in constant order and stored in the
           original order, which decides the emitted instruction order. */
        {
            x3_u64 gifWord18;
            x3_u64 gifWord24;
            x3_u64 gifWord28;
            x3_u64 gifWord32;
            x3_u64 gifWord36;
            x3_u64 gifWord46;
            x3_u64 gifWord42;
            gifWord18 = 0xA00UL;
            gifWord24 = 0xF00000UL;
            gifWord28 = 0xF00A00UL;
            gifWord32 = 0x9100000UL;
            gifWord36 = 0x9100A00UL;
            gifWord42 = 0xA000000UL;
            gifWord46 = 0xA000A00UL;
            x3_gFacePacketTemplate[18] = gifWord18;
            x3_gFacePacketTemplate[46] = gifWord46;
            x3_gFacePacketTemplate[24] = gifWord24;
            x3_gFacePacketTemplate[28] = gifWord28;
            x3_gFacePacketTemplate[32] = gifWord32;
            x3_gFacePacketTemplate[36] = gifWord36;
            x3_gFacePacketTemplate[42] = gifWord42;
            x3_gFacePacketTemplate[14] = 0;
        }
    } else {
        {
            x3_u64 gifWord18;
            x3_u64 gifWord24;
            x3_u64 gifWord28;
            x3_u64 gifWord32;
            x3_u64 gifWord36;
            x3_u64 gifWord46;
            x3_u64 gifWord42;
            gifWord18 = 0x9F0UL;
            gifWord24 = 0xF00000UL;
            gifWord28 = 0xF009F0UL;
            gifWord32 = 0x9100000UL;
            gifWord36 = 0x91009F0UL;
            gifWord42 = 0xA000000UL;
            gifWord46 = 0xA0009F0UL;
            x3_gFacePacketTemplate[18] = gifWord18;
            x3_gFacePacketTemplate[46] = gifWord46;
            x3_gFacePacketTemplate[24] = gifWord24;
            x3_gFacePacketTemplate[28] = gifWord28;
            x3_gFacePacketTemplate[32] = gifWord32;
            x3_gFacePacketTemplate[36] = gifWord36;
            x3_gFacePacketTemplate[42] = gifWord42;
            x3_gFacePacketTemplate[14] = 0;
        }
    }

    *(FacePacket *)((FaceQuad2 *)batchQuads + (*batchLength)) = *(FacePacket *)x3_gFacePacketTemplate;

    *batchLength = *batchLength + 25;
    x3_xglPacketScratchFlush();
}

unsigned char x3_gFaceCornerTable[64] = {20, 0, 0, 0, 10, 0, 0, 0, 0,  0, 0,  0, 0, 0, 0,  0, 76, 1, 0, 0, 10, 0,
                                      0,  0, 0, 0, 0,  0, 0, 0, 0,  0, 20, 0, 0, 0, 22, 1, 0,  0, 0, 0, 0,  0,
                                      0,  0, 0, 0, 76, 1, 0, 0, 22, 1, 0,  0, 0, 0, 0,  0, 0,  0, 0, 0};

x3_u64 x3_gFacePacketTemplate[50] = {
    0x30000UL,   71,          0, 6,  0, 20,          68,          66, 0x131000000UL,
    78,          348,         0, 0,  1, 0,           3,           0,  12,
    2560,        3,           0, 12, 0, 1,           0xF00000UL,  3,  0,
    4,           0xF00A00UL,  3, 0,  4, 0x9100000UL, 3,           0,  4,
    0x9100A00UL, 3,           0, 4,  0, 1,           0xA000000UL, 3,  0,
    4,           0xA000A00UL, 3, 0,  4};