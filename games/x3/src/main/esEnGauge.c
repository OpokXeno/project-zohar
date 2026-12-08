#include "common.h"
#include "main/keyGuide.h"
#include "main/njPlane.h"
#include "main/njString.h"
#include "shared.h"
#include "gs.h"
#include "main/xgl_direct_queue.h"

#include "main/selectPanel.h"
#include "x3_nj_draw.h"

/* One plane of the EN gauge: the NjPlane record, then the tail every plane object has (the stride is 0xC0). */
typedef struct GaugePlaneSlot {
    NjPlane plane;
    unsigned char unmodeled_80[0x40];
} GaugePlaneSlot;

/* The EN gauge of the E.S. battle HUD. The original kept it inside the block of main globals, the plane and string
 * records at fixed offsets. The port owns it here, with the real record types (the strings are larger than the
 * original's 0x100 bytes). The queue holds at most 20 rows and the cursor row, so the arrays have 21 entries (the
 * original's row planes overlapped the row names when the queue was full). */
struct EsGaugeBlock {
    float gaugeX;
    float gaugeY;
    NjString unusedTitle;
    NjString unusedSubtitle;
    GaugePlaneSlot costEndPlane;
    GaugePlaneSlot rowPlanes[21];
    NjString rowNames[21];
    int gaugeMode;
    int esCommandCount;
    int rowTickY[21];
    int spanCurrentY;
    int spanQueuedY;
    int spanCursorY;
    int queuedCostTotal;
    int cursorFadeFrames;
    int gaugeOpacity;
    int currentEn;
    int maxEn;
    int cursorCost;
    const char *cursorName;
    int queuePosition;
    int rowCost[21];
    const char *rowName[21];
};

static struct EsGaugeBlock x3_gEsGauge;

typedef int s32;

#include "main/hudSequence.h"


#include "main/esEnGauge.h"
#include "main/damageNumbers.h"
#include "main/xglFontDraw.h"
#include "main/xglFontQueue.h"
#include "main/hudSceneCalls.h"

extern s32 x3_gEsEnGaugeQueuePositionAtSetup;
/* The scene link cache of sceneEntryLayout.c: a button mask and a text for each of the two key guide entries. */
typedef struct SceneLinkCache {
    s32 firstButtons;
    const char *firstText;
    s32 secondButtons;
    const char *secondText;
} SceneLinkCache;

extern SceneLinkCache x3_gSceneLinkCache;
void x3_keyGuideClearEntries(void);

/* Copies an E.S. battle setup request (current and maximum EN, mode, queue position, command count, the 22 name and
 * cost pairs) into the EN gauge block. When the queue position goes from zero to non-zero it registers the key guide
 * entries of the command queue, and when it goes back to zero it registers the single-entry guide. */
void x3_esEnGaugeSetup(EsGaugeRequest *request) {
    int rowIndex;
    const char *cursorNameInit;
    int currentEn;
    int cost;
    const char *name;
    int gaugeModeInit;

    x3_gEsGauge.queuePosition = 0;
    x3_gEsGauge.esCommandCount = 0;
    cursorNameInit = request->pairs[20].name;
    currentEn = request->currentEn;
    x3_gEsGauge.cursorName = cursorNameInit;
    x3_gEsGauge.currentEn = currentEn;
    x3_gEsGauge.maxEn = request->maxEn;
    x3_gEsGauge.queuePosition = request->queuePosition;
    x3_gEsGauge.cursorCost = request->pairs[20].cost;
    memset(x3_gEsGauge.rowCost, 0, sizeof(x3_gEsGauge.rowCost));
    memset(x3_gEsGauge.rowName, 0, sizeof(x3_gEsGauge.rowName));
    for (rowIndex = 0; rowIndex < x3_gEsGauge.queuePosition; rowIndex++) {
        x3_gEsGauge.rowCost[rowIndex] = 0;
        cost = request->pairs[rowIndex].cost;
        name = request->pairs[rowIndex].name;
        x3_gEsGauge.rowCost[rowIndex] = cost;
        x3_gEsGauge.rowName[rowIndex] = name;
    }
    gaugeModeInit = request->mode;
    x3_gEsGauge.esCommandCount = request->esCommandCount;
    x3_gEsGauge.gaugeMode = gaugeModeInit;
    if (x3_gEsEnGaugeQueuePositionAtSetup == 0 && x3_gEsGauge.queuePosition > 0) {
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry(x3_gSceneLinkCache.firstButtons, x3_gSceneLinkCache.firstText);
        x3_keyGuideAddEntry(x3_gSceneLinkCache.secondButtons, x3_gSceneLinkCache.secondText);
        x3_keyGuideCommit();
    } else if (x3_gEsEnGaugeQueuePositionAtSetup > 0 && x3_gEsGauge.queuePosition == 0) {
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry(x3_gSceneLinkCache.secondButtons, x3_gSceneLinkCache.secondText);
        x3_keyGuideCommit();
    }
    x3_gEsEnGaugeQueuePositionAtSetup = x3_gEsGauge.queuePosition;
}

typedef float f32;

typedef unsigned char u8;

/* The publish mask word: 0xFFFF while publishing is enabled. The original kept it inside a 32-byte block shared with
 * the pending counter and the published count. */
#define gPublishMask x3_gMainGlobals[0].sequenceEnable

/* Sets the word at gPublishMaskStorage to 0xFFFF when publishEnabled is non-zero, otherwise to 0 (the role of the word
 * is not visible in the code). */
void x3_publishMaskSet(s32 publishEnabled) {
    if (publishEnabled != 0) {
        gPublishMask = 0xFFFF;
        return;
    }
    gPublishMask = 0;
}

