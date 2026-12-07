#include "common.h"
#include "main/ee_stdarg.h"
#include "shared.h"
#include "gs.h"

void x3_xglPacketScratchAddQuad(long long quadwordHigh, long long quadwordLow);

#include "main/xgl_render.h"

/* One value of the scratchpad block at 0x70000000 (the effect work area). */
#define SEF_SCRATCHPAD(type, offset) (*(type *)(0x70000000 + (offset)))

/* The batch: A+D pairs, the first one carries the GIF tag. */
static GsAdPair *xglScratchQuads;
static int xglScratchBatchQuadCount;

typedef struct ScriptedCameraSlot {
    float paramValue;  /* +0x00 */
    signed char byte4; /* +0x04 */
    signed char byte5; /* +0x05 */
    signed char byte6; /* +0x06 */
    unsigned char unmodeled_07;
    float paramExtra; /* +0x08 */
} ScriptedCameraSlot;

typedef struct ScriptedCameraSetup {
    unsigned char unmodeled_00[0x30];
    float valueAt30; /* +0x30 */
    unsigned char unmodeled_34[0x50 - 0x34];
    float angleLimits[2][2]; /* +0x50 */
    unsigned char unmodeled_60[0x94 - 0x60];
    unsigned short presetValue94; /* +0x94 */
    unsigned char unmodeled_96[0xB0 - 0x96];
    ScriptedCameraSlot cameraParamSlots[2]; /* +0xB0 */
} ScriptedCameraSetup;

typedef int s32;

int x3_rgDispModelHasFlag100(void);

/*
 * Initialises a scripted camera setup: clears the block, sets both angle limit pairs to +-pi, valueAt30 to about 40
 * degrees in radians and presetValue94 to 9999, then the two cameraParamSlots, whose paramExtra depends on the flag
 * that rgDispModelHasFlag100 reads.
 */
void x3_scriptedCameraSetupInit(ScriptedCameraSetup *camera) {
    int modelFlagged;
    ScriptedCameraSlot *cameraParamSlot;

    modelFlagged = x3_rgDispModelHasFlag100();
    memset(camera, 0, 208);
    camera->angleLimits[0][0] = -3.1415903568267822f;
    camera->angleLimits[0][1] = 3.1415903568267822f;
    camera->angleLimits[1][0] = -3.1415903568267822f;
    camera->angleLimits[1][1] = 3.1415903568267822f;
    camera->valueAt30 = 0.69813120f;
    camera->presetValue94 = 9999;

    cameraParamSlot = &camera->cameraParamSlots[0];
    cameraParamSlot->byte4 = -64;
    cameraParamSlot->byte5 = 1;
    if (modelFlagged == 0) {
        cameraParamSlot->paramExtra = 0.3f;
    } else {
        cameraParamSlot->paramExtra = 3.0f;
    }
    cameraParamSlot->byte6 = 2;

    cameraParamSlot = &camera->cameraParamSlots[1];
    cameraParamSlot->byte4 = 95;
    cameraParamSlot->byte5 = 1;
    if (modelFlagged == 0) {
        cameraParamSlot->paramExtra = 1.0f;
    } else {
        cameraParamSlot->paramExtra = 10.0f;
    }
    cameraParamSlot->byte6 = 2;
}

void *x3_RgDispModelFindByKey(int key);

/* Returns 1 when the RgDispModel with key 0 has flag 0x100 set, otherwise 0. */
int x3_rgDispModelHasFlag100(void) {
    int *modelFlags;

    modelFlags = x3_RgDispModelFindByKey(0);
    if (modelFlags == 0) {
        return 0;
    }
    if (*modelFlags & 0x100) {
        return 1;
    }
    return 0;
}

