#include "common.h"

typedef int s32;

typedef float f32;

typedef unsigned char u8;

const f32 x3_gWavePlaneOffset[4] = {12.0f, 12.0f, 0.0f, 0.0f};

const f32 x3_gBoostPromptRowMinimum[4] = {399.0f, 30.0f, 0.0f, 0.0f};

extern u8 gBoostGaugePlanes[384];
void x3_njPlaneInit();
void x3_njPlaneSetMode();

/* Resets the boost gauge block at gHudSceneStorage: four plane records start in mode 2 and the step and fade counters
   are cleared. The block base is gBoostGaugePlanes - 0x120 (the plane array starts at +0x120). */
void x3_boostGaugePlanesReset(void) {
    x3_njPlaneInit(gBoostGaugePlanes);
    x3_njPlaneSetMode(gBoostGaugePlanes, 2);
    x3_njPlaneInit(gBoostGaugePlanes + 0xC0);
    x3_njPlaneSetMode(gBoostGaugePlanes + 0xC0, 2);
    x3_njPlaneInit(gBoostGaugePlanes + 0x180);
    x3_njPlaneSetMode(gBoostGaugePlanes + 0x180, 2);
    x3_njPlaneInit(gBoostGaugePlanes + 0x240);
    x3_njPlaneSetMode(gBoostGaugePlanes + 0x240, 2);
    {
        u8 *menuBase = gBoostGaugePlanes - 0x120;
        *(s32 *)(menuBase + 0x420) = 0;
        *(s32 *)(menuBase + 0x424) = 0;
        *(s32 *)(menuBase + 0x428) = 0;
        *(s32 *)(menuBase + 0x42C) = 0;
        *(s32 *)(menuBase + 0x430) = 0;
    }
}

typedef struct PointRow {
    f32 x;
    f32 y;
    f32 pad[2];
} PointRow;

typedef struct SlotGroupPosition {
    f32 x;
    f32 y;
} SlotGroupPosition;

/* One 0xC0-byte plane record of the slot menu block (the NjPlane view is not used: the size differs). */
typedef struct SlotMenuPlane {
    u8 unk_00[0xC0];
} SlotMenuPlane;

/* The boost gauge block at gHudSceneStorage (stockX/maxStockX are the stock and maximum stock of the two gauges). Plane
 * records follow the cursors; the bar fields are written by the fill code. */
typedef struct BoostGaugeState {
    s32 active; /* 0x000 */
    u8 unmodeled_004[0xDC];
    PointRow origin;          /* 0x0E0 */
    PointRow rowCursorTop;    /* 0x0F0 */
    PointRow rowCursorMiddle; /* 0x100 */
    PointRow rowCursorBottom; /* 0x110 */
    s32 plane[0xC0];          /* 0x120 */
    s32 animationStep;        /* 0x420 */
    s32 fadeBase;             /* 0x424 */
    s32 fadeSlotZero;         /* 0x428 */
    s32 fadeSlotOne;          /* 0x42C */
    s32 fadeSlotTwo;          /* 0x430 */
    u8 unmodeled_434[0xC];
    PointRow panel;                   /* 0x440, panel.x/panel.y are the panel origin */
    SlotMenuPlane planes[13];         /* 0x450..0xE10 */
    SlotGroupPosition groupOrigin[3]; /* 0xE10, 0xE18, 0xE20 */
    u8 unmodeled_E28[0x8];
    f32 unk_E30;
    f32 unk_E34;
    f32 unk_E38;
    s32 barValueA; /* 0xE3C */
    s32 barTotalA; /* 0xE40 */
    s32 stockA;
    s32 maxStockA;
    s32 barValueB; /* 0xE4C */
    s32 barTotalB; /* 0xE50 */
    s32 stockB;
    s32 maxStockB;
} BoostGaugeState;

