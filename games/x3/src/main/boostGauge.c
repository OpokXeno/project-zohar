#include "common.h"
#include "main/njPlane.h"
#include "main/hudSceneStorage.h"
#include "main/fontQueue.h"
#include "main/sineWaves.h"
#include "main/fontQueue.h"
#include "main/xglFontQueue.h"
#include "main/xglFontDraw.h"
#include "main/hudSceneCalls.h"
#include "main/hudPanels.h"

void x3_njPlaneDrawDigitsReversed(NjPlane *plane, s32 number, s32 digitCount, s32 spacingMode);

typedef int s32;

typedef float f32;

typedef unsigned char u8;

const f32 x3_gWavePlaneOffset[4] = {12.0f, 12.0f, 0.0f, 0.0f};

const f32 x3_gBoostPromptRowMinimum[4] = {399.0f, 30.0f, 0.0f, 0.0f};


/* Resets the boost gauge block: the four plane records start in mode 2 and the step and fade counters are cleared. */
void x3_boostGaugePlanesReset(void) {
    s32 planeIndex;

    for (planeIndex = 0; planeIndex < 4; planeIndex++) {
        x3_njPlaneInit(&x3_gHudSceneStorage.boostPlanes[planeIndex].plane);
        x3_njPlaneSetMode(&x3_gHudSceneStorage.boostPlanes[planeIndex].plane, 2);
    }
    x3_gHudSceneStorage.animationStep = 0;
    x3_gHudSceneStorage.fadeBase = 0;
    x3_gHudSceneStorage.fadeSlotZero = 0;
    x3_gHudSceneStorage.fadeSlotOne = 0;
    x3_gHudSceneStorage.fadeSlotTwo = 0;
}

#define gBoostGauge x3_gHudSceneStorage
s32 x3_slotQueryI(s32 visibleSlotIndex);
f32 x3_partyPanelHomeX(void);

/* Animates the boost gauge display and prompt rows: the origin follows the global float, the three cursors and the fade
   levels move with the step counter (up while active, down otherwise), and the glow fade is derived from the step. */
