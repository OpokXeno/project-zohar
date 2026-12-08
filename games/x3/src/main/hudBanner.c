#include "common.h"
#include "main/xc_decode.h"

#include "shared.h"
#include "main/njPlane.h"
#include "main/xglCdReadQueue.h"
#include "x3_frame.h"
typedef signed char s8;

typedef int s32;

typedef unsigned char u8;

typedef float f32;

/* State of the start bonus banner that slides in at the start of a battle: its two endpoints, frame counters, icon
   number (the glyph 0x35 + iconNumber) and phase (which message is shown). */
typedef struct BannerState {
    /* 0x00 */ f32 fromX;
    /* 0x04 */ f32 fromY;
    /* 0x08 */ u8 unk_08[0x8];
    /* 0x10 */ f32 toX;
    /* 0x14 */ f32 toY;
    /* 0x18 */ s32 slideStepCount;
    /* 0x1C */ s32 fadeLevel;
    /* 0x20 */ s32 enabled;
    /* 0x24 */ s8 iconNumber;
    /* 0x25 */ s8 phase;
} BannerState;

extern unsigned char x3_gBannerStateArea[];

#define gBannerState (*(BannerState *)&x3_gBannerStateArea)

/* Clears the whole banner state: both endpoints, the slide and fade counters, the enabled flag, the phase
 * and the icon number. */
void x3_bannerStateClear(void) {
    gBannerState.fromX = 0;
    gBannerState.fromY = 0;
    gBannerState.slideStepCount = 0;
    gBannerState.fadeLevel = 0;
    gBannerState.enabled = 0;
    gBannerState.phase = 0;
    gBannerState.iconNumber = 0;
}

/* Starts the banner: enables it and restarts its slide step and fade counters. */
void x3_bannerStart(void) {
    gBannerState.slideStepCount = 0;
    gBannerState.fadeLevel = 0;
    gBannerState.enabled = 1;
}

/* Stops the banner: slide step and fade go to zero and enabled is cleared. */
void x3_bannerStop(void) {
    gBannerState.slideStepCount = 0;
    gBannerState.fadeLevel = 0;
    gBannerState.enabled = 0;
}

/* Stores sceneStage as the banner phase: 0 shows message 74, anything else message 75. */
void x3_bannerSetPhase(s8 sceneStage) {
    gBannerState.phase = sceneStage;
}

/* Stores sceneLinkSetting as the banner icon number (the glyph drawn is 0x35 + this number). */
void x3_bannerSetIcon(s8 sceneLinkSetting) {
    gBannerState.iconNumber = sceneLinkSetting;
}

/* Banner slide: while enabled, slideStepCount counts up; for the first 4 steps the endpoints move toward the
 * positions in gBannerPositionTable, and the link disables itself after 0x1F steps. */
extern s32 x3_gBannerPositionTable[8];

void x3_bannerSlideUpdate(void) {
    s32 slideStep;
    s32 columnOffset;

    if (gBannerState.enabled == 0) {
        return;
    }
    slideStep = gBannerState.slideStepCount + 1;
    gBannerState.slideStepCount = slideStep;
    if (slideStep < 5) {
        gBannerState.fadeLevel = slideStep << 5;
        columnOffset = (4 - slideStep) * 10;
        gBannerState.fromX = (f32)(x3_gBannerPositionTable[0] + columnOffset);
        gBannerState.toX = (f32)(x3_gBannerPositionTable[2] + columnOffset);
        gBannerState.fromY = (f32)x3_gBannerPositionTable[1];
        gBannerState.toY = (f32)x3_gBannerPositionTable[3];
    }
    if (gBannerState.slideStepCount >= 0x1F) {
        gBannerState.enabled = 0;
        return;
    }
}

typedef long long s64;

void x3_njPlaneInit(NjPlane *plane);
void x3_njPlaneSetOffset(NjPlane *plane, f32 x, f32 y);
void x3_njPlaneSetMode(NjPlane *plane, s32 mode);
void x3_njPlaneSetTintWord(NjPlane *plane, u64 value);
void x3_njPlaneDrawGlyph(NjPlane *plane, s32 id, s32 flags);
const char *x3_stringTableGet(s32 id);
void x3_fontQueueRectTwoColors(u16 *rect, s32 x, s32 y, s32 color);

typedef struct BannerFrame {
    NjTextRecord record;
    NjPlane plane;
    u8 planeMatrix[0x40];
    u16 rect[4];
} BannerFrame;

/* Scene x to the screen x of a banner rect: 16 units per pixel plus the 0x6FF8 origin. */
static __inline__ s32 bannerScreenX(s32 x) {
    return x * 16 + 0x6FF8;
}

/* Scene y to the screen y of a banner rect: 16 units per pixel plus the 0x71F8 origin. */
static __inline__ s32 bannerScreenY(s32 y) {
    y <<= 4;
    y += 0x71F8;
    return y;
}

/* Draws the banner while enabled: two font rects and a GS packet built from the link state; returns 0
 * when the link is disabled, else the packet submit result. */
