#include "common.h"

#include "shared.h"
#include "gs.h"
typedef int s32;

typedef short s16;

typedef float f32;

extern s32 x3_gNameplateInactive;

/* Clears gNameplateInactive: the name plate goes back to its normal colours. */
void x3_nameplateResetInactive(void) {
    x3_gNameplateInactive = 0;
}

typedef struct DialogueBandSprite {
    u32 animationFlags;
    unsigned char unmodeled_04[0x1C];
    f32 coords[4];
    unsigned char unmodeled_30[0x4];
    f32 alphaScale;
    f32 animationProgress;
    u32 fontMask;
    u32 boxColour;
} DialogueBandSprite;

f32 x3_dialogueBandRectWrite(s16 *rectOut, f32 *coords, f32 yOffset);
void x3_fontQueueDepthTest(s32 depthTest);
void x3_xglFontSetAlphaScale(s32 alphaScale);
void x3_fontQueueColorState(s32 mask);
void x3_fontQueueFrameBuffer(unsigned short page, unsigned char psm);
void x3_xglFontDrawBoxBlend(unsigned short *rect, s32 inset, unsigned int colour, unsigned int blendMode);
extern unsigned short gRenderDisplayBufferBase[];
typedef struct DialogueBandItem {
    u8 unk_00[0x20];
    f32 coords[4];
    u8 unk_30[0x8];
    f32 animationProgress;
} DialogueBandItem;

void x3_dialogueBandRectSlideIn(s32 spriteRect, DialogueBandItem *idSprite);
void x3_dialogueBandRectBob(s32 spriteRect, DialogueBandItem *idSprite);
f32 x3_dialogueBandRectCollapse(s32 spriteRect, DialogueBandItem *idSprite);

/* Queues the dialogue band of one window; its rect and alpha come from the slide-in, bob or static path chosen by
 * flags. */
void x3_dialogueBandDraw(DialogueBandSprite *sprite) {
    unsigned short rect[4];
    f32 alphaScale;
    u32 channelAlphas[2];

    if ((sprite->animationFlags & 0x6) != 0) {
        if ((sprite->animationFlags & 0x40) != 0) {
            alphaScale = sprite->alphaScale * ((sprite->animationProgress * 2.0f) - 1.0f);
            if (alphaScale < 0.0f) {
                return;
            }
            x3_dialogueBandRectSlideIn(rect, sprite);
        } else {
            alphaScale = sprite->alphaScale * sprite->animationProgress;
            if ((sprite->animationFlags & 0x20) != 0) {
                x3_dialogueBandRectBob(rect, sprite);
            } else {
                x3_dialogueBandRectCollapse(rect, sprite);
            }
        }
    } else {
        x3_dialogueBandRectWrite(rect, sprite->coords, 0.0f);
        alphaScale = sprite->alphaScale;
    }
    x3_fontQueueDepthTest(0);
    x3_xglFontSetAlphaScale(128);
    x3_fontQueueFrameBuffer(gRenderDisplayBufferBase[0], 0);
    channelAlphas[0] = (sprite->fontMask >> 24) * alphaScale;
    channelAlphas[1] = (sprite->boxColour >> 24) * alphaScale;
    x3_fontQueueColorState((sprite->fontMask & 0x00FFFFFF) | (channelAlphas[0] << 24));
    x3_xglFontDrawBoxBlend(rect, 4, (sprite->boxColour & 0x00FFFFFF) | (channelAlphas[1] << 24), 1);
}

/* Writes the GS 12.4 rect of a dialogue band into rectOut: x is fixed, y comes from coords[1] and
 * coords[3] shifted by yOffset. Returns the shifted top y. */
f32 x3_dialogueBandRectWrite(s16 *rectOut, f32 *coords, f32 yOffset) {
    f32 rectTopY;

    rectTopY = coords[1] + yOffset;
    rectOut[0] = 0x6F88;
    rectOut[2] = -0x6F98;
    rectOut[3] = ((((s32)(coords[3] - yOffset)) * 0x10) + 0x71F8);
    rectOut[1] = ((((s32)rectTopY) * 0x10) + 0x71F8);
    return rectTopY;
}

/* kept apart: fontMask and boxColour are s32 here and u32 in DialogueBandSprite; the field types decide the emitted
 * order */
typedef struct WindowBoxSprite {
    unsigned char unmodeled_00[0x20];
    f32 coords[4];
    unsigned char unmodeled_30[0xC];
    s32 fontMask;
    s32 boxColour;
} WindowBoxSprite;

/* Queues the text box of a view sprite: GS 12.4 screen rect from coords (0x7000/0x7200 origin), then its font and box
 * colours. */
void x3_windowBoxDraw(WindowBoxSprite *sprite) {
    unsigned short rect[4];

    rect[0] = (((s32)sprite->coords[0]) * 0x10) + 0x7000;
    rect[1] = (((s32)sprite->coords[1]) * 0x10) + 0x7200;
    rect[2] = (((s32)sprite->coords[2]) * 0x10) + 0x7000;
    rect[3] = (((s32)sprite->coords[3]) * 0x10) + 0x7200;
    x3_fontQueueDepthTest(0);
    x3_xglFontSetAlphaScale(128);
    x3_fontQueueColorState(sprite->fontMask);
    x3_fontQueueFrameBuffer(gRenderDisplayBufferBase[0], 0);
    x3_xglFontDrawBoxBlend(rect, 3, sprite->boxColour, 1);
}

/* kept apart: threshold sits at 0x38 here, where DialogueBandSprite has unmodeled_30 and alphaScale; the field types
 * decide the emitted order */
typedef struct WindowBoxFadeSprite {
    u32 animationFlags;
    unsigned char unmodeled_04[0x1C];
    f32 coords[4];
    unsigned char unmodeled_30[0x8];
    f32 threshold;
    s32 fontMask;
    s32 boxColour;
} WindowBoxFadeSprite;

typedef struct WindowFrameFrameItem {
    u32 ownerFlags;
    u8 unmodeled_04[0x1C];
    f32 coords[4];
    u8 unmodeled_30[4];
    f32 scale;
    f32 animationProgress;
    u32 flags;
} WindowFrameFrameItem;

extern unsigned short gRenderWorkBufferBase[];
void x3_windowBoxPastePulseWrite(x3_u64 *records, s32 *count, WindowFrameFrameItem *item);
void x3_windowBoxPasteInsetWrite(x3_u64 *records, s32 *count, WindowFrameFrameItem *item);

/* Queues the animated plain box of a window (drawn into the work page) unless flags bit 0x40 is set and threshold is
 * below 0.5; flag 0x40 then picks the follow-up callback. */
void x3_windowBoxAnimatedDraw(WindowBoxFadeSprite *sprite) {
    unsigned short rect[4];

    if ((sprite->animationFlags & 0x40) != 0 && sprite->threshold < 0.5f) {
        return;
    }
    rect[0] = (((s32)sprite->coords[0]) * 0x10) + 0x7000;
    rect[1] = (((s32)sprite->coords[1]) * 0x10) + 0x7200;
    rect[2] = (((s32)sprite->coords[2]) * 0x10) + 0x7000;
    rect[3] = (((s32)sprite->coords[3]) * 0x10) + 0x7200;
    x3_fontQueueDepthTest(0);
    x3_xglFontSetAlphaScale(128);
    x3_fontQueueColorState((sprite->fontMask & 0x00FFFFFF) | 0x80000000);
    x3_fontQueueFrameBuffer(gRenderWorkBufferBase[0], 0);
    x3_xglFontDrawBoxBlend(rect, 3, (sprite->boxColour & 0x00FFFFFF) | 0x80000000, 1);
    if ((sprite->animationFlags & 0x40) == 0) {
        x3_scratchBatchQueueCallback(x3_windowBoxPastePulseWrite, sprite);
    } else {
        x3_scratchBatchQueueCallback(x3_windowBoxPasteInsetWrite, sprite);
    }
}