typedef struct SRenderPages {
    unsigned char unmodeled_00[0x0e];
    unsigned short workBufferBase; /* sRender+0x18: the work page (gRenderStateBlock.work_buffer_base) */
    unsigned short unmodeled_10;
    unsigned short textureBase; /* sRender+0x1C: the texture page (gRenderStateBlock.texture_base) */
    unsigned short unmodeled_14;
    unsigned short display_buffer_base; /* sRender+0x20: the page the packet being built draws into */
    unsigned short flipBase; /* sRender+0x22: the page that holds the previous picture (gRenderStateBlock.flip_base) */
} SRenderPages;

typedef struct SRenderState {
    unsigned char unmodeled_00[0x0a];
    SRenderPages pages; /* +0x0A */
} SRenderState;

static unsigned char sLetterboxFade[8];

/* Clears the 8-byte letterbox fade control (the block gLetterboxFade views). */
void x3_gsLetterboxFadeClear(void) {
    memset(sLetterboxFade, 0, 8);
}

/* Stores enabled as the fadeIn flag of the letterbox fade. */
void x3_gsLetterboxFadeSet(s32 enabled) {
    sLetterboxFade[0] = enabled;
}

typedef struct FadeControl {
    signed char fadeIn; /* +0 */
    float fade;         /* +4 */
} FadeControl;

void x3_xglPacketScratchBegin(void);
void x3_xglPacketScratchFlush(void);
u64 x3_gsMakeFrame(int framePage, int unusedFlag);

/* The letterbox fade control (sLetterboxFade) as a typed view: the fadeIn flag and the fade amount that
 * gsLetterboxFadeDraw steps. */
#define gLetterboxFade (*(FadeControl *)sLetterboxFade)

/*
 * Steps the letterbox fade (up by 0.1 per call while fadeIn is set, down otherwise, held in 0..1) and, while the
 * fade is not zero, adds the two black bands at the top and bottom of the screen to the scratchpad batch and flushes
 * it.
 */
void x3_gsLetterboxFadeDraw(void) {
    int bandOffset;
    int topRowY;
    int bottomBandOffset;
    int bottomRowY;
    long long leftVertexLow;
    long long rightVertexLow;
    long long bottomRowCoords;

    if (gLetterboxFade.fadeIn != 0) {
        if (gLetterboxFade.fade < 1.0f) {
            gLetterboxFade.fade = gLetterboxFade.fade + 0.1f;
            if (gLetterboxFade.fade >= 1.0f) {
                gLetterboxFade.fade = 1.0f;
            }
        }
    } else {
        if (gLetterboxFade.fade > 0.0f) {
            gLetterboxFade.fade = gLetterboxFade.fade - 0.1f;
            if (gLetterboxFade.fade <= 0.0f) {
                gLetterboxFade.fade = 0.0f;
            }
        }
    }
    if (gLetterboxFade.fade == 0.0f) {
        return;
    }
    x3_xglPacketScratchBegin();
    leftVertexLow = ((long long)-1 << 32) | 0x7000;
    rightVertexLow = ((long long)-1 << 32) | 0x9000;
    x3_xglPacketScratchAddQuad(GS_PRIM, 76);
    x3_xglPacketScratchAddQuad(GS_ALPHA_1, 68);
    x3_xglPacketScratchAddQuad(GS_FRAME_1, ((u64 (*)(int framePage))x3_gsMakeFrame)(0));
    bandOffset = (int)(sinf(gLetterboxFade.fade * 1.57f) * 30.0f);
    x3_xglPacketScratchAddQuad(GS_RGBAQ, 0x80000000LL);
    x3_xglPacketScratchAddQuad(GS_XYZ3, ((long long)-1 << 32) | ((long long)0x7200 << 16) | 0x7000);
    topRowY = bandOffset - 5;
    x3_xglPacketScratchAddQuad(GS_XYZ3, ((long long)-1 << 32) | ((long long)0x7200 << 16) | 0x9000);
    topRowY = topRowY << 4;
    topRowY = topRowY + 0x7200;
    x3_xglPacketScratchAddQuad(GS_XYZF2, ((long long)topRowY << 16) | leftVertexLow);
    x3_xglPacketScratchAddQuad(GS_XYZF2, ((long long)topRowY << 16) | rightVertexLow);
    x3_xglPacketScratchAddQuad(GS_RGBAQ, 0);
    x3_xglPacketScratchAddQuad(GS_XYZF2, ((long long)((bandOffset << 4) + 0x7200) << 16) | leftVertexLow);
    x3_xglPacketScratchAddQuad(GS_XYZF2, ((long long)((bandOffset << 4) + 0x7200) << 16) | rightVertexLow);
    bandOffset = 448 - bandOffset;
    bottomBandOffset = bandOffset + 5;
    bottomRowY = bandOffset << 4;
    x3_xglPacketScratchAddQuad(GS_RGBAQ, 0x80000000LL);
    bottomBandOffset <<= 4;
    x3_xglPacketScratchAddQuad(GS_XYZ3, (long long)(int)0x8E007000);
    x3_xglPacketScratchAddQuad(GS_XYZ3, (long long)(int)0x8E009000);
    x3_xglPacketScratchAddQuad(GS_XYZF2, ((long long)(bottomBandOffset + 0x7200) << 16) | leftVertexLow);
    bottomRowY += 0x7200;
    bottomRowCoords = bottomRowY;
    bottomRowCoords <<= 16;
    x3_xglPacketScratchAddQuad(GS_XYZF2, ((long long)(bottomBandOffset + 0x7200) << 16) | rightVertexLow);
    x3_xglPacketScratchAddQuad(GS_RGBAQ, 0);
    x3_xglPacketScratchAddQuad(GS_XYZF2, bottomRowCoords | leftVertexLow);
    x3_xglPacketScratchAddQuad(GS_XYZF2, bottomRowCoords | rightVertexLow);
    x3_xglPacketScratchFlush();
}