void x3_boostGaugeAnimate(void) {
    HudSceneStorage *menu;
    s32 slotMaximum;
    s32 nextAnimationStep;
    s32 fadeSpanUp;
    s32 fadeSpanDown;
    s32 stepDown;
    s32 cursorBaseX;
    s32 cursorY;
    f32 originX;
    f32 originY;

    /* kept: the three queries run in this order; slotMaximum itself is not read after the clamps */
    slotMaximum = 54;
    if (slotMaximum < x3_slotQueryI(0)) {
        slotMaximum = x3_slotQueryI(0);
    }
    if (slotMaximum < x3_slotQueryI(1)) {
        slotMaximum = x3_slotQueryI(1);
    }
    if (slotMaximum < x3_slotQueryI(2)) {
        slotMaximum = x3_slotQueryI(2);
    }

    originX = x3_partyPanelHomeX() - 32.0f;
    menu = &x3_gHudSceneStorage;
    originY = 321.0f;
    menu->origin.y = originY;
    menu->origin.x = originX;
    x3_njPlaneSetOffset(&menu->boostPlanes[0].plane, originX, originY);

    if (menu->active != 0) {
        {
            s32 stepUp = menu->animationStep + 1;
            menu->animationStep = stepUp;
            if (stepUp >= 7) {
                menu->animationStep = 6;
            }
        }
        cursorBaseX = (s32)(menu->origin.x + 3.0f);
        menu->rowCursorTop.x = (f32)(cursorBaseX - 2 * (3 - menu->animationStep));
        cursorY = (s32)(menu->origin.y + 19.0f);
        menu->rowCursorTop.y = (f32)cursorY;
        if ((f32)cursorBaseX < menu->rowCursorTop.x) {
            menu->rowCursorTop.x = (f32)cursorBaseX;
        }
        fadeSpanUp = menu->animationStep * 42;
        menu->fadeSlotZero = fadeSpanUp;
        if (fadeSpanUp >= 129) {
            menu->fadeSlotZero = 128;
        }
        if (menu->fadeSlotZero < 0) {
            menu->fadeSlotZero = 0;
        }
        cursorBaseX = (s32)(menu->origin.x + 3.0f);
        menu->rowCursorMiddle.x = (f32)(cursorBaseX - 2 * (4 - menu->animationStep));
        cursorY = (s32)(menu->origin.y + 44.0f);
        menu->rowCursorMiddle.y = (f32)cursorY;
        if ((f32)cursorBaseX < menu->rowCursorMiddle.x) {
            menu->rowCursorMiddle.x = (f32)cursorBaseX;
        }
        menu->fadeSlotOne = fadeSpanUp - 42;
        if (fadeSpanUp - 42 >= 129) {
            menu->fadeSlotOne = 128;
        }
        if (menu->fadeSlotOne < 0) {
            menu->fadeSlotOne = 0;
        }
        cursorBaseX = (s32)(menu->origin.x + 3.0f);
        menu->rowCursorBottom.x = (f32)(cursorBaseX - 2 * (5 - menu->animationStep));
        cursorY = (s32)(menu->origin.y + 69.0f);
        menu->rowCursorBottom.y = (f32)cursorY;
        if ((f32)cursorBaseX < menu->rowCursorBottom.x) {
            menu->rowCursorBottom.x = (f32)cursorBaseX;
        }
        menu->fadeSlotTwo = fadeSpanUp - 84;
        if (fadeSpanUp - 84 >= 129) {
            menu->fadeSlotTwo = 128;
        }
    } else {
        nextAnimationStep = menu->animationStep - 1;
        if (nextAnimationStep < 0) {
            nextAnimationStep = 0;
        }
        cursorBaseX = (s32)(menu->origin.x + 3.0f);
        menu->animationStep = nextAnimationStep;
        stepDown = nextAnimationStep;
        menu->rowCursorTop.x = (f32)(cursorBaseX - 2 * (5 - stepDown));
        cursorY = (s32)(menu->origin.y + 19.0f);
        menu->rowCursorTop.y = (f32)cursorY;
        if ((f32)cursorBaseX < menu->rowCursorTop.x) {
            menu->rowCursorTop.x = (f32)cursorBaseX;
        }
        /* kept: this store is never read; removing it changes the emitted register choice */
        nextAnimationStep = 0;
        fadeSpanDown = stepDown * 42;
        menu->fadeSlotZero = fadeSpanDown - 84;
        if (fadeSpanDown - 84 >= 129) {
            menu->fadeSlotZero = 128;
        }
        if (menu->fadeSlotZero < 0) {
            menu->fadeSlotZero = 0;
        }
        cursorBaseX = (s32)(menu->origin.x + 3.0f);
        menu->rowCursorMiddle.x = (f32)(cursorBaseX - 2 * (4 - stepDown));
        cursorY = (s32)(menu->origin.y + 44.0f);
        menu->rowCursorMiddle.y = (f32)cursorY;
        if ((f32)cursorBaseX < menu->rowCursorMiddle.x) {
            menu->rowCursorMiddle.x = (f32)cursorBaseX;
        }
        menu->fadeSlotOne = fadeSpanDown - 42;
        if (fadeSpanDown - 42 >= 129) {
            menu->fadeSlotOne = 128;
        }
        if (menu->fadeSlotOne < 0) {
            menu->fadeSlotOne = 0;
        }
        cursorBaseX = (s32)(menu->origin.x + 3.0f);
        menu->rowCursorBottom.x = (f32)(cursorBaseX - 2 * (3 - stepDown));
        cursorY = (s32)(menu->origin.y + 69.0f);
        menu->rowCursorBottom.y = (f32)cursorY;
        if ((f32)cursorBaseX < menu->rowCursorBottom.x) {
            menu->rowCursorBottom.x = (f32)cursorBaseX;
        }
        menu->fadeSlotTwo = fadeSpanDown;
        if (fadeSpanDown >= 129) {
            menu->fadeSlotTwo = 128;
        }
    }

    if (menu->fadeSlotTwo < 0) {
        menu->fadeSlotTwo = 0;
    }
    {
        HudSceneStorage *fadeMenu = &x3_gHudSceneStorage;
        s32 fadeBaseValue = fadeMenu->animationStep * 25;
        fadeMenu->fadeBase = fadeBaseValue;
        if (fadeBaseValue >= 129) {
            fadeMenu->fadeBase = 128;
        }
        if (fadeMenu->fadeBase < 0) {
            fadeMenu->fadeBase = 0;
        }
    }
}

void x3_xglFontSetDepthIndex(s32);
void x3_fontQueueColorState(s32);