extern u8 x3_gHudSceneStorage[];
#define gBoostGauge (*(BoostGaugeState *)x3_gHudSceneStorage)
s32 x3_slotQueryI(s32 visibleSlotIndex);
f32 x3_partyPanelHomeX(void);
void x3_njPlaneSetOffset(void *, f32, f32);

/* Animates the boost gauge display and prompt rows: the origin follows the global float, the three cursors and the fade
   levels move with the step counter (up while active, down otherwise), and the glow fade is derived from the step. */
void x3_boostGaugeAnimate(void) {
    BoostGaugeState *menu;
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
    menu = (BoostGaugeState *)x3_gHudSceneStorage;
    originY = 321.0f;
    menu->origin.y = originY;
    menu->origin.x = originX;
    x3_njPlaneSetOffset(menu->plane, originX, originY);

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
        BoostGaugeState *fadeMenu = (BoostGaugeState *)x3_gHudSceneStorage;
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

extern u8 gSlotPreviewPlaneMiddle[192];
extern u8 gSlotPreviewPlaneBottom[1392];
/* Plane records 6..11 of the slot menu block (0xC0 bytes each); the code reaches them from gHudSceneStorage. */
extern u8 gSlotMenuLatePlanes[1152];
s32 x3_xglFontGetDepthIndex();
void x3_xglFontSetDepthIndex(s32);
void x3_njPlaneSetLevel(void *, f32);
void x3_njPlaneDrawGlyph();
u8 *x3_slotGetWordA(s32);
u8 *x3_slotRecordFetch(s32);
void x3_fontQueueColorState(s32);
void x3_xglFontQueueFlaggedRow(s32, s32, s32);

/* Draws the three boost prompt rows (not previews). Each one sets its plane level from the fade field, moves the plane
   to its cursor and queues a flagged font row when the slot record has its flag at +296. */
void x3_boostPromptDraw(void) {
    u8 *firstPlane;
    BoostGaugeState *menu;
    u8 *slotRowBlock;
    s32 savedColor;
    s32 flaggedRowX;
    s32 flaggedRowY;

    savedColor = x3_xglFontGetDepthIndex();
    x3_xglFontSetDepthIndex(0x00FFFF01);
    firstPlane = gBoostGaugePlanes;
    menu = (BoostGaugeState *)(firstPlane - 0x120);
    x3_njPlaneSetLevel(firstPlane, (f32)menu->fadeBase);
    x3_njPlaneDrawGlyph(firstPlane, 21, 0);
    slotRowBlock = x3_slotGetWordA(0);
    if (slotRowBlock != 0) {
        slotRowBlock = x3_slotRecordFetch(0);
        if (*(s32 *)(slotRowBlock + 296) != 0) {
            u8 *slotPlane = gBoostGaugePlanes + 0xC0;
            x3_njPlaneSetLevel(slotPlane, (f32)menu->fadeSlotZero);
            x3_njPlaneSetOffset(slotPlane, menu->rowCursorTop.x, menu->rowCursorTop.y);
            x3_njPlaneDrawGlyph(slotPlane, 26, 0);
            flaggedRowX = (((s32)menu->rowCursorTop.x) << 4) + 0x7038;
            flaggedRowY = (((s32)menu->rowCursorTop.y) << 4) + 0x7228;
            x3_fontQueueColorState((s32)((long long)menu->fadeSlotZero << 24 | 0x808080));
            x3_xglFontQueueFlaggedRow(flaggedRowX & 0xFFF8, flaggedRowY & 0xFFF8, 128);
        }
    }
    slotRowBlock = x3_slotGetWordA(1);
    if (slotRowBlock != 0) {
        slotRowBlock = x3_slotRecordFetch(1);
        if (*(s32 *)(slotRowBlock + 296) != 0) {
            u8 *slotPlane = gSlotPreviewPlaneMiddle;
            BoostGaugeState *menuB = (BoostGaugeState *)((u8 *)slotPlane - 0x2A0);
            x3_njPlaneSetLevel(slotPlane, (f32)menuB->fadeSlotOne);
            x3_njPlaneSetOffset(slotPlane, menuB->rowCursorMiddle.x, menuB->rowCursorMiddle.y);
            x3_njPlaneDrawGlyph(slotPlane, 26, 0);
            flaggedRowX = (((s32)menuB->rowCursorMiddle.x) << 4) + 0x7038;
            flaggedRowY = (((s32)menuB->rowCursorMiddle.y) << 4) + 0x7228;
            x3_fontQueueColorState((s32)((long long)menuB->fadeSlotOne << 24 | 0x808080));
            x3_xglFontQueueFlaggedRow(flaggedRowX & 0xFFF8, flaggedRowY & 0xFFF8, 16);
        }
    }
    slotRowBlock = x3_slotGetWordA(2);
    if (slotRowBlock != 0) {
        slotRowBlock = x3_slotRecordFetch(2);
        if (*(s32 *)(slotRowBlock + 296) != 0) {
            u8 *slotPlane = gSlotPreviewPlaneBottom;
            BoostGaugeState *menuC = (BoostGaugeState *)((u8 *)slotPlane - 0x360);
            x3_njPlaneSetLevel(slotPlane, (f32)menuC->fadeSlotTwo);
            x3_njPlaneSetOffset(slotPlane, menuC->rowCursorBottom.x, menuC->rowCursorBottom.y);
            x3_njPlaneDrawGlyph(slotPlane, 26, 0);
            flaggedRowX = (((s32)menuC->rowCursorBottom.x) << 4) + 0x7038;
            flaggedRowY = (((s32)menuC->rowCursorBottom.y) << 4) + 0x7228;
            x3_fontQueueColorState((s32)((long long)menuC->fadeSlotTwo << 24 | 0x808080));
            x3_xglFontQueueFlaggedRow(flaggedRowX & 0xFFF8, flaggedRowY & 0xFFF8, 32);
        }
    }
    x3_xglFontSetDepthIndex(savedColor);
}

void x3_njPlaneSetSize(u8 *, f32, f32);
void x3_njPlaneSetTint(u8 *, f32, f32, f32);

/* Resets the boost gauge block: the groups go to the panel origin, the plane records are initialised (mode, origin
   or tint in the original order) and the two bar value/total pairs are cleared. */
void x3_boostGaugeGroupsReset(void) {
    BoostGaugeState *menu = &gBoostGauge;
    f32 originX;
    f32 originY;
    f32 tintG;
    f32 zeroF;

    zeroF = 0.0f;
    menu->unk_E38 = zeroF;
    menu->unk_E34 = zeroF;
    menu->panel.x = x3_gBoostPromptRowMinimum[0];
    menu->panel.y = x3_gBoostPromptRowMinimum[1];
    menu->groupOrigin[0].x = x3_gBoostPromptRowMinimum[0];
    menu->groupOrigin[0].y = x3_gBoostPromptRowMinimum[1];
    menu->groupOrigin[1].x = x3_gBoostPromptRowMinimum[0];
    menu->groupOrigin[1].y = x3_gBoostPromptRowMinimum[1];
    menu->unk_E30 = zeroF;
    menu->groupOrigin[2].x = x3_gBoostPromptRowMinimum[0];
    menu->groupOrigin[2].y = x3_gBoostPromptRowMinimum[1];

    originX = 64.0f;
    x3_njPlaneInit(menu->planes[0].unk_00);
    originY = 11.0f;
    x3_njPlaneSetMode(menu->planes[0].unk_00, 2);
    x3_njPlaneInit(menu->planes[1].unk_00);
    tintG = 137.0f;
    x3_njPlaneSetMode(menu->planes[1].unk_00, 2);
    x3_njPlaneInit(menu->planes[2].unk_00);
    x3_njPlaneSetMode(menu->planes[2].unk_00, 16);
    x3_njPlaneSetSize(menu->planes[2].unk_00, originX, originY);
    x3_njPlaneInit(menu->planes[3].unk_00);
    x3_njPlaneSetTint(menu->planes[3].unk_00, 128.0f, tintG, 249.0f);
    x3_njPlaneInit(menu->planes[4].unk_00);
    x3_njPlaneSetTint(menu->planes[4].unk_00, 100.0f, 104.0f, 161.0f);
    x3_njPlaneInit(menu->planes[5].unk_00);
    x3_njPlaneSetMode(menu->planes[5].unk_00, 2);
    x3_njPlaneInit(menu->planes[6].unk_00);
    x3_njPlaneSetMode(menu->planes[6].unk_00, 2);
    x3_njPlaneInit(menu->planes[7].unk_00);
    x3_njPlaneSetMode(menu->planes[7].unk_00, 2);
    x3_njPlaneInit(menu->planes[8].unk_00);
    x3_njPlaneSetMode(menu->planes[8].unk_00, 16);
    x3_njPlaneSetSize(menu->planes[8].unk_00, originX, originY);
    x3_njPlaneInit(menu->planes[9].unk_00);
    x3_njPlaneSetTint(menu->planes[9].unk_00, 200.0f, 141.0f, 141.0f);
    x3_njPlaneInit(menu->planes[10].unk_00);
    x3_njPlaneSetTint(menu->planes[10].unk_00, tintG, 97.0f, 101.0f);
    x3_njPlaneInit(menu->planes[11].unk_00);
    x3_njPlaneSetMode(menu->planes[11].unk_00, 2);
    x3_njPlaneInit(menu->planes[12].unk_00);
    x3_njPlaneSetMode(menu->planes[12].unk_00, 2);

    menu->barTotalA = 0;
    menu->barValueA = 0;
    menu->maxStockA = 0;
    menu->stockA = 0;
    menu->barTotalB = 0;
    menu->barValueB = 0;
    menu->maxStockB = 0;
    menu->stockB = 0;
}

typedef struct SlotLevelEntry {
    f32 slotLevel;
    u8 unk_04[0x4];
} SlotLevelEntry;

extern SlotLevelEntry gBoostPromptRowTable[];

/* Stores requestedLevel as the y of boost prompt row slotNumber in gBoostPromptRowTable, raised to
 * gBoostPromptRowMinimum[0] when it is lower. Called by sceneLevelStep (hudScene.c) with the three row positions. */
void x3_boostPromptRowSet(s32 slotNumber, f32 requestedLevel) {
    SlotLevelEntry *slotLevelEntry;
    f32 levelMinimum;
    f32 levelValue;

    levelValue = requestedLevel;
    levelMinimum = x3_gBoostPromptRowMinimum[0];
    slotLevelEntry = &gBoostPromptRowTable[slotNumber];
    slotLevelEntry->slotLevel = levelValue;
    if (levelValue < levelMinimum) {
        slotLevelEntry->slotLevel = levelMinimum;
    }
}

extern u8 gSlotLabelPlane[192];
void x3_njPlaneSetBounds(u8 *, s32, s32, s32, s32);

/* Places the label planes of both groups at their origins, then sets the two fill bars: a bar is
   width = value * 64 / total, clamped at zero, drawn at the panel origin. The bars are planes C and H. */
void x3_boostGaugeBarsUpdate(void) {
    u8 *slotPlaneBase = gSlotLabelPlane;
    u8 *barPlaneA = slotPlaneBase - 1920;
    BoostGaugeState *menu = (BoostGaugeState *)(slotPlaneBase - 3408);
    s32 barTotal;
    s32 barWidth;
    f32 barOriginX;

    x3_njPlaneSetOffset(slotPlaneBase, menu->groupOrigin[0].x + 2.0f, menu->groupOrigin[0].y + 55.0f);
    x3_njPlaneSetOffset(slotPlaneBase - 2304, menu->groupOrigin[1].x, menu->groupOrigin[1].y + 5.0f);
    x3_njPlaneSetOffset(slotPlaneBase - 2112, menu->groupOrigin[1].x, menu->groupOrigin[1].y + 15.0f);
    x3_njPlaneSetOffset(barPlaneA, menu->groupOrigin[1].x, menu->groupOrigin[1].y + 15.0f);
    x3_njPlaneSetOffset(slotPlaneBase - 1728, menu->groupOrigin[1].x + 66.0f, menu->groupOrigin[1].y + 8.0f);
    x3_njPlaneSetOffset(slotPlaneBase - 1536, menu->groupOrigin[1].x + 90.0f, menu->groupOrigin[1].y + 8.0f);
    x3_njPlaneSetOffset(slotPlaneBase - 1344, menu->groupOrigin[1].x, menu->groupOrigin[1].y + 15.0f);
    x3_njPlaneSetOffset(slotPlaneBase - 1152, menu->groupOrigin[2].x, menu->groupOrigin[2].y + 30.0f);
    x3_njPlaneSetOffset(slotPlaneBase - 960, menu->groupOrigin[2].x, menu->groupOrigin[2].y + 40.0f);
    x3_njPlaneSetOffset(slotPlaneBase - 768, menu->groupOrigin[2].x, menu->groupOrigin[2].y + 40.0f);
    x3_njPlaneSetOffset(slotPlaneBase - 576, menu->groupOrigin[2].x + 66.0f, menu->groupOrigin[2].y + 33.0f);
    x3_njPlaneSetOffset(slotPlaneBase - 384, menu->groupOrigin[2].x + 90.0f, menu->groupOrigin[2].y + 33.0f);
    x3_njPlaneSetOffset(slotPlaneBase - 192, menu->groupOrigin[2].x, menu->groupOrigin[2].y + 40.0f);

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
        BoostGaugeState *menuB = &gBoostGauge;
        s32 barTotalB = menuB->barTotalB;
        if (barTotalB > 0) {
            u8 *barPlaneB;
            barWidth = (menuB->barValueB << 6) / barTotalB;
            barOriginX = (f32)barWidth;
            if (barOriginX <= 0.0f) {
                barOriginX = 0.0f;
                barWidth = 0;
            }
            barPlaneB = (u8 *)menuB + 2640;
            x3_njPlaneSetSize(barPlaneB, barOriginX, 10.0f);
            x3_njPlaneSetBounds(barPlaneB, 0, 0, barWidth, 10);
        }
    }
}