/* Sets or clears HUD layer flag 0x0001 (the ticks of the mode B pack, the command list) of the E.S. battle HUD layer
 * flags (hudLayerFlags). */
void x3_esHudSetCommandListLayer(s32 enable) {
    if (enable != 0) {
        x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags | 1;
        return;
    }
    x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags & 0xFFFE;
}

/* Sets or clears one HUD layer flag group (the four unit panels) of the E.S. battle HUD layer flags (hudLayerFlags):
 * flagGroup 1, 2, 3 and 5 are the single bits 0x0200, 0x0400, 0x0800 and 0x1000; group 4 is the three bits 0x0E00. */
void x3_esHudSetUnitPanelLayer(s32 flagGroup, s32 enable) {
    if (flagGroup == 4) {
        if (enable != 0) {
            x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags | 0xE00;
            return;
        }
        x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags & 0xF1FF;
        return;
    }
    if (flagGroup == 1) {
        if (enable != 0) {
            x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags | 0x200;
            return;
        }
        x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags & 0xFDFF;
        return;
    }
    if (flagGroup == 2) {
        if (enable != 0) {
            x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags | 0x400;
            return;
        }
        x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags & 0xFBFF;
        return;
    }
    if (flagGroup == 3) {
        if (enable != 0) {
            x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags | 0x800;
            return;
        }
        x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags & 0xF7FF;
        return;
    }
    if (flagGroup != 5) {
        return;
    }
    if (enable != 0) {
        x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags | 0x1000;
        return;
    }
    x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags & 0xEFFF;
}

/* Sets or clears HUD layer flag 0x0002 (the EN gauge) of the E.S. battle HUD layer flags (hudLayerFlags). */
void x3_esHudSetGaugeLayer(s32 enable) {
    if (enable != 0) {
        x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags | 2;
        return;
    }
    x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags & 0xFFFD;
}

/* Sets or clears HUD layer flag 0x0008 (the counter box) of the E.S. battle HUD layer flags (hudLayerFlags). */
void x3_esHudSetCounterBoxLayer(s32 enable) {
    if (enable != 0) {
        x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags | 8;
        return;
    }
    x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags & 0xFFF7;
}


/* Sets or clears HUD layer flag 0x0010 (the effect pool planes). Clearing also clears the reticles (reticleAssignActor
 * with 0). The original returned the new flag word or the result of that call, which no caller reads. */
void x3_esHudSetEffectPoolLayer(s32 enable) {
    if (enable != 0) {
        x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags | 0x10;
        return;
    }
    x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags & 0xFFEF;
    x3_reticleAssignActor(0);
}

/* Sets or clears HUD layer flag 0x0020 (the scene groups) of the E.S. battle HUD layer flags (hudLayerFlags). */
void x3_esHudSetSceneGroupsLayer(s32 enable) {
    if (enable != 0) {
        x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags | 0x20;
        return;
    }
    x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags & 0xFFDF;
}

/* Sets or clears HUD layer flag 0x0040 (the key guide) of the E.S. battle HUD layer flags (hudLayerFlags). */
void x3_esHudSetKeyGuideLayer(s32 enable) {
    if (enable != 0) {
        x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags | 0x40;
        return;
    }
    x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags & 0xFFBF;
}

/* Sets or clears HUD layer flag 0x2000 (the caption box that layoutDrawCaptionBox draws). */
void x3_esHudSetCaptionBoxLayer(s32 enable) {
    if (enable != 0) {
        x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags | 0x2000;
        return;
    }
    x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags & 0xDFFF;
}

/* Sets or clears HUD layer flag 0x0080 (the sheet frame) of the E.S. battle HUD layer flags (hudLayerFlags). */
void x3_esHudSetSheetFrameLayer(s32 enable) {
    if (enable != 0) {
        x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags | 0x80;
        return;
    }
    x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags & 0xFF7F;
}

/* Sets or clears HUD layer flag 0x0100 (the damage numbers). Clearing also resets the damage numbers. The original
 * returned the new flag word or the result of that call, which no caller reads. */
void x3_esHudSetDamageNumbersLayer(s32 enable) {
    if (enable != 0) {
        x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags | 0x100;
        return;
    }
    x3_gMainGlobals[0].sequenceFlags = x3_gMainGlobals[0].sequenceFlags & 0xFEFF;
    x3_damageNumbersReset();
}

void x3_slotUsedFlagSet(s32 slotId, s32 used);

/* Marks slot usedSlotId as used through slotUsedFlagSet (called by the event viewer and robo menu code). */
void x3_slotMarkUsed(s32 usedSlotId) {
    x3_slotUsedFlagSet(usedSlotId, 1);
}

/* Clears the used flag of the twelve slots. */
void x3_slotUsedFlagsClearAll(void) {
    s32 slotId;

    for (slotId = 0; slotId < 12; slotId++) {
        x3_slotUsedFlagSet(slotId, 0);
    }
}

#define gPublishedCount x3_gMainGlobals[0].counterValue

/* Stores the published count word (gPublishedCountStorage). */
void x3_publishedCountSet(s32 newPublishedCount) {
    gPublishedCount = newPublishedCount;
}

static float gEsEnGaugeGlowLevel;
extern float x3_gEsEnGaugePhase;
float x3_xglSin(float angle);
double fptodp(float value);
float dptofp(double value);

void x3_njPlaneInit(NjPlane *element);
void x3_njPlaneSetOffset(NjPlane *element, float x, float y);
void x3_njPlaneSetSize(NjPlane *element, float scale, float y);
void x3_njPlaneSetLevel(NjPlane *element, float value);
void x3_njPlaneSetMode(NjPlane *element, int count);
void x3_njPlaneSubmitGsRecords(NjPlane *element);

