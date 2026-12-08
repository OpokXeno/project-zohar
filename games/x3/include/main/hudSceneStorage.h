/* header_harvest: hand-maintained (the HUD scene storage shared by hudScene.c and boostGauge.c). */
#ifndef INCLUDE_MAIN_HUDSCENESTORAGE_H
#define INCLUDE_MAIN_HUDSCENESTORAGE_H

#include "shared.h"
#include "main/njPlane.h"

/* A position with the two padding floats of a vector row. */
typedef struct PointRow {
    f32 x;
    f32 y;
    f32 pad[2];
} PointRow;

typedef struct SlotGroupPosition {
    f32 x;
    f32 y;
} SlotGroupPosition;

typedef struct SceneWordQuad {
    s32 word0;
    s32 word1;
    s32 word2;
    s32 word3;
} SceneWordQuad;

/* The HUD scene block (hudScene.c, boostGauge.c): the boost gauge with its prompt rows and its planes, and at the end the
 * two bar value pairs, which the scene also reads as a pair of word quads. The words that follow it (the cell marker
 * and the scene counters) are x3_gCellMarker, x3_gSceneSecondWord and x3_sceneMaskBits. The boost prompt rows of the
 * scene level step are the x of groupOrigin[0..2]. */
typedef struct HudSceneStorage {
    s32 active; /* 0x000: the boost gauge flag, cleared by sceneSystemsInit */
    u8 unmodeled_004[0xDC];
    PointRow origin;                 /* 0x0E0 */
    PointRow rowCursorTop;           /* 0x0F0 */
    PointRow rowCursorMiddle;        /* 0x100 */
    PointRow rowCursorBottom;        /* 0x110 */
    NjPlaneWithTail boostPlanes[4];  /* 0x120: fade plane, then the planes of the three prompt rows */
    s32 animationStep;               /* 0x420 */
    s32 fadeBase;                    /* 0x424 */
    s32 fadeSlotZero;                /* 0x428 */
    s32 fadeSlotOne;                 /* 0x42C */
    s32 fadeSlotTwo;                 /* 0x430 */
    u8 unmodeled_434[0xC];
    PointRow panel;                  /* 0x440, panel.x and panel.y are the panel origin */
    NjPlaneWithTail slotPlanes[13];  /* 0x450 */
    SlotGroupPosition groupOrigin[3]; /* 0xE10, 0xE18, 0xE20 */
    u8 unmodeled_E28[0x8];
    f32 level0; /* 0xE30 */
    f32 level1; /* 0xE34 */
    f32 level2; /* 0xE38 */
    union {
        struct {
            s32 barValueA; /* 0xE3C */
            s32 barTotalA; /* 0xE40 */
            s32 stockA;
            s32 maxStockA;
            s32 barValueB; /* 0xE4C */
            s32 barTotalB; /* 0xE50 */
            s32 stockB;
            s32 maxStockB;
        };
        SceneWordQuad quadPair[2]; /* 0xE3C, written by sceneQuadPairSet */
    };
    u8 unmodeled_E5C[4];
} HudSceneStorage;

_Static_assert(sizeof(HudSceneStorage) == 0xE60, "the HUD scene block is 0xE60 bytes");
_Static_assert(offsetof(HudSceneStorage, boostPlanes) == 0x120, "the boost planes lie at +0x120");
_Static_assert(offsetof(HudSceneStorage, slotPlanes) == 0x450, "the slot planes lie at +0x450");
_Static_assert(offsetof(HudSceneStorage, groupOrigin) == 0xE10, "the group origins lie at +0xE10");

extern HudSceneStorage x3_gHudSceneStorage;

#endif /* INCLUDE_MAIN_HUDSCENESTORAGE_H */
