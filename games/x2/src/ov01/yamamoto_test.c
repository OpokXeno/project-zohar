#include "common.h"
#include "main/battle_result.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "main/res_get_path.h"
#include "main/xgl_cd_arena.h"
#include "main/menu_scene.h"
#include "main/msg_state.h"
#include "main/xenoActor.h"
#include "shared.h"
#include "main/xgl_camera.h"
#include "main/xgl_studio.h"
#include "ov01/scene.h"
#include "ov01/tgt_select.h"
#include "ov01/choice_menu.h"
#include "ov01/debug_entry.h"

#define OV01_STUDIO_COUNT 4
#define OV01_STUDIO_CAMERA_COUNT 8

/* Scene driver: runs the setup chain, then the frame loop until the config menu returns 0. */
void x2_ov01StudioCameraSetup(void);

void x2_YamamotoTest(void) {
    int selectStatus;

    x2_xglRenderClearFrame();
    x2_ClearEnv.value.color_g = 64;
    x2_ClearEnv.value.color_a = 128;
    x2_ClearEnv.value.color_b = 0;
    x2_ClearEnv.value.color_r = 0;
    /* The original gave the upper half of the memory; here it is the game's resource area. */
    x2_GameResourceInit(x2_GameResourceArea(), GAME_RES_AREA_SIZE);
    x2_ov01InitAll();
    x2_ov01StudioCameraSetup();
    x2_menuSceneReset();
    x2_msgResetAll();
    for (;;) {
        x2_ov01SceneEnter();
        if (x2_configMenuRun(0) == 0) {
            break;
        }
        x2_ov01SceneLoop();
        x2_ov01SceneEnd();
        x2_GameResArenaRelease();
        selectStatus = x2_battleRetCodeGet();
        if (selectStatus == 1 || selectStatus == 3) {
            x2_xglCdArenaOpen(0, 0);
            x2_battleResultScene(0);
        }
        x2_xglSleep();
    }
    x2_ov01SceneEnd();
    x2_GameResArenaRelease();
    x2_xglRenderClearFrame();
}

/* Studio camera setup: four studios of eight cameras each; camera 0 of each studio is the main camera. */
void x2_ov01StudioCameraSetup(void) {
    int studio_index;
    int camera_index;
    XglCamera *camera;

    x2_XenoActorPoolInitDefault();
    x2_xglRenderDispOn();
    x2_xglStudioInit();
    for (studio_index = 0; studio_index < OV01_STUDIO_COUNT; studio_index++) {
        x2_xglStudioChange(studio_index);
        x2_xglStudioMainCameraInit();
        camera = x2_xglStudioGetCamera2(0);
        camera->state = 2;
        x2_xglCameraSetPadPort(camera, 1);
        for (camera_index = 1; camera_index < OV01_STUDIO_CAMERA_COUNT; camera_index++) {
            camera = x2_xglStudioGetCamera2(camera_index);
            x2_xglCameraInit(camera);
            x2_xglCameraMove(camera);
            x2_xglCameraSetPadPort(camera, 0);
            camera->state = 2;
        }
    }
    x2_studioSceneFlagClear();
    x2_xglRenderCpUDispOff();
}

/* Empty stub: does nothing and has no recorded caller. */
void x2_ov01Dummy(void) {}