/* Draws the pulsing glow of the EN gauge: gEsEnGaugeGlowLevel comes from the sine of the gauge phase through dpadd;
 * when the span between the queued and cursor EN is not negative, eight additive planes (a ring of offsets around the
 * span) are placed at the gauge column and submitted. */
void x3_esEnGaugeDrawGlow(void) {
    GaugePlaneSlot planes[8];
    float spanLength;
    int planeIndex;

    gEsEnGaugeGlowLevel = dptofp(dpadd(fptodp(x3_xglSin(x3_gEsEnGaugePhase)), 1.5)) * 8.0f;
    spanLength = x3_gEsGauge.spanCursorY - x3_gEsGauge.spanQueuedY;
    if (!(spanLength < 0.0f)) {
        for (planeIndex = 0; planeIndex < 8; planeIndex++) {
            x3_njPlaneInit(&planes[planeIndex].plane);
            x3_njPlaneSetTint(&planes[planeIndex].plane, 89.0f, 232.0f, 209.0f);
            x3_njPlaneSetLevel(&planes[planeIndex].plane, gEsEnGaugeGlowLevel);
            x3_njPlaneSetMode(&planes[planeIndex].plane, 32);
            x3_njPlaneSetSize(&planes[planeIndex].plane, 6.0f, spanLength);
        }
        x3_njPlaneSetOffset(&planes[0].plane, x3_gEsGauge.gaugeX + 17.0f - 2.0f, x3_gEsGauge.spanQueuedY);
        x3_njPlaneSetOffset(&planes[1].plane, x3_gEsGauge.gaugeX + 17.0f, x3_gEsGauge.spanQueuedY - 2);
        x3_njPlaneSetOffset(&planes[2].plane, x3_gEsGauge.gaugeX + 17.0f + 2.0f, x3_gEsGauge.spanQueuedY);
        x3_njPlaneSetOffset(&planes[3].plane, x3_gEsGauge.gaugeX + 17.0f, x3_gEsGauge.spanQueuedY + 2);
        x3_njPlaneSetOffset(&planes[4].plane, x3_gEsGauge.gaugeX + 17.0f - 1.0f, x3_gEsGauge.spanQueuedY - 1);
        x3_njPlaneSetOffset(&planes[5].plane, x3_gEsGauge.gaugeX + 17.0f + 1.0f, x3_gEsGauge.spanQueuedY - 1);
        x3_njPlaneSetOffset(&planes[6].plane, x3_gEsGauge.gaugeX + 17.0f + 1.0f, x3_gEsGauge.spanQueuedY + 1);
        x3_njPlaneSetOffset(&planes[7].plane, x3_gEsGauge.gaugeX + 17.0f - 1.0f, x3_gEsGauge.spanQueuedY + 1);
        for (planeIndex = 0; planeIndex < 8; planeIndex++) {
            x3_njPlaneSubmitGsRecords(&planes[planeIndex].plane);
        }
    }
}

extern s32 x3_gLayoutPointTable[];
void x3_njStringReset(NjString *string);

/* Resets the whole EN gauge block, sets both EN values to 999, then sets up its two unused title strings, the cost-end
 * plane and the twenty row planes and name strings. */
void x3_esEnGaugeInit(void) {
    s32 recordIndex;

    memset(&x3_gEsGauge, 0, sizeof(x3_gEsGauge));
    x3_gEsGauge.currentEn = 999;
    x3_gEsGauge.maxEn = 999;
    x3_gEsGauge.gaugeX = (f32)x3_gLayoutPointTable[0];
    x3_gEsGauge.gaugeY = (f32)x3_gLayoutPointTable[1];
    x3_njStringReset(&x3_gEsGauge.unusedTitle);
    x3_njStringSetColor(&x3_gEsGauge.unusedTitle, 186, 247, 236);
    x3_njStringSetZoom(&x3_gEsGauge.unusedTitle, 13, 14);
    x3_njStringSetFlags(&x3_gEsGauge.unusedTitle, 524);
    x3_njStringReset(&x3_gEsGauge.unusedSubtitle);
    x3_njStringSetColor(&x3_gEsGauge.unusedSubtitle, 186, 247, 236);
    x3_njStringSetZoom(&x3_gEsGauge.unusedSubtitle, 13, 14);
    x3_njStringSetFlags(&x3_gEsGauge.unusedSubtitle, 12);
    x3_njPlaneInit(&x3_gEsGauge.costEndPlane.plane);
    x3_njPlaneSetMode(&x3_gEsGauge.costEndPlane.plane, 34);
    for (recordIndex = 0; recordIndex < 20; recordIndex++) {
        x3_njPlaneInit(&x3_gEsGauge.rowPlanes[recordIndex].plane);
        x3_njPlaneSetTint(&x3_gEsGauge.rowPlanes[recordIndex].plane, 128.0f, 128.0f, 128.0f);
        x3_njPlaneSetLevel(&x3_gEsGauge.rowPlanes[recordIndex].plane, 128.0f);
        x3_njPlaneSetMode(&x3_gEsGauge.rowPlanes[recordIndex].plane, 2);
        x3_njStringReset(&x3_gEsGauge.rowNames[recordIndex]);
        x3_njStringSetColor(&x3_gEsGauge.rowNames[recordIndex], 186, 247, 236);
        x3_njStringSetZoom(&x3_gEsGauge.rowNames[recordIndex], 15, 15);
        x3_njStringSetFlags(&x3_gEsGauge.rowNames[recordIndex], 2060);
    }
    x3_gEsGauge.gaugeOpacity = 0;
}