/* Draws the three boost prompt rows (not previews). Each one sets its plane level from the fade field, moves the plane
   to its cursor and queues a flagged font row when the slot record has its flag at +296. */
void x3_boostPromptDraw(void) {
    HudSceneStorage *menu = &x3_gHudSceneStorage;
    SlotRecord *slotRecord;
    s32 savedColor;
    s32 flaggedRowX;
    s32 flaggedRowY;

    savedColor = x3_xglFontGetDepthIndex();
    x3_xglFontSetDepthIndex(0x00FFFF01);
    x3_njPlaneSetLevel(&menu->boostPlanes[0].plane, (f32)menu->fadeBase);
    x3_njPlaneDrawGlyph(&menu->boostPlanes[0].plane, 21, 0);
    if (x3_slotGetWordA(0) != 0) {
        slotRecord = x3_slotRecordFetch(0);
        if (slotRecord->pairAFirst != 0) {
            NjPlane *slotPlane = &menu->boostPlanes[1].plane;
            x3_njPlaneSetLevel(slotPlane, (f32)menu->fadeSlotZero);
            x3_njPlaneSetOffset(slotPlane, menu->rowCursorTop.x, menu->rowCursorTop.y);
            x3_njPlaneDrawGlyph(slotPlane, 26, 0);
            flaggedRowX = (((s32)menu->rowCursorTop.x) << 4) + 0x7038;
            flaggedRowY = (((s32)menu->rowCursorTop.y) << 4) + 0x7228;
            x3_fontQueueColorState((s32)((long long)menu->fadeSlotZero << 24 | 0x808080));
            x3_xglFontQueueFlaggedRow(flaggedRowX & 0xFFF8, flaggedRowY & 0xFFF8, 128);
        }
    }
    if (x3_slotGetWordA(1) != 0) {
        slotRecord = x3_slotRecordFetch(1);
        if (slotRecord->pairAFirst != 0) {
            NjPlane *slotPlane = &menu->boostPlanes[2].plane;
            x3_njPlaneSetLevel(slotPlane, (f32)menu->fadeSlotOne);
            x3_njPlaneSetOffset(slotPlane, menu->rowCursorMiddle.x, menu->rowCursorMiddle.y);
            x3_njPlaneDrawGlyph(slotPlane, 26, 0);
            flaggedRowX = (((s32)menu->rowCursorMiddle.x) << 4) + 0x7038;
            flaggedRowY = (((s32)menu->rowCursorMiddle.y) << 4) + 0x7228;
            x3_fontQueueColorState((s32)((long long)menu->fadeSlotOne << 24 | 0x808080));
            x3_xglFontQueueFlaggedRow(flaggedRowX & 0xFFF8, flaggedRowY & 0xFFF8, 16);
        }
    }
    if (x3_slotGetWordA(2) != 0) {
        slotRecord = x3_slotRecordFetch(2);
        if (slotRecord->pairAFirst != 0) {
            NjPlane *slotPlane = &menu->boostPlanes[3].plane;
            x3_njPlaneSetLevel(slotPlane, (f32)menu->fadeSlotTwo);
            x3_njPlaneSetOffset(slotPlane, menu->rowCursorBottom.x, menu->rowCursorBottom.y);
            x3_njPlaneDrawGlyph(slotPlane, 26, 0);
            flaggedRowX = (((s32)menu->rowCursorBottom.x) << 4) + 0x7038;
            flaggedRowY = (((s32)menu->rowCursorBottom.y) << 4) + 0x7228;
            x3_fontQueueColorState((s32)((long long)menu->fadeSlotTwo << 24 | 0x808080));
            x3_xglFontQueueFlaggedRow(flaggedRowX & 0xFFF8, flaggedRowY & 0xFFF8, 32);
        }
    }
    x3_xglFontSetDepthIndex(savedColor);
}

/* Resets the boost gauge block: the groups go to the panel origin, the plane records are initialised (mode, origin
   or tint in the original order) and the two bar value/total pairs are cleared. */