extern const s32 x3_gBoostSparkOffsets[18];
unsigned int x3_sineWaveMidGet(void);

/* Draws the two sparkle rings: the eight x/y offsets in gBoostSparkOffsets place a plane each, mode 34, level taken
   from the sine wave, when the group's flag pair says it is shown. */
void x3_boostGaugeSparkleDraw(void) {
    s32 sparkPlane[0x30];
    s32 i;
    s32 originX;
    s32 originY;
    BoostGaugeState *menu = &gBoostGauge;

    if (menu->maxStockA == menu->stockA) {
        originX = (s32)menu->groupOrigin[1].x;
        originY = (s32)(menu->groupOrigin[1].y + 15.0f);
        for (i = 0; i < 8; i++) {
            x3_njPlaneInit(sparkPlane);
            x3_njPlaneSetOffset(sparkPlane, (f32)(originX + x3_gBoostSparkOffsets[i * 2]),
                             (f32)(originY + x3_gBoostSparkOffsets[i * 2 + 1]));
            x3_njPlaneSetMode(sparkPlane, 34);
            x3_njPlaneSetLevel(sparkPlane, (f32)(u8)(x3_sineWaveMidGet() >> 1));
            x3_njPlaneDrawGlyph(sparkPlane, 24, 0);
        }
    }
    menu = &gBoostGauge;
    if (menu->maxStockB == menu->stockB) {
        originX = (s32)menu->groupOrigin[2].x;
        originY = (s32)(menu->groupOrigin[2].y + 40.0f);
        for (i = 0; i < 8; i++) {
            x3_njPlaneInit(sparkPlane);
            x3_njPlaneSetOffset(sparkPlane, (f32)(originX + x3_gBoostSparkOffsets[i * 2]),
                             (f32)(originY + x3_gBoostSparkOffsets[i * 2 + 1]));
            x3_njPlaneSetMode(sparkPlane, 34);
            x3_njPlaneSetLevel(sparkPlane, (f32)(u8)(x3_sineWaveMidGet() >> 1));
            x3_njPlaneDrawGlyph(sparkPlane, 25, 0);
        }
    }
}