/* Re-initialises the unused titles, the cost-end plane, the row planes and the row name strings without clearing the
 * block, and zeroes the opacity, the fade frames and the gauge mode. */
void x3_esEnGaugeResetStrings(void) {
    s32 recordIndex;

    x3_gEsGauge.gaugeX = (f32)x3_gLayoutPointTable[0];
    x3_gEsGauge.gaugeY = (f32)x3_gLayoutPointTable[1];
    x3_njStringReset(&x3_gEsGauge.unusedTitle);
    x3_njStringSetColor(&x3_gEsGauge.unusedTitle, 186, 247, 236);
    x3_njStringSetZoom(&x3_gEsGauge.unusedTitle, 13, 14);
    x3_njStringSetFlags(&x3_gEsGauge.unusedTitle, 524);
    x3_njStringReset(&x3_gEsGauge.unusedSubtitle);
    x3_njStringSetColor(&x3_gEsGauge.unusedSubtitle, 186, 247, 236);
    x3_njStringSetZoom(&x3_gEsGauge.unusedSubtitle, 13, 14);
    x3_njStringSetFlags(&x3_gEsGauge.unusedSubtitle, 12);
    x3_njPlaneInit(&x3_gEsGauge.costEndPlane.plane);
    x3_njPlaneSetMode(&x3_gEsGauge.costEndPlane.plane, 34);
    for (recordIndex = 0; recordIndex < 20; recordIndex++) {
        x3_njPlaneInit(&x3_gEsGauge.rowPlanes[recordIndex].plane);
        x3_njPlaneSetTint(&x3_gEsGauge.rowPlanes[recordIndex].plane, 128.0f, 128.0f, 128.0f);
        x3_njPlaneSetLevel(&x3_gEsGauge.rowPlanes[recordIndex].plane, 128.0f);
        x3_njPlaneSetMode(&x3_gEsGauge.rowPlanes[recordIndex].plane, 2);
        x3_njStringReset(&x3_gEsGauge.rowNames[recordIndex]);
        x3_njStringSetColor(&x3_gEsGauge.rowNames[recordIndex], 186, 247, 236);
        x3_njStringSetZoom(&x3_gEsGauge.rowNames[recordIndex], 15, 15);
        x3_njStringSetFlags(&x3_gEsGauge.rowNames[recordIndex], 2060);
    }
    x3_gEsGauge.gaugeOpacity = 0;
    x3_gEsGauge.cursorFadeFrames = 0;
    x3_gEsGauge.gaugeMode = 0;
}

typedef struct PlaneOrigin {
    float x;
    float y;
} PlaneOrigin;

/* Stores the top left corner (x, y) of the EN gauge that the drawing functions offset from. */
void x3_esEnGaugeSetOrigin(PlaneOrigin origin) {
    x3_gEsGauge.gaugeX = origin.x;
    x3_gEsGauge.gaugeY = origin.y;
}

/* Stores value in the EN gauge opacity (gaugeOpacity of x3_gEsGauge), the cursor record value of
 * counterBoxFrameUpdate. */
void x3_recordWordSet(s32 value) {
    x3_gEsGauge.gaugeOpacity = value;
}

void x3_njStringSetTint(NjString *string, u64 rgba);
extern const char *x3_gPlaneRingStringCounterPrev;
extern s32 x3_gPlaneRingRowCountPrev;

/* Converts the EN values to screen y positions for the gauge in the current gaugeMode (0: spans only, 1: rows too),
 * then moves the cost-end plane and the row planes and name strings. */