void x3_boostGaugeGroupsReset(void) {
    HudSceneStorage *menu = &gBoostGauge;
    f32 originX;
    f32 originY;
    f32 tintG;
    f32 zeroF;

    zeroF = 0.0f;
    menu->level2 = zeroF;
    menu->level1 = zeroF;
    menu->panel.x = x3_gBoostPromptRowMinimum[0];
    menu->panel.y = x3_gBoostPromptRowMinimum[1];
    menu->groupOrigin[0].x = x3_gBoostPromptRowMinimum[0];
    menu->groupOrigin[0].y = x3_gBoostPromptRowMinimum[1];
    menu->groupOrigin[1].x = x3_gBoostPromptRowMinimum[0];
    menu->groupOrigin[1].y = x3_gBoostPromptRowMinimum[1];
    menu->level0 = zeroF;
    menu->groupOrigin[2].x = x3_gBoostPromptRowMinimum[0];
    menu->groupOrigin[2].y = x3_gBoostPromptRowMinimum[1];

    originX = 64.0f;
    x3_njPlaneInit(&menu->slotPlanes[0].plane);
    originY = 11.0f;
    x3_njPlaneSetMode(&menu->slotPlanes[0].plane, 2);
    x3_njPlaneInit(&menu->slotPlanes[1].plane);
    tintG = 137.0f;
    x3_njPlaneSetMode(&menu->slotPlanes[1].plane, 2);
    x3_njPlaneInit(&menu->slotPlanes[2].plane);
    x3_njPlaneSetMode(&menu->slotPlanes[2].plane, 16);
    x3_njPlaneSetSize(&menu->slotPlanes[2].plane, originX, originY);
    x3_njPlaneInit(&menu->slotPlanes[3].plane);
    x3_njPlaneSetTint(&menu->slotPlanes[3].plane, 128.0f, tintG, 249.0f);
    x3_njPlaneInit(&menu->slotPlanes[4].plane);
    x3_njPlaneSetTint(&menu->slotPlanes[4].plane, 100.0f, 104.0f, 161.0f);
    x3_njPlaneInit(&menu->slotPlanes[5].plane);
    x3_njPlaneSetMode(&menu->slotPlanes[5].plane, 2);
    x3_njPlaneInit(&menu->slotPlanes[6].plane);
    x3_njPlaneSetMode(&menu->slotPlanes[6].plane, 2);
    x3_njPlaneInit(&menu->slotPlanes[7].plane);
    x3_njPlaneSetMode(&menu->slotPlanes[7].plane, 2);
    x3_njPlaneInit(&menu->slotPlanes[8].plane);
    x3_njPlaneSetMode(&menu->slotPlanes[8].plane, 16);
    x3_njPlaneSetSize(&menu->slotPlanes[8].plane, originX, originY);
    x3_njPlaneInit(&menu->slotPlanes[9].plane);
    x3_njPlaneSetTint(&menu->slotPlanes[9].plane, 200.0f, 141.0f, 141.0f);
    x3_njPlaneInit(&menu->slotPlanes[10].plane);
    x3_njPlaneSetTint(&menu->slotPlanes[10].plane, tintG, 97.0f, 101.0f);
    x3_njPlaneInit(&menu->slotPlanes[11].plane);
    x3_njPlaneSetMode(&menu->slotPlanes[11].plane, 2);
    x3_njPlaneInit(&menu->slotPlanes[12].plane);
    x3_njPlaneSetMode(&menu->slotPlanes[12].plane, 2);

    menu->barTotalA = 0;
    menu->barValueA = 0;
    menu->maxStockA = 0;
    menu->stockA = 0;
    menu->barTotalB = 0;
    menu->barValueB = 0;
    menu->maxStockB = 0;
    menu->stockB = 0;
}

/* Stores requestedLevel as the x of boost prompt row slotNumber (the group origin), raised to
 * gBoostPromptRowMinimum[0] when it is lower. Called by sceneLevelStep (hudScene.c) with the three row positions. */
void x3_boostPromptRowSet(s32 slotNumber, f32 requestedLevel) {
    SlotGroupPosition *row;
    f32 levelMinimum;
    f32 levelValue;

    levelValue = requestedLevel;
    levelMinimum = x3_gBoostPromptRowMinimum[0];
    row = &x3_gHudSceneStorage.groupOrigin[slotNumber];
    row->x = levelValue;
    if (levelValue < levelMinimum) {
        row->x = levelMinimum;
    }
}

void x3_njPlaneSetBounds(NjPlane *, s32, s32, s32, s32);

/* Places the label planes of both groups at their origins, then sets the two fill bars: a bar is
   width = value * 64 / total, clamped at zero, drawn at the panel origin. The bars are planes C and H. */
