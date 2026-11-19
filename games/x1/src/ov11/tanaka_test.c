/*
 * OV11 original TU 0: 0x00a00000..0x00a00100 (2 functions)
 */
#include "common.h"
#include "shared.h"
#include "main/step_loop.h"
#include "main/xgl_studio.h"
#include "ov11/mini_g.h"

extern void x1_xglStudioChange(int studio_index);
extern void x1_xglStudioGetCamera(StudioCamera **camera_out, int camera_index);
extern void x1_xglLightSetDefault(StudioLight *light);

/* Sets the main camera position and rotation, then the default light. */
static void Init(void) {
    StudioCamera *camera;
    StudioCamera *camera_to_initialize;
    StudioLight *light;

    x1_xglStudioChange(0);
    x1_xglStudioGetCamera(&camera, 0);
    camera_to_initialize = camera;
    camera_to_initialize->position.vector.y = 1.0f;
    camera_to_initialize->position.vector.z = 8.0f;
    camera_to_initialize->position.vector.w = 1.0f;
    camera_to_initialize->rotation.vector.w = 1.0f;
    camera_to_initialize->rotation.vector.x = 0.0f;
    camera_to_initialize->rotation.vector.y = 0.0f;
    camera_to_initialize->rotation.vector.z = 0.0f;
    camera_to_initialize->position.vector.x = 0.0f;

    x1_xglStudioGetLight(&light);
    x1_xglLightSetDefault(light);
}

typedef struct TanakaClearEnv {
    u8 unmodeled_00[0x20];
    u32 color_r;
    u32 color_g;
    u32 color_b;
    u32 color_a;
    u8 unmodeled_30[0x30];
} TanakaClearEnv;

extern TanakaClearEnv x1_ClearEnv;
extern void x1_xglRenderClearFrame(void);
extern void x1_xglRenderClearDepth(void);
const char x1_casinoEntryDebugText[] = "Casino Entry\n";
const char x1_casinoExitDebugText[] = "Casino Exit\n";

/* Runs the casino test: clears the frame, runs the mini-game until it returns nonzero, then clears depth. */
void x1_TanakaTest(void) {
    X1StepPass pass = X1_STEP_PASS_INIT;

    x1_xglRenderClearFrame();
    x1_ClearEnv.color_a = 0x80;
    x1_ClearEnv.color_g = 0;
    x1_ClearEnv.color_b = 0;
    x1_ClearEnv.color_r = 0;
    Init();
    printf(x1_casinoEntryDebugText);
    x1_MiniG_Init();
    /* One pass per logic frame, run at once for a press, and the screens that have something
     * moving are drawn on the frames between passes (main/step_loop.h). */
    for (;;) {
        int run = x1_StepPassBegin(&pass);

        x1_StepPassDrawable(&pass, x1_MiniG_Drawable());
        if (run) {
            if (x1_MiniG_Main() != 0) {
                break;
            }
        } else if (x1_StepDrawRun) {
            x1_MiniG_DrawRun();
        }
        x1_StepPassEnd(&pass);
    }
    x1_StepPassLeave(&pass);
    x1_xglSleep();
    x1_xglSleep();
    printf(x1_casinoExitDebugText);
    x1_xglRenderClearDepth();
}