extern u8 gSlotMenuPlaneBytes[];

typedef unsigned short u16;

typedef long long s64;

s32 x3_xglFontGetStateMask(void);
void x3_fontQueueRectTwoColors(u16 *, s32, s32, s32);
void x3_xglFontQueueCursorSprite(s32, s32, s32);
void x3_hudShadowRuleDraw(s32, s32, s32, s32);
void x3_njPlaneDrawDigitsReversed(void *, s32, s32, s32);

/* Draws the boost gauge frame and sprites: the panel rectangle, the three groups' planes with their levels (each
   level clamped to 128, the bar planes to 32) and their cursor sprites, then the shadow pair and the sparkles. */
void x3_boostGaugeDraw(void) {
    BoostGaugeState *menu = &gBoostGauge;
    u8 *slotPlaneBase = gSlotLabelPlane;
    u8 *planeJ = gSlotMenuPlaneBytes + 192;
    u16 rect[4];
    s32 savedColor;
    s32 savedMask;
    s32 level;
    f32 levelF;

    savedColor = x3_xglFontGetDepthIndex();
    savedMask = x3_xglFontGetStateMask();
    level = (s32)menu->unk_E30;
    if (level > 64) {
        level = 64;
    }
    x3_xglFontSetDepthIndex(0xFFFF01);
    rect[0] = (((s32)menu->panel.x) << 4) + 0x6FF8;
    rect[1] = (((s32)menu->panel.y) << 4) + 0x71F8;
    rect[2] = (((s32)menu->panel.x + 113) << 4) + 0x6FF8;
    rect[3] = (((s32)menu->panel.y + 55) << 4) + 0x71F8;
    x3_fontQueueRectTwoColors(rect, 0, level << 24, 0x101);

    level = (s32)menu->unk_E38;
    if (level > 128) {
        level = 128;
    }
    levelF = (f32)level;
    x3_njPlaneSetLevel(menu->planes[0].unk_00, levelF);
    x3_njPlaneSetLevel(menu->planes[1].unk_00, levelF);
    x3_njPlaneSetLevel(menu->planes[2].unk_00, levelF);
    x3_njPlaneSetLevel(menu->planes[3].unk_00, levelF);
    x3_njPlaneSetLevel(menu->planes[4].unk_00, levelF);
    if (level > 32) {
        level = 32;
    }
    x3_njPlaneSetLevel(menu->planes[5].unk_00, (f32)level);
    x3_njPlaneDrawGlyph(menu->planes[0].unk_00, 27, 0);
    x3_njPlaneDrawGlyph(menu->planes[1].unk_00, 23, 0);
    x3_njPlaneDrawGlyph(menu->planes[5].unk_00, 24, 0);
    x3_njPlaneDrawGlyph(menu->planes[2].unk_00, 24, 0);
    x3_njPlaneDrawDigitsReversed(menu->planes[3].unk_00, menu->stockA, 1, 1);

    level = (s32)menu->unk_E38;
    if (level > 128) {
        level = 128;
    }
    x3_fontQueueColorState((s32)((s64)level << 24 | 0xA16864));
    rect[0] = (((s32)menu->groupOrigin[1].x) << 4) + 0x74F8;
    rect[1] = (((s32)menu->groupOrigin[1].y) << 4) + 0x7288;
    x3_xglFontQueueCursorSprite(rect[0], rect[1], 17);
    x3_njPlaneDrawDigitsReversed(menu->planes[4].unk_00, menu->maxStockA, 1, 1);

    level = (s32)menu->unk_E34;
    if (level > 128) {
        level = 128;
    }
    levelF = (f32)level;
    x3_njPlaneSetLevel(menu->planes[6].unk_00, levelF);
    x3_njPlaneSetLevel(menu->planes[7].unk_00, levelF);
    x3_njPlaneSetLevel(menu->planes[8].unk_00, levelF);
    x3_njPlaneSetLevel(menu->planes[9].unk_00, levelF);
    x3_njPlaneSetLevel(menu->planes[10].unk_00, levelF);
    if (level > 32) {
        level = 32;
    }
    x3_njPlaneSetLevel(menu->planes[11].unk_00, (f32)level);
    x3_njPlaneDrawGlyph(menu->planes[6].unk_00, 28, 0);
    x3_njPlaneDrawGlyph(menu->planes[7].unk_00, 23, 0);
    x3_njPlaneDrawGlyph(menu->planes[11].unk_00, 25, 0);
    x3_njPlaneDrawGlyph(menu->planes[8].unk_00, 25, 0);
    x3_njPlaneDrawDigitsReversed(menu->planes[9].unk_00, menu->stockB, 1, 1);

    level = (s32)menu->unk_E38;
    if (level > 128) {
        level = 128;
    }
    x3_fontQueueColorState((s32)((s64)level << 24 | 0x656189));
    rect[0] = (((s32)menu->groupOrigin[2].x) << 4) + 0x74F8;
    rect[1] = (((s32)menu->groupOrigin[2].y) << 4) + 0x7418;
    x3_xglFontQueueCursorSprite(rect[0], rect[1], 17);
    x3_njPlaneDrawDigitsReversed(menu->planes[10].unk_00, menu->maxStockB, 1, 1);

    x3_hudShadowRuleDraw((s32)(menu->groupOrigin[0].x + 1.0f), (s32)(menu->panel.y + 55.0f), 112, (s32)menu->unk_E30);
    x3_njPlaneSetLevel(slotPlaneBase, menu->unk_E30);
    x3_njPlaneDrawGlyph(planeJ, 19, 0);
    x3_boostGaugeSparkleDraw();
    x3_fontQueueColorState(savedMask);
    x3_xglFontSetDepthIndex(savedColor);
}