void x3_esEnGaugeUpdateSpans(void) {
    s32 originX;
    s32 originY;
    s32 rowIndex;
    s32 gaugeBaseX;
    f32 gaugeBaseXFloat;
    s32 colorAlpha;
    s32 columnX[2];
    NjString *rowString;

    originX = (s32)x3_gEsGauge.gaugeX;
    originY = (s32)x3_gEsGauge.gaugeY;
    x3_gEsGauge.queuedCostTotal = 0;
    switch (x3_gEsGauge.gaugeMode) {
    case 0: x3_gEsGauge.spanQueuedY = originY + 198 - 166 * x3_gEsGauge.currentEn / x3_gEsGauge.maxEn; return;
    case 1:
        rowIndex = 0;
        x3_gEsGauge.spanQueuedY = originY + 198 - 166 * x3_gEsGauge.currentEn / x3_gEsGauge.maxEn;
        if (x3_gEsGauge.queuePosition > 0) {
            columnX[0] = originX + 37;
            columnX[1] = originX + 57;

            do {
                rowString = &x3_gEsGauge.rowNames[rowIndex];
                x3_gEsGauge.queuedCostTotal += x3_gEsGauge.rowCost[rowIndex];
                x3_gEsGauge.rowTickY[rowIndex] =
                    x3_gEsGauge.spanQueuedY + 166 * x3_gEsGauge.queuedCostTotal / x3_gEsGauge.maxEn;
                x3_njPlaneSetLevel(&x3_gEsGauge.rowPlanes[rowIndex].plane, 128.0f);
                x3_njStringSetTint(rowString, 0x80AC5B5A);
                x3_njPlaneSetOffset(&x3_gEsGauge.rowPlanes[rowIndex].plane, (f32)columnX[0],
                                 (f32)(x3_gEsGauge.rowTickY[rowIndex] - 10));
                x3_njStringSetPosition(rowString, (f32)columnX[1],
                                    (f32)(x3_gEsGauge.rowTickY[rowIndex] - 10));
                x3_njStringSetLineText(rowString, x3_gEsGauge.rowName[rowIndex]);
                rowIndex++;
            } while (rowIndex < x3_gEsGauge.queuePosition);
        }
        break;
    default: return;
    }
    {
        s32 oldDrawCount;

        x3_gEsGauge.spanCurrentY = originY + 198 - 166 * x3_gEsGauge.currentEn / x3_gEsGauge.maxEn;
        oldDrawCount = x3_gEsGauge.queuedCostTotal;
        x3_gEsGauge.spanQueuedY = originY + 198 - 166 * (x3_gEsGauge.currentEn - oldDrawCount) / x3_gEsGauge.maxEn;
        x3_gEsGauge.queuedCostTotal += x3_gEsGauge.cursorCost;
        x3_gEsGauge.spanCursorY = x3_gEsGauge.spanCurrentY + 166 * x3_gEsGauge.queuedCostTotal / x3_gEsGauge.maxEn;
    }
    if (x3_gEsGauge.cursorCost != 0) {
        gaugeBaseX = originX + 37;
        x3_gEsGauge.cursorFadeFrames = x3_gEsGauge.cursorFadeFrames + 1;
        if (x3_gEsGauge.cursorFadeFrames >= 31) {
            x3_gEsGauge.cursorFadeFrames = 30;
        }
        if ((x3_gPlaneRingStringCounterPrev == 0 && x3_gEsGauge.cursorName != 0) ||
            x3_gPlaneRingRowCountPrev != x3_gEsGauge.queuePosition) {
            x3_gEsGauge.cursorFadeFrames = 0;
        }
        gaugeBaseXFloat = (f32)gaugeBaseX;
        x3_njPlaneSetOffset(&x3_gEsGauge.costEndPlane.plane, gaugeBaseXFloat, (f32)(x3_gEsGauge.spanCursorY - 10));
        colorAlpha = 192 - 32 * x3_gEsGauge.cursorFadeFrames;
        if (colorAlpha > 128) {
            colorAlpha = 128;
        }
        x3_njPlaneSetLevel(&x3_gEsGauge.costEndPlane.plane, (f32)colorAlpha);
        if (x3_gEsGauge.cursorFadeFrames < 4) {
            gaugeBaseX += 5 * (4 - x3_gEsGauge.cursorFadeFrames);
        }
        x3_njPlaneSetLevel(&x3_gEsGauge.rowPlanes[x3_gEsGauge.queuePosition].plane,
                        (f32)(32 * x3_gEsGauge.cursorFadeFrames));
        colorAlpha = x3_gEsGauge.cursorFadeFrames << 4;
        if (colorAlpha > 128) {
            colorAlpha = 128;
        }
        x3_njStringSetTint(&x3_gEsGauge.rowNames[x3_gEsGauge.queuePosition],
                        ((u64)colorAlpha << 24) | 0x00808080);
        x3_njPlaneSetOffset(&x3_gEsGauge.rowPlanes[x3_gEsGauge.queuePosition].plane, gaugeBaseXFloat,
                         (f32)(x3_gEsGauge.spanCursorY - 10));
        x3_njStringSetPosition(&x3_gEsGauge.rowNames[x3_gEsGauge.queuePosition], (f32)(gaugeBaseX + 20),
                            (f32)(x3_gEsGauge.spanCursorY - 10));
        x3_njStringSetLineText(&x3_gEsGauge.rowNames[x3_gEsGauge.queuePosition], x3_gEsGauge.cursorName);
    }
    x3_gPlaneRingStringCounterPrev = x3_gEsGauge.cursorName;
    x3_gPlaneRingRowCountPrev = x3_gEsGauge.queuePosition;
}

s32 x3_xglFontGetDepthIndex(void);
s32 x3_xglFontGetStateMask(void);
void x3_esEnGaugeSubmitFrame(void);
void x3_esEnGaugeSubmitSpanSprite(void);
void x3_esEnGaugeSubmitRows(void);
void x3_xglFontSetDepthIndex(s32 index);
void x3_fontQueueColorState(s32 state);
const char *x3_hudTextLookup(s32 index);
void x3_njPlaneDrawGlyph(NjPlane *plane, s32 glyph, s32 mode);

/* Draws the whole EN gauge when layer bit 0x2 is set: the frame, the span (mode 0) or the rows and glow (mode 1), then
 * the label, the EN left after the queue and the maximum EN. */
