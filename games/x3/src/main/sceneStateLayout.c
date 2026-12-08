#include "common.h"
#include "main/sceneStateLayout.h"
#include "main/njPlane.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"
#include "main/cur_matrix_asm.h"

#include "main/sineWaves.h"
void x3_hitReadoutReset(void);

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

/* The actor of the marker (hudPanels.c still declares it as a word). */
void x3_damageMarkerBRegisterActor(struct XenoActor *actor, s32 channelMask);

/* Registers actor in the damage marker table B (damageMarkerBRegisterActor). The original declared no argument and
 * passed its caller's arguments on. */
void x3_damageMarkerBAdd(struct XenoActor *actor, s32 channelMask) {
    x3_damageMarkerBRegisterActor(actor, channelMask);
}

void x3_actionBannerInit(void);
/* The text of the banner line (hudBarsAndBanner.c still declares it as a word). */
void x3_actionBannerSetText(const char *text);
void x3_actionBannerSetColour(s32 bannerColour);
void x3_actionBannerSetIcon(s32 bannerIcon);

/* Shows text as the caption line: resets the draw block, sets draw flag A then B, then the layout text. Called by
 * src/ov02/scene_layout_text.c and battle_menu.c. */
void x3_captionShow(const char *text, s32 drawFlagB, s32 drawFlagA) {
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

void x3_unitMarkersReset(void);

/* Resets the label slots (unitMarkersReset, tu374.c). Called by src/ov02/actionSession.c. */
void x3_labelSlotsReset(void) {
    x3_unitMarkersReset();
}

/* The cell marker: the actor the cursor cell follows in battle, the cell plane and its screen position, then five
 * words of the HUD scene (hudScene.c). The original laid it out right after gHudSceneStorage (0xE60..0xF64) as one
 * array of words, which hudScene.c read as the end of its scene block. It is its own object now. */
SceneCellMarker x3_gCellMarker;

/* Sets the actor the cell marker follows, or none. Called by src/ov02/battle_advance.c and data_vpad.c. */
void x3_cellMarkerSetActor(struct XenoActor *actor) {
    x3_gCellMarker.actor = actor;
}

/* Clears the cell: the actor and the plane position, then re-inits the cell plane in mode 2. */
void x3_sceneCellPlaneReset(void) {
    /* kept: one float zero local, not four literals, keeps a single zero register */
    float zeroPlaneCoord = 0.0f;

    x3_gCellMarker.actor = 0;
    x3_gCellMarker.plane.y = zeroPlaneCoord;
    x3_gCellMarker.plane.x = zeroPlaneCoord;
    x3_gCellMarker.planeLast.y = zeroPlaneCoord;
    x3_gCellMarker.planeLast.x = zeroPlaneCoord;
    x3_njPlaneInit(&x3_gCellMarker.cell.plane);
    x3_njPlaneSetMode(&x3_gCellMarker.cell.plane, 2);
}

int x3_XenoActorMulVector(struct XenoActor *actor, u32 nodeKey, Vector4 *vector, int useGlobalMatrix);
XglCamera *x3_xglStudioSelectGetActiveCamera(s32 index);

/* Moves the cell plane to follow the actor: projects its position (the height of its node 2, the x and z of the
 * actor) to the screen, snaps a move under 30 pixels on either axis back to the last position, and sets the level
 * from the wave. Without an actor it resets the cell through sceneCellPlaneReset. The screen point is in the
 * console's 1/16 pixel units around the drawing area at 1792, 1824 (4:3 picture). */
void x3_sceneCellPlaneFollow(void) {
    Vector4 worldPos;
    ScreenVector4 screenPos;
    XglCamera *camera;
    float targetX;
    float targetY;
    float delta;
    float planeY;

    if (x3_gCellMarker.actor != 0) {
        x3_XenoActorMulVector(x3_gCellMarker.actor, 2, &worldPos, 1);
        worldPos.x = x3_gCellMarker.actor->position.x;
        worldPos.z = x3_gCellMarker.actor->position.z;
        camera = x3_xglStudioSelectGetActiveCamera(0);
        x3__CurMatrixSet(&camera->volume[0].viewMatrix);
        x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
        if (x3__CurRotTransPersClipScreen(&screenPos, &worldPos) == 0) {
            targetX = (float)(screenPos.x / 16 - 1792);
            targetY = (float)(screenPos.y / 16 - 1824);
            delta = targetX - x3_gCellMarker.planeLast.x;
            x3_gCellMarker.plane.x = targetX;
            x3_gCellMarker.plane.y = targetY;
            if (delta < 0.0f) {
                delta = -delta;
            }
            if (delta < 30.0f) {
                x3_gCellMarker.plane.x = x3_gCellMarker.planeLast.x;
            }
            delta = x3_gCellMarker.plane.y - x3_gCellMarker.planeLast.y;
            if (delta < 0.0f) {
                delta = -delta;
            }
            if (delta < 30.0f) {
                x3_gCellMarker.plane.y = x3_gCellMarker.planeLast.y;
            }
            planeY = x3_gCellMarker.plane.y;
            x3_njPlaneSetOffset(&x3_gCellMarker.cell.plane, x3_gCellMarker.plane.x - 30.0f, planeY - 16.0f);
            x3_njPlaneSetLevel(&x3_gCellMarker.cell.plane, (float)(128 - x3_sineWaveFastGet() * 2));
            x3_gCellMarker.planeLast = x3_gCellMarker.plane;
        }
    } else {
        x3_sceneCellPlaneReset();
    }
}

/* Draws the cell glyph 0x2A at the cell plane while the cell marker has an actor. Called by hudScene.c. */
void x3_sceneCellUpdateIfEnabled(void) {
    if (x3_gCellMarker.actor != 0) {
        x3_njPlaneDrawGlyph(&x3_gCellMarker.cell.plane, 0x2A, 0);
    }
}

/* The two words after the cell marker (hudScene.c reads the first as its counterB) and the scene mask words (its mask
 * and sceneFlags). */
s32 x3_gSceneSecondWord[2];
s32 x3_sceneMaskBits[5];