typedef long long s64;

typedef struct WindowFramePacketWords {
    x3_u64 doublewords[30];
} WindowFramePacketWords;

typedef union WindowFramePacketUnion {
    WindowFramePacketWords p;
    x3_u64 rawDoublewords[30];
} WindowFramePacketUnion;

extern x3_u64 x3_gWindowBoxPastePulseTemplate[30];
s64 x3_gsMakeFrame(s32);
s64 x3_gsFramePageTexture(s32, s32);
s64 __fixunssfdi(f32);

/* Writes one 15-quadword paste frame of the animated plain box: the frame and texture settings, the colour from the
 * item flags and its progress, the four corners and the pulse-offset vertices. Advances *count by 15 quadwords. */
void x3_windowBoxPastePulseWrite(x3_u64 *records, s32 *count, WindowFrameFrameItem *item) {
    f32 *coords = item->coords;
    f32 progress = item->animationProgress;
    f32 pulse = (0.5f - __builtin_fabsf(0.5f - progress)) * (coords[3] - coords[1]);
    f32 x;
    f32 y;
    f32 z;
    f32 w;
    f32 fade;
    f32 pixelScale;
    f32 offset;
    u32 flags;
    s64 packedX;
    s64 packedY;
    s64 packedZ;
    s64 packedW;

    if (item->ownerFlags & 2) {
        fade = progress;
    } else {
        fade = 1.0f - progress;
    }
    offset = fade * 15.0f;
    x3_gWindowBoxPastePulseTemplate[4] = x3_gsMakeFrame(0);
    x3_gWindowBoxPastePulseTemplate[6] = x3_gsFramePageTexture(2, 1);
    flags = item->flags;
    x3_gWindowBoxPastePulseTemplate[10] =
        ((s32)((f32)(flags >> 24) * item->scale * item->animationProgress) << 24) | 0x808080;
    x3_gWindowBoxPastePulseTemplate[20] = ((s32)((f32)(item->flags >> 24) * item->scale * (1.0f - fade)) << 24) | 0x808080;
    pixelScale = 16.0f;
    x = coords[0];
    packedX = __fixunssfdi(x * pixelScale);
    y = coords[1];
    packedY = __fixunssfdi(y * pixelScale);
    x3_gWindowBoxPastePulseTemplate[22] = packedX | (packedY << 16);
    x3_gWindowBoxPastePulseTemplate[12] = packedX | (packedY << 16);
    z = coords[2];
    packedZ = __fixunssfdi(z * pixelScale);
    w = coords[3];
    packedW = __fixunssfdi(w * pixelScale);
    x3_gWindowBoxPastePulseTemplate[26] = packedZ | (packedW << 16);
    x3_gWindowBoxPastePulseTemplate[16] = packedZ | (packedW << 16);
    x3_gWindowBoxPastePulseTemplate[14] =
        (s64)((((s32)x) << 4) + 0x7000) | ((s64)((((s32)(y + pulse)) << 4) + 0x7200) << 16) | 0xFFFFFFFF00000000ULL;
    x3_gWindowBoxPastePulseTemplate[18] =
        (s64)((((s32)z) << 4) + 0x7000) | ((s64)((((s32)(w - pulse)) << 4) + 0x7200) << 16) | 0xFFFFFFFF00000000ULL;
    x3_gWindowBoxPastePulseTemplate[24] = (s64)((((s32)(x - offset)) << 4) + 0x7000) |
                                       ((s64)((((s32)(y - offset)) << 4) + 0x7200) << 16) | 0xFFFFFFFF00000000ULL;
    x3_gWindowBoxPastePulseTemplate[28] = (s64)((((s32)(z + offset)) << 4) + 0x7000) |
                                       ((s64)((((s32)(w + offset)) << 4) + 0x7200) << 16) | 0xFFFFFFFF00000000ULL;
    ((WindowFramePacketUnion *)(records + *count * 2))->p = *(WindowFramePacketWords *)x3_gWindowBoxPastePulseTemplate;
    *count += 15;
}

extern x3_u64 x3_gWindowBoxPasteInsetTemplate[20];

typedef struct WindowFramePacketWords20 {
    x3_u64 doublewords[20];
} WindowFramePacketWords20;

typedef union WindowFramePacketUnion20 {
    WindowFramePacketWords20 p;
    x3_u64 rawDoublewords[20];
} WindowFramePacketUnion20;

/* Writes one 15-quadword paste frame of the animated plain box with the vertices pulled in by margin (20). Advances
 * *count by 15. */
void x3_windowBoxPasteInsetWrite(x3_u64 *records, s32 *count, WindowFrameFrameItem *item) {
    f32 *coords = item->coords;
    f32 progress = item->animationProgress;
    f32 signedProgress = progress + progress - 1.0f;
    f32 pixelScale;
    f32 margin;
    f32 x;
    f32 y;
    f32 z;
    f32 w;
    s64 retA;
    s64 retB;
    s64 retC;
    s64 retD;

    margin = 20.0f;
    x3_gWindowBoxPasteInsetTemplate[4] = x3_gsMakeFrame(0);
    x3_gWindowBoxPasteInsetTemplate[6] = x3_gsFramePageTexture(2, 1);
    x3_gWindowBoxPasteInsetTemplate[10] =
        ((s32)((f32)(item->flags >> 24) * signedProgress * item->scale) << 24) | 0x808080;
    pixelScale = 16.0f;
    x = coords[0];
    retA = __fixunssfdi(x * pixelScale);
    y = coords[1];
    retB = __fixunssfdi(y * pixelScale);
    x3_gWindowBoxPasteInsetTemplate[12] = retA | (retB << 16);
    z = coords[2];
    retC = __fixunssfdi(z * pixelScale);
    w = coords[3];
    retD = __fixunssfdi((w - 1.0f) * pixelScale);
    x3_gWindowBoxPasteInsetTemplate[16] = retC | (retD << 16);
    x3_gWindowBoxPasteInsetTemplate[14] = (s64)((((s32)(x - margin)) << 4) + 0x7000) |
                                       ((s64)((((s32)(y - margin)) << 4) + 0x7200) << 16) | 0xFFFFFFFF00000000ULL;
    x3_gWindowBoxPasteInsetTemplate[18] = (s64)((((s32)(z + margin)) << 4) + 0x7000) |
                                       ((s64)((((s32)(w + margin)) << 4) + 0x7200) << 16) | 0xFFFFFFFF00000000ULL;
    ((WindowFramePacketUnion20 *)(records + *count * 2))->p = *(WindowFramePacketWords20 *)x3_gWindowBoxPasteInsetTemplate;
    *count += 15;
}

static s32 singletonFadePacketAppend(s32, s32, s64);

/* Appends one fade packet to the balloon batch quads, its colour alpha being fadeAmount * 70 in the top byte. */
void x3_fadeLayerAppend(s32 scratchQuads, s32 scratchQuadsUsed, f32 fadeAmount) {
    singletonFadePacketAppend(scratchQuads, scratchQuadsUsed, __fixunssfdi(fadeAmount * 70.0f) << 0x18);
}

typedef struct FadePacketWords {
    x3_u64 doublewords[14];
} FadePacketWords;

typedef union FadePacketUnion {
    FadePacketWords p;
    x3_u64 rawDoublewords[14];
} FadePacketUnion;

extern x3_u64 x3_gFadeLayerTemplate[14];

/* Writes the fade packet with the colour alpha taken from *fadeAmount (scaled by 105). */
void x3_fadeLayerPacketWrite(s32 packetOut, s32 recordsWritten, f32 *fadeAmount) {
    singletonFadePacketAppend(packetOut, recordsWritten, __fixunssfdi(*fadeAmount * 105.0f) << 0x18);
}