void x3_esEnGaugeDraw(void) {
    GaugePlaneSlot cursorPlanes[2];
    unsigned short cursorPosition[2];
    s32 rawTextY;
    s32 colorIndex;
    s32 stateMask;
    s32 originX;
    s32 originY;
    f32 planeX;
    const char *titleEntry;

    colorIndex = x3_xglFontGetDepthIndex();
    stateMask = x3_xglFontGetStateMask();
    originX = (s32)x3_gEsGauge.gaugeX;
    originY = (s32)x3_gEsGauge.gaugeY;
    x3_esEnGaugeSubmitFrame();
    switch (x3_gEsGauge.gaugeMode) {
    case 0: x3_esEnGaugeSubmitSpanSprite(); break;
    case 1:
        x3_esEnGaugeSubmitRows();
        x3_esEnGaugeDrawGlow();
        break;
    }
    x3_njPlaneInit(&cursorPlanes[0].plane);
    x3_njPlaneSetMode(&cursorPlanes[0].plane, 2);
    planeX = (f32)(originX + 15);
    x3_njPlaneSetOffset(&cursorPlanes[0].plane, planeX, (f32)(originY + 18));
    x3_njPlaneSetLevel(&cursorPlanes[0].plane, (f32)x3_gEsGauge.gaugeOpacity);
    x3_njPlaneDrawGlyph(&cursorPlanes[0].plane, 40, 0);
    x3_njPlaneInit(&cursorPlanes[1].plane);
    x3_njPlaneSetMode(&cursorPlanes[1].plane, 2);
    x3_njPlaneSetOffset(&cursorPlanes[1].plane, planeX, (f32)(originY + 205));
    x3_njPlaneSetLevel(&cursorPlanes[1].plane, (f32)x3_gEsGauge.gaugeOpacity);
    x3_njPlaneDrawGlyph(&cursorPlanes[1].plane, 41, 0);
    rawTextY = ((2043 + originY) << 4) - 8;
    x3_fontQueueColorState(0x2D | (0x2E << 8) | (0x56 << 16) | (x3_gEsGauge.gaugeOpacity << 24));
    titleEntry = x3_hudTextLookup(3);
    x3_xglFontDrawStringScaled((((1805 + originX) << 4) - 8) & 0xFFF8, (((2047 + originY) << 4) - 8) & 0xFFF8, titleEntry,
                            13);
    originY = (unsigned short)rawTextY;
    x3_fontQueueColorState(0xC4 | (0xC4 << 8) | (0xC4 << 16) | (x3_gEsGauge.gaugeOpacity << 24));
    x3_xglFontDrawDigits((((1855 + originX) << 4) - 8) & 0xFFF8, originY,
                      x3_gEsGauge.currentEn - x3_gEsGauge.queuedCostTotal, 16);
    x3_xglFontDrawUnsignedNumber((((1870 + originX) << 4) - 8) & 0xFFF8, originY, x3_gEsGauge.maxEn, 16);
    cursorPosition[0] = (unsigned short)(((1857 + originX) << 4) - 8);
    cursorPosition[1] = rawTextY;
    x3_xglFontQueueCursorSprite(cursorPosition[0], originY, 16);
    x3_fontQueueColorState(stateMask);
    x3_xglFontSetDepthIndex(colorIndex);
}

/* Builds the gauge frame as a GS packet list (one PRIM/RGBAQ/XYZ group per shape, with the XYZ3 and XYZ2 address
 * registers) in the direct queue and submits it. */
void x3_esEnGaugeSubmitFrame(void) {
    X3NjBuilder builder;
    int originX;
    int originY;
    int alpha;

    originX = (int)x3_gEsGauge.gaugeX;
    originY = (int)x3_gEsGauge.gaugeY;
    x3_njb_init(&builder);
    /* register 8 (clamp) has no meaning for the draw service */
    x3_njb_scissor(&builder, 0, 0x1FF, 0, 0x1BF);
    x3_njb_test_word(&builder, 0x30003);
    originY = originY * 16;
    /* register 70 (colour clamp) has no meaning for the draw service */
    x3_njb_blend_word(&builder, 0x8000000044ULL);
    originX = originX * 16;
    alpha = x3_gEsGauge.gaugeOpacity;
    if (alpha >= 78) {
        alpha = 77;
    }
    x3_njb_end(&builder);
    x3_njb_begin(&builder, 4, 1);
    x3_njb_color(&builder, 14 | (38 << 8) | (34 << 16) | ((u32)(alpha) << 24));
    x3_njb_vertex_held(&builder, originX + 0x7000, originY + 0x7200, 0xFFFF00);
    x3_njb_vertex_held(&builder, originX + 0x7000, originY + 0x7310, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x70D0, originY + 0x72D0, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x70B0, originY + 0x73C0, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x71C0, originY + 0x72D0, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x71C0, originY + 0x73C0, 0xFFFF00);
    x3_njb_vertex_held(&builder, originX + 0x70B0, originY + 0x73C0, 0xFFFF00);
    x3_njb_vertex_held(&builder, originX + 0x71C0, originY + 0x73C0, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x70B0, originY + 0x7E90, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x71C0, originY + 0x7E90, 0xFFFF00);
    x3_njb_vertex_held(&builder, originX + 0x7000, originY + 0x7F40, 0xFFFF00);
    x3_njb_vertex_held(&builder, originX + 0x7000, originY + 0x8050, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x70B0, originY + 0x7E90, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x70D0, originY + 0x7F80, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x71C0, originY + 0x7E90, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x71C0, originY + 0x7F80, 0xFFFF00);
    alpha = x3_gEsGauge.gaugeOpacity;
    if (alpha >= 116) {
        alpha = 115;
    }
    x3_njb_end(&builder);
    x3_njb_begin(&builder, 2, 1);
    x3_njb_color(&builder, 89 | (232 << 8) | (209 << 16) | ((u32)(alpha) << 24));
    x3_njb_vertex_held(&builder, originX + 0x7000, originY + 0x7200, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x70D0, originY + 0x72D0, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x71C0, originY + 0x72D0, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x71C0, originY + 0x7F80, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x70D0, originY + 0x7F80, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x7000, originY + 0x8050, 0xFFFF00);
    x3_njb_vertex_held(&builder, originX + 0x7000, originY + 0x7310, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x70B0, originY + 0x73C0, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x70B0, originY + 0x7E90, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x7000, originY + 0x7F40, 0xFFFF00);
    x3_njb_vertex_held(&builder, originX + 0x70B0, originY + 0x73C0, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x71C0, originY + 0x73C0, 0xFFFF00);
    x3_njb_vertex_held(&builder, originX + 0x70B0, originY + 0x7E90, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x71C0, originY + 0x7E90, 0xFFFF00);
    x3_njb_vertex_held(&builder, originX + 0x7000, originY + 0x81B0, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x70D0, originY + 0x80E0, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x7710, originY + 0x80E0, 0xFFFF00);
    alpha = x3_gEsGauge.gaugeOpacity;
    if (alpha >= 129) {
        alpha = 128;
    }
    x3_njb_end(&builder);
    x3_njb_begin(&builder, 6, 1);
    x3_njb_color(&builder, 0 | (0 << 8) | (0 << 16) | ((u32)(alpha) << 24));
    x3_njb_vertex_held(&builder, originX + 0x7100, originY + 0x73D0, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x7180, originY + 0x7E80, 0xFFFF00);
    x3_njb_end(&builder);
    x3_njb_begin(&builder, 6, 1);
    x3_njb_color(&builder, 72 | (72 << 8) | (72 << 16) | ((u32)(alpha) << 24));
    x3_njb_vertex_held(&builder, originX + 0x7110, originY + 0x7400, 0xFFFF00);
    x3_njb_vertex(&builder, originX + 0x7170, originY + 0x7E60, 0xFFFF00);
    x3_njb_end(&builder);
}