s32 x3_slotPairActive();
s32 x3_sineWaveFastGet();

/* Draws the wave plane while slotPairActive() is nonzero: placed at gWavePlaneOffset, mode 2, level 0x80 less twice
 * the sine wave value, glyph 0x15. Called by sceneDrawLayers (hudScene.c). */
void x3_wavePlaneDraw(void) {
    s32 wavePlane[0x30];
    s32 sineValue;

    if (x3_slotPairActive() != 0) {
        x3_njPlaneInit(&wavePlane[0]);
        x3_njPlaneSetOffset(&wavePlane[0], x3_gWavePlaneOffset[0], x3_gWavePlaneOffset[1]);
        x3_njPlaneSetMode(&wavePlane[0], 2);
        sineValue = x3_sineWaveFastGet();
        x3_njPlaneSetLevel(&wavePlane[0], 0x80 - (sineValue * 2));
        x3_njPlaneDrawGlyph(&wavePlane[0], 0x15, 0);
    }
}

s32 x3_reticleAssignActor(s32);
s32 x3_reticleSetColourSet(s32);

/* Points the target reticles at an actor: reticleSetColourSet writes the colour set of all eight records, then
 * reticleAssignActor hands the actor to the reticles (it sets no mode or tail in the usual sense). Called by the battle
 * unit panel (src/ov02/battle_unit_panel.c). */
void x3_reticlePoint(s32 actorHandle, s32 colourSet) {
    x3_reticleSetColourSet(colourSet);
    x3_reticleAssignActor(actorHandle);
}

extern SlotLevelEntry gBoostPromptRowTable[10];