s32 x3_bannerDraw(void) {
    BannerFrame frame;
    s32 drawStatus;
    s32 halfFadeWord;

    drawStatus = gBannerState.enabled;
    /* kept: the do/while(0) with break keeps the early-exit order. */
    do {
        int savedAnchor;

        if (drawStatus == 0) {
            break;
        }
        savedAnchor = x3_frame_anchor();
        x3_frame_anchor_set(ZR_ANCHOR_RIGHT);
        x3_njPlaneInit(&frame.plane);
        x3_njPlaneSetOffset(&frame.plane, gBannerState.fromX + 10.0f, gBannerState.fromY);
        x3_njPlaneSetMode(&frame.plane, 2);
        x3_njPlaneSetTintWord(&frame.plane, ((s64)gBannerState.fadeLevel << 0x18) | 0x545934);
        halfFadeWord = (gBannerState.fadeLevel / 2) << 0x18;
        frame.rect[1] = bannerScreenY((s32)gBannerState.toY);
        frame.rect[0] = bannerScreenX((s32)gBannerState.toX);
        frame.rect[2] = bannerScreenX((s32)gBannerState.toX + 64);
        frame.rect[3] = bannerScreenY((u16)x3_gBannerPositionTable[5] + (s32)gBannerState.toY);
        x3_fontQueueRectTwoColors(frame.rect, 0, halfFadeWord, 0x101);
        frame.rect[0] = bannerScreenX((s32)gBannerState.toX + 64);
        frame.rect[2] = bannerScreenX((u16)x3_gBannerPositionTable[4] + (s32)gBannerState.toX);
        x3_fontQueueRectTwoColors(frame.rect, halfFadeWord, halfFadeWord, 0x101);
        frame.record.tint[0] = 45.0f;
        frame.record.tint[1] = 46.0f;
        frame.record.tint[2] = 86.0f;
        frame.record.level = (f32)gBannerState.fadeLevel;
        frame.record.x = (s32)gBannerState.fromX;
        frame.record.y = (s32)gBannerState.fromY;
        frame.record.fontSize = 18;
        frame.record.planeMode = 0;
        if (gBannerState.phase == 0) {
            frame.record.text = x3_stringTableGet(74);
        } else {
            frame.record.text = x3_stringTableGet(75);
        }
        x3_njPlaneDrawGlyph(&frame.plane, gBannerState.iconNumber + 0x35, 0);
        x3_njPlaneDrawTextRecordRight(&frame.record);
        x3_frame_anchor_set(savedAnchor);
        drawStatus = 1;
    } while (0);
    return drawStatus;
}

/* The table of the HUD texts. The read of its file clears up to the end of the file's last sector, as the original's
 * read of whole sectors wrote it (there over the layout slot records that follow, which are set later), so the buffer
 * holds a whole sector. */
static unsigned char gHudTextTable[2048];
void x3_xcBlockClear(void *block);

/* Loads the HUD text table: submits the load command (resource key 0x09000005) into gHudTextTable and waits for the
 * read. */
void x3_hudTextLoad(void) {
    XcLoadCommand packet;

    x3_xcBlockClear(&packet);
    packet.key = 0x09000005;
    packet.buffer = gHudTextTable;
    x3_xcLoadFile(&packet);
    x3_xglCdWaitQueueDrain(0, 0, 0);
}

s32 x3_tableGetWord(const void *table, s32 index);
const char *x3_tableResolveEntry(const void *table, s32 index);

/* Looks up the HUD text of key: finds it in the subtable that word 1 of gHudTextTable points to. */
const char *x3_hudTextLookup(s32 key) {
    s32 subtableOffset;
    subtableOffset = x3_tableGetWord(gHudTextTable, 1);
    return x3_tableResolveEntry(&gHudTextTable[subtableOffset], key);
}

/* Stores x, y and z in the first three floats of vector. */
void x3_vecSetXYZ(f32 *vector, f32 x, f32 y, f32 z) {
    vector[0] = x;
    vector[1] = y;
    vector[2] = z;
}

typedef struct VectorTriple {
    Vector4 vectors[3];
} VectorTriple;

/* Not a banner function: copies three vectors into dstVectors; the copy goes through a local array, which decides the
 * emitted stores. */
void x3_vectorTripleCopy(VectorTriple *dstVectors, Vector4 *firstVector, Vector4 *secondVector, Vector4 *thirdVector) {
    VectorTriple vectors;

    vectors.vectors[0] = *firstVector;
    {
        Vector4 *secondVectorSlot = &vectors.vectors[1];

        *secondVectorSlot = *secondVector;
    }
    /* kept: the empty do/while(0) between the two copies decides the emitted order. */
    do {
    } while (0);
    {
        Vector4 *thirdVectorSlot = &vectors.vectors[2];

        *thirdVectorSlot = *thirdVector;
    }
    dstVectors->vectors[0] = vectors.vectors[0];
    dstVectors->vectors[1] = vectors.vectors[1];
    dstVectors->vectors[2] = vectors.vectors[2];
}

/* .data: gBannerPositionTable holds the banner positions read above; gFallbackBubbleOffsets is read by
 * targetPanelLayout (another TU). */
s32 x3_gBannerPositionTable[8] = {462, 200, 296, 200, 216, 22, 0, 0};

f32 x3_gFallbackBubbleOffsets[4] = {0.0f, -70.0f, 0.0f, 0.0f};