/* Builds the packet of the filled EN span of mode 0, a sprite (PRIM, RGBAQ, two XYZ) into the direct queue and submits
 * it. */
void x3_esEnGaugeSubmitSpanSprite(void) {
    X3NjBuilder builder;
    int originX;
    int originY;
    int alpha;
    int spanStart;

    originX = (int)x3_gEsGauge.gaugeX;
    originY = (int)x3_gEsGauge.gaugeY;
    alpha = x3_gEsGauge.gaugeOpacity;
    if (alpha > 128) {
        alpha = 128;
    }
    x3_njb_init(&builder);
    x3_njb_test_word(&builder, 0x30003);
    x3_njb_blend_word(&builder, 0x8000000044ULL);
    spanStart = x3_gEsGauge.spanQueuedY;
    x3_njb_end(&builder);
    x3_njb_begin(&builder, 6, 1);
    x3_njb_color(&builder, 89 | (232 << 8) | (209 << 16) | ((u32)(alpha) << 24));
    x3_njb_vertex_held(&builder, originX * 16 + 0x7110, spanStart * 16 + 0x7200, 0xFFFF00);
    x3_njb_vertex(&builder, originX * 16 + 0x7170, originY * 16 + 0x7E60, 0xFFFF00);
    x3_njb_end(&builder);
}

void x3_njStringDraw(NjString *string);

/* Builds the packets of the queued-cost span and the per-row ticks into the direct queue, submits them, then draws the
 * row markers and name strings and the cost-end marker. */
void x3_esEnGaugeSubmitRows(void) {
    X3NjBuilder builder;
    int originX;
    int originY;
    int index;
    int spanEnd;
    int levelY;

    originX = (int)x3_gEsGauge.gaugeX;
    originY = (int)x3_gEsGauge.gaugeY;
    x3_njb_init(&builder);
    x3_njb_test_word(&builder, 0x30003);
    x3_njb_blend_word(&builder, 0x8000000044ULL);
    spanEnd = x3_gEsGauge.spanCursorY;
    x3_njb_end(&builder);
    x3_njb_begin(&builder, 6, 1);
    x3_njb_color(&builder, 59 | (124 << 8) | (113 << 16) | ((u32)(128) << 24));
    x3_njb_vertex_held(&builder, originX * 16 + 0x7110, x3_gEsGauge.spanCurrentY * 16 + 0x7200, 0xFFFF00);
    x3_njb_vertex(&builder, originX * 16 + 0x7170, spanEnd * 16 + 0x7200, 0xFFFF00);
    if (x3_gEsGauge.cursorName != 0) {
        x3_gEsGauge.rowName[x3_gEsGauge.queuePosition] = x3_gEsGauge.cursorName;
    }
    /* The original stored spanEnd through a byte offset at the tick of the cursor row. */
    x3_gEsGauge.rowTickY[x3_gEsGauge.queuePosition] = spanEnd;
    x3_njb_end(&builder);
    x3_njb_begin(&builder, 6, 1);
    x3_njb_color(&builder, 89 | (232 << 8) | (209 << 16) | ((u32)(128) << 24));
    x3_njb_vertex_held(&builder, originX * 16 + 0x7110, x3_gEsGauge.spanCursorY * 16 + 0x7200, 0xFFFF00);
    x3_njb_vertex(&builder, originX * 16 + 0x7170, originY * 16 + 0x7E60, 0xFFFF00);
    for (index = 0; index < x3_gEsGauge.queuePosition; index++) {
        x3_njb_end(&builder);
        x3_njb_begin(&builder, 1, 1);
        x3_njb_color(&builder, 89 | (232 << 8) | (209 << 16) | ((u32)(128) << 24));
        levelY = x3_gEsGauge.rowTickY[index] * 16 + 0x7200;
        x3_njb_vertex_held(&builder, originX * 16 + 0x70D0, levelY, 0xFFFF00);
        x3_njb_vertex(&builder, originX * 16 + 0x7230, levelY, 0xFFFF00);
    }
    if (x3_gEsGauge.cursorCost != 0) {
        x3_njb_end(&builder);
        x3_njb_begin(&builder, 1, 1);
        x3_njb_color(&builder, 89 | (232 << 8) | (209 << 16) | ((u32)(128) << 24));
        x3_njb_vertex_held(&builder, originX * 16 + 0x70D0, x3_gEsGauge.spanCursorY * 16 + 0x7200, 0xFFFF00);
        x3_njb_vertex(&builder, originX * 16 + 0x7230, x3_gEsGauge.spanCursorY * 16 + 0x7200, 0xFFFF00);
    }
    x3_njb_end(&builder);
    for (index = 0; index < x3_gEsGauge.queuePosition; index++) {
        x3_njPlaneDrawGlyph(&x3_gEsGauge.rowPlanes[index].plane, 123, 0);
        x3_njStringDraw(&x3_gEsGauge.rowNames[index]);
    }
    if (x3_gEsGauge.cursorCost != 0) {
        x3_njPlaneDrawGlyph(&x3_gEsGauge.rowPlanes[x3_gEsGauge.queuePosition].plane, 126, 0);
        x3_njStringDraw(&x3_gEsGauge.rowNames[x3_gEsGauge.queuePosition]);
        if (x3_gEsGauge.cursorFadeFrames < 4) {
            x3_njPlaneDrawGlyph(&x3_gEsGauge.costEndPlane.plane, 126, 0);
        }
    }
}

