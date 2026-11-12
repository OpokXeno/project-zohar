/* The lighting panel's actions (x1_debug_light.c) on the game's own records, without a window and
 * without running a scene: the field overlay is loaded from the user's pack, the studio's light
 * set and the field camera definitions are given known values, and the actions are run as the
 * command line runs them.
 *
 * Checked:
 *   - x1.light changes the ambient colour, a light's colour and its direction (as a vector and
 *     as angles); x1.map_color, x1.clear_color, x1.fog, x1.floor_light and x1.wind change theirs
 *   - x1.light_restore brings every value back bit for bit, and says so when nothing changed
 *   - a value the scene writes again after a change is noted by x1_debug_light_frame, and
 *     written back by it only while the change is held
 *   - bad numbers are refused and change nothing
 * Exit code 77 when the user's pack is absent. */
#include "main/exm_2.h"
#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/maptbl.h"
#include "main/xgl_light.h"
#include "main/xgl_render.h"
#include "main/xgl_studio.h"
#include "x1_debug_actions.h"
#include "x1_files.h"
#include "x1_overlay.h"

#include "zohar/zdbg_content.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "x1_test_data.h"

#undef printf

StudioLight *x1_xglStudioGetLight2(void);
void x1_xglLightSetDefault(StudioLight *lightSet);
extern StudioLight x1_GameIdLight[16];
void x1_EXM_InitWind(void);
void x1_EXM_GetWindPara(EXM_WindState *para);
unsigned x1_debug_light_state(unsigned *held, unsigned overwritten[6]);

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
        }                                                                                                              \
    } while (0)

static int run(const char *line) {
    char error[256];
    int count = zdbg_action_record_count();
    ZdbgActionRecord record;
    if (zdbg_action_submit(line, ZDBG_FROM_COMMAND_LINE, error, sizeof(error)) != Z_OK) {
        printf("refused: %s: %s\n", line, error);
        return -1;
    }
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    if (zdbg_action_record_count() == count || !zdbg_action_record(zdbg_action_record_count() - 1, &record))
        return -1;
    printf("%s -> %s\n", line, record.result);
    return record.status;
}

static int near(float a, float b) {
    return fabsf(a - b) < 1e-4f;
}

typedef struct Everything {
    StudioLight studio;
    Vector4 map_color;
    unsigned int clear;
    CfCameraDefinition cameras[33];
    StudioLight floor[16];
    EXM_WindState wind;
} Everything;

static void take(Everything *out) {
    memset(out, 0, sizeof(*out));
    out->studio = *x1_xglStudioGetLight2();
    out->map_color = x1_GameLoopState.map_color;
    out->clear = x1_xglRenderClearColorGet();
    memcpy(out->cameras, x1_CfCameraDefine, sizeof(out->cameras));
    memcpy(out->floor, x1_GameIdLight, sizeof(out->floor));
    x1_EXM_GetWindPara(&out->wind);
    out->wind.shake_rad = 0.0f;
}