/* Appends the 7-quadword fade packet template gFadeLayerTemplate at packetOut[*recordsWritten], colour word set to
 * fadeColour. */
static s32 singletonFadePacketAppend(s32 packetOut, s32 recordsWritten, s64 fadeColour) {
    s32 *recordCount = (s32 *)recordsWritten;

    x3_gFadeLayerTemplate[8] = fadeColour;
    ((FadePacketUnion *)((x3_u64 *)packetOut + *recordCount * 2))->p = *(FadePacketWords *)x3_gFadeLayerTemplate;
    return *recordCount += 7;
}

extern u8 x3_gMenuAtlasBuffer[];
extern u8 x3_gMessageMinigameFlag;
void x3_xglPacketTextureTrans(void *buffer);
struct XglTextureTransSet;
struct XglTextureTransSet *x3_fontResourceGet(void);
void x3_xglTextureTransSetUpload(struct XglTextureTransSet *textureSet);

/* Prepares the font texture for upload. Returns 0 when there is no font buffer, or, while the message minigame
 * flag is set, when the second texture set (fontResourceGet) is missing; returns 1 otherwise. */
s32 x3_fontTexturePrepare(void) {
    void *texture = x3_gMenuAtlasBuffer;

    if (texture == 0) {
        return 0;
    }
    x3_xglPacketTextureTrans(texture);
    if (x3_gMessageMinigameFlag != 0) {
        texture = x3_fontResourceGet();
        if (texture == 0) {
            return 0;
        }
        x3_xglTextureTransSetUpload(texture);
    }
    return 1;
}

typedef union WindowFrameGifRecord {
    struct {
        u64 registerValue;
        u64 reg;
    } registerPair;
    u64 doublewords[2];
} WindowFrameGifRecord;

typedef struct WindowFrameScreenState {
    f32 offset[2];
    s32 mode;
} WindowFrameScreenState;

typedef struct WindowFrameIdPage {
    s32 originX;
    s32 originY;
    u16 clutOffset;
} WindowFrameIdPage;

typedef struct WindowFrameIdState {
    f32 corner[6][2];
    s32 uvAltA;
    s32 uvAltB;
    s32 visible;
    s32 colour;
    f32 wavePoint[4][4];
} WindowFrameIdState;

static WindowFrameIdState gSingletonIdState;
extern f32 x3_gWindowParams[2];
extern x3_u64 x3_gWindowFramePages[4];
extern unsigned short gFontClutBase[];
s32 x3_balloonFrameTableGet(s32 row, s32 column);
void x3_balloonFrameTableSet(s32 row, s32 column, s32 cellValue);
void x3_balloonFrameTableRowAdd(s32 tableRow, s32 rowDelta);
void x3_balloonTailBuild(s32 id, void *idSource, s32 idKind);
void x3_balloonTailWedgeDraw(WindowFrameGifRecord *records, s32 *count);
void x3_scratchWindowLocalToScreen(f32 *screen, f32 *point);

/* Appends one GIF register write (data, register) and advances the record count. */
static inline void windowFrameGifPut(WindowFrameGifRecord *gifRecords, s32 *recordsWritten, u64 registerData, u64 reg) {
    gifRecords[*recordsWritten].registerPair.reg = reg;
    gifRecords[*recordsWritten].registerPair.registerValue = registerData;
    *recordsWritten += 1;
}

/* Draws the nine-piece balloon frame: sets the 4x4 table of texture coordinates for rect with the page origin and the
 * clut, writes the GIF tag and the packed vertex pairs, then the tail state (balloonTailBuild) and the tail wedge
 * (balloonTailWedgeDraw). */
void x3_balloonFrameDraw(WindowFrameGifRecord *gifRecords, s32 *recordsWritten, f32 *rect, void *idSource, s32 idKind) {
    f32 width;
    f32 height;
    u16 clutBase;
    u32 clutPageOffset;
    u16 clutEnd;
    s32 column;
    s32 row;

    if (((WindowFrameScreenState *)x3_gWindowParams)->mode == 0) {
        clutBase = gFontClutBase[0];
    } else {
        clutBase = gFontClutBase[1];
    }
    width = rect[2] - rect[0];
    height = rect[3] - rect[1];
    clutBase <<= 5;
    clutPageOffset =
        ((WindowFrameIdPage *)x3_gWindowFramePages)[((WindowFrameScreenState *)x3_gWindowParams)->mode].clutOffset;
    clutEnd = clutBase + clutPageOffset;
    x3_balloonFrameTableSet(0, 0, 0);
    x3_balloonFrameTableSet(0, 1, 16);
    x3_balloonFrameTableSet(0, 2, 32);
    x3_balloonFrameTableSet(0, 3, 48);
    x3_balloonFrameTableSet(1, 0, 0);
    x3_balloonFrameTableSet(1, 1, 16);
    x3_balloonFrameTableSet(1, 2, 32);
    x3_balloonFrameTableSet(1, 3, 48);
    x3_balloonFrameTableSet(2, 0, 0);
    x3_balloonFrameTableSet(2, 1, 16);
    x3_balloonFrameTableSet(2, 2, (s32)(width - 16.0f));
    x3_balloonFrameTableSet(2, 3, (s32)width);
    x3_balloonFrameTableSet(3, 0, 0);
    x3_balloonFrameTableSet(3, 1, 16);
    x3_balloonFrameTableSet(3, 2, (s32)(height - 16.0f));
    x3_balloonFrameTableSet(3, 3, (s32)height);
    x3_balloonFrameTableRowAdd(
        0, ((WindowFrameIdPage *)x3_gWindowFramePages)[((WindowFrameScreenState *)x3_gWindowParams)->mode].originX);
    x3_balloonFrameTableRowAdd(
        1, ((WindowFrameIdPage *)x3_gWindowFramePages)[((WindowFrameScreenState *)x3_gWindowParams)->mode].originY);
    x3_balloonFrameTableRowAdd(2, (s32)rect[0]);
    x3_balloonFrameTableRowAdd(3, (s32)rect[1]);
    {
        u64 word = 0x29340000UL | clutBase | ((x3_u64)(clutEnd) << 37) | 0x2000000680000000UL;
        u64 tag = 6;
        gifRecords[*recordsWritten].registerPair.reg = tag;
        gifRecords[*recordsWritten].registerPair.registerValue = word;
        *recordsWritten += 1;
        tag = 278;
        gifRecords[*recordsWritten].registerPair.reg = 0;
        gifRecords[*recordsWritten].registerPair.registerValue = tag;
        *recordsWritten += 1;
    }
    windowFrameGifPut(gifRecords, recordsWritten, (u32)((idKind & 0xFFFFFF) | 0x80000000), 1);
    for (row = 0; row < 3; row++) {
        for (column = 0; column < 3; column++) {
            gifRecords[*recordsWritten].registerPair.reg = 3;
            gifRecords[*recordsWritten].registerPair.registerValue =
                (x3_balloonFrameTableGet(0, column) << 4) | ((u64)(x3_balloonFrameTableGet(1, row) << 4) << 16);
            *recordsWritten += 1;
            gifRecords[*recordsWritten].registerPair.reg = 4;
            gifRecords[*recordsWritten].registerPair.registerValue =
                ((x3_balloonFrameTableGet(2, column) << 4) + 0x7000) |
                ((u64)((x3_balloonFrameTableGet(3, row) << 4) + 0x7200) << 16);
            *recordsWritten += 1;
            gifRecords[*recordsWritten].registerPair.reg = 3;
            gifRecords[*recordsWritten].registerPair.registerValue =
                (x3_balloonFrameTableGet(0, column + 1) << 4) | ((u64)(x3_balloonFrameTableGet(1, row + 1) << 4) << 16);
            *recordsWritten += 1;
            gifRecords[*recordsWritten].registerPair.reg = 4;
            gifRecords[*recordsWritten].registerPair.registerValue =
                ((x3_balloonFrameTableGet(2, column + 1) << 4) + 0x7000) |
                ((u64)((x3_balloonFrameTableGet(3, row + 1) << 4) + 0x7200) << 16);
            *recordsWritten += 1;
        }
    }
    x3_balloonTailBuild((s32)rect, idSource, idKind);
    if (gSingletonIdState.visible != 0) {
        x3_balloonTailWedgeDraw(gifRecords, recordsWritten);
    }
}

