#include "common.h"
#include "main/sceneStateLayout.h"

s32 x3_hitReadoutReset();

/* Resets the scene tail state through hitReadoutReset (tu373.c). Called by src/ov02/battle_action_state.c. */
void x3_turnLaneTailReset(void) {
    x3_hitReadoutReset();
}

void x3_damageMarkerARegisterActor(struct XenoActor *actor, s32 channelMask);

/* Registers actor in the damage marker table with channelMask (damageMarkerARegisterActor, tu362.c). Called by
 * src/ov02/battle_scene.c and actionSession.c. */
void x3_damageMarkerAdd(struct XenoActor *actor, s32 channelMask) {
    x3_damageMarkerARegisterActor(actor, channelMask);
}

s32 x3_damageMarkerBRegisterActor();

/* Registers a marker of table B (damageMarkerBRegisterActor, tu362.c); its own arguments pass through unchanged. */
void x3_damageMarkerBAdd(void) {
    x3_damageMarkerBRegisterActor();
}

s32 x3_actionBannerInit();
s32 x3_actionBannerSetText();
s32 x3_actionBannerSetColour(s32);
s32 x3_actionBannerSetIcon(s32);

/* Shows text as the caption line: resets the draw block, sets draw flag A then B, then the layout text. Called by
 * src/ov02/scene_layout_text.c and battle_menu.c. */
void x3_captionShow(char *text, s32 drawFlagB, s32 drawFlagA) {
    x3_actionBannerInit();
    x3_actionBannerSetColour(drawFlagA);
    x3_actionBannerSetIcon(drawFlagB);
    x3_actionBannerSetText(text);
}

/* Hides the caption line: resets the draw block and sets the layout text to none. Called by
 * src/ov02/scene_layout_text.c. */
void x3_captionHide(void) {
    x3_actionBannerInit();
    x3_actionBannerSetText(0);
}

void x3_unitMarkerBind(struct XenoActor *actor);

/* Binds actor to a label slot (unitMarkerBind, tu374.c). Called by src/ov02/actionSession.c. */
void x3_labelSlotBind(struct XenoActor *actor) {
    x3_unitMarkerBind(actor);
}

s32 x3_unitMarkersReset();

/* Resets the label slots (unitMarkersReset, tu374.c). Called by src/ov02/actionSession.c. */
void x3_labelSlotsReset(void) {
    x3_unitMarkersReset();
}

static s32 gCellMarker[65]; /* the cell marker word of gHudSceneStorage (name kept: config symbol) */

/* Stores actor as the first word of gCellMarker, which is the cell marker word at 0xE60 of gHudSceneStorage
 * (cellUpdateEnabled below). Called by src/ov02/battle_advance.c and data_vpad.c. */
void x3_cellMarkerSetActor(s32 actor) {
    gCellMarker[0] = actor;
}

/* The state block at gHudSceneStorage: only the cell marker actor (cellUpdateEnabled) and the cell plane are laid out
 * here. Its size is part of the object: keep it at 0xE80. */
typedef struct BattleSpoils {
    u8 unk_0000[0xE60];
    s32 cellUpdateEnabled; /* 0xE60 */
    u8 unk_E64[0xC];
    u8 cell[0x10]; /* 0xE70, only its address is used */
} BattleSpoils;

/* kept apart: the float plane position at 0xF30..0xF44 (not part of BattleSpoils, see above). */
typedef struct ScenePlanePosition {
    u8 unk_0000[0xF30];
    float planeX; /* 0xF30 */
    float planeY; /* 0xF34 */
    u8 unk_F38[0x8];
    float planeLastX; /* 0xF40 */
    float planeLastY; /* 0xF44 */
} ScenePlanePosition;

#define scenePlaneView (*(ScenePlanePosition *)&x3_gHudSceneStorage)

struct Vec2 {
    float x;
    float y;
};

union PlanePos {
    double align;
    struct Vec2 v;
};

struct XenoActor {
    u8 unk_0000[0x20];
    float posX; /* 0x20 */
    u8 unk_24[0x4];
    float posZ; /* 0x28 */
};

/* kept apart: the field types decide the emitted order (an actor pointer and a union plane). */
typedef struct SceneStateActorView {
    u8 unk_0000[0xE60];
    struct XenoActor *cellUpdateEnabled; /* 0xE60 */
    u8 unk_E64[0xC];
    u8 cell[0x10]; /* 0xE70, only its address is used */
    u8 unk_E80[0xB0];
    union PlanePos plane; /* 0xF30 */
    u8 unk_F38[0x8];
    union PlanePos planeLast; /* 0xF40 */
} SceneStateActorView;

