#include "common.h"
#include "main/gs_packet_setup.h"

#include "main/xgl_font.h"
#include "main/xgl_render.h"
#include "vu0_macro.h"
#include "x3_frame.h"
#include "x3_ui2d.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

/* The fades of the letterbox and of the menu, the frame page words and some helpers. The original wrote GS register
 * pairs into a batch at the scratchpad and sent it into the packet. The port draws the same primitives through the 2D
 * state (x3_ui2d.h). */

extern XglRenderStateBlock x3_gRenderStateBlock;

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

/* The letterbox fade control (sLetterboxFade) as a typed view: the fadeIn flag and the fade amount that
 * gsLetterboxFadeDraw steps. */
#define gLetterboxFade (*(FadeControl *)sLetterboxFade)

/* Steps a fade: up by 0.1 per call while fadeIn is set, down otherwise, held in 0..1. */
static void fadeStep(FadeControl *control) {
    if (control->fadeIn != 0) {
        if (control->fade < 1.0f) {
            control->fade = control->fade + 0.1f;
            if (control->fade >= 1.0f) {
                control->fade = 1.0f;
            }
        }
    } else {
        if (control->fade > 0.0f) {
            control->fade = control->fade - 0.1f;
            if (control->fade <= 0.0f) {
                control->fade = 0.0f;
            }
        }
    }
}

/* One black band of the letterbox as a shaded, blended strip of six corners: opaque from row edgeY to row solidY, then
 * fading to nothing at row clearY (rows in sixteenths with the origin). The band runs across the whole picture, the
 * sides of a wider one included, as it ran across the whole of the original's. */
static void letterboxBand(u32 edgeY, u32 solidY, u32 clearY) {
    X3DrawVertex strip[6];
    const u32 extend = (u32)x3_frame_picture_extend() << 4;
    const u32 leftX = 0x7000 - extend;
    const u32 rightX = 0x9000 + extend;

    x3_ui2d_color(0x80000000u);
    x3_ui2d_vertex(&strip[0], leftX, edgeY, 0xFFFFFFFFu, 0, 0);
    x3_ui2d_vertex(&strip[1], rightX, edgeY, 0xFFFFFFFFu, 0, 0);
    x3_ui2d_vertex(&strip[2], leftX, solidY, 0xFFFFFFFFu, 0, 0);
    x3_ui2d_vertex(&strip[3], rightX, solidY, 0xFFFFFFFFu, 0, 0);
    x3_ui2d_color(0);
    x3_ui2d_vertex(&strip[4], leftX, clearY, 0xFFFFFFFFu, 0, 0);
    x3_ui2d_vertex(&strip[5], rightX, clearY, 0xFFFFFFFFu, 0, 0);
    x3_ui2d_draw(X3_DRAW_TRIANGLE_STRIP, X3_UI2D_GOURAUD | X3_UI2D_BLEND, strip, 6);
}

/*
 * Steps the letterbox fade and, while the fade is not zero, draws the two black bands at the top and bottom of the
 * screen into the page the frame is drawn in, with the normal blend.
 */