/* Draws the outer part of the balloon tail on the screen: four work page points mapped to screen, then the texture,
 * colour, UV and vertex records. */
void x3_balloonTailPasteDraw(WindowFrameGifRecord *gifRecords, s32 *recordsWritten) {
    f32 topLeft[4];
    f32 bottomLeft[4];
    f32 topRight[4];
    f32 bottomRight[4];

    if (gSingletonIdState.visible != 0) {
        x3_scratchWindowLocalToScreen(topLeft, gSingletonIdState.wavePoint[0]);
        x3_scratchWindowLocalToScreen(bottomLeft, gSingletonIdState.wavePoint[2]);
        x3_scratchWindowLocalToScreen(topRight, gSingletonIdState.wavePoint[1]);
        x3_scratchWindowLocalToScreen(bottomRight, gSingletonIdState.wavePoint[3]);
        gifRecords[*recordsWritten].registerPair.reg = GS_TEX0_1;
        gifRecords[*recordsWritten].registerPair.registerValue =
            0x29340000UL | ((x3_u64)(gFontClutBase[0] << 5)) |
            ((x3_u64)((gFontClutBase[0] << 5) + 936) << 37) | 0x2000000680000000UL;
        *recordsWritten += 1;
        windowFrameGifPut(gifRecords, recordsWritten, 0x15C, GS_PRIM);
        gifRecords[*recordsWritten].registerPair.reg = GS_RGBAQ;
        gifRecords[*recordsWritten].registerPair.registerValue = (u32)(gSingletonIdState.colour | 0x80000000);
        *recordsWritten += 1;
        if (gSingletonIdState.uvAltA == 0) {
            windowFrameGifPut(gifRecords, recordsWritten, 0x07902750, GS_UV);
        } else {
            windowFrameGifPut(gifRecords, recordsWritten, 0x07902830, GS_UV);
        }
        gifRecords[*recordsWritten].registerPair.reg = GS_XYZ3;
        gifRecords[*recordsWritten].registerPair.registerValue = GS_SET_XYZ(topLeft[0], topLeft[1], 0);
        *recordsWritten += 1;
        gifRecords[*recordsWritten].registerPair.reg = GS_XYZ3;
        gifRecords[*recordsWritten].registerPair.registerValue = GS_SET_XYZ(bottomRight[0], bottomRight[1], 0);
        *recordsWritten += 1;
        windowFrameGifPut(gifRecords, recordsWritten, 0x079027C0, GS_UV);
        gifRecords[*recordsWritten].registerPair.reg = GS_XYZF2;
        gifRecords[*recordsWritten].registerPair.registerValue = GS_SET_XYZ(topRight[0], topRight[1], 0);
        *recordsWritten += 1;
        if (gSingletonIdState.uvAltB == 0) {
            windowFrameGifPut(gifRecords, recordsWritten, 0x07902750, GS_UV);
        } else {
            windowFrameGifPut(gifRecords, recordsWritten, 0x07902830, GS_UV);
        }
        gifRecords[*recordsWritten].registerPair.reg = GS_XYZ3;
        gifRecords[*recordsWritten].registerPair.registerValue = GS_SET_XYZ(bottomRight[0], bottomRight[1], 0);
        *recordsWritten += 1;
        gifRecords[*recordsWritten].registerPair.reg = GS_XYZF2;
        gifRecords[*recordsWritten].registerPair.registerValue = GS_SET_XYZ(bottomLeft[0], bottomLeft[1], 0);
        *recordsWritten += 1;
    }
}

typedef unsigned char u8;

typedef struct WindowFrameGifPair {
    u64 data;
    u64 reg;
} WindowFrameGifPair;

/* The command block of a plain window box: the VIF packet handle, then the 12 A+D records
 * (GIF tag, ZBUF, ALPHA, PRIM, colours and the four corners) that go out as one direct packet. */
typedef struct WindowFrameBoxCommand {
    void *packet;
    unsigned char unmodeled_04[0x2C];
    WindowFrameGifPair records[12];
} WindowFrameBoxCommand;

typedef union WindowFrameCoord {
    s32 coordinate;
    u32 bits;
} WindowFrameCoord;

typedef struct WindowFrameRect {
    s32 left;
    s32 top;
    u8 unmodeled_08[8];
    s32 right;
    s32 bottom;
} WindowFrameRect;

void sceVif1PkAddDirectDataN(void *packet, const void *data, unsigned int qwc);

/* Stores one GIF register/data pair. */
static inline void windowFramePairPut(WindowFrameGifPair *pair, u64 reg, u64 data) {
    pair->reg = reg;
    pair->data = data;
}

/* Builds the GIF command of one plain window box from rect (x0, y0, x1, y1 in 12.4 fixed point with the
 * 0x7000/0x7200 origin) and sends it as a 12-record VIF direct packet. */
void x3_windowBoxCommandSend(WindowFrameBoxCommand *command, float *rect) {
    WindowFrameRect box;

    ((WindowFrameCoord *)&box.left)->coordinate = ((s32)rect[0] << 4) + 0x7000;
    ((WindowFrameCoord *)&box.top)->coordinate = ((s32)rect[1] << 4) + 0x7200;
    ((WindowFrameCoord *)&box.right)->coordinate = ((s32)rect[2] << 4) + 0x7000;
    ((WindowFrameCoord *)&box.bottom)->coordinate = ((s32)rect[3] << 4) + 0x7200;
    windowFramePairPut(&command->records[0], GIF_AD, 0x1000000000008000ULL);
    windowFramePairPut(&command->records[1], 0x4E, 0x131000000ULL);
    windowFramePairPut(&command->records[2], 0x42, 0x44);
    windowFramePairPut(&command->records[3], GS_PRIM, 0x4C);
    windowFramePairPut(&command->records[4], GS_RGBAQ, 0x20A08080);
    windowFramePairPut(&command->records[5], GS_XYZ3, GS_SET_XYZ(box.left, box.top, 0xFFFFFFFF));
    windowFramePairPut(&command->records[6], GS_RGBAQ, 0x20A08080);
    windowFramePairPut(&command->records[7], GS_XYZ3, GS_SET_XYZ(box.right, box.top, 0xFFFFFFFF));
    windowFramePairPut(&command->records[8], GS_XYZF2, GS_SET_XYZ(box.left, box.bottom, 0xFFFFFFFF));
    windowFramePairPut(&command->records[9], GS_RGBAQ, (s32)0x80A08080);
    windowFramePairPut(&command->records[10], GS_XYZF2, GS_SET_XYZ(box.right, box.bottom, 0xFFFFFFFF));
    windowFramePairPut(&command->records[11], 0x4E, 0x31000000);
    ((WindowFrameGifRecord *)&command->records[0])->registerPair.registerValue += 11;
    sceVif1PkAddDirectDataN(command->packet, command->records, 12);
}

extern x3_u64 x3_gPageCursorTemplate[24];

typedef struct {
    x3_u64 doublewords[24];
} WindowFrameQuadPacketWords;

typedef union {
    WindowFrameQuadPacketWords p;
    x3_u64 rawDoublewords[24];
} WindowFrameQuadPacketUnion;

/* Writes one 12-quadword GIF packet of a page cursor marker sprite at pos into
 * packetOut at the current record count. A nonzero lowerBottomEdge lowers the bottom
 * edge by 1 pixel instead of raising it by 4. */