#define sceneCellActorView (*(SceneStateActorView *)&x3_gHudSceneStorage)

extern BattleSpoils x3_gHudSceneStorage;
void x3_njPlaneInit(void *plane);
void x3_njPlaneSetMode(void *plane, s32 mode);

/* Clears the cell: the enable flag and the plane position, then re-inits the cell plane in mode 2. */
void x3_sceneCellPlaneReset(void) {
    /* kept: one float zero local, not four literals, keeps a single zero register */
    float zeroPlaneCoord = 0.0f;

    x3_gHudSceneStorage.cellUpdateEnabled = 0;
    scenePlaneView.planeY = zeroPlaneCoord;
    scenePlaneView.planeX = zeroPlaneCoord;
    scenePlaneView.planeLastY = zeroPlaneCoord;
    scenePlaneView.planeLastX = zeroPlaneCoord;
    x3_njPlaneInit(x3_gHudSceneStorage.cell);
    x3_njPlaneSetMode(x3_gHudSceneStorage.cell, 2);
}

s32 x3_XenoActorMulVector(struct XenoActor *actor, s32 kind, float *out, s32 flag);
void *x3_xglStudioSelectGetActiveCamera(s32 index);
void x3__CurMatrixSet(void *matrix);
void x3__CurSetViewScaleTrans(void *scale, void *trans);
s32 x3__CurRotTransPersClipScreen(s32 *screen, float *vec);
void x3_njPlaneSetOffset(void *plane, float x, float y);
s32 x3_sineWaveFastGet(void);
void x3_njPlaneSetLevel(void *plane, float level);

/* Moves the cell plane to follow the enabled actor: projects its position to the screen,
 * snaps a move under 30 units on either axis back to the last position, and sets the level from the wave.
 * With the cell disabled it resets the cell through sceneCellPlaneReset. */
void x3_sceneCellPlaneFollow(void) {
    float worldPos[4];
    s32 screenPos[2];
    u8 *camera;
    float targetX;
    float targetY;
    float delta;
    float planeY;

    if (x3_gHudSceneStorage.cellUpdateEnabled != 0) {
        x3_XenoActorMulVector(x3_gHudSceneStorage.cellUpdateEnabled, 2, worldPos, 1);
        worldPos[0] = sceneCellActorView.cellUpdateEnabled->posX;
        worldPos[2] = sceneCellActorView.cellUpdateEnabled->posZ;
        camera = x3_xglStudioSelectGetActiveCamera(0);
        x3__CurMatrixSet(camera + 1136);
        x3__CurSetViewScaleTrans(camera + 128, camera + 112);
        if (x3__CurRotTransPersClipScreen(screenPos, worldPos) == 0) {
            targetX = (float)(screenPos[0] / 16 - 1792);
            targetY = (float)(screenPos[1] / 16 - 1824);
            delta = targetX - sceneCellActorView.planeLast.v.x;
            sceneCellActorView.plane.v.x = targetX;
            sceneCellActorView.plane.v.y = targetY;
            if (delta < 0.0f) {
                delta = -delta;
            }
            if (delta < 30.0f) {
                sceneCellActorView.plane.v.x = sceneCellActorView.planeLast.v.x;
            }
            delta = sceneCellActorView.plane.v.y - sceneCellActorView.planeLast.v.y;
            if (delta < 0.0f) {
                delta = -delta;
            }
            if (delta < 30.0f) {
                sceneCellActorView.plane.v.y = sceneCellActorView.planeLast.v.y;
            }
            planeY = sceneCellActorView.plane.v.y;
            x3_njPlaneSetOffset(x3_gHudSceneStorage.cell, sceneCellActorView.plane.v.x - 30.0f, planeY - 16.0f);
            x3_njPlaneSetLevel(x3_gHudSceneStorage.cell, (float)(128 - x3_sineWaveFastGet() * 2));
            sceneCellActorView.planeLast = sceneCellActorView.plane;
        }
    } else {
        x3_sceneCellPlaneReset();
    }
}

s32 x3_njPlaneDrawGlyph(void *, s32, s32);

/* Draws the cell glyph 0x2A at the cell plane while gHudSceneStorage.cellUpdateEnabled is set. Called by tu357.c. */
void x3_sceneCellUpdateIfEnabled(void) {
    if (x3_gHudSceneStorage.cellUpdateEnabled != 0) {
        x3_njPlaneDrawGlyph(x3_gHudSceneStorage.cell, 0x2A, 0);
    }
}

s32 x3_gSceneSecondWord[2];
s32 x3_sceneMaskBits[5];

/* .bss, autobss: the uninitialized data of this file, in address order. */