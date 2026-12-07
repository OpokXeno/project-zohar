#include "common.h"
#include "main/keyGuide.h"
#include "main/njPlane.h"
#include "main/njString.h"
#include "shared.h"
#include "gs.h"
#include "main/xgl_direct_queue.h"

typedef enum RowNameEnum { ROW_NAME_MAX = 0x7FFFFFFF } RowNameEnum;

struct EsGaugeBlock {
    float gaugeX;
    float gaugeY;
    unsigned char unmodeled_0008[0x0010 - 0x0008];
    unsigned char unusedTitle[0x0100];
    unsigned char unusedSubtitle[0x0100];
    unsigned char costEndPlane[0x00C0];
    unsigned char rowPlanes[20][0x00C0];
    unsigned char rowNames[20][0x0100];
    int gaugeMode;
    int esCommandCount;
    int rowTickY[20];
    int spanCurrentY;
    int spanQueuedY;
    int spanCursorY;
    int queuedCostTotal;
    int cursorFadeFrames;
    int gaugeOpacity;
    int currentEn;
    int maxEn;
    int cursorCost;
    int cursorName;
    int queuePosition;
    int rowCost[20];
    RowNameEnum rowName[20];
    unsigned char unmodeled_26F4[0x5048 - 0x26F4];
    int hudLayerFlags;
};

typedef int s32;

extern struct EsGaugeBlock x3_gMainGlobals;

typedef struct SetupPair {
    int high;
    int low;
} SetupPair;

typedef struct EsGaugeRequest {
    int currentEn;
    int maxEn;
    int mode;
    int queuePosition;
    int esCommandCount;
    SetupPair pairs[22];
} EsGaugeRequest;

extern s32 x3_gEsEnGaugeQueuePositionAtSetup;
extern s32 x3_gSceneLinkCache[];
void x3_keyGuideClearEntries(void);

/* Copies an E.S. battle setup request (current and maximum EN, mode, queue position, command count, the 22 name and
 * cost pairs) into the EN gauge block. When the queue position goes from zero to non-zero it registers the key guide
 * entries of the command queue, and when it goes back to zero it registers the single-entry guide. */
void x3_esEnGaugeSetup(EsGaugeRequest *request) {
    int rowIndex;
    int cursorNameInit;
    int currentEn;
    int cost;
    int name;
    int gaugeModeInit;

    x3_gMainGlobals.queuePosition = 0;
    x3_gMainGlobals.esCommandCount = 0;
    cursorNameInit = request->pairs[20].high;
    currentEn = request->currentEn;
    x3_gMainGlobals.cursorName = cursorNameInit;
    x3_gMainGlobals.currentEn = currentEn;
    x3_gMainGlobals.maxEn = request->maxEn;
    x3_gMainGlobals.queuePosition = request->queuePosition;
    x3_gMainGlobals.cursorCost = request->pairs[20].low;
    memset(x3_gMainGlobals.rowCost, 0, 80);
    memset(x3_gMainGlobals.rowName, 0, 440);
    for (rowIndex = 0; rowIndex < x3_gMainGlobals.queuePosition; rowIndex++) {
        x3_gMainGlobals.rowCost[rowIndex] = 0;
        cost = request->pairs[rowIndex].low;
        name = request->pairs[rowIndex].high;
        x3_gMainGlobals.rowCost[rowIndex] = cost;
        x3_gMainGlobals.rowName[rowIndex] = name;
    }
    gaugeModeInit = request->mode;
    x3_gMainGlobals.esCommandCount = request->esCommandCount;
    x3_gMainGlobals.gaugeMode = gaugeModeInit;
    if (x3_gEsEnGaugeQueuePositionAtSetup == 0 && x3_gMainGlobals.queuePosition > 0) {
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry(x3_gSceneLinkCache[0], x3_gSceneLinkCache[1]);
        x3_keyGuideAddEntry(x3_gSceneLinkCache[2], x3_gSceneLinkCache[3]);
        x3_keyGuideCommit();
    } else if (x3_gEsEnGaugeQueuePositionAtSetup > 0 && x3_gMainGlobals.queuePosition == 0) {
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry(x3_gSceneLinkCache[2], x3_gSceneLinkCache[3]);
        x3_keyGuideCommit();
    }
    x3_gEsEnGaugeQueuePositionAtSetup = x3_gMainGlobals.queuePosition;
}

typedef float f32;

typedef unsigned char u8;

/* The word at gPublishMaskStorage (an unsized table in the original: kept unsized so the code keeps its addressing). */
#define gPublishMask (*(s32 *)gPublishMaskStorage)

extern unsigned char gPublishMaskStorage[];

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
        x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags | 1;
        return;
    }
    x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags & 0xFFFE;
}

/* Sets or clears one HUD layer flag group (the four unit panels) of the E.S. battle HUD layer flags (hudLayerFlags):
 * flagGroup 1, 2, 3 and 5 are the single bits 0x0200, 0x0400, 0x0800 and 0x1000; group 4 is the three bits 0x0E00. */
void x3_esHudSetUnitPanelLayer(s32 flagGroup, s32 enable) {
    if (flagGroup == 4) {
        if (enable != 0) {
            x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags | 0xE00;
            return;
        }
        x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags & 0xF1FF;
        return;
    }
    if (flagGroup == 1) {
        if (enable != 0) {
            x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags | 0x200;
            return;
        }
        x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags & 0xFDFF;
        return;
    }
    if (flagGroup == 2) {
        if (enable != 0) {
            x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags | 0x400;
            return;
        }
        x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags & 0xFBFF;
        return;
    }
    if (flagGroup == 3) {
        if (enable != 0) {
            x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags | 0x800;
            return;
        }
        x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags & 0xF7FF;
        return;
    }
    if (flagGroup != 5) {
        return;
    }
    if (enable != 0) {
        x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags | 0x1000;
        return;
    }
    x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags & 0xEFFF;
}