void x3_boostGaugeBarsUpdate(void) {
    HudSceneStorage *menu = &x3_gHudSceneStorage;
    NjPlane *barPlaneA = &menu->slotPlanes[2].plane;
    s32 barTotal;
    s32 barWidth;
    f32 barOriginX;

    x3_njPlaneSetOffset(&menu->slotPlanes[12].plane, menu->groupOrigin[0].x + 2.0f, menu->groupOrigin[0].y + 55.0f);
    x3_njPlaneSetOffset(&menu->slotPlanes[0].plane, menu->groupOrigin[1].x, menu->groupOrigin[1].y + 5.0f);
    x3_njPlaneSetOffset(&menu->slotPlanes[1].plane, menu->groupOrigin[1].x, menu->groupOrigin[1].y + 15.0f);
    x3_njPlaneSetOffset(barPlaneA, menu->groupOrigin[1].x, menu->groupOrigin[1].y + 15.0f);
    x3_njPlaneSetOffset(&menu->slotPlanes[3].plane, menu->groupOrigin[1].x + 66.0f, menu->groupOrigin[1].y + 8.0f);
    x3_njPlaneSetOffset(&menu->slotPlanes[4].plane, menu->groupOrigin[1].x + 90.0f, menu->groupOrigin[1].y + 8.0f);
    x3_njPlaneSetOffset(&menu->slotPlanes[5].plane, menu->groupOrigin[1].x, menu->groupOrigin[1].y + 15.0f);
    x3_njPlaneSetOffset(&menu->slotPlanes[6].plane, menu->groupOrigin[2].x, menu->groupOrigin[2].y + 30.0f);
    x3_njPlaneSetOffset(&menu->slotPlanes[7].plane, menu->groupOrigin[2].x, menu->groupOrigin[2].y + 40.0f);
    x3_njPlaneSetOffset(&menu->slotPlanes[8].plane, menu->groupOrigin[2].x, menu->groupOrigin[2].y + 40.0f);
    x3_njPlaneSetOffset(&menu->slotPlanes[9].plane, menu->groupOrigin[2].x + 66.0f, menu->groupOrigin[2].y + 33.0f);
    x3_njPlaneSetOffset(&menu->slotPlanes[10].plane, menu->groupOrigin[2].x + 90.0f, menu->groupOrigin[2].y + 33.0f);
    x3_njPlaneSetOffset(&menu->slotPlanes[11].plane, menu->groupOrigin[2].x, menu->groupOrigin[2].y + 40.0f);

    barTotal = menu->barTotalA;
    if (menu->maxStockA == menu->stockA) {
        menu->barValueA = barTotal;
    }
    if (menu->maxStockB == menu->stockB) {
        menu->barValueB = menu->barTotalB;
    }
    if (barTotal > 0) {
        barWidth = (menu->barValueA << 6) / barTotal;
        barOriginX = (f32)barWidth;
        if (barOriginX <= 0.0f) {
            barOriginX = 0.0f;
            barWidth = 0;
        }
        x3_njPlaneSetSize(barPlaneA, barOriginX, 10.0f);
        x3_njPlaneSetBounds(barPlaneA, 0, 0, barWidth, 10);
    }

    {
        HudSceneStorage *menuB = &gBoostGauge;
        s32 barTotalB = menuB->barTotalB;
        if (barTotalB > 0) {
            NjPlane *barPlaneB;
            barWidth = (menuB->barValueB << 6) / barTotalB;
            barOriginX = (f32)barWidth;
            if (barOriginX <= 0.0f) {
                barOriginX = 0.0f;
                barWidth = 0;
            }
            barPlaneB = &menuB->slotPlanes[8].plane;
            x3_njPlaneSetSize(barPlaneB, barOriginX, 10.0f);
            x3_njPlaneSetBounds(barPlaneB, 0, 0, barWidth, 10);
        }
    }
}

extern const s32 x3_gBoostSparkOffsets[18];

/* Draws the two sparkle rings: the eight x/y offsets in gBoostSparkOffsets place a plane each, mode 34, level taken
   from the sine wave, when the group's flag pair says it is shown. */
