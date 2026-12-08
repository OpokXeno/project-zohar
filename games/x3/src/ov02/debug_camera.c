/*
 * OV02 original TU 80: 0x00aabbc8..0x00aabe08 (4 functions)
 */
#include "common.h"
#include "main/xgl_2.h"
#include "main/xgl_pad.h"
#include "x3_text.h"

typedef int s32;
typedef float f32;
/* The index of the camera mode name shown by the debug camera. Nothing writes it, so it stays 0. */
s32 x3_gCameraModeIndex = 0;
extern char *x3_gCameraModeNames[];

s32 x3_cameraModeIndexGet(void) {
    return x3_gCameraModeIndex;
}

char *x3_cameraModeNameGet(void) {
    if (x3_gCameraModeNames[x3_gCameraModeIndex] == 0) {
        return (char *)x3_text(X3_TEXT_MAIN_CAMERA_MODE_SPECIAL);
    }
    return x3_gCameraModeNames[x3_gCameraModeIndex];
}

f32 x3_cameraYawOpposite(void) {
    return x3_xglStudioGetCamera2(0)->travel.rotation.y + PI_F;
}

/* The face buttons, R1 and R2 are the debug camera's own; the camera pad override does not receive them. */
#define DEBUG_CAMERA_RESERVED_BUTTONS (PAD_R2 | PAD_R1 | PAD_TRIANGLE | PAD_CIRCLE | PAD_CROSS | PAD_SQUARE)
#define YAW_SNAP_STEP 0.5235988f      /* pi / 6 */
#define YAW_SNAP_TOLERANCE 0.2617994f /* pi / 12 */
#define YAW_FULL_TURN 6.2831855f      /* 2 * pi */
#define DEBUG_CAMERA_FOCUS 12.0f

float x3_xglWrapAnglePositive(float angle);
void x3_xglCameraSetPadPort(XglCamera *camera, int port);
void x3_sdvSetCameraPadOverride(int held, int pressed, int repeated, int rightX, int rightY, int leftX, int leftY);

/* Debug camera pad handling on port 0: triangle snaps the yaw to the nearest 30 degree step, square zeroes
 * the pitch, and the remaining buttons and sticks drive the camera through the pad override. */
void x3_debugCameraUpdate(void) {
    XglCamera *camera;
    PadRecordUnaligned pad;
    float yaw;
    float snapYaw;

    camera = x3_xglStudioGetCamera2(0);
    pad = *(PadRecordUnaligned *)x3_padGetPortData(0);
    camera->cameraState = 2;
    if (pad.pressed & PAD_TRIANGLE) {
        yaw = x3_xglWrapAnglePositive(camera->travel.rotation.y);
        for (snapYaw = 0.0f; snapYaw < YAW_FULL_TURN; snapYaw += YAW_SNAP_STEP) {
            if (__builtin_fabsf(yaw - snapYaw) < YAW_SNAP_TOLERANCE) {
                camera->travel.rotation.y = snapYaw;
                break;
            }
        }
    }
    if (pad.pressed & PAD_SQUARE) {
        /* Through the union (alias set 0): the plain travel.rotation.x store was compiled and loses the
         * reload of pad.pressed after it (3 rows, 2 words short). */
        ((DoublewordVector4 *)&camera->travel.rotation)->vector.x = 0.0f;
    }
    camera->travel.focus = DEBUG_CAMERA_FOCUS;
    pad.held &= ~DEBUG_CAMERA_RESERVED_BUTTONS;
    pad.pressed &= ~DEBUG_CAMERA_RESERVED_BUTTONS;
    pad.repeated &= ~DEBUG_CAMERA_RESERVED_BUTTONS;
    x3_xglCameraSetPadPort(camera, 1);
    x3_sdvSetCameraPadOverride(pad.held, pad.pressed, pad.repeated, pad.rightX, pad.rightY, pad.leftX, pad.leftY);
}

/* Names of the 28 camera modes of the battle commands (a likely reading: no source writes x3_gCameraModeIndex);
 * cameraModeNameGet returns the name at x3_gCameraModeIndex. The name "SPECIAL" is a word of the games' text and
 * comes from the text table (camera_mode_special): its place here is empty. */
char *x3_gCameraModeNames[28] = {
    "NOCTRL",
    "MENU",
    "FAR_MOVE",
    "NEAR_MOVE",
    "STEPIN",
    "NEXTTARGET_SHOT",
    "NEXTTARGET_BLOW",
    "SHOT_START",
    "UP_SHOT_START",
    "BLOW_START",
    "DIRECT_SHOT_START",
    "ALL_START",
    "COMBINATION_BLOW_START",
    "COMBINATION_SHOT_START",
    "ANIMA",
    0,
    "ITEM_SELECT",
    "ITEM_TARGET_SELECT",
    "ITEM_ANALYZE_SELECT",
    "ITEM_USE",
    "ITEM_USE_TARGET",
    "ITEM_USE_TARGET_ALL",
    "CHARGE",
    "PC_DEAD",
    "START",
    "WIN",
    "LOSE",
    "ESCAPE",
};