void x3_gsLetterboxFadeDraw(void) {
    int bandOffset;

    fadeStep(&gLetterboxFade);
    if (gLetterboxFade.fade == 0.0f) {
        return;
    }
    x3_ui2d_blend(0, 1, 0, 1, 0);
    x3_ui2d_target(x3_gRenderStateBlock.display_buffer_base);
    bandOffset = (int)(sinf(gLetterboxFade.fade * 1.57f) * 30.0f);
    letterboxBand(0x7200, (u32)(((bandOffset - 5) << 4) + 0x7200), (u32)((bandOffset << 4) + 0x7200));
    bandOffset = 448 - bandOffset;
    letterboxBand(0x8E00, (u32)(((bandOffset + 5) << 4) + 0x7200), (u32)((bandOffset << 4) + 0x7200));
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

/* The darkening of the whole picture (windowFrame.c). */
void x3_fadeLayerAppend(f32 fadeAmount);

/* The menu dim fade control (sMenuDimFade) as a typed view: the fadeIn flag and the fade amount that gsMenuDimFadeDraw
 * steps. */
#define gMenuDimFade (*(FadeControl *)sMenuDimFade)

/*
 * Steps the menu dim fade the same way, and while it is not zero draws the fade layer (fadeLayerAppend) into the page
 * the frame is drawn in.
 */
void x3_gsMenuDimFadeDraw(void) {
    fadeStep(&gMenuDimFade);
    if (gMenuDimFade.fade == 0.0f) {
        return;
    }
    x3_ui2d_target(x3_gRenderStateBlock.display_buffer_base);
    x3_fadeLayerAppend(gMenuDimFade.fade);
}

/* The texture word naming a frame page: its base in blocks (page << 5), 512 texels a row (8), 32-bit texels, 512 x
 * 512 (9 and 9), the alpha flag and the palette page. */
static u64 framePageTexture(u32 page, int tex_cc, u32 palettePage) {
    return (u64)(page << 5) | (u64)8 << 14 | (u64)9 << 26 | (u64)9 << 30 | (u64)(tex_cc & 1) << 34 |
           (u64)(palettePage & 0x3FFF) << 37;
}

/* GS TEX0 of a 512x512 PSMCT32 frame page (TBW 8, TW and TH 9): framePage 0 is the page the packet draws into with CBP
 * set to the texture page, framePage 1 the flip page (the previous picture), framePage 2 the work page; tex_cc goes to
 * TCC, TFX stays 0. The port keeps the words as the names of the pages (x3_frame.h maps each to a capture). */
u64 x3_gsFramePageTexture(int framePage, int tex_cc) {
    const XglRenderStateBlock *pages = &x3_gRenderStateBlock;

    switch (framePage) {
    case 0: return framePageTexture(pages->display_buffer_base, tex_cc, pages->texture_base);
    case 1: return framePageTexture(pages->flip_base, tex_cc, 0);
    case 2: return framePageTexture(pages->work_buffer_base, tex_cc, 0);
    default: return 0;
    }
}

/* GS FRAME register value of a 512-pixel-wide (FBW 8) frame page: framePage 0 the page the packet draws into, 1 the
 * flip page (the previous picture), 2 the work page; unusedFlag is not read. */
u64 x3_gsMakeFrame(int framePage, int unusedFlag) {
    (void)unusedFlag;
    switch (framePage) {
    case 0: return x3_gRenderStateBlock.display_buffer_base | 0x80000;
    case 1: return x3_gRenderStateBlock.flip_base | 0x80000;
    case 2: return x3_gRenderStateBlock.work_buffer_base | 0x80000;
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

    Vu0SubVector(&originToBase, basePoint, originPoint);
    x3_xglVectorLength(&firstDirectionLength, firstDirection);
    x3_xglVectorLength(&secondDirectionLength, secondDirection);
    x3_xglVectorInner(&dotFirstSecond, firstDirection, secondDirection);
    x3_xglVectorInner(&dotOriginToBaseFirst, (const Vector4 *)&originToBase, firstDirection);
    x3_xglVectorInner(&dotOriginToBaseSecond, (const Vector4 *)&originToBase, secondDirection);
    firstDirectionLengthSquared = firstDirectionLength * firstDirectionLength;
    numerator = dotFirstSecond * dotOriginToBaseFirst - firstDirectionLengthSquared * dotOriginToBaseSecond;
    denominator =
        firstDirectionLengthSquared * secondDirectionLength * secondDirectionLength - dotFirstSecond * dotFirstSecond;
    if (denominator == 0.0f) {
        return 0;
    }
    scaledSecondDirection = *secondDirection;
    x3_xglVectorScale((Vector4 *)&scaledSecondDirection, (const Vector4 *)&scaledSecondDirection, numerator / denominator);
    Vu0AddVector(resultPoint, basePoint, &scaledSecondDirection);
    return 1;
}

/* The prefix of a debug text: the control codes of the debug colour and size, then the text. */
const unsigned char x3_xglFontDebugTextFormat[8] = {0x0b, 0x0d, 0x02, 0x25, 0x73, 0x00, 0x00, 0x00};

/* printf-style debug text at pixel (x, y) (halved for the font grid): formats into a temporary buffer, prints it
 * through xglFontDebugPrintf with the control-code prefix xglFontDebugTextFormat, then frees the buffer. */
void x3_xglFontDebugPrintAt(s32 x, s32 y, const char *format, ...) {
    va_list arguments;
    va_list measured;
    int textLength;
    char *text;

    va_start(arguments, format);
    va_copy(measured, arguments);
    /* B32: the original sized the buffer by the format's length plus 10 and formatted past its end when
     * the arguments made the text longer. The port sizes it by the formatted text. */
    textLength = vsnprintf(0, 0, format, measured);
    va_end(measured);
    if (textLength >= 0) {
        text = malloc((size_t)textLength + 1);
        if (text != 0) {
            vsnprintf(text, (size_t)textLength + 1, format, arguments);
            x3_xglFontDebugPrintf(x >> 1, y >> 1, (const char *)x3_xglFontDebugTextFormat, text);
            free(text);
        }
    }
    va_end(arguments);
}

/*
 * Draws one flat blended sprite from (spriteLeft, spriteTop) to (spriteRight, spriteBottom), in pixels, into the page
 * the frame is drawn in: colour 0x40202020 with the normal blend, the depth test always passing.
 */
void x3_gsSpriteDrawRect(int spriteLeft, int spriteTop, int spriteRight, int spriteBottom) {
    X3DrawVertex corners[2];

    x3_ui2d_target(x3_gRenderStateBlock.display_buffer_base);
    x3_ui2d_blend(0, 1, 0, 1, 0);
    x3_ui2d_test(0, 0, 0, 0, 0, 0, 1, 1);
    x3_ui2d_color(0x40202020u);
    x3_ui2d_vertex(&corners[0], (u32)((spriteLeft << 4) + 0x7000), (u32)((spriteTop << 4) + 0x7200), 0, 0, 0);
    x3_ui2d_vertex(&corners[1], (u32)((spriteRight << 4) + 0x7000), (u32)((spriteBottom << 4) + 0x7200), 0, 0, 0);
    x3_ui2d_draw(X3_DRAW_SPRITES, X3_UI2D_BLEND, corners, 2);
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