void x3_boostGaugeSparkleDraw(void) {
    NjPlaneWithTail sparkPlane;
    s32 i;
    s32 originX;
    s32 originY;
    HudSceneStorage *menu = &gBoostGauge;

    if (menu->maxStockA == menu->stockA) {
        originX = (s32)menu->groupOrigin[1].x;
        originY = (s32)(menu->groupOrigin[1].y + 15.0f);
        for (i = 0; i < 8; i++) {
            x3_njPlaneInit(&sparkPlane.plane);
            x3_njPlaneSetOffset(&sparkPlane.plane, (f32)(originX + x3_gBoostSparkOffsets[i * 2]),
                             (f32)(originY + x3_gBoostSparkOffsets[i * 2 + 1]));
            x3_njPlaneSetMode(&sparkPlane.plane, 34);
            x3_njPlaneSetLevel(&sparkPlane.plane, (f32)(u8)(x3_sineWaveMidGet() >> 1));
            x3_njPlaneDrawGlyph(&sparkPlane.plane, 24, 0);
        }
    }
    menu = &gBoostGauge;
    if (menu->maxStockB == menu->stockB) {
        originX = (s32)menu->groupOrigin[2].x;
        originY = (s32)(menu->groupOrigin[2].y + 40.0f);
        for (i = 0; i < 8; i++) {
            x3_njPlaneInit(&sparkPlane.plane);
            x3_njPlaneSetOffset(&sparkPlane.plane, (f32)(originX + x3_gBoostSparkOffsets[i * 2]),
                             (f32)(originY + x3_gBoostSparkOffsets[i * 2 + 1]));
            x3_njPlaneSetMode(&sparkPlane.plane, 34);
            x3_njPlaneSetLevel(&sparkPlane.plane, (f32)(u8)(x3_sineWaveMidGet() >> 1));
            x3_njPlaneDrawGlyph(&sparkPlane.plane, 25, 0);
        }
    }
}

typedef unsigned short u16;

typedef long long s64;

s32 x3_xglFontGetStateMask(void);
void x3_hudShadowRuleDraw(s32, s32, s32, s32);

/* Draws the boost gauge frame and sprites: the panel rectangle, the three groups' planes with their levels (each
   level clamped to 128, the bar planes to 32) and their cursor sprites, then the shadow pair and the sparkles. */