void x3_pageCursorDraw(x3_u64 *packetOut, s32 *recordsWritten, f32 *pos, s32 lowerBottomEdge) {
    s32 xPixel;
    s32 yPixel;
    s32 yBottomPixel;
    int *recordsWrittenPtr;
    yPixel = (s32)(pos[1] + 13.0f + x3_gWindowParams[1]);
    xPixel = (s32)(pos[0] + 4.0f + x3_gWindowParams[0]);
    x3_gPageCursorTemplate[10] =
        ((x3_u64)(xPixel * 16 + 0x7000) | ((x3_u64)(yPixel * 16 + 0x7200) << 16)) | 0xFFFFFFFF00000000UL;
    yBottomPixel = lowerBottomEdge != 0 ? yPixel + 1 : yPixel - 4;
    x3_gPageCursorTemplate[6] = 0xFFFFFFFF80808080UL;
    x3_gPageCursorTemplate[14] =
        ((x3_u64)(xPixel * 16 + 0x70B0) | ((x3_u64)(yPixel * 16 + 0x72B0) << 16)) | 0xFFFFFFFF00000000UL;
    x3_gPageCursorTemplate[18] =
        ((x3_u64)(xPixel * 16 + 0x7000) | ((x3_u64)(yBottomPixel * 16 + 0x7200) << 16)) |
        0xFFFFFFFF00000000UL;
    x3_gPageCursorTemplate[22] =
        ((x3_u64)(xPixel * 16 + 0x70B0) | ((x3_u64)(yBottomPixel * 16 + 0x72B0) << 16)) |
        0xFFFFFFFF00000000UL;
    x3_gPageCursorTemplate[0] = 0x29340000UL | ((x3_u64)(gFontClutBase[0] << 5)) |
                             ((x3_u64)((gFontClutBase[0] << 5) + 816) << 37) | 0x2000000680000000UL;
    recordsWrittenPtr = recordsWritten;
    ((WindowFrameQuadPacketUnion *)(packetOut + *recordsWrittenPtr * 2))->p =
        *(WindowFrameQuadPacketWords *)x3_gPageCursorTemplate;
    *recordsWrittenPtr += 12;
}

extern s32 x3_gNameplateInactive;

/* Converts a pixel row to the GS 12.4 Y coordinate of the window boxes. */
static inline s32 gsPrimitiveY(s32 pixelY) {
    pixelY <<= 4;
    pixelY += 0x7200;
    return pixelY;
}

/* Writes the GIF packet of the name plate: a gradient band with a
 * middle line and outer side ticks. The colour pair follows
 * gNameplateInactive. Queued by stepStateDrawText through the batch callback queue. */
void x3_nameplateDraw(WindowFrameGifRecord *gifRecords, s32 *recordsWritten, WindowFrameRect *rect) {
    s32 xLeft;
    s32 xLeftBorder;
    s32 xRight;
    s32 xRightBorder;
    s32 yTop;
    s32 yBottom;
    s32 xLeftScaled;
    s32 xRightScaled;
    s32 yMiddle;
    s32 yMiddleHigh;
    s32 yMiddleLow;
    u32 colourMidBand;
    u32 colourEdge;

    xLeftScaled = (s32)((f32)rect->left + x3_gWindowParams[0]) << 4;
    xLeft = xLeftScaled + 0x7000;
    xRightScaled = (s32)((f32)rect->right + x3_gWindowParams[0]) << 4;
    xRight = xRightScaled + 0x7000;
    yTop = gsPrimitiveY((s32)((f32)rect->top + x3_gWindowParams[1]));
    yBottom = gsPrimitiveY((s32)((f32)rect->bottom + x3_gWindowParams[1]));
    yMiddle = (yTop + yBottom) >> 1;
    yMiddleLow = yMiddle - 90;
    yMiddleHigh = yMiddle + 90;
    xLeftBorder = xLeftScaled + 0x7000 - 0x140;
    xRightBorder = xRightScaled + 0x7000 + 0x898;
    if (x3_gNameplateInactive == 0) {
        colourMidBand = 0xA0AA8C8C;
        colourEdge = 0x00DC0028;
    } else {
        colourMidBand = 0xA0646464;
        colourEdge = 0x00802828;
    }
    windowFrameGifPut(gifRecords, recordsWritten, 0x1000000000008000ULL, GIF_AD);
    windowFrameGifPut(gifRecords, recordsWritten, 0x4D, GS_PRIM);
    windowFrameGifPut(gifRecords, recordsWritten, colourMidBand, GS_RGBAQ);
    windowFrameGifPut(gifRecords, recordsWritten, GS_SET_XYZ(xLeft, yMiddle, 0xFFFFFFFF), GS_XYZ3);
    windowFrameGifPut(gifRecords, recordsWritten, GS_SET_XYZ(xRight, yMiddle, 0xFFFFFFFF), GS_XYZ3);
    windowFrameGifPut(gifRecords, recordsWritten, colourEdge, GS_RGBAQ);
    windowFrameGifPut(gifRecords, recordsWritten, GS_SET_XYZ(xRight, yTop, 0xFFFFFFFF), GS_XYZF2);
    windowFrameGifPut(gifRecords, recordsWritten, GS_SET_XYZ(xLeft, yTop, 0xFFFFFFFF), GS_XYZF2);
    windowFrameGifPut(gifRecords, recordsWritten, GS_SET_XYZ(xLeftBorder, yMiddleLow, 0xFFFFFFFF), GS_XYZF2);
    windowFrameGifPut(gifRecords, recordsWritten, GS_SET_XYZ(xLeftBorder, yMiddleHigh, 0xFFFFFFFF), GS_XYZF2);
    windowFrameGifPut(gifRecords, recordsWritten, GS_SET_XYZ(xLeft, yBottom, 0xFFFFFFFF), GS_XYZF2);
    windowFrameGifPut(gifRecords, recordsWritten, GS_SET_XYZ(xRight, yBottom, 0xFFFFFFFF), GS_XYZF2);
    windowFrameGifPut(gifRecords, recordsWritten, colourMidBand, GS_RGBAQ);
    windowFrameGifPut(gifRecords, recordsWritten, GS_SET_XYZ(xRight, yMiddle, 0xFFFFFFFF), GS_XYZF2);
    windowFrameGifPut(gifRecords, recordsWritten, 0x4D, GS_PRIM);
    windowFrameGifPut(gifRecords, recordsWritten, colourMidBand, GS_RGBAQ);
    windowFrameGifPut(gifRecords, recordsWritten, GS_SET_XYZ(xRight, yMiddle, 0xFFFFFFFF), GS_XYZ3);
    windowFrameGifPut(gifRecords, recordsWritten, colourEdge, GS_RGBAQ);
    windowFrameGifPut(gifRecords, recordsWritten, GS_SET_XYZ(xRight, yTop, 0xFFFFFFFF), GS_XYZ3);
    windowFrameGifPut(gifRecords, recordsWritten, GS_SET_XYZ(xRightBorder, yMiddleLow, 0xFFFFFFFF), GS_XYZF2);
    windowFrameGifPut(gifRecords, recordsWritten, GS_SET_XYZ(xRightBorder, yMiddleHigh, 0xFFFFFFFF), GS_XYZF2);
    windowFrameGifPut(gifRecords, recordsWritten, GS_SET_XYZ(xRight, yBottom, 0xFFFFFFFF), GS_XYZF2);
}

/* Stores one GIF register/data pair and returns the next record. */
static inline WindowFrameGifRecord *windowFrameRecordNext(WindowFrameGifRecord *record, u64 reg, u64 data) {
    record->registerPair.reg = reg;
    record->registerPair.registerValue = data;
    return record + 1;
}

typedef struct WindowFrameBackdropRect {
    WindowFrameCoord left;
    WindowFrameCoord top;
    u64 unmodeled_08;
    WindowFrameCoord right;
    WindowFrameCoord bottom;
    u64 unmodeled_18;
} WindowFrameBackdropRect;