int main(void) {
    ZfsSystem *files;
    StudioLight *light;
    Everything before, after;
    unsigned held = 0, overwritten[6];
    int i;

    setvbuf(stdout, 0, _IOLBF, 0);
    zlog_add_console_sink();
    struct stat info;

    if (stat(X1_TEST_MAIN_PACK, &info) != 0) {
        printf("skipped: %s does not exist\n", X1_TEST_MAIN_PACK);
        return X1_TEST_SKIP;
    }
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(1);
    if (!files || zfs_mount_pack(files, X1_TEST_MAIN_PACK, 0, 0) != 0) {
        printf("cannot mount the pack\n");
        return 1;
    }
    x1_files_set_system(files);
    x1_overlay_init();
    x1_overlay_load(1);
    x1_xglStudioChange(0);
    light = x1_xglStudioGetLight2();
    x1_xglLightSetDefault(light);
    for (i = 0; i < 16; i++)
        x1_xglLightSetDefault(&x1_GameIdLight[i]);
    x1_EXM_InitWind();
    x1_GameLoopState.kind = GAME_MODE_CF_MAIN;
    x1_GameLoopState.current_event_id = 260;
    x1_GameLoopState.camera_index = 1;
    x1_GameLoopState.map_color.x = x1_GameLoopState.map_color.y = x1_GameLoopState.map_color.z = 1.0f;
    x1_GameLoopState.map_color.w = 1.0f;
    x1_xglRenderClearColor(0x80102030u);
    x1_CfCameraDefine[1].fog_parameters[0] = 8.5f;
    x1_CfCameraDefine[1].fog_parameters[1] = 18.0f;
    x1_CfCameraDefine[1].fog_parameters[3] = 0.4f;
    x1_CfCameraDefine[1].fog_color.x = x1_CfCameraDefine[1].fog_color.y = x1_CfCameraDefine[1].fog_color.z = 255.0f;

    zdbg_content_clear();
    x1_debug_light_register();
    take(&before);

    /* Nothing changed: restore says so, the frame point does nothing. */
    CHECK(run("x1.light_restore") == Z_OK);
    CHECK(x1_debug_light_state(0, 0) == 0);

    /* Each kind. */
    CHECK(run("x1.light index=0 color=0.1,0.25,0.6") == Z_OK);
    CHECK(near(light->ambient_color.x, 0.1f) && near(light->ambient_color.y, 0.25f) && near(light->ambient_color.z, 0.6f));
    CHECK(run("x1.light index=1 color=1.6,0.25,0.25") == Z_OK);
    CHECK(near(light->lights[0].color.x, 1.6f) && near(light->lights[0].color.z, 0.25f));
    CHECK(run("x1.light index=2 dir=0,2,0") == Z_OK);
    CHECK(near(light->lights[1].direction.x, 0.0f) && near(light->lights[1].direction.y, 1.0f));
    CHECK(run("x1.light index=3 yaw=90 pitch=-30") == Z_OK);
    CHECK(near(light->lights[2].direction.x, 0.8660254f) && near(light->lights[2].direction.y, -0.5f) &&
          fabsf(light->lights[2].direction.z) < 1e-4f);
    CHECK(run("x1.map_color color=1.8,0.7,0.7") == Z_OK);
    CHECK(near(x1_GameLoopState.map_color.x, 1.8f) && near(x1_GameLoopState.map_color.y, 0.7f));
    CHECK(run("x1.clear_color color=255,0,64") == Z_OK);
    CHECK(x1_xglRenderClearColorGet() == 0x804000FFu);
    CHECK(run("x1.fog near=2 far=12 min=0 max=1 color=255,40,40") == Z_OK);
    CHECK(near(x1_CfCameraDefine[1].fog_parameters[0], 2.0f) && near(x1_CfCameraDefine[1].fog_parameters[1], 12.0f) &&
          near(x1_CfCameraDefine[1].fog_parameters[3], 1.0f) && near(x1_CfCameraDefine[1].fog_color.y, 40.0f));
    CHECK(near(x1_CfCameraDefine[2].fog_parameters[0], before.cameras[2].fog_parameters[0]));
    CHECK(run("x1.floor_light slot=3 index=1 color=0,1,0") == Z_OK);
    CHECK(near(x1_GameIdLight[2].lights[0].color.y, 1.0f) && near(x1_GameIdLight[2].lights[0].color.x, 0.0f));
    CHECK(run("x1.wind mode=directional vector=0.5,0,0.2,1 power=0.3 time=0.1") == Z_OK);
    {
        EXM_WindState w;
        x1_EXM_GetWindPara(&w);
        CHECK(w.mode == 1 && near(w.direction.x, 0.5f) && near(w.direction.w, 1.0f) && near(w.shake_power, 0.3f) &&
              near(w.shake_time, 0.1f));
    }
    CHECK(x1_debug_light_state(0, 0) == 63);

    /* Refused requests change nothing. */
    take(&after);
    CHECK(run("x1.light index=1 color=1,2") != Z_OK);
    CHECK(run("x1.light index=0 dir=1,0,0") != Z_OK);
    CHECK(run("x1.map_color color=a,b,c") != Z_OK);
    {
        Everything again;
        take(&again);
        CHECK(memcmp(&again, &after, sizeof(again)) == 0);
    }

    /* The scene writes a value again: noted, not written back until held. */
    light->ambient_color.x = 0.9f;
    x1_debug_light_frame();
    x1_debug_light_state(&held, overwritten);
    CHECK(overwritten[0] == 1 && held == 0);
    CHECK(near(light->ambient_color.x, 0.9f));
    CHECK(run("x1.light_hold on=1") == Z_OK);
    x1_debug_light_frame();
    CHECK(near(light->ambient_color.x, 0.1f));
    x1_GameLoopState.map_color.x = 3.0f;
    x1_debug_light_frame();
    CHECK(near(x1_GameLoopState.map_color.x, 1.8f));
    x1_debug_light_state(&held, overwritten);
    CHECK(held == 63 && overwritten[1] == 1);
    CHECK(run("x1.light_hold on=0") == Z_OK);
    light->ambient_color.x = 0.9f;
    x1_debug_light_frame();
    CHECK(near(light->ambient_color.x, 0.9f));

    /* Restore: everything as before, bit for bit. */
    CHECK(run("x1.light_restore") == Z_OK);
    take(&after);
    CHECK(memcmp(&after.studio, &before.studio, sizeof(before.studio)) == 0);
    CHECK(memcmp(&after.map_color, &before.map_color, sizeof(before.map_color)) == 0);
    CHECK(after.clear == before.clear);
    CHECK(memcmp(after.cameras, before.cameras, sizeof(before.cameras)) == 0);
    CHECK(memcmp(after.floor, before.floor, sizeof(before.floor)) == 0);
    CHECK(memcmp(&after.wind, &before.wind, sizeof(before.wind)) == 0);
    CHECK(x1_debug_light_state(0, 0) == 0);

    /* A change in another scene forgets the copies of the last one. */
    CHECK(run("x1.map_color color=2,2,2") == Z_OK);
    x1_GameLoopState.current_event_id = 230;
    x1_debug_light_frame();
    CHECK(x1_debug_light_state(0, 0) == 0);
    CHECK(near(x1_GameLoopState.map_color.x, 2.0f));

    /* The text forms. */
    CHECK(run("x1.light_text form=actions") == Z_OK);
    CHECK(run("x1.light_text form=script") == Z_OK);

    /* Fog needs a field place. */
    x1_GameLoopState.kind = GAME_MODE_BATTLE;
    CHECK(run("x1.fog near=3") != Z_OK);

    zdbg_content_clear();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
