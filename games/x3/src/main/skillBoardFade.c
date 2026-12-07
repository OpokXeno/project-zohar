#include "common.h"
#include "main/xgl_render.h"
#include "main/xgl_2.h"
#include "main/cameraActor.h"
#include "main/padStatus.h"

void x3_skillBgDraw(void);

/* The alpha of the clear colour, the scene's own (the fade never changed it). */
#define SKILL_BOARD_CLEAR_ALPHA 0x80000000u

/* Sets the fade target to 0x80: the skill board fades in. The fade value is the first stepped value of the skill board
 * view (cameraActor.h). */
void x3_skillBoardFadeIn(CameraActor *cameraActor) {
    x3_setSteppedTarget(&cameraActor->steppedValues[0], 0x80);
}

/* Sets the fade target to 0 (the skill board fades out) and switches off studio camera 1 (the first word of the
 * camera, its active flag). */
void x3_skillBoardFadeOut(CameraActor *cameraActor) {
    x3_setSteppedTarget(&cameraActor->steppedValues[0], 0);
    x3_xglStudioGetCamera2(1)->active = 0;
}

/* Steps the fade value toward its target, then sets the background colour of the skill board from it: red and green
 * take value * 0x17 >> 6, blue takes value * 0x13 >> 6. */
void x3_skillBoardFadeUpdate(CameraActor *cameraActor) {
    s32 redLevel;
    s32 greenLevel;
    s32 blueLevel;
    x3_stepValueTowardTarget(&cameraActor->steppedValues[0]);
    redLevel = (cameraActor->steppedValues[0].level * 0x17) >> 6;
    greenLevel = cameraActor->steppedValues[0].level * 0x17;
    blueLevel = cameraActor->steppedValues[0].level * 0x13;
    x3_xglRenderClearColor((u32)redLevel | ((u32)(greenLevel >> 6) << 8) | ((u32)(blueLevel >> 6) << 16) | SKILL_BOARD_CLEAR_ALPHA);
}

/* Steps the second stepped value of the skill board view (the one after the fade value), then draws the board model
 * through skillBgDraw. */
void x3_skillBoardDrawModel(CameraActor *cameraActor) {
    x3_stepValueTowardTarget(&cameraActor->steppedValues[1]);
    x3_skillBgDraw();
}