static unsigned char sMenuDimFade[8];

/* Clears the 8-byte menu dim fade control (the block gMenuDimFade views). */
void x3_gsMenuDimFadeClear(void) {
    memset(sMenuDimFade, 0, 8);
}

/* Stores enabled as the fadeIn flag of the menu dim fade. */
void x3_gsMenuDimFadeSet(s32 enabled) {
    sMenuDimFade[0] = enabled;
}

void x3_xglPacketScratchGetBatch(GsAdPair **quadsOut, s32 **batchQuadCountOut);
void x3_fadeLayerAppend(s32 scratchQuads, s32 scratchQuadsUsed, float fadeAmount);

/* The menu dim fade control (sMenuDimFade) as a typed view: the fadeIn flag and the fade amount that gsMenuDimFadeDraw
 * steps. */
#define gMenuDimFade (*(FadeControl *)sMenuDimFade)

/*
 * Steps the menu dim fade the same way, and while it is not zero adds the frame page 0 and the fade to the
 * batch through fadeLayerAppend (which only appends a fade template to the batch).
 */
void x3_gsMenuDimFadeDraw(void) {
    GsAdPair *scratchQuads;
    s32 *scratchQuadsUsed;

    if (gMenuDimFade.fadeIn != 0) {
        if (gMenuDimFade.fade < 1.0f) {
            gMenuDimFade.fade = gMenuDimFade.fade + 0.1f;
            if (gMenuDimFade.fade >= 1.0f) {
                gMenuDimFade.fade = 1.0f;
            }
        }
    } else {
        if (gMenuDimFade.fade > 0.0f) {
            gMenuDimFade.fade = gMenuDimFade.fade - 0.1f;
            if (gMenuDimFade.fade <= 0.0f) {
                gMenuDimFade.fade = 0.0f;
            }
        }
    }
    if (gMenuDimFade.fade == 0.0f) {
        return;
    }
    x3_xglPacketScratchBegin();
    x3_xglPacketScratchGetBatch(&scratchQuads, &scratchQuadsUsed);
    x3_xglPacketScratchAddQuad(GS_FRAME_1, ((u64 (*)(int framePage))x3_gsMakeFrame)(0));
    x3_fadeLayerAppend((s32)scratchQuads, (s32)scratchQuadsUsed, gMenuDimFade.fade);
    x3_xglPacketScratchFlush();
}