/* Sets or clears HUD layer flag 0x0002 (the EN gauge) of the E.S. battle HUD layer flags (hudLayerFlags). */
void x3_esHudSetGaugeLayer(s32 enable) {
    if (enable != 0) {
        x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags | 2;
        return;
    }
    x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags & 0xFFFD;
}

/* Sets or clears HUD layer flag 0x0008 (the counter box) of the E.S. battle HUD layer flags (hudLayerFlags). */
void x3_esHudSetCounterBoxLayer(s32 enable) {
    if (enable != 0) {
        x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags | 8;
        return;
    }
    x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags & 0xFFF7;
}

s32 x3_reticleAssignActor(s32 a0);

/* Sets or clears HUD layer flag 0x0010 (the effect pool planes). Setting returns the new flag word; clearing returns
 * the result of reticleAssignActor. */
s32 x3_esHudSetEffectPoolLayer(s32 enable) {
    s32 sequenceFlagWord;

    if (enable != 0) {
        sequenceFlagWord = x3_gMainGlobals.hudLayerFlags | 0x10;
        x3_gMainGlobals.hudLayerFlags = sequenceFlagWord;
        return sequenceFlagWord;
    }
    x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags & 0xFFEF;
    return x3_reticleAssignActor(enable);
}

/* Sets or clears HUD layer flag 0x0020 (the scene groups) of the E.S. battle HUD layer flags (hudLayerFlags). */
void x3_esHudSetSceneGroupsLayer(s32 enable) {
    if (enable != 0) {
        x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags | 0x20;
        return;
    }
    x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags & 0xFFDF;
}

/* Sets or clears HUD layer flag 0x0040 (the key guide) of the E.S. battle HUD layer flags (hudLayerFlags). */
void x3_esHudSetKeyGuideLayer(s32 enable) {
    if (enable != 0) {
        x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags | 0x40;
        return;
    }
    x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags & 0xFFBF;
}

/* Sets or clears HUD layer flag 0x0080 (the sheet frame) of the E.S. battle HUD layer flags (hudLayerFlags). */
void x3_esHudSetSheetFrameLayer(s32 enable) {
    if (enable != 0) {
        x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags | 0x80;
        return;
    }
    x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags & 0xFF7F;
}

s32 x3_damageNumbersReset(void);

/* Sets or clears HUD layer flag 0x0100 (the damage numbers). Setting returns the new flag word; clearing returns the
 * result of damageNumbersReset. */
