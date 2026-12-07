#include "common.h"
#include "main/xgl_render.h"

typedef int s32;
typedef signed char s8;
typedef short s16;
typedef unsigned char u8;

/* The skill board view object (cameraActor.c): its s16 fade value at 0x54 is stepped toward a target by
 * stepValueTowardTarget; a second value sits at +0x58. */
typedef struct SteppedObject {
    u8 unk_00[0x54];
    s16 steppedValue;
} SteppedObject;
s32 x3_setSteppedTarget(s16 *, s32);

/* Sets the fade target to 0x80: the skill board fades in. */
void x3_skillBoardFadeIn(SteppedObject *steppedObject) {
    x3_setSteppedTarget(&steppedObject->steppedValue, 0x80);
}

s32 *x3_xglStudioGetCamera2(s32);

/* Sets the fade target to 0 (the skill board fades out) and clears the first word of studio camera 2
 * (xglStudioGetCamera2(1)). */
void x3_skillBoardFadeOut(SteppedObject *steppedObject) {
    x3_setSteppedTarget(&steppedObject->steppedValue, 0);
    *x3_xglStudioGetCamera2(1) = 0;
}

s32 x3_stepValueTowardTarget();

/* Steps the fade value toward its target, then sets the background colour of the skill board from it: red and green
 * take value * 0x17 >> 6, blue takes value * 0x13 >> 6. */
void x3_skillBoardFadeUpdate(SteppedObject *steppedObject) {
    s32 greenLevel;
    s32 blueLevel;
    x3_stepValueTowardTarget(&steppedObject->steppedValue);
    x3_gEnvFlags.color.red = (steppedObject->steppedValue * 0x17) >> 6;
    greenLevel = steppedObject->steppedValue * 0x17;
    x3_gEnvFlags.color.green = greenLevel >> 6;
    blueLevel = steppedObject->steppedValue * 0x13;
    x3_gEnvFlags.color.blue = blueLevel >> 6;
}

s32 x3_skillBgDraw();

/* Steps the second value at +0x58 of the skill board view, then draws the board model through skillBgDraw. */
void x3_skillBoardDrawModel(s32 steppedObjectAddress) {
    x3_stepValueTowardTarget(steppedObjectAddress + 0x58);
    x3_skillBgDraw();
}