/* The render page bases of sRender (0x004C8386, owned outside this TU): only the halfwords this TU reads are modeled.
 * The layout is the X3 one (work page +0x18, texture page +0x1C, which the X2 copies of the struct do not use); sRender
 * lies 10 bytes before gRenderStateBlock. */
extern SRenderState sRender;

/* GS TEX0 of a 512x512 PSMCT32 frame page (TBW 8, TW and TH 9): framePage 0 is the page the packet draws into with CBP
 * set to the texture page, framePage 1 the flip page (the previous picture), framePage 2 the work page; tex_cc goes to
 * TCC, TFX stays 0. */
u64 x3_gsFramePageTexture(int framePage, int tex_cc) {
    switch (framePage) {
    case 0: {
        SRenderPages *pages = &sRender.pages;

        return GS_SET_TEX0(pages->display_buffer_base << 5, 8, GS_PSMCT32, 9, 9, tex_cc, 0, pages->textureBase, 0, 0, 0,
                           0);
    }
    case 1: return GS_SET_TEX0(sRender.pages.flipBase << 5, 8, GS_PSMCT32, 9, 9, tex_cc, 0, 0, 0, 0, 0, 0);
    case 2: return GS_SET_TEX0(sRender.pages.workBufferBase << 5, 8, GS_PSMCT32, 9, 9, tex_cc, 0, 0, 0, 0, 0, 0);
    default: return 0;
    }
}

/* GS FRAME register value of a 512-pixel-wide (FBW 8) frame page: framePage 0 the page the packet draws into, 1 the
 * flip page (the previous picture), 2 the work page; unusedFlag is not read. */
u64 x3_gsMakeFrame(int framePage, int unusedFlag) {
    switch (framePage) {
    case 0: return sRender.pages.display_buffer_base | 0x80000;
    case 1: return sRender.pages.flipBase | 0x80000;
    case 2: return sRender.pages.workBufferBase | 0x80000;
    default: return 0;
    }
}

/* The vector helpers take a Vector4 or a DoublewordAlignedVector4 (same 16 bytes) for their vector arguments. */
void x3_xglVectorLength(float *length, const void *vector);
void x3_xglVectorInner(float *dotProduct, const Vector4 *left, const void *right);
void x3_xglVectorScale(Vector4 *destination, const Vector4 *source, float scale);

/*
 * Writes into resultPoint the point basePoint + t * secondDirection, with t = numerator / denominator built from the
 * dot products of firstDirection, secondDirection and originToBase = basePoint - originPoint. Returns 0 without
 * writing when the denominator is zero, 1 otherwise.
 */
int x3_xglPointOffsetAlongDirection(Vector4 *resultPoint, const Vector4 *originPoint, const Vector4 *firstDirection,
                                 const Vector4 *basePoint, const DoublewordAlignedVector4 *secondDirection) {
    AlignedVector4 originToBase;
    float firstDirectionLength;
    float secondDirectionLength;
    float dotFirstSecond;
    float dotOriginToBaseFirst;
    float dotOriginToBaseSecond;
    DoublewordAlignedVector4 scaledSecondDirection;
    float firstDirectionLengthSquared;
    float denominator;
    float numerator;

    __asm__ __volatile__("lqc2 $vf20,0(%1)\n lqc2 $vf21,0(%2)\n vsub.xyzw $vf20,$vf20,$vf21\n sqc2 $vf20,0(%0)"
                         :
                         : "r"(&originToBase), "r"(basePoint), "r"(originPoint)
                         : "memory");
    x3_xglVectorLength(&firstDirectionLength, firstDirection);
    x3_xglVectorLength(&secondDirectionLength, secondDirection);
    x3_xglVectorInner(&dotFirstSecond, firstDirection, secondDirection);
    x3_xglVectorInner(&dotOriginToBaseFirst, &originToBase, firstDirection);
    x3_xglVectorInner(&dotOriginToBaseSecond, &originToBase, secondDirection);
    firstDirectionLengthSquared = firstDirectionLength * firstDirectionLength;
    numerator = dotFirstSecond * dotOriginToBaseFirst - firstDirectionLengthSquared * dotOriginToBaseSecond;
    denominator =
        firstDirectionLengthSquared * secondDirectionLength * secondDirectionLength - dotFirstSecond * dotFirstSecond;
    if (denominator == 0.0f) {
        return 0;
    }
    scaledSecondDirection = *secondDirection;
    x3_xglVectorScale((Vector4 *)&scaledSecondDirection, (const Vector4 *)&scaledSecondDirection, numerator / denominator);
    __asm__ __volatile__("lqc2 $vf20,0(%1)\n lqc2 $vf21,0(%2)\n vadd.xyzw $vf20,$vf20,$vf21\n sqc2 $vf20,0(%0)"
                         :
                         : "r"(resultPoint), "r"(basePoint), "r"(&scaledSecondDirection)
                         : "memory");
    return 1;
}