typedef struct WindowFrameBackdropCommand {
    void *packet;
    unsigned char unmodeled_04[0x2C];
    WindowFrameGifRecord records[42];
} WindowFrameBackdropCommand;

/* Builds and queues the 42-quadword direct VIF/GIF packet for the glow behind a
 * keyword label: an inset inner quad and four feathered outer glow bands derived
 * from rect. */
void x3_keywordGlowSend(WindowFrameBackdropCommand *command, WindowFrameBackdropRect *rect) {
    WindowFrameGifRecord *base;
    WindowFrameGifRecord *cursor;
    WindowFrameBackdropRect outer;
    WindowFrameBackdropRect inner;

    inner = *rect;
    inner.left.coordinate += 60;
    inner.top.coordinate += 160;
    inner.right.coordinate -= 60;
    inner.bottom.coordinate -= 160;
    outer = inner;
    outer.left.coordinate -= 150;
    outer.top.coordinate -= 150;
    outer.right.coordinate += 150;
    outer.bottom.coordinate += 150;
    base = command->records;
    cursor = windowFrameRecordNext(base, GIF_AD, 0x1000000000008000ULL);
    cursor = windowFrameRecordNext(cursor, GS_ALPHA_1, 0x44);
    cursor = windowFrameRecordNext(cursor, GS_ZBUF_1, 0x131000000ULL);
    cursor = windowFrameRecordNext(cursor, GS_PRIM, 0x4D);
    cursor = windowFrameRecordNext(cursor, GS_RGBAQ, 0x284080FF);
    cursor =
        windowFrameRecordNext(cursor, GS_XYZ3, GS_SET_XYZ(inner.left.coordinate, inner.top.coordinate, 0xFFFFFFFF));
    cursor =
        windowFrameRecordNext(cursor, GS_XYZ3, GS_SET_XYZ(inner.left.coordinate, inner.bottom.coordinate, 0xFFFFFFFF));
    cursor = windowFrameRecordNext(cursor, GS_XYZF2,
                                   GS_SET_XYZ(inner.right.coordinate, inner.bottom.coordinate, 0xFFFFFFFF));
    cursor =
        windowFrameRecordNext(cursor, GS_XYZF2, GS_SET_XYZ(inner.right.coordinate, inner.top.coordinate, 0xFFFFFFFF));
    cursor = windowFrameRecordNext(cursor, GS_PRIM, 0x4D);
    cursor = windowFrameRecordNext(cursor, GS_RGBAQ, 0x284080FF);
    cursor =
        windowFrameRecordNext(cursor, GS_XYZ3, GS_SET_XYZ(inner.left.coordinate, inner.top.coordinate, 0xFFFFFFFF));
    cursor =
        windowFrameRecordNext(cursor, GS_XYZ3, GS_SET_XYZ(inner.right.coordinate, inner.top.coordinate, 0xFFFFFFFF));
    cursor = windowFrameRecordNext(cursor, GS_RGBAQ, 0x4080FF);
    cursor =
        windowFrameRecordNext(cursor, GS_XYZF2, GS_SET_XYZ(inner.left.coordinate, outer.top.coordinate, 0xFFFFFFFF));
    cursor =
        windowFrameRecordNext(cursor, GS_XYZF2, GS_SET_XYZ(outer.left.coordinate, inner.top.coordinate, 0xFFFFFFFF));
    cursor =
        windowFrameRecordNext(cursor, GS_XYZF2, GS_SET_XYZ(outer.left.coordinate, inner.bottom.coordinate, 0xFFFFFFFF));
    cursor = windowFrameRecordNext(cursor, GS_PRIM, 0x4D);
    cursor = windowFrameRecordNext(cursor, GS_RGBAQ, 0x284080FF);
    cursor =
        windowFrameRecordNext(cursor, GS_XYZ3, GS_SET_XYZ(inner.left.coordinate, inner.bottom.coordinate, 0xFFFFFFFF));
    cursor =
        windowFrameRecordNext(cursor, GS_XYZ3, GS_SET_XYZ(inner.left.coordinate, inner.top.coordinate, 0xFFFFFFFF));
    cursor = windowFrameRecordNext(cursor, GS_RGBAQ, 0x4080FF);
    cursor =
        windowFrameRecordNext(cursor, GS_XYZF2, GS_SET_XYZ(outer.left.coordinate, inner.bottom.coordinate, 0xFFFFFFFF));
    cursor =
        windowFrameRecordNext(cursor, GS_XYZF2, GS_SET_XYZ(inner.left.coordinate, outer.bottom.coordinate, 0xFFFFFFFF));
    cursor = windowFrameRecordNext(cursor, GS_XYZF2,
                                   GS_SET_XYZ(inner.right.coordinate, outer.bottom.coordinate, 0xFFFFFFFF));
    cursor = windowFrameRecordNext(cursor, GS_PRIM, 0x4D);
    cursor = windowFrameRecordNext(cursor, GS_RGBAQ, 0x284080FF);
    cursor =
        windowFrameRecordNext(cursor, GS_XYZ3, GS_SET_XYZ(inner.right.coordinate, inner.bottom.coordinate, 0xFFFFFFFF));
    cursor =
        windowFrameRecordNext(cursor, GS_XYZ3, GS_SET_XYZ(inner.left.coordinate, inner.bottom.coordinate, 0xFFFFFFFF));
    cursor = windowFrameRecordNext(cursor, GS_RGBAQ, 0x4080FF);
    cursor = windowFrameRecordNext(cursor, GS_XYZF2,
                                   GS_SET_XYZ(inner.right.coordinate, outer.bottom.coordinate, 0xFFFFFFFF));
    cursor = windowFrameRecordNext(cursor, GS_XYZF2,
                                   GS_SET_XYZ(outer.right.coordinate, inner.bottom.coordinate, 0xFFFFFFFF));
    cursor =
        windowFrameRecordNext(cursor, GS_XYZF2, GS_SET_XYZ(outer.right.coordinate, inner.top.coordinate, 0xFFFFFFFF));
    cursor = windowFrameRecordNext(cursor, GS_PRIM, 0x4D);
    cursor = windowFrameRecordNext(cursor, GS_RGBAQ, 0x284080FF);
    cursor =
        windowFrameRecordNext(cursor, GS_XYZ3, GS_SET_XYZ(inner.right.coordinate, inner.top.coordinate, 0xFFFFFFFF));
    cursor =
        windowFrameRecordNext(cursor, GS_XYZ3, GS_SET_XYZ(inner.right.coordinate, inner.bottom.coordinate, 0xFFFFFFFF));
    cursor = windowFrameRecordNext(cursor, GS_RGBAQ, 0x4080FF);
    cursor =
        windowFrameRecordNext(cursor, GS_XYZF2, GS_SET_XYZ(outer.right.coordinate, inner.top.coordinate, 0xFFFFFFFF));
    cursor =
        windowFrameRecordNext(cursor, GS_XYZF2, GS_SET_XYZ(inner.right.coordinate, outer.top.coordinate, 0xFFFFFFFF));
    cursor =
        windowFrameRecordNext(cursor, GS_XYZF2, GS_SET_XYZ(inner.left.coordinate, outer.top.coordinate, 0xFFFFFFFF));
    cursor = windowFrameRecordNext(cursor, GS_ZBUF_1, 0x31000000);
    base->registerPair.registerValue += 41;
    sceVif1PkAddDirectDataN(command->packet, base, 42);
}

extern x3_u64 x3_gButtonPicturePacket[14];

typedef struct {
    x3_u64 doublewords[14];
} PacketWords;

typedef union {
    PacketWords p;
    x3_u64 rawDoublewords[14];
} PacketUnion;

