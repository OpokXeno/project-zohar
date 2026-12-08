/* header_harvest: hand-maintained (the scene state functions of main/tu361). */
#ifndef INCLUDE_MAIN_SCENESTATELAYOUT_H
#define INCLUDE_MAIN_SCENESTATELAYOUT_H

#include "shared.h"
#include "main/njPlane.h"

struct XenoActor;

/* The cell marker of the battle HUD (sceneStateLayout.c). The console kept it right after the HUD scene block, at
 * 0xE60..0xF64 of that symbol, and hudScene.c read its last five words as part of its scene block. */
typedef struct SceneCellPosition {
    float x;
    float y;
} SceneCellPosition;

typedef struct SceneCellMarker {
    struct XenoActor *actor; /* 0xE60: the actor the cell follows, 0 for none */
    _Alignas(16) NjPlaneWithTail cell; /* 0xE70: the cell plane */
    SceneCellPosition plane;           /* 0xF30: the position this frame */
    u8 unmodeled_F38[8];
    SceneCellPosition planeLast; /* 0xF40: the position of the last frame */
    u8 unmodeled_F48[8];
    /* 0xF50..0xF60: the words hudScene.c names sceneWordF50, counterA, sceneWordF58, sceneWordF5C and sceneWordF60. */
    s32 hudWords[5];
} SceneCellMarker;

extern SceneCellMarker x3_gCellMarker;
/* The words after the marker: hudScene.c's counterB is gSceneSecondWord[0], its mask and sceneFlags are
 * sceneMaskBits[0] and [1]. */
extern s32 x3_gSceneSecondWord[2];
extern s32 x3_sceneMaskBits[5];

void x3_cellMarkerSetActor(struct XenoActor *actor);
void x3_sceneCellPlaneReset(void);
void x3_sceneCellPlaneFollow(void);
void x3_sceneCellUpdateIfEnabled(void);

/* Entry points called by OV02; the names are labels. damageMarkerAdd adds a damage marker, captionShow/Clear show/hide
   the caption line, labelSlotBind binds a label slot, labelSlotsReset resets the label slots. */
void x3_damageMarkerAdd(struct XenoActor *actor, s32 channelMask);
void x3_captionShow(const char *text, s32 drawFlagB, s32 drawFlagA);
void x3_captionHide(void);
void x3_labelSlotBind(struct XenoActor *actor);
void x3_labelSlotsReset(void);

#endif /* INCLUDE_MAIN_SCENESTATELAYOUT_H */