const unsigned char x3_xglFontDebugTextFormat[8] = {0x0b, 0x0d, 0x02, 0x25, 0x73, 0x00, 0x00, 0x00};

char *xglFontDebugTextAlloc();
s32 xglFontDebugTextFree();
s32 x3_xglFontDebugPrintf();

/* printf-style debug text at pixel (x, y) (halved for the font grid): formats into a temporary buffer, prints it
 * through xglFontDebugPrintf with the control-code prefix xglFontDebugTextFormat, then frees the buffer. */
void x3_xglFontDebugPrintAt(s32 x, s32 y, const char *format, ...) {
    s32 formatLength;
    char *text;
    s32 pixelX;
    s32 pixelY;
    pixelX = x;
    pixelY = y;
    formatLength = strlen(format);
    text = xglFontDebugTextAlloc(formatLength + 10);
    vsprintf(text, format, ((va_list)__builtin_next_arg(format)) - ((8 - __builtin_args_info(2)) * 8));
    x3_xglFontDebugPrintf(pixelX >> 1, pixelY >> 1, x3_xglFontDebugTextFormat, text);
    xglFontDebugTextFree(text);
}

/*
 * Adds one flat blended sprite from (spriteLeft, spriteTop) to (spriteRight, spriteBottom) to the scratchpad batch
 * and flushes it. The 0x7000 and 0x7200 terms are the X and Y offsets the sprite coordinates carry.
 */
void x3_gsSpriteDrawRect(int spriteLeft, int spriteTop, int spriteRight, int spriteBottom) {
    x3_xglPacketScratchBegin();
    x3_xglPacketScratchAddQuad(GS_TEXFLUSH, 0);
    x3_xglPacketScratchAddQuad(GS_FRAME_1, ((u64 (*)(int framePage))x3_gsMakeFrame)(0));
    x3_xglPacketScratchAddQuad(GS_ALPHA_1, 0x44);
    x3_xglPacketScratchAddQuad(GS_TEST_1, GS_TEST_ZTE_ALWAYS);
    x3_xglPacketScratchAddQuad(GS_PRIM, GS_PRIM_SPRITE_ABE);
    x3_xglPacketScratchAddQuad(GS_RGBAQ, 0x40202020);
    x3_xglPacketScratchAddQuad(GS_XYZ3,
                            (long long)((spriteLeft << 4) + 0x7000) | ((long long)((spriteTop << 4) + 0x7200) << 16));
    x3_xglPacketScratchAddQuad(GS_XYZF2, (long long)((spriteRight << 4) + 0x7000) |
                                          ((long long)((spriteBottom << 4) + 0x7200) << 16));
    x3_xglPacketScratchFlush();
}

/*
 * Compares two strings character by character. Returns 1 at the first differing character; returns 0 when one of
 * them ends first (the characters so far are equal).
 */