s32 x3_esHudSetDamageNumbersLayer(s32 enable) {
    s32 sequenceFlagWord;

    if (enable != 0) {
        sequenceFlagWord = x3_gMainGlobals.hudLayerFlags | 0x100;
        x3_gMainGlobals.hudLayerFlags = sequenceFlagWord;
        return sequenceFlagWord;
    }
    x3_gMainGlobals.hudLayerFlags = x3_gMainGlobals.hudLayerFlags & 0xFEFF;
    return x3_damageNumbersReset();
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

#define gPublishedCount (*(s32 *)gPublishedCountStorage)

extern unsigned char gPublishedCountStorage[];

/* Stores the published count word (gPublishedCountStorage). */
void x3_publishedCountSet(s32 newPublishedCount) {
    gPublishedCount = newPublishedCount;
}

static float gEsEnGaugeGlowLevel;
extern float x3_gEsEnGaugePhase;
float x3_xglSin(float angle);
double fptodp(float value);
double dpAdd(double lhs, double rhs);
float dptofp(double value);

void x3_njPlaneInit(NjPlane *element);
void x3_njPlaneSetOffset(NjPlane *element, float x, float y);
void x3_njPlaneSetSize(NjPlane *element, float scale, float y);
void x3_njPlaneSetLevel(NjPlane *element, float value);
void x3_njPlaneSetMode(NjPlane *element, int count);
void x3_njPlaneSubmitGsRecords(NjPlane *element);

/* One plane of the EN gauge: the NjPlane record at +0x00, then 0x40 bytes this TU does not model (the stride is 0xC0).
 */
typedef struct GaugePlaneSlot {
    NjPlane plane;
    unsigned char unmodeled_80[0x40];
} GaugePlaneSlot;

/* Draws the pulsing glow of the EN gauge: gEsEnGaugeGlowLevel comes from the sine of the gauge phase through dpAdd;
 * when the span between the queued and cursor EN is not negative, eight additive planes (a ring of offsets around the
 * span) are placed at the gauge column and submitted. */
void x3_esEnGaugeDrawGlow(void) {
    GaugePlaneSlot planes[8];
    float spanLength;
    int planeIndex;

    gEsEnGaugeGlowLevel = dptofp(dpAdd(fptodp(x3_xglSin(x3_gEsEnGaugePhase)), 1.5)) * 8.0f;
    spanLength = x3_gMainGlobals.spanCursorY - x3_gMainGlobals.spanQueuedY;
    if (!(spanLength < 0.0f)) {
        for (planeIndex = 0; planeIndex < 8; planeIndex++) {
            x3_njPlaneInit(&planes[planeIndex].plane);
            x3_njPlaneSetTint(&planes[planeIndex].plane, 89.0f, 232.0f, 209.0f);
            x3_njPlaneSetLevel(&planes[planeIndex].plane, gEsEnGaugeGlowLevel);
            x3_njPlaneSetMode(&planes[planeIndex].plane, 32);
            x3_njPlaneSetSize(&planes[planeIndex].plane, 6.0f, spanLength);
        }
        x3_njPlaneSetOffset(&planes[0].plane, x3_gMainGlobals.gaugeX + 17.0f - 2.0f, x3_gMainGlobals.spanQueuedY);
        x3_njPlaneSetOffset(&planes[1].plane, x3_gMainGlobals.gaugeX + 17.0f, x3_gMainGlobals.spanQueuedY - 2);
        x3_njPlaneSetOffset(&planes[2].plane, x3_gMainGlobals.gaugeX + 17.0f + 2.0f, x3_gMainGlobals.spanQueuedY);
        x3_njPlaneSetOffset(&planes[3].plane, x3_gMainGlobals.gaugeX + 17.0f, x3_gMainGlobals.spanQueuedY + 2);
        x3_njPlaneSetOffset(&planes[4].plane, x3_gMainGlobals.gaugeX + 17.0f - 1.0f, x3_gMainGlobals.spanQueuedY - 1);
        x3_njPlaneSetOffset(&planes[5].plane, x3_gMainGlobals.gaugeX + 17.0f + 1.0f, x3_gMainGlobals.spanQueuedY - 1);
        x3_njPlaneSetOffset(&planes[6].plane, x3_gMainGlobals.gaugeX + 17.0f + 1.0f, x3_gMainGlobals.spanQueuedY + 1);
        x3_njPlaneSetOffset(&planes[7].plane, x3_gMainGlobals.gaugeX + 17.0f - 1.0f, x3_gMainGlobals.spanQueuedY + 1);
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

    memset(&x3_gMainGlobals, 0, 9984);
    x3_gMainGlobals.currentEn = 999;
    x3_gMainGlobals.maxEn = 999;
    x3_gMainGlobals.gaugeX = (f32)x3_gLayoutPointTable[0];
    x3_gMainGlobals.gaugeY = (f32)x3_gLayoutPointTable[1];
    x3_njStringReset((NjString *)x3_gMainGlobals.unusedTitle);
    x3_njStringSetColor((NjString *)x3_gMainGlobals.unusedTitle, 186, 247, 236);
    x3_njStringSetZoom((NjString *)x3_gMainGlobals.unusedTitle, 13, 14);
    x3_njStringSetFlags((NjString *)x3_gMainGlobals.unusedTitle, 524);
    x3_njStringReset((NjString *)x3_gMainGlobals.unusedSubtitle);
    x3_njStringSetColor((NjString *)x3_gMainGlobals.unusedSubtitle, 186, 247, 236);
    x3_njStringSetZoom((NjString *)x3_gMainGlobals.unusedSubtitle, 13, 14);
    x3_njStringSetFlags((NjString *)x3_gMainGlobals.unusedSubtitle, 12);
    x3_njPlaneInit((NjPlane *)x3_gMainGlobals.costEndPlane);
    x3_njPlaneSetMode((NjPlane *)x3_gMainGlobals.costEndPlane, 34);
    for (recordIndex = 0; recordIndex < 20; recordIndex++) {
        x3_njPlaneInit((NjPlane *)x3_gMainGlobals.rowPlanes[recordIndex]);
        x3_njPlaneSetTint((NjPlane *)x3_gMainGlobals.rowPlanes[recordIndex], 128.0f, 128.0f, 128.0f);
        x3_njPlaneSetLevel((NjPlane *)x3_gMainGlobals.rowPlanes[recordIndex], 128.0f);
        x3_njPlaneSetMode((NjPlane *)x3_gMainGlobals.rowPlanes[recordIndex], 2);
        x3_njStringReset((NjString *)x3_gMainGlobals.rowNames[recordIndex]);
        x3_njStringSetColor((NjString *)x3_gMainGlobals.rowNames[recordIndex], 186, 247, 236);
        x3_njStringSetZoom((NjString *)x3_gMainGlobals.rowNames[recordIndex], 15, 15);
        x3_njStringSetFlags((NjString *)x3_gMainGlobals.rowNames[recordIndex], 2060);
    }
    x3_gMainGlobals.gaugeOpacity = 0;
}

/* Re-initialises the unused titles, the cost-end plane, the row planes and the row name strings without clearing the
 * block, and zeroes the opacity, the fade frames and the gauge mode. */
void x3_esEnGaugeResetStrings(void) {
    s32 recordIndex;

    x3_gMainGlobals.gaugeX = (f32)x3_gLayoutPointTable[0];
    x3_gMainGlobals.gaugeY = (f32)x3_gLayoutPointTable[1];
    x3_njStringReset((NjString *)x3_gMainGlobals.unusedTitle);
    x3_njStringSetColor((NjString *)x3_gMainGlobals.unusedTitle, 186, 247, 236);
    x3_njStringSetZoom((NjString *)x3_gMainGlobals.unusedTitle, 13, 14);
    x3_njStringSetFlags((NjString *)x3_gMainGlobals.unusedTitle, 524);
    x3_njStringReset((NjString *)x3_gMainGlobals.unusedSubtitle);
    x3_njStringSetColor((NjString *)x3_gMainGlobals.unusedSubtitle, 186, 247, 236);
    x3_njStringSetZoom((NjString *)x3_gMainGlobals.unusedSubtitle, 13, 14);
    x3_njStringSetFlags((NjString *)x3_gMainGlobals.unusedSubtitle, 12);
    x3_njPlaneInit((NjPlane *)x3_gMainGlobals.costEndPlane);
    x3_njPlaneSetMode((NjPlane *)x3_gMainGlobals.costEndPlane, 34);
    for (recordIndex = 0; recordIndex < 20; recordIndex++) {
        x3_njPlaneInit((NjPlane *)x3_gMainGlobals.rowPlanes[recordIndex]);
        x3_njPlaneSetTint((NjPlane *)x3_gMainGlobals.rowPlanes[recordIndex], 128.0f, 128.0f, 128.0f);
        x3_njPlaneSetLevel((NjPlane *)x3_gMainGlobals.rowPlanes[recordIndex], 128.0f);
        x3_njPlaneSetMode((NjPlane *)x3_gMainGlobals.rowPlanes[recordIndex], 2);
        x3_njStringReset((NjString *)x3_gMainGlobals.rowNames[recordIndex]);
        x3_njStringSetColor((NjString *)x3_gMainGlobals.rowNames[recordIndex], 186, 247, 236);
        x3_njStringSetZoom((NjString *)x3_gMainGlobals.rowNames[recordIndex], 15, 15);
        x3_njStringSetFlags((NjString *)x3_gMainGlobals.rowNames[recordIndex], 2060);
    }
    x3_gMainGlobals.gaugeOpacity = 0;
    x3_gMainGlobals.cursorFadeFrames = 0;
    x3_gMainGlobals.gaugeMode = 0;
}

typedef struct PlaneOrigin {
    float x;
    float y;
} PlaneOrigin;

/* Stores the top left corner (x, y) of the EN gauge that the drawing functions offset from. */
void x3_esEnGaugeSetOrigin(PlaneOrigin origin) {
    x3_gMainGlobals.gaugeX = origin.x;
    x3_gMainGlobals.gaugeY = origin.y;
}

#define gRecordWord (*(s32 *)x3_gRecordWordStorage)

extern unsigned char x3_gRecordWordStorage[];

/* Stores value in the record word (gRecordWordStorage), the cursor record value of counterBoxFrameUpdate. */
void x3_recordWordSet(s32 value) {
    gRecordWord = value;
}

void x3_njStringSetTint(NjString *string, u64 rgba);
extern s32 x3_gPlaneRingStringCounterPrev;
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
    unsigned char *firstStringRecord;
    unsigned char *rowString;

    originX = (s32)x3_gMainGlobals.gaugeX;
    originY = (s32)x3_gMainGlobals.gaugeY;
    x3_gMainGlobals.queuedCostTotal = 0;
    switch (x3_gMainGlobals.gaugeMode) {
    case 0: x3_gMainGlobals.spanQueuedY = originY + 198 - 166 * x3_gMainGlobals.currentEn / x3_gMainGlobals.maxEn; return;
    case 1:
        rowIndex = 0;
        x3_gMainGlobals.spanQueuedY = originY + 198 - 166 * x3_gMainGlobals.currentEn / x3_gMainGlobals.maxEn;
        if (x3_gMainGlobals.queuePosition > 0) {
            columnX[0] = originX + 37;
            columnX[1] = originX + 57;

            firstStringRecord = x3_gMainGlobals.rowNames[0];
            do {
                rowString = firstStringRecord + rowIndex * 256;
                x3_gMainGlobals.queuedCostTotal += x3_gMainGlobals.rowCost[rowIndex];
                x3_gMainGlobals.rowTickY[rowIndex] =
                    x3_gMainGlobals.spanQueuedY + 166 * x3_gMainGlobals.queuedCostTotal / x3_gMainGlobals.maxEn;
                x3_njPlaneSetLevel((NjPlane *)x3_gMainGlobals.rowPlanes[rowIndex], 128.0f);
                x3_njStringSetTint((NjString *)rowString, 0x80AC5B5A);
                x3_njPlaneSetOffset((NjPlane *)x3_gMainGlobals.rowPlanes[rowIndex], (f32)columnX[0],
                                 (f32)(x3_gMainGlobals.rowTickY[rowIndex] - 10));
                x3_njStringSetPosition((NjString *)rowString, (f32)columnX[1],
                                    (f32)(x3_gMainGlobals.rowTickY[rowIndex] - 10));
                x3_njStringSetLineText((NjString *)rowString, x3_gMainGlobals.rowName[rowIndex]);
                rowIndex++;
            } while (rowIndex < x3_gMainGlobals.queuePosition);
        }
        break;
    default: return;
    }
    {
        s32 oldDrawCount;

        x3_gMainGlobals.spanCurrentY = originY + 198 - 166 * x3_gMainGlobals.currentEn / x3_gMainGlobals.maxEn;
        oldDrawCount = x3_gMainGlobals.queuedCostTotal;
        x3_gMainGlobals.spanQueuedY = originY + 198 - 166 * (x3_gMainGlobals.currentEn - oldDrawCount) / x3_gMainGlobals.maxEn;
        x3_gMainGlobals.queuedCostTotal += x3_gMainGlobals.cursorCost;
        x3_gMainGlobals.spanCursorY = x3_gMainGlobals.spanCurrentY + 166 * x3_gMainGlobals.queuedCostTotal / x3_gMainGlobals.maxEn;
    }
    if (x3_gMainGlobals.cursorCost != 0) {
        gaugeBaseX = originX + 37;
        x3_gMainGlobals.cursorFadeFrames = x3_gMainGlobals.cursorFadeFrames + 1;
        if (x3_gMainGlobals.cursorFadeFrames >= 31) {
            x3_gMainGlobals.cursorFadeFrames = 30;
        }
        if ((x3_gPlaneRingStringCounterPrev == 0 && x3_gMainGlobals.cursorName != 0) ||
            x3_gPlaneRingRowCountPrev != x3_gMainGlobals.queuePosition) {
            x3_gMainGlobals.cursorFadeFrames = 0;
        }
        gaugeBaseXFloat = (f32)gaugeBaseX;
        x3_njPlaneSetOffset((NjPlane *)x3_gMainGlobals.costEndPlane, gaugeBaseXFloat, (f32)(x3_gMainGlobals.spanCursorY - 10));
        colorAlpha = 192 - 32 * x3_gMainGlobals.cursorFadeFrames;
        if (colorAlpha > 128) {
            colorAlpha = 128;
        }
        x3_njPlaneSetLevel((NjPlane *)x3_gMainGlobals.costEndPlane, (f32)colorAlpha);
        if (x3_gMainGlobals.cursorFadeFrames < 4) {
            gaugeBaseX += 5 * (4 - x3_gMainGlobals.cursorFadeFrames);
        }
        x3_njPlaneSetLevel((NjPlane *)x3_gMainGlobals.rowPlanes[x3_gMainGlobals.queuePosition],
                        (f32)(32 * x3_gMainGlobals.cursorFadeFrames));
        colorAlpha = x3_gMainGlobals.cursorFadeFrames << 4;
        if (colorAlpha > 128) {
            colorAlpha = 128;
        }
        x3_njStringSetTint((NjString *)x3_gMainGlobals.rowNames[x3_gMainGlobals.queuePosition],
                        ((u64)colorAlpha << 24) | 0x00808080);
        x3_njPlaneSetOffset((NjPlane *)x3_gMainGlobals.rowPlanes[x3_gMainGlobals.queuePosition], gaugeBaseXFloat,
                         (f32)(x3_gMainGlobals.spanCursorY - 10));
        x3_njStringSetPosition((NjString *)x3_gMainGlobals.rowNames[x3_gMainGlobals.queuePosition], (f32)(gaugeBaseX + 20),
                            (f32)(x3_gMainGlobals.spanCursorY - 10));
        x3_njStringSetLineText((NjString *)x3_gMainGlobals.rowNames[x3_gMainGlobals.queuePosition], x3_gMainGlobals.cursorName);
    }
    x3_gPlaneRingStringCounterPrev = x3_gMainGlobals.cursorName;
    x3_gPlaneRingRowCountPrev = x3_gMainGlobals.queuePosition;
}

s32 x3_xglFontGetDepthIndex(void);
s32 x3_xglFontGetStateMask(void);
void x3_esEnGaugeSubmitFrame(void);
void x3_esEnGaugeSubmitSpanSprite(void);
void x3_esEnGaugeSubmitRows(void);
void x3_xglFontSetDepthIndex(s32 index);
void x3_fontQueueColorState(s32 state);
void *x3_hudTextLookup(s32 index);
void x3_xglFontDrawStringScaled(s32 x, s32 y, void *entry, s32 scale);
void x3_xglFontDrawDigits(s32 x, s32 y, s32 value, s32 digits);
s32 x3_xglFontDrawUnsignedNumber(s32 baseX, s32 baseY, s32 number, s32 scale);
void x3_xglFontQueueCursorSprite(s32 x, s32 y, s32 size);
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
    void *titleEntry;

    colorIndex = x3_xglFontGetDepthIndex();
    stateMask = x3_xglFontGetStateMask();
    originX = (s32)x3_gMainGlobals.gaugeX;
    originY = (s32)x3_gMainGlobals.gaugeY;
    x3_esEnGaugeSubmitFrame();
    switch (x3_gMainGlobals.gaugeMode) {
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
    x3_njPlaneSetLevel(&cursorPlanes[0].plane, (f32)x3_gMainGlobals.gaugeOpacity);
    x3_njPlaneDrawGlyph(&cursorPlanes[0].plane, 40, 0);
    x3_njPlaneInit(&cursorPlanes[1].plane);
    x3_njPlaneSetMode(&cursorPlanes[1].plane, 2);
    x3_njPlaneSetOffset(&cursorPlanes[1].plane, planeX, (f32)(originY + 205));
    x3_njPlaneSetLevel(&cursorPlanes[1].plane, (f32)x3_gMainGlobals.gaugeOpacity);
    x3_njPlaneDrawGlyph(&cursorPlanes[1].plane, 41, 0);
    rawTextY = ((2043 + originY) << 4) - 8;
    x3_fontQueueColorState(GS_SET_RGBAQ(0x2D, 0x2E, 0x56, x3_gMainGlobals.gaugeOpacity, 0));
    titleEntry = x3_hudTextLookup(3);
    x3_xglFontDrawStringScaled((((1805 + originX) << 4) - 8) & 0xFFF8, (((2047 + originY) << 4) - 8) & 0xFFF8, titleEntry,
                            13);
    originY = (unsigned short)rawTextY;
    x3_fontQueueColorState(GS_SET_RGBAQ(0xC4, 0xC4, 0xC4, x3_gMainGlobals.gaugeOpacity, 0));
    x3_xglFontDrawDigits((((1855 + originX) << 4) - 8) & 0xFFF8, originY,
                      x3_gMainGlobals.currentEn - x3_gMainGlobals.queuedCostTotal, 16);
    x3_xglFontDrawUnsignedNumber((((1870 + originX) << 4) - 8) & 0xFFF8, originY, x3_gMainGlobals.maxEn, 16);
    cursorPosition[0] = (unsigned short)(((1857 + originX) << 4) - 8);
    cursorPosition[1] = rawTextY;
    x3_xglFontQueueCursorSprite(cursorPosition[0], originY, 16);
    x3_fontQueueColorState(stateMask);
    x3_xglFontSetDepthIndex(colorIndex);
}

extern XglDirectQueueEntry *x3_xglDirectQueueBuffer;
extern int x3_xglDirectQueueCount;
void x3_nmlPacketGsInit(void);
void x3_xglDirectQueueSubmitRef(void);

/* One A+D register write of the direct queue as this TU lays it out (the shared entry is a union, which is alias set
 * 0). */
typedef struct GsQueueRecord {
    u64 registerValue;
    u64 registerAddress;
} GsQueueRecord;

/* Builds the gauge frame as a GS packet list (one PRIM/RGBAQ/XYZ group per shape, with the XYZ3 and XYZ2 address
 * registers) in the direct queue and submits it. */
void x3_esEnGaugeSubmitFrame(void) {
    GsQueueRecord *record;
    GsQueueRecord *queueWriteStart;
    int originX;
    int originY;
    int alpha;
    int gsXyz3Address = 0x0D;

    originX = (int)x3_gMainGlobals.gaugeX;
    originY = (int)x3_gMainGlobals.gaugeY;
    x3_nmlPacketGsInit();
    queueWriteStart = record = (GsQueueRecord *)(x3_xglDirectQueueBuffer + QUEUE_COUNT);
    record->registerValue = 5;
    record->registerAddress = 8;
    record++;
    record->registerValue = GS_SET_SCISSOR(0, 0x1FF, 0, 0x1BF);
    record->registerAddress = 64;
    record++;
    record->registerValue = 0x30003;
    record->registerAddress = 71;
    record++;
    originY = originY * 16;
    record->registerValue = 1;
    record->registerAddress = 70;
    record++;
    record->registerValue = 0x8000000044ULL;
    record->registerAddress = 66;
    record++;
    originX = originX * 16;
    alpha = x3_gMainGlobals.gaugeOpacity;
    if (alpha >= 78) {
        alpha = 77;
    }
    record->registerValue = 76;
    record->registerAddress = GS_PRIM;
    record++;
    record->registerValue = GS_SET_RGBAQ(14, 38, 34, alpha, 1);
    record->registerAddress = GS_RGBAQ;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x7000, originY + 0x7200, 0xFFFF00);
    record->registerAddress = gsXyz3Address;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x7000, originY + 0x7310, 0xFFFF00);
    record->registerAddress = gsXyz3Address;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x70D0, originY + 0x72D0, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x70B0, originY + 0x73C0, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x71C0, originY + 0x72D0, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x71C0, originY + 0x73C0, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x70B0, originY + 0x73C0, 0xFFFF00);
    record->registerAddress = gsXyz3Address;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x71C0, originY + 0x73C0, 0xFFFF00);
    record->registerAddress = gsXyz3Address;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x70B0, originY + 0x7E90, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x71C0, originY + 0x7E90, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x7000, originY + 0x7F40, 0xFFFF00);
    record->registerAddress = gsXyz3Address;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x7000, originY + 0x8050, 0xFFFF00);
    record->registerAddress = gsXyz3Address;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x70B0, originY + 0x7E90, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x70D0, originY + 0x7F80, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x71C0, originY + 0x7E90, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x71C0, originY + 0x7F80, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    alpha = x3_gMainGlobals.gaugeOpacity;
    if (alpha >= 116) {
        alpha = 115;
    }
    record->registerValue = 74;
    record->registerAddress = GS_PRIM;
    record++;
    record->registerValue = GS_SET_RGBAQ(89, 232, 209, alpha, 1);
    record->registerAddress = GS_RGBAQ;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x7000, originY + 0x7200, 0xFFFF00);
    record->registerAddress = gsXyz3Address;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x70D0, originY + 0x72D0, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x71C0, originY + 0x72D0, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x71C0, originY + 0x7F80, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x70D0, originY + 0x7F80, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x7000, originY + 0x8050, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x7000, originY + 0x7310, 0xFFFF00);
    record->registerAddress = gsXyz3Address;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x70B0, originY + 0x73C0, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x70B0, originY + 0x7E90, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x7000, originY + 0x7F40, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x70B0, originY + 0x73C0, 0xFFFF00);
    record->registerAddress = gsXyz3Address;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x71C0, originY + 0x73C0, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x70B0, originY + 0x7E90, 0xFFFF00);
    record->registerAddress = gsXyz3Address;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x71C0, originY + 0x7E90, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x7000, originY + 0x81B0, 0xFFFF00);
    record->registerAddress = gsXyz3Address;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x70D0, originY + 0x80E0, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x7710, originY + 0x80E0, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    alpha = x3_gMainGlobals.gaugeOpacity;
    if (alpha >= 129) {
        alpha = 128;
    }
    record->registerValue = 78;
    record->registerAddress = GS_PRIM;
    record++;
    record->registerValue = GS_SET_RGBAQ(0, 0, 0, alpha, 1);
    record->registerAddress = GS_RGBAQ;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x7100, originY + 0x73D0, 0xFFFF00);
    record->registerAddress = gsXyz3Address;
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x7180, originY + 0x7E80, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = 78;
    record->registerAddress = GS_PRIM;
    record++;
    record->registerValue = GS_SET_RGBAQ(72, 72, 72, alpha, 1);
    record->registerAddress = GS_RGBAQ;
    record++;
    record->registerAddress = gsXyz3Address;
    record->registerValue = GS_SET_XYZ(originX + 0x7110, originY + 0x7400, 0xFFFF00);
    record++;
    record->registerValue = GS_SET_XYZ(originX + 0x7170, originY + 0x7E60, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    x3_xglDirectQueueCount = QUEUE_COUNT + (((unsigned int)record - (unsigned int)queueWriteStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

/* Builds the packet of the filled EN span of mode 0, a sprite (PRIM, RGBAQ, two XYZ) into the direct queue and submits
 * it. */
void x3_esEnGaugeSubmitSpanSprite(void) {
    GsQueueRecord *record;
    GsQueueRecord *queueWriteStart;
    int originX;
    int originY;
    int alpha;
    int spanStart;

    originX = (int)x3_gMainGlobals.gaugeX;
    originY = (int)x3_gMainGlobals.gaugeY;
    alpha = x3_gMainGlobals.gaugeOpacity;
    if (alpha > 128) {
        alpha = 128;
    }
    x3_nmlPacketGsInit();
    spanStart = x3_gMainGlobals.spanQueuedY;
    queueWriteStart = record = (GsQueueRecord *)(x3_xglDirectQueueBuffer + x3_xglDirectQueueCount);
    record->registerValue = GS_SET_PRIM(6, 1, 0, 0, 1, 0, 0, 0, 0);
    record->registerAddress = GS_PRIM;
    record++;
    record->registerValue = GS_SET_RGBAQ(89, 232, 209, alpha, 1);
    record->registerAddress = GS_RGBAQ;
    record++;
    record->registerValue = GS_SET_XYZ(originX * 16 + 0x7110, spanStart * 16 + 0x7200, 0xFFFF00);
    record->registerAddress = 0x0D;
    record++;
    record->registerValue = GS_SET_XYZ(originX * 16 + 0x7170, originY * 16 + 0x7E60, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    QUEUE_COUNT = x3_xglDirectQueueCount + (((unsigned int)record - (unsigned int)queueWriteStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

void x3_njStringDraw(NjString *string);

/* The next free record of the direct queue. */
static inline GsQueueRecord *queueBegin(void) {
    return (GsQueueRecord *)x3_xglDirectQueueBuffer + QUEUE_COUNT;
}

/* Adds the records between queueWriteStart and record to the direct queue count. */
static inline void queueCommit(GsQueueRecord *record, GsQueueRecord *queueWriteStart) {
    QUEUE_COUNT += ((unsigned int)record - (unsigned int)queueWriteStart) >> 4;
}

/* Builds the packets of the queued-cost span and the per-row ticks into the direct queue, submits them, then draws the
 * row markers and name strings and the cost-end marker. */
void x3_esEnGaugeSubmitRows(void) {
    GsQueueRecord *record;
    GsQueueRecord *queueWriteStart;
    int originX;
    int originY;
    int index;
    int spanEnd;
    int levelY;
    struct EsGaugeBlock *gaugeBlockPlus8;

    originX = (int)x3_gMainGlobals.gaugeX;
    originY = (int)x3_gMainGlobals.gaugeY;
    x3_nmlPacketGsInit();
    spanEnd = x3_gMainGlobals.spanCursorY;
    queueWriteStart = record = queueBegin();
    record->registerValue = GS_SET_PRIM(6, 1, 0, 0, 1, 0, 0, 0, 0);
    record->registerAddress = GS_PRIM;
    record++;
    record->registerValue = GS_SET_RGBAQ(59, 124, 113, 128, 1);
    record->registerAddress = GS_RGBAQ;
    record++;
    record->registerValue = GS_SET_XYZ(originX * 16 + 0x7110, x3_gMainGlobals.spanCurrentY * 16 + 0x7200, 0xFFFF00);
    record->registerAddress = 0x0D;
    record++;
    record->registerValue = GS_SET_XYZ(originX * 16 + 0x7170, spanEnd * 16 + 0x7200, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    if (x3_gMainGlobals.cursorName != 0) {
        x3_gMainGlobals.rowName[x3_gMainGlobals.queuePosition] = x3_gMainGlobals.cursorName;
    }
    /* Stores spanEnd at byte 9688 + queuePosition * 4 of the block; this TU's struct does not name that word. */
    gaugeBlockPlus8 = (struct EsGaugeBlock *)((char *)&x3_gMainGlobals + 8);
    *(int *)((char *)gaugeBlockPlus8 + 9680 + x3_gMainGlobals.queuePosition * 4) = spanEnd;
    record->registerValue = GS_SET_PRIM(6, 1, 0, 0, 1, 0, 0, 0, 0);
    record->registerAddress = GS_PRIM;
    record++;
    record->registerValue = GS_SET_RGBAQ(89, 232, 209, 128, 1);
    record->registerAddress = GS_RGBAQ;
    record++;
    record->registerValue = GS_SET_XYZ(originX * 16 + 0x7110, x3_gMainGlobals.spanCursorY * 16 + 0x7200, 0xFFFF00);
    record->registerAddress = 0x0D;
    record++;
    record->registerValue = GS_SET_XYZ(originX * 16 + 0x7170, originY * 16 + 0x7E60, 0xFFFF00);
    record->registerAddress = GS_XYZ2;
    record++;
    for (index = 0; index < x3_gMainGlobals.queuePosition; index++) {
        record->registerValue = GS_SET_PRIM(1, 1, 0, 0, 1, 0, 0, 0, 0);
        record->registerAddress = GS_PRIM;
        record++;
        record->registerValue = GS_SET_RGBAQ(89, 232, 209, 128, 1);
        record->registerAddress = GS_RGBAQ;
        record++;
        levelY = x3_gMainGlobals.rowTickY[index] * 16 + 0x7200;
        record->registerValue = GS_SET_XYZ(originX * 16 + 0x70D0, levelY, 0xFFFF00);
        record->registerAddress = 0x0D;
        record++;
        record->registerValue = GS_SET_XYZ(originX * 16 + 0x7230, levelY, 0xFFFF00);
        record->registerAddress = GS_XYZ2;
        record++;
    }
    if (x3_gMainGlobals.cursorCost != 0) {
        record->registerValue = GS_SET_PRIM(1, 1, 0, 0, 1, 0, 0, 0, 0);
        record->registerAddress = GS_PRIM;
        record++;
        record->registerValue = GS_SET_RGBAQ(89, 232, 209, 128, 1);
        record->registerAddress = GS_RGBAQ;
        record++;
        record->registerValue = GS_SET_XYZ(originX * 16 + 0x70D0, x3_gMainGlobals.spanCursorY * 16 + 0x7200, 0xFFFF00);
        record->registerAddress = 0x0D;
        record++;
        record->registerValue = GS_SET_XYZ(originX * 16 + 0x7230, x3_gMainGlobals.spanCursorY * 16 + 0x7200, 0xFFFF00);
        record->registerAddress = GS_XYZ2;
        record++;
    }
    queueCommit(record, queueWriteStart);
    x3_xglDirectQueueSubmitRef();
    for (index = 0; index < x3_gMainGlobals.queuePosition; index++) {
        x3_njPlaneDrawGlyph((NjPlane *)x3_gMainGlobals.rowPlanes[index], 123, 0);
        x3_njStringDraw((NjString *)x3_gMainGlobals.rowNames[index]);
    }
    if (x3_gMainGlobals.cursorCost != 0) {
        x3_njPlaneDrawGlyph((NjPlane *)x3_gMainGlobals.rowPlanes[x3_gMainGlobals.queuePosition], 126, 0);
        x3_njStringDraw((NjString *)x3_gMainGlobals.rowNames[x3_gMainGlobals.queuePosition]);
        if (x3_gMainGlobals.cursorFadeFrames < 4) {
            x3_njPlaneDrawGlyph((NjPlane *)x3_gMainGlobals.costEndPlane, 126, 0);
        }
    }
}

/* .sdata: the three words the asm functions read and write through their symbols. */
s32 x3_gEsEnGaugeQueuePositionAtSetup = 0;

s32 x3_gPlaneRingStringCounterPrev = 0;

s32 x3_gPlaneRingRowCountPrev = 0;

/* .bss: the buffers of the asm functions (guessed type: the code reads them only through the asm). */
unsigned char x3_gPlaneRingScratchA[192];
unsigned char x3_gPlaneRingScratchB[9068];
unsigned char x3_gRecordWordStorage[10756];

/* .sbss, autobss: the uninitialized data of this file, in address order. */
float x3_gEsEnGaugePhase;

s32 x3_reticleAssignActor(s32);
s32 x3_reticleSetColourSet(s32);

/* Points the reticles at actor: sets the colour set of all reticle records (reticleSetColourSet), then hands the actor
 * to them (reticleAssignActor). Twin of reticlePoint in boostGauge.c. */
void x3_esReticlePoint(s32 actor, s32 colourSet) {
    x3_reticleSetColourSet(colourSet);
    x3_reticleAssignActor(actor);
}

s32 x3_sceneSlotGroupsReset();
s32 x3_damageNumbersReset();

/* Resets the scene groups (sceneSlotGroupsReset, defined in tu362.c), then the plane slots (damageNumbersReset,
 * tu369.c). */
void x3_hudResetSceneGroupsAndDamageNumbers(void) {
    x3_sceneSlotGroupsReset();
    x3_damageNumbersReset();
}

s32 x3_sceneCounterLimitReset();

/* Clears the effect pool counters through sceneCounterLimitReset (tu362.c): counter limit 8, resetCounter 0. */
void x3_effectPoolResetCounters(void) {
    x3_sceneCounterLimitReset();
}

void x3_sceneWordTableStore();
s32 x3_valueTableSet();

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
s32 x3_counterSet(void);

/* Stores pendingCounterValue in word 0 of gPendingCounterValue, then calls counterSet (tu362.c) with no arguments: it
 * takes the value still in $a0. */
void x3_pendingValueCommit(s32 pendingCounterValue) {
    x3_gPendingCounterValue[0] = pendingCounterValue;
    x3_counterSet();
}

s32 x3_valueTableSet(void);

/* Forwards its two arguments, unchanged, to valueTableSet (tu362.c). */
void x3_slotEntryClear(void) {
    x3_valueTableSet();
}

s32 x3_sceneRecordsFill();

/* Forwards its arguments, unchanged, to sceneRecordsFill (tu362.c). */
void x3_recordListFlush(void) {
    x3_sceneRecordsFill();
}

s32 x3_hitReadoutStart();

/* Starts a new hit readout: calls hitReadoutStart (tu373.c), which shows the total row and restarts its counter. */
void x3_hitReadoutShowTotal(void) {
    x3_hitReadoutStart();
}

s32 x3_damageNumberSubmit();

/* Submits a damage number (actor, amount, mark bits) in style 0 through damageNumberSubmit (tu369.c). */
void x3_damageNumberSubmitPlain(s32 id, s32 submitValue, s32 submitFlags) {
    x3_damageNumberSubmit(id, submitValue, 0, submitFlags);
}

/* Submits a damage number (actor, amount, mark bits) in style 2 (teal) through damageNumberSubmit (tu369.c). */
void x3_damageNumberSubmitTeal(s32 id, s32 submitValue, s32 submitFlags) {
    x3_damageNumberSubmit(id, submitValue, 2, submitFlags);
}

s32 x3_hitReadoutPairDigitsSet();

/* Feeds the pair row of the hit readout: calls hitReadoutPairDigitsSet (tu373.c) with no arguments, so it receives the
 * caller's $a0 and $a1 (the two numbers) unchanged. */
void x3_hitReadoutSetPair(void) {
    x3_hitReadoutPairDigitsSet();
}

s32 x3_hitReadoutTotalDigitsSet();

/* Updates the hit readout in its E.S. layout: the arguments are the total, the count and the colour kind, passed to
 * hitReadoutTotalDigitsSet (tu373.c) with layout 1. */
void x3_hitReadoutSetTotal(s32 id, s32 submitValue, s32 submitFlags) {
    x3_hitReadoutTotalDigitsSet(id, submitValue, 1, submitFlags);
}

s32 x3_hitReadoutReset();

/* Hides the hit readout and clears its digits through hitReadoutReset. */
void x3_hitReadoutHide(void) {
    x3_hitReadoutReset();
}

s32 x3_damageMarkerARegisterActor();

/* Forwards its arguments, unchanged, to damageMarkerARegisterActor (tu362.c). */
void x3_ownerModeRequest(void) {
    x3_damageMarkerARegisterActor();
}

/* .bss: one 32-byte block. Word 0 is the pending counter value; tu401's asm reads word 1 as gPublishMaskStorage and
   words 3..7 as gPublishedCountStorage (inner labels of this block). */
s32 x3_gPendingCounterValue[8];