/* Writes one 7-quadword GIF packet of a button picture at pos. tagKind
 * below 4 selects the short layout, 4 and up the long one. The packet is
 * built in gButtonPicturePacket and copied to packetOut at the current record count. */
void x3_buttonPictureDraw(x3_u64 *packetOut, s32 *recordsWritten, f32 *pos, s32 tagKind) {
    f32 xScreen;
    f32 yScreen;
    s32 xPixel;
    s32 yPixel;
    int *recordsWrittenPtr;

    xScreen = pos[0] + x3_gWindowParams[0];
    yScreen = pos[1] + x3_gWindowParams[1];
    xPixel = (s32)xScreen;
    yPixel = (s32)yScreen;
    x3_gButtonPicturePacket[0] = 0x29340000UL | ((x3_u64)(gFontClutBase[0] << 5)) |
                              ((x3_u64)((gFontClutBase[0] << 5) + 820) << 37) | 0x2000000680000000UL;
    if (tagKind < 4) {
        x3_gButtonPicturePacket[6] = 0x09600000UL | (((tagKind << 3) + tagKind) << 5);
        tagKind = tagKind + 1;
        x3_gButtonPicturePacket[10] = 0x0A900000UL | (x3_u64)((((tagKind << 3) + tagKind) << 5) + 16);
        x3_gButtonPicturePacket[8] =
            ((xPixel * 16 + 0x7000) | ((x3_u64)(yPixel * 16 + 0x7200) << 16)) | 0xFFFFFFFF00000000UL;
        x3_gButtonPicturePacket[12] =
            ((x3_u64)(xPixel * 16 + 0x7130) | ((x3_u64)(yPixel * 16 + 0x7330) << 16)) |
            0xFFFFFFFF00000000UL;
    } else {
        tagKind = tagKind - 4;
        x3_gButtonPicturePacket[6] =
            0x09600000UL | (x3_u64)(((((((tagKind << 1) + tagKind) << 3) - tagKind) << 4)) + 1152);
        tagKind = tagKind + 1;
        x3_gButtonPicturePacket[10] =
            0x0A900000UL | (x3_u64)(((((((tagKind << 1) + tagKind) << 3) - tagKind) << 4)) + 1168);
        x3_gButtonPicturePacket[8] =
            ((x3_u64)(xPixel * 16 + 0x7000) | ((x3_u64)(yPixel * 16 + 0x7200) << 16)) |
            0xFFFFFFFF00000000UL;
        x3_gButtonPicturePacket[12] =
            ((x3_u64)(xPixel * 16 + 0x7180) | ((x3_u64)(yPixel * 16 + 0x7330) << 16)) |
            0xFFFFFFFF00000000UL;
    }
    recordsWrittenPtr = recordsWritten;
    ((PacketUnion *)(packetOut + *recordsWrittenPtr * 2))->p = *(PacketWords *)x3_gButtonPicturePacket;
    *recordsWrittenPtr += 7;
}

extern s32 x3_gBalloonFrameTable[][4];

/* Adds delta to the four cells of one row of the nine-piece frame table. */
void x3_balloonFrameTableRowAdd(s32 tableRow, s32 rowDelta) {
    x3_gBalloonFrameTable[tableRow][0] += rowDelta;
    x3_gBalloonFrameTable[tableRow][1] += rowDelta;
    x3_gBalloonFrameTable[tableRow][2] += rowDelta;
    x3_gBalloonFrameTable[tableRow][3] += rowDelta;
}

/* Switches the name plate to its grey colours (gNameplateInactive = 1): the speaker is inactive; nameplateDraw then
 * uses its second colour pair. */
void x3_nameplateSetInactive(void) {
    x3_gNameplateInactive = 1;
}

/* Switches the name plate back to its normal colours (gNameplateInactive = 0). */
void x3_nameplateSetActive(void) {
    x3_gNameplateInactive = 0;
}

/* Writes the rect of a dialogue band that collapses toward its middle:
 * the offset is half the box height times (1 - animationProgress). */
f32 x3_dialogueBandRectCollapse(s32 spriteRect, DialogueBandItem *idSprite) {
    double halfHeight = (double)(idSprite->coords[3] - idSprite->coords[1]) * 0.5;
    f32 collapseOffset = (f32)(halfHeight * (1.0f - idSprite->animationProgress));
    return x3_dialogueBandRectWrite(spriteRect, idSprite->coords, collapseOffset);
}


/* Writes the rect of a dialogue band that bobs: the offset is (1 - sin(animationProgress * 1.57)) times half the box
 * height. */
void x3_dialogueBandRectBob(s32 spriteRect, DialogueBandItem *idSprite) {
    f32 bobOffset;
    bobOffset =
        (1.0f - sinf(idSprite->animationProgress * 1.57f)) * ((idSprite->coords[3] - idSprite->coords[1]) * 0.5f);
    x3_dialogueBandRectWrite(spriteRect, idSprite->coords, bobOffset);
}

/* Writes the rect of a dialogue band that slides in: the offset is (1 - animationProgress) * -35. */
void x3_dialogueBandRectSlideIn(s32 spriteRect, DialogueBandItem *idSprite) {
    x3_dialogueBandRectWrite(spriteRect, idSprite->coords, (1.0f - idSprite->animationProgress) * -35.0f);
}

typedef struct XglTextureTransEntry {
    unsigned int widthAndBlocks;
    unsigned int height;
    unsigned int vramOffset;
    unsigned int quadwordCount;
    unsigned int pixelDataOffset;
} XglTextureTransEntry;

typedef struct XglTextureTransSet {
    unsigned char unmodeled_00[8];
    int textureCount;
    unsigned int textureTableOffset;
} XglTextureTransSet;

typedef struct WindowFrameRenderPages {
    unsigned char unmodeled_00[0x14];
    unsigned short textureBase;
} WindowFrameRenderPages;

typedef struct WindowFrameRender {
    unsigned char unmodeled_00[0x0A];
    WindowFrameRenderPages pages;
} WindowFrameRender;

extern WindowFrameRender sRender;
extern x3_u64 x3_gXglTextureUploadBlock[14];
void *x3_xglPacketGetCurrent(void);
void sceVif1PkCnt(void *packet, unsigned int count);
void sceVif1PkAddDataN(void *packet, const void *data, unsigned int qwc);
void sceVif1PkRef(void *packet, void *data, unsigned int qwc, unsigned int a, unsigned int b, unsigned int c);

/* Queues the image uploads of one texture transfer set on the current VIF1
 * packet. Each entry gets a GS register block built in gXglTextureUploadBlock and a
 * reference to its pixel data. widthAndBlocks holds the width in its low half;
 * when that is the whole field the block count is derived from the width. */
void x3_xglTextureTransSetUpload(XglTextureTransSet *textureSet) {
    XglTextureTransEntry *transEntry;
    int i;
    int blockWidth;
    int pixelWidth;
    void *vifPacket;

    vifPacket = x3_xglPacketGetCurrent();
    transEntry = (XglTextureTransEntry *)((unsigned char *)textureSet + textureSet->textureTableOffset);
    for (i = 0; i < textureSet->textureCount; i++) {
        pixelWidth = transEntry->widthAndBlocks & 0xFFFF;
        if (transEntry->widthAndBlocks == pixelWidth) {
            blockWidth = (pixelWidth + 63) / 64;
        } else {
            blockWidth = transEntry->widthAndBlocks >> 16;
        }
        x3_gXglTextureUploadBlock[6] =
            ((x3_u64)(((((&sRender.pages)->textureBase) << 11) + transEntry->vramOffset) >> 6) << 32) |
            ((x3_u64)blockWidth << 48);
        x3_gXglTextureUploadBlock[10] = pixelWidth | ((x3_u64)transEntry->height << 32);
        sceVif1PkCnt(vifPacket, 0);
        sceVif1PkAddDataN(vifPacket, x3_gXglTextureUploadBlock, 28);
        sceVif1PkRef(vifPacket, (unsigned char *)textureSet + transEntry->pixelDataOffset, transEntry->quadwordCount, 0,
                     0, 0);
        transEntry++;
    }
}