/* .sdata: the three words the asm functions read and write through their symbols. */
s32 x3_gEsEnGaugeQueuePositionAtSetup = 0;

const char *x3_gPlaneRingStringCounterPrev = 0;

s32 x3_gPlaneRingRowCountPrev = 0;

/* .sbss, autobss: the uninitialized data of this file, in address order. */
float x3_gEsEnGaugePhase;


/* Points the reticles at actor: sets the colour set of all reticle records (reticleSetColourSet), then hands the actor
 * to them (reticleAssignActor). Twin of reticlePoint in boostGauge.c. */
void x3_esReticlePoint(struct XenoActor *actor, s32 colourSet) {
    x3_reticleSetColourSet(colourSet);
    x3_reticleAssignActor(actor);
}


/* Resets the scene groups (sceneSlotGroupsReset, defined in tu362.c), then the plane slots (damageNumbersReset,
 * tu369.c). */
void x3_hudResetSceneGroupsAndDamageNumbers(void) {
    x3_sceneSlotGroupsReset();
    x3_damageNumbersReset();
}

void x3_sceneCounterLimitReset(void);

/* Clears the effect pool counters through sceneCounterLimitReset (tu362.c): counter limit 8, resetCounter 0. */
void x3_effectPoolResetCounters(void) {
    x3_sceneCounterLimitReset();
}


/* Stores the leading run of non-zero slot values and clears every slot from the first zero slot on. */
void x3_valueTableStorePrefix(s32 *slotLevels) {
    s32 i;
    s32 runEnded;

    runEnded = 0;
    for (i = 0; i < 12; i++) {
        if (slotLevels[i] != 0 && runEnded == 0) {
            x3_sceneWordTableStore(i, slotLevels[i], 1);
            /* kept: the re-test of the stored slot decides the emitted order. */
            if (slotLevels[i] == 0) {
                x3_valueTableSet(i, 0);
            } else {
                x3_valueTableSet(i, 1);
            }
        } else {
            x3_sceneWordTableStore(i, 0, 1);
            runEnded = 1;
            x3_valueTableSet(i, 0);
        }
    }
}

extern s32 x3_gPendingCounterValue[];
void x3_counterSet(s32 counterValue);

/* Stores pendingCounterValue in word 0 of gPendingCounterValue, then passes it to counterSet. */
void x3_pendingValueCommit(s32 pendingCounterValue) {
    x3_gPendingCounterValue[0] = pendingCounterValue;
    x3_counterSet(pendingCounterValue);
}

/* Forwards its two arguments, unchanged, to valueTableSet (tu362.c). */
void x3_slotEntryClear(s32 slot, s32 kind) {
    x3_valueTableSet(slot, kind);
}

void x3_sceneRecordsFill(s32 *queuedValues, s32 queuedRecordCount);

/* Forwards its arguments, unchanged, to sceneRecordsFill (tu362.c). */
void x3_recordListFlush(s32 *records, s32 count) {
    x3_sceneRecordsFill(records, count);
}

void x3_hitReadoutStart(void);

/* Starts a new hit readout: calls hitReadoutStart (tu373.c), which shows the total row and restarts its counter. */
void x3_hitReadoutShowTotal(void) {
    x3_hitReadoutStart();
}


/* Submits a damage number (actor, amount, mark bits) in style 0 through damageNumberSubmit (tu369.c). */
void x3_damageNumberSubmitPlain(struct XenoActor *actor, s32 amount, s32 markMask) {
    x3_damageNumberSubmit(actor, amount, 0, markMask);
}

/* Submits a damage number (actor, amount, mark bits) in style 2 (teal) through damageNumberSubmit (tu369.c). */
void x3_damageNumberSubmitTeal(struct XenoActor *actor, s32 amount, s32 markMask) {
    x3_damageNumberSubmit(actor, amount, 2, markMask);
}

void x3_hitReadoutPairDigitsSet(s32 number, s32 secondNumber);

/* Feeds the pair row of the hit readout: the two numbers go to hitReadoutPairDigitsSet (tu373.c). */
void x3_hitReadoutSetPair(s32 number, s32 secondNumber) {
    x3_hitReadoutPairDigitsSet(number, secondNumber);
}

void x3_hitReadoutTotalDigitsSet(s32 number, s32 countValue, s8 layoutFlag, s32 colourKindValue);

/* Updates the hit readout in its E.S. layout: the arguments are the total, the count and the colour kind, passed to
 * hitReadoutTotalDigitsSet (tu373.c) with layout 1. */
void x3_hitReadoutSetTotal(s32 id, s32 submitValue, s32 submitFlags) {
    x3_hitReadoutTotalDigitsSet(id, submitValue, 1, submitFlags);
}

void x3_hitReadoutReset(void);

/* Hides the hit readout and clears its digits through hitReadoutReset. */
void x3_hitReadoutHide(void) {
    x3_hitReadoutReset();
}

void x3_damageMarkerARegisterActor(struct XenoActor *actor, s32 channelMask);

/* Forwards its arguments, unchanged, to damageMarkerARegisterActor (tu362.c). */
void x3_ownerModeRequest(struct XenoActor *actor, s32 channelMask) {
    x3_damageMarkerARegisterActor(actor, channelMask);
}

/* The pending counter value (word 0 of the original 32-byte block that also held the publish mask and count). */
s32 x3_gPendingCounterValue[1];