int x3_xglStringCompareUntilEnd(signed char *leftName, signed char *rightName) {
    signed char leftChar;
    signed char rightChar;

    for (;;) {
        leftChar = *leftName;
        leftName++;
        if (leftChar == 0) {
            return 0;
        }
        rightChar = *rightName;
        rightName++;
        if (rightChar == 0) {
            return 0;
        }
        if (leftChar != rightChar) {
            return 1;
        }
    }
}

/* Returns how many words precede the first zero word of zeroTermWords (0 when the first word is zero). */
s32 x3_countWordsUntilZero(s32 *zeroTermWords) {
    s32 *cursor;
    s32 zeroTermWordCount;

    cursor = zeroTermWords;
    zeroTermWordCount = 0;
    if (*cursor != 0) {
        do {
            cursor += 1;
            zeroTermWordCount += 1;
        } while (*cursor != 0);
    }
    return zeroTermWordCount;
}

struct XglPacket *x3_xglPacketGetCurrent(void);
/* The scaffold word (splat name sCurrentPacket, gp-relative in .sbss): the packet the batch is added to. */
static struct XglPacket *sCurrentPacket;

/* Starts a scratchpad batch: the current packet, the scratchpad base, a zero count, then the first quadword (the GIF
 * tag, A+D register 0x0E). */
void x3_xglPacketScratchBegin(void) {
    sCurrentPacket = x3_xglPacketGetCurrent();
    xglScratchQuads = &SEF_SCRATCHPAD(GsAdPair, 0x0);
    xglScratchBatchQuadCount = 0;
    x3_xglPacketScratchAddQuad(0xE, 0x1000000000008000LL);
}

s32 sceVif1PkAddDirectDataN(XglPacket *, GsAdPair *, s32);
s32 sceVif1PkCloseDirectHLCode(XglPacket *);
s32 sceVif1PkCnt(XglPacket *, s32, u64);
s32 sceVif1PkOpenDirectHLCode(XglPacket *, s32);

/* Closes the scratchpad batch: writes the quadword count minus one into the GIF tag (first quadword), then sends the
 * batch to the current packet as one VIF1 direct-data block. */
void x3_xglPacketScratchFlush(void) {
    u64 gifTag;

    gifTag = xglScratchQuads->data + (xglScratchBatchQuadCount - 1);
    xglScratchQuads->data = gifTag;
    sceVif1PkCnt(sCurrentPacket, 0, gifTag);
    sceVif1PkOpenDirectHLCode(sCurrentPacket, 0);
    sceVif1PkAddDirectDataN(sCurrentPacket, xglScratchQuads, xglScratchBatchQuadCount);
    sceVif1PkCloseDirectHLCode(sCurrentPacket);
}

/* Returns the scratchpad batch quadword array and the address of its quadword count through the two out pointers. */
void x3_xglPacketScratchGetBatch(GsAdPair **quadsOut, s32 **batchQuadCountOut) {
    GsAdPair *quads;

    quads = xglScratchQuads;
    *batchQuadCountOut = &xglScratchBatchQuadCount;
    *quadsOut = quads;
}

/* Appends one 128-bit quadword (quadwordHigh, quadwordLow) to the batch. */
void x3_xglPacketScratchAddQuad(long long quadwordHigh, long long quadwordLow) {
    int newBatchQuadCount;

    newBatchQuadCount = xglScratchBatchQuadCount + 1;
    xglScratchQuads[xglScratchBatchQuadCount].reg = quadwordHigh;
    xglScratchQuads[xglScratchBatchQuadCount].data = quadwordLow;
    xglScratchBatchQuadCount = newBatchQuadCount;
}

/* The hook tables and flag words below are fields of gRenderStateBlock (xgl_render.c, 0x4C8390..0x4C8418):
   its final packet callbacks (+0x18..+0x6F). */
extern s32 gRenderStateHookTable[10];
extern int gRoboSceneHookTable[];
extern int gGameLoopCallbacks[];
extern void *gifStateModeHook[];
extern void (*gFrameUpdateHooks[])(void);
extern unsigned char *gStateFrameCallbacks[];