s32 x3_balloonTailStateBuild(void *state, s32 id, void *idSource, s32 idKind);

/* Builds the balloon tail state: balloonTailStateBuild on gSingletonIdState with id, idSource and idKind. */
void x3_balloonTailBuild(s32 id, void *idSource, s32 idKind) {
    x3_balloonTailStateBuild(&gSingletonIdState, id, idSource, idKind);
}

/* Converts a pixel row to the GS 12.4 Y coordinate of the window boxes. */
static inline s32 gsPrimitiveX(s32 x) {
    x <<= 4;
    x += 0x7000;
    return x;
}

/* Packs (x, y) into one GS XYZ word (12.4 fixed point with the 0x7000/0x7200 origin). */
static inline u64 windowFrameXy(f32 x, f32 y) {
    s32 px = ((s32)x << 4) + 0x7000;
    s32 py = ((s32)y << 4) + 0x7200;
    return (u64)px | ((u64)py << 16);
}

/* Clamps a coordinate to 0..0xFFFF. */
static inline s64 windowFrameClampU16(s64 coordinate) {
    s64 clamped = coordinate;
    if (clamped < 0) {
        clamped = 0;
    }
    if (clamped > 0xFFFF) {
        clamped = 0xFFFF;
    }
    return clamped;
}

/* Clamps the GS x and y of a point to 16 bits each and packs them into one XY word. */
static inline u64 windowFrameClampXy(f32 x, f32 y) {
    return (u64)windowFrameClampU16(gsPrimitiveX((s32)x)) | ((u64)windowFrameClampU16(gsPrimitiveY((s32)y)) << 16);
}

/* Writes the balloon tail wedge records: the corner vertices with their UV and colour, the clamped
 * wave-point vertex, then the corner vertices again. */
void x3_balloonTailWedgeDraw(WindowFrameGifRecord *records, s32 *count) {
    windowFrameGifPut(records, count, 0x11C, GS_PRIM);
    if (gSingletonIdState.uvAltA == 0) {
        windowFrameGifPut(records, count, 0x07902750, GS_UV);
    } else {
        windowFrameGifPut(records, count, 0x07902830, GS_UV);
    }
    records[*count].registerPair.reg = GS_XYZ3;
    records[*count].registerPair.registerValue =
        windowFrameXy(gSingletonIdState.corner[0][0], gSingletonIdState.corner[0][1]);
    *count += 1;
    records[*count].registerPair.reg = GS_XYZ3;
    records[*count].registerPair.registerValue =
        windowFrameXy(gSingletonIdState.corner[1][0], gSingletonIdState.corner[1][1]);
    *count += 1;
    windowFrameGifPut(records, count, 0x079027C0, GS_UV);
    records[*count].registerPair.reg = GS_XYZF2;
    records[*count].registerPair.registerValue =
        windowFrameXy(gSingletonIdState.corner[2][0], gSingletonIdState.corner[2][1]);
    *count += 1;
    records[*count].registerPair.reg = GS_XYZF2;
    records[*count].registerPair.registerValue =
        windowFrameXy(gSingletonIdState.corner[3][0], gSingletonIdState.corner[3][1]);
    *count += 1;
    if (gSingletonIdState.uvAltB == 0) {
        windowFrameGifPut(records, count, 0x07902750, GS_UV);
    } else {
        windowFrameGifPut(records, count, 0x07902830, GS_UV);
    }
    records[*count].registerPair.reg = GS_XYZF2;
    records[*count].registerPair.registerValue =
        windowFrameXy(gSingletonIdState.corner[4][0], gSingletonIdState.corner[4][1]);
    *count += 1;
    records[*count].registerPair.reg = GS_XYZF2;
    records[*count].registerPair.registerValue =
        windowFrameXy(gSingletonIdState.corner[5][0], gSingletonIdState.corner[5][1]);
    *count += 1;
    {
        u64 clampWord = windowFrameClampXy(gSingletonIdState.wavePoint[3][0], gSingletonIdState.wavePoint[3][1]);
        windowFrameGifPut(records, count, 0x30003, GS_TEST_1);
        windowFrameGifPut(records, count, 0x11D, GS_PRIM);
        records[*count].registerPair.reg = GS_RGBAQ;
        records[*count].registerPair.registerValue = gSingletonIdState.colour & 0xFFFFFF;
        *count += 1;
        windowFrameGifPut(records, count, 0x079027C0, GS_UV);
        windowFrameGifPut(records, count, clampWord, GS_XYZ3);
    }
    records[*count].registerPair.reg = GS_XYZ3;
    records[*count].registerPair.registerValue =
        windowFrameXy(gSingletonIdState.corner[0][0], gSingletonIdState.corner[0][1]);
    *count += 1;
    records[*count].registerPair.reg = GS_XYZF2;
    records[*count].registerPair.registerValue =
        windowFrameXy(gSingletonIdState.corner[2][0], gSingletonIdState.corner[2][1]);
    *count += 1;
    records[*count].registerPair.reg = GS_XYZF2;
    records[*count].registerPair.registerValue =
        windowFrameXy(gSingletonIdState.corner[4][0], gSingletonIdState.corner[4][1]);
    *count += 1;
}

/* Sets the cell at [row][column] of the nine-piece frame table to cellValue. */
void x3_balloonFrameTableSet(s32 row, s32 column, s32 cellValue) {
    x3_gBalloonFrameTable[row][column] = cellValue;
}

/* Returns the cell at [row][column] of the nine-piece frame table. */
s32 x3_balloonFrameTableGet(s32 row, s32 column) {
    return x3_gBalloonFrameTable[row][column];
}

x3_u64 x3_gWindowBoxPastePulseTemplate[30] = {0x100000000000800EUL,
                                                  14,
                                                  68,
                                                  66,
                                                  0,
                                                  76,
                                                  0,
                                                  6,
                                                  350,
                                                  0,
                                                  0,
                                                  1,
                                                  0,
                                                  3,
                                                  0,
                                                  12,
                                                  0,
                                                  3,
                                                  0,
                                                  4,
                                                  0,
                                                  1,
                                                  0,
                                                  3,
                                                  0,
                                                  12,
                                                  0,
                                                  3,
                                                  0,
                                                  4};

x3_u64 x3_gWindowBoxPasteInsetTemplate[20] = {
    0x1000000000008009UL, 14, 68, 66, 0, 76, 0, 6, 350, 0, 0, 1, 0, 3, 0, 12, 0, 3, 0, 4};

x3_u64 x3_gFadeLayerTemplate[14] = {0x1000000000008006UL, 14, 0x131000000UL,        78, 68, 66, 78, 0, 0, 1,
                                        0xFFFFFFFF72007000UL, 12, 0xFFFFFFFF8E009000UL, 4};

x3_u64 x3_gXglTextureUploadBlock[14] = {
    0, 0x5100000600000000UL, 0x5000000000008001UL, 0xEEEEEUL, 0, 63, 0, 80, 0, 81, 0, 82, 0, 83};

x3_u64 x3_gWindowFramePages[4] = {0x7100000244UL, 0x5F000003A8UL, 0x33800000088UL, 0};

x3_u64 x3_gPageCursorTemplate[24] = {0,           6, 0x3000DUL, 71, 350,         0, 0, 1, 0x8700C40UL, 3, 0, 4,
                                         0x9700D40UL, 3, 0,         4,  0x8700B40UL, 3, 0, 4, 0x9700C40UL, 3, 0, 4};

x3_u64 x3_gButtonPicturePacket[14] = {0, 6, 350, 0, 0x80808080UL, 1, 0, 3, 0, 4, 0, 3, 0, 4};

s32 x3_gBalloonFrameTable[4][4] = {0};