void x3_boostGaugeDraw(void) {
    HudSceneStorage *menu = &gBoostGauge;
    NjPlane *slotPlaneBase = &menu->slotPlanes[12].plane;
    NjPlane *planeJ = &menu->slotPlanes[12].plane;
    FontRect rect;
    s32 savedColor;
    s32 savedMask;
    s32 level;
    f32 levelF;

    savedColor = x3_xglFontGetDepthIndex();
    savedMask = x3_xglFontGetStateMask();
    level = (s32)menu->level0;
    if (level > 64) {
        level = 64;
    }
    x3_xglFontSetDepthIndex(0xFFFF01);
    rect.left = (((s32)menu->panel.x) << 4) + 0x6FF8;
    rect.top = (((s32)menu->panel.y) << 4) + 0x71F8;
    rect.right = (((s32)menu->panel.x + 113) << 4) + 0x6FF8;
    rect.bottom = (((s32)menu->panel.y + 55) << 4) + 0x71F8;
    x3_fontQueueRectTwoColors(&rect, 0, level << 24, 0x101);

    level = (s32)menu->level2;
    if (level > 128) {
        level = 128;
    }
    levelF = (f32)level;
    x3_njPlaneSetLevel(&menu->slotPlanes[0].plane, levelF);
    x3_njPlaneSetLevel(&menu->slotPlanes[1].plane, levelF);
    x3_njPlaneSetLevel(&menu->slotPlanes[2].plane, levelF);
    x3_njPlaneSetLevel(&menu->slotPlanes[3].plane, levelF);
    x3_njPlaneSetLevel(&menu->slotPlanes[4].plane, levelF);
    if (level > 32) {
        level = 32;
    }
    x3_njPlaneSetLevel(&menu->slotPlanes[5].plane, (f32)level);
    x3_njPlaneDrawGlyph(&menu->slotPlanes[0].plane, 27, 0);
    x3_njPlaneDrawGlyph(&menu->slotPlanes[1].plane, 23, 0);
    x3_njPlaneDrawGlyph(&menu->slotPlanes[5].plane, 24, 0);
    x3_njPlaneDrawGlyph(&menu->slotPlanes[2].plane, 24, 0);
    x3_njPlaneDrawDigitsReversed(&menu->slotPlanes[3].plane, menu->stockA, 1, 1);

    level = (s32)menu->level2;
    if (level > 128) {
        level = 128;
    }
    x3_fontQueueColorState((s32)((s64)level << 24 | 0xA16864));
    rect.left = (((s32)menu->groupOrigin[1].x) << 4) + 0x74F8;
    rect.top = (((s32)menu->groupOrigin[1].y) << 4) + 0x7288;
    x3_xglFontQueueCursorSprite(rect.left, rect.top, 17);
    x3_njPlaneDrawDigitsReversed(&menu->slotPlanes[4].plane, menu->maxStockA, 1, 1);

    level = (s32)menu->level1;
    if (level > 128) {
        level = 128;
    }
    levelF = (f32)level;
    x3_njPlaneSetLevel(&menu->slotPlanes[6].plane, levelF);
    x3_njPlaneSetLevel(&menu->slotPlanes[7].plane, levelF);
    x3_njPlaneSetLevel(&menu->slotPlanes[8].plane, levelF);
    x3_njPlaneSetLevel(&menu->slotPlanes[9].plane, levelF);
    x3_njPlaneSetLevel(&menu->slotPlanes[10].plane, levelF);
    if (level > 32) {
        level = 32;
    }
    x3_njPlaneSetLevel(&menu->slotPlanes[11].plane, (f32)level);
    x3_njPlaneDrawGlyph(&menu->slotPlanes[6].plane, 28, 0);
    x3_njPlaneDrawGlyph(&menu->slotPlanes[7].plane, 23, 0);
    x3_njPlaneDrawGlyph(&menu->slotPlanes[11].plane, 25, 0);
    x3_njPlaneDrawGlyph(&menu->slotPlanes[8].plane, 25, 0);
    x3_njPlaneDrawDigitsReversed(&menu->slotPlanes[9].plane, menu->stockB, 1, 1);

    level = (s32)menu->level2;
    if (level > 128) {
        level = 128;
    }
    x3_fontQueueColorState((s32)((s64)level << 24 | 0x656189));
    rect.left = (((s32)menu->groupOrigin[2].x) << 4) + 0x74F8;
    rect.top = (((s32)menu->groupOrigin[2].y) << 4) + 0x7418;
    x3_xglFontQueueCursorSprite(rect.left, rect.top, 17);
    x3_njPlaneDrawDigitsReversed(&menu->slotPlanes[10].plane, menu->maxStockB, 1, 1);

    x3_hudShadowRuleDraw((s32)(menu->groupOrigin[0].x + 1.0f), (s32)(menu->panel.y + 55.0f), 112, (s32)menu->level0);
    x3_njPlaneSetLevel(slotPlaneBase, menu->level0);
    x3_njPlaneDrawGlyph(planeJ, 19, 0);
    x3_boostGaugeSparkleDraw();
    x3_fontQueueColorState(savedMask);
    x3_xglFontSetDepthIndex(savedColor);
}

s32 x3_slotPairActive(void);

/* Draws the wave plane while slotPairActive() is nonzero: placed at gWavePlaneOffset, mode 2, level 0x80 less twice
 * the sine wave value, glyph 0x15. Called by sceneDrawLayers (hudScene.c). */
void x3_wavePlaneDraw(void) {
    NjPlaneWithTail wavePlane;
    s32 sineValue;

    if (x3_slotPairActive() != 0) {
        x3_njPlaneInit(&wavePlane.plane);
        x3_njPlaneSetOffset(&wavePlane.plane, x3_gWavePlaneOffset[0], x3_gWavePlaneOffset[1]);
        x3_njPlaneSetMode(&wavePlane.plane, 2);
        sineValue = x3_sineWaveFastGet();
        x3_njPlaneSetLevel(&wavePlane.plane, 0x80 - (sineValue * 2));
        x3_njPlaneDrawGlyph(&wavePlane.plane, 0x15, 0);
    }
}


/* Points the target reticles at an actor: reticleSetColourSet writes the colour set of all eight records, then
 * reticleAssignActor hands the actor to the reticles (it sets no mode or tail in the usual sense). Called by the battle
 * unit panel (src/ov02/battle_unit_panel.c). */
void x3_reticlePoint(struct XenoActor *actor, s32 colourSet) {
    x3_reticleSetColourSet(colourSet);
    x3_reticleAssignActor(actor);
}
