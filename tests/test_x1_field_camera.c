/* The field camera (main/game_camera.c) and the event cameras (main/tcamera.c,
 * main/game_init_camera.c) against the converted pack, with the real resource system, map
 * code, collision queries, actor table and player code.
 *
 * The test loads the first field scene, data\\scene\\cf0210.txt, with the map MC_VOK21 and
 * the player's resources, places the player at the map's first entrance and walks it with
 * pad input while the field camera runs every frame as the game loop runs it.
 *
 * The expected values come from documentation/game/field.md ("The field camera"):
 *   - GameCameraReset gives every definition a field of view of 40 degrees, a pitch of
 *     -22.5 degrees, a distance of 3 and an interpolation of 0.03, selects camera mode 1,
 *     installs GameCamera and sets the snap flag
 *   - the camera looks at a point 1.2 above the player's feet, jumps to it when the snap
 *     flag is set and otherwise restarts its interpolation after a change of camera; an
 *     interpolation of 0.03 per frame ends within 34 frames, after which the camera follows
 *     its target in the same frame
 *   - the camera floors are the meshes of list 0x100 of the map's .id file, found by their
 *     identifier; GameCameraChangeID takes the default camera 0x8000 when the map has none
 *     for an id
 * and from documentation/scripting/events.md: an event camera is a studio camera whose
 * position, rotation and field of view the Camera natives set (TCAMERA_set*). The view
 * matrix of a camera placed at an eye point and turned to a target is checked against a
 * look-at matrix computed here.
 *
 * Exit code 77 means that the pack is not there and the test was skipped.
 * The stand-ins below are weak, so that a build that links the real function of a file
 * ported later takes that one. */
#include "main/act_1.h"
#include "main/act_2.h"
#include "main/enemy_1.h"
#include "main/game_camera.h"
#include "main/game_init_camera.h"
#include "main/game_loop_state.h"
#include "main/jnt.h"
#include "main/look_at_player.h"
#include "main/near_dir.h"
#include "main/tcamera.h"
#include "main/xgl_camera.h"
#include "main/map_1.h"
#include "main/maptbl.h"
#include "main/Undulate.h"
#include "Undulate.h"
#include "main/xgl_cd.h"
#include "main/xgl_pad.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "act_1.h"
#include "game_init_camera.h"
#include "res_get_path.h"
#include "x1_files.h"
#include "x1_resource.h"
#include "zohar/zfs.h"
#include "zohar/zi.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

#define PACK_PATH X1_TEST_MAIN_PACK
#define AREA 0x01000000
#define FIRST_FIELD_SCENE 210 /* a field scene id has no event bit: data\\scene\\cf0210.txt */
#define MAP_VOK21 36
#define GAMEPAD_ID 9
#define AXIS_LEFT_X 0
#define AXIS_LEFT_Y 1
#define PLAYER_CHARACTER 1 /* the party leader of a new game */
#define PLAYER_ID 1        /* GameInit: ACT_create(0, 1) */
#define WALK_RATE 0.0008f
#define PI 3.14159265f

void x1_overlay_init(void);
void x1_overlay_load(int overlay);
void x1_GameResourceInit(int unused_area, int size);
void x1_Player_System_Init(Actor *player_actor);
void x1_GameCfPlayerMove(void);
void x1_GameCfPlayerMoveInit(void);
void x1_xglPadInitial(void);
void x1_ACT_setModelWrapper(Actor *actor, int unused);
void x1_ACT_setHumanHand(Actor *actor, int hand);
void x1_ACT_setRelation(Actor *child, Actor *parent, int joint, int mode);
float x1_UnduCheck(float *sample, void *output, UnduParam *query);
void x1_UnduParamInit(UnduParam *query);
extern XglPadRecord x1_PadData[2];

/* ---- Checks ---- */
static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            if (failures < 60)                                                                                         \
                printf("FAILED line %d: %s\n", __LINE__, #condition);                                                  \
        }                                                                                                              \
    } while (0)

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (actual);                                                                             \
        long long expected_value = (expected);                                                                         \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            if (failures < 60)                                                                                         \
                printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value,                 \
                       expected_value);                                                                                \
        }                                                                                                              \
    } while (0)

#define CHECK_NEAR(actual, expected, tolerance)                                                                        \
    do {                                                                                                               \
        double actual_value = (actual);                                                                                \
        double expected_value = (expected);                                                                            \
        checks++;                                                                                                      \
        if (!(fabs(actual_value - expected_value) <= (tolerance))) {                                                   \
            failures++;                                                                                                \
            if (failures < 60)                                                                                         \
                printf("FAILED line %d: %s is %.7g, expected %.7g\n", __LINE__, #actual, actual_value,                 \
                       expected_value);                                                                                \
        }                                                                                                              \
    } while (0)

#define STAND_IN __attribute__((weak))

/* The record of the game loop (main/game.c). */
GameLoopState x1_GameLoopState;

/* ---- Stand-ins of files that are not linked ---- */
typedef struct TestFadeState {
    u8 unmodeled_00[0x10];
    u8 state;
    u8 unmodeled_11[3];
} TestFadeState;
extern TestFadeState x1_tsk;

/* The model library: the test draws nothing. */
STAND_IN void x1_nmlModelSetLight(Matrix4 *colorMatrix, Matrix4 *normalMatrix) {}
STAND_IN void x1_nmlModelSetTexture(const char *texture) {}
STAND_IN void x1_nmlModelSetMapEntry(void) {}
STAND_IN void x1_nmlModelSetMulColor(const Vector4 *color) {}
STAND_IN int x1_nmlModelSetRenderLevel(int level) {
    return 0;
}
STAND_IN void x1_nmlModelSetPlace(Matrix4 *place) {}
STAND_IN void x1_nmlModelSetClip(int clip) {}
STAND_IN void x1_nmlModelEntry(void *model) {}
STAND_IN void x1_nmlModelSetSortOffset(float offset) {}
STAND_IN void x1_nmlModelSetMapShadowParts(int partId) {}
STAND_IN void x1_nmlModelSetTexMap(int mode, int size, float weight) {}
STAND_IN void x1_nmlModelSetShadowCaster(int kind, int size) {}
STAND_IN void x1_nmlModelSetToumei(int enabled) {}
STAND_IN void x1_nmlModelSetZwrite(int enabled) {}
STAND_IN void x1_nmlModelSetStencil(int enabled) {}
STAND_IN void x1_nmlModelSetFilter(int filter, float start, float end) {}
STAND_IN void x1_nmlModelSetTransparency(float transparency) {}
STAND_IN void x1_nmlModelSetReflTransparency(float transparency) {}
STAND_IN void x1_nmlModelSetShadowMapEntry(void) {}
STAND_IN void x1_nmlModelGetGblPosition(Vector4 *position) {
    position->x = position->y = position->z = 0.0f;
    position->w = 1.0f;
}
STAND_IN void x1_nmlModelSetPartsVisible(void *model, int partId, int visible) {}
STAND_IN void x1_nmlModelSetMapLastInit(void) {}
STAND_IN void x1_nmlModelSetFadeInCancel(int frames) {}
STAND_IN void x1_nmlModelSetFadeOutCancel(int frames) {}
STAND_IN void x1_nmlModelSendBackBufferSignal(void) {}
STAND_IN void x1_nmlModelSetGlobalFogDist(float a, float b, float c, float d) {}
STAND_IN void x1_nmlModelSetGlobalFogCol(const Vector4 *color) {}
STAND_IN void x1_xglCullingMapSet(const void *cullingMap) {}
STAND_IN int x1_dataThinkDataSet(int thinkNo, const void *data) {
    return 0;
}
STAND_IN int x1_dataThinkNameGet(char *path, int scene_id) {
    path[0] = 0;
    return 0;
}

/* The rest of the model library that the actor code names. None of them is reached by the
 * player's movement, and each answers 0. */
#define MODEL_STAND_IN(name)                                                                                           \
    STAND_IN long name() {                                                                                             \
        return 0;                                                                                                      \
    }
MODEL_STAND_IN(x1_nmlModelAskNonLinearCamera)
MODEL_STAND_IN(x1_nmlModelClear)
MODEL_STAND_IN(x1_nmlModelSetAlpha)
MODEL_STAND_IN(x1_nmlModelSetAxisSymmetry)
MODEL_STAND_IN(x1_nmlModelSetFaceModel)
MODEL_STAND_IN(x1_nmlModelSetFogCol)
MODEL_STAND_IN(x1_nmlModelSetFogDist)
MODEL_STAND_IN(x1_nmlModelSetHumanModel)
MODEL_STAND_IN(x1_nmlModelSetParent)
MODEL_STAND_IN(x1_nmlModelSetPartsPixelAlpha)
MODEL_STAND_IN(x1_nmlModelSetPixelAlpha)
MODEL_STAND_IN(x1_nmlModelSetPointLight)
MODEL_STAND_IN(x1_nmlModelSetScale)
MODEL_STAND_IN(x1_nmlModelSetShadowHeight)
MODEL_STAND_IN(x1_nmlModelSetShapeId)
MODEL_STAND_IN(x1_nmlModelSetWindow)
MODEL_STAND_IN(x1_nmlModelCalcClip)

/* The renderer, as far as the map change fade reaches it. */
STAND_IN XglRenderState x1_sRender;
STAND_IN void x1_xglRenderDrawFlipPk(XglPacket *packet) {}

/* The studio: one light and the studio cameras. */
static StudioLight test_light;
static StudioCamera test_cameras[8];
STAND_IN StudioLight *x1_xglStudioGetLight2(void) {
    return &test_light;
}
STAND_IN void x1_xglLightCalcMatrix(StudioLight *lightSet) {}
STAND_IN StudioCamera *x1_xglStudioGetCamera2(int index) {
    return &test_cameras[index & 7];
}
STAND_IN void x1_xglStudioGetCamera(StudioCamera **camera, int index) {
    *camera = &test_cameras[index & 7];
}
STAND_IN StudioCamera *x1_xglStudioGetActiveCamera(void) {
    return &test_cameras[0];
}
STAND_IN StudioCamera *x1_xglStudioSelectGetActiveCamera(int studio_index) {
    return &test_cameras[0];
}
STAND_IN void x1_xglStudioFlushActiveCamera(void) {}

/* The script machine, which a scene resource script ends in. */
static char script_loaded[256];
STAND_IN int x1_SCRIPT_load2(const char *path) {
    snprintf(script_loaded, sizeof(script_loaded), "%s", path);
    return 0;
}
STAND_IN void *x1_SCRIPT_exec2(void) {
    return 0;
}
STAND_IN void x1_SCRIPT_fade(int time) {}
STAND_IN void x1_SCRIPT_frameLock2Battle(void) {}
/* The field timer: input is read from its third frame on. */
STAND_IN int x1_SCRIPT_getCfTime(void) {
    return 100;
}
STAND_IN int x1_GameDiskChange(int disk) {
    return 0;
}
STAND_IN void x1_Intermission(int number) {}
STAND_IN void x1_GameMpeg2Play(char *name, int mode) {}
static char preset_loaded[64];
STAND_IN void x1_Enemy_LoadPreset(void *address, const char *name) {
    snprintf(preset_loaded, sizeof(preset_loaded), "%s", name);
}
STAND_IN int x1_sefLoadEffectCfName(int cf_id, char *effect_name) {
    return 0;
}
STAND_IN int x1_sefLoadMemoryEffectCfName(void *data, char *effect_name, int size) {
    return 0;
}
STAND_IN void *x1_sefCreateEffectCf(int code, int a, int b) {
    return 0;
}
STAND_IN void x1_sefDeleteEffectCf(void *effect) {}

/* The sound driver. */
static char leader_bank[64];
STAND_IN void x1_xglSoundLoadEffect(const char *name, void *address, int bank) {
    if (bank == 2)
        snprintf(leader_bank, sizeof(leader_bank), "%s", name);
}
STAND_IN void x1_xglSoundSendEffect(void *swd, void *sed, int bank) {}
STAND_IN void x1_xglSoundSendSmd(void *smd) {}
STAND_IN int x1_xglSoundSendSmd2(void *smd, int bank) {
    return 0;
}
STAND_IN void x1_xglSoundSequenceNormal(int volume) {}
STAND_IN void x1_xglSoundSequenceNormal2(int channel, int volume) {}
STAND_IN int x1_xglSoundEffectCheckID(int id, int arg) {
    return 0;
}
STAND_IN void x1_xglSoundEffectStopID(int id, int arg) {}
STAND_IN int x1_SsdCheckPlayEffectFileID(int file_id) {
    return 0;
}
STAND_IN int x1_SsdGetResultValue(int *value) {
    *value = 0;
    return 0;
}
STAND_IN int x1_SsdGetSeqPlayStatus(int sequence) {
    return 0;
}
STAND_IN void x1_xglFontDebugPrintf(int x, int y, const char *format, ...) {}
STAND_IN unsigned short x1_xglSRand(void) {
    static unsigned short value = 0x1234;

    value = (unsigned short)(value * 31 + 7);
    return value;
}
/* No story flag is set: the leader keeps its model and motion set. */
STAND_IN int x1_xglFlagsGet(int flag, int mode) {
    return 0;
}
STAND_IN char *x1_DB_pathGetShortPath(char *destination, const char *path, int size) {
    snprintf(destination, (size_t)size + 1, "%s", path);
    return destination;
}
STAND_IN void x1_DB_reset(int x, int y) {}
STAND_IN void x1_DB_println(const char *format, ...) {}
STAND_IN void x1_DB_params(const char *params) {}
STAND_IN void x1_LOG(const char *format, ...) {}

/* The enemies: none is in the scene. */
STAND_IN int x1_Check_EnemyBurn(void) {
    return 0;
}
STAND_IN int x1_Check_EnemyElec(void) {
    return 0;
}
STAND_IN int x1_Check_EnemyFound(void) {
    return 0;
}
STAND_IN void x1_Enemy_FindByEar(Actor *player, const Vector4 *position) {}

/* Ladders (main/get_ladder.c): the scene has none. The real file brings the script machine. */
STAND_IN int x1_Ladder_Main(Actor *player) {
    return 0;
}
/* The event locators (main/call_java_method.c), which start scripts. */
static int locator_checks;
STAND_IN void x1_Check_Locater(Actor *player) {
    locator_checks++;
}

/* The actor helpers of files this test does not link (main/game_radar.c, main/enemy_1.c,
 * main/set_motion.c, main/init_uwamono_sys.c), with the behaviour the test relies on. */
STAND_IN int x1_CheckActorExist(Actor *actor) {
    return actor->inUseId > 0 && !(actor->flags & 8);
}
STAND_IN int x1_Get_EffectCode(int attr) {
    int i;

    attr &= 0xff00;
    for (i = 0; i < 15; i++)
        if (attr == 0x8100 + 0x100 * i)
            return i;
    return -1;
}
STAND_IN int x1_Get_MostNear_Actor(Actor *player) {
    return player->number;
}
static int look_at_calls;
STAND_IN void x1_Actor_LookAt(Actor *actor) {
    look_at_calls++;
}
STAND_IN void x1_Actor_LookAt_Set(Actor *actor, int mode, Vector4 *target) {}
STAND_IN void x1_Actor_LookAt_Release(Actor *actor, int mode) {}
STAND_IN void x1_Actor_LookAt_Init(Actor *actor) {}
/* The floor light (main/game_id_light_set.c): the built build still probes through the
 * scratchpad address there (follow-up game_id_light_set.c:58-64). */
static int light_calls;
STAND_IN void x1_GameIdLightSet(Actor *actor, UnduParam *query) {
    light_calls++;
}
static int shadow_calls;
STAND_IN void x1_Set_Shadow(Actor *actor) {
    shadow_calls++;
}
/* No map unit is placed by this scene. */
STAND_IN int x1_HitCheckMapUnit(void *actor) {
    return -1;
}
STAND_IN int x1_HitCheckMapUnitWithNyuru(void *actor) {
    return 1;
}
STAND_IN void x1_ShootMapUnit(void) {
    printf("FAILED: the stand-in of x1_ShootMapUnit was called\n");
    failures++;
}
STAND_IN int x1_HitCheckMapUnitPos(const Vector4 *position) {
    return -1;
}
STAND_IN int x1_HitCheckMapUnitPosSize(const Vector4 *position, float size) {
    return -1;
}
STAND_IN int x1_CrossPointUwamono(const Vector4 *position, const Vector4 *previous, float radius, Vector4 *result) {
    return 0;
}

/* The debug text and the light of main/game_init_camera.c, and the display environment
 * that the camera's screen set-up reads (main/xgl_render.c): no renderer is linked. */
STAND_IN int x1_xglFontGetFlags(void) {
    return 0;
}
STAND_IN void x1_xglFontPrint(int x, int y, int z, const char *text) {}
STAND_IN void x1_xglStudioGetLight(StudioLight **light) {
    *light = &test_light;
}
STAND_IN void x1_xglLightSetDefault(StudioLight *light) {}
STAND_IN unsigned char x1_DispEnv[0x100] __attribute__((aligned(16)));

/* The depth of field (main/game_defocus.c). */
STAND_IN unsigned char x1_GameDefocusParam[16 * 68] __attribute__((aligned(16)));
static int defocus_checks;
STAND_IN void x1_GameDefocusCheck(void) {
    defocus_checks++;
}

/* Data of other files. */
STAND_IN ActSequenceEntry x1_actSequence[64];
STAND_IN StudioLight x1_GameIdLight[16];
STAND_IN unsigned char x1_GameBgDrawType2Param[0x100] __attribute__((aligned(16)));
STAND_IN unsigned char x1_UnduTest[0x100] __attribute__((aligned(16)));
STAND_IN unsigned char x1_UnduTemp[0x100] __attribute__((aligned(16)));
STAND_IN unsigned char x1_SaveData[0x20000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_SoundWork[0x10000] __attribute__((aligned(16)));
STAND_IN EnemyWorkEntry x1_enepc[ENEMY_COUNT];
STAND_IN DoublewordVector4 x1_EnemyTarget;
STAND_IN short x1_EfTab_Code[15];
STAND_IN short x1_EfTab_Intr[15] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
STAND_IN short x1_EfTab_Loop[15];
STAND_IN int x1_EneTerritoryID;
STAND_IN const char x1_GameEmptyName[8] = "";
STAND_IN const char x1_GameMcTestName[16] = "MC_TEST";
STAND_IN char x1_EWDefaultResourcePath[23] = "data\\scene\\";
STAND_IN unsigned char x1_UseTestPath;
STAND_IN void *x1_AdrsEnemyPreset;

/* ---- The four system threads ---- */
void x1_xglRenderEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}

void x1_xglStudioEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}

/* ---- Pad input through the input module ---- */
static void stick(int x, int y) {
    ZpEvent e;

    memset(&e, 0, sizeof(e));
    e.type = ZP_EVENT_GAMEPAD_AXIS;
    e.a = GAMEPAD_ID;
    e.b = AXIS_LEFT_X;
    e.c = x;
    zi_handle_event(&e);
    e.b = AXIS_LEFT_Y;
    e.c = y;
    zi_handle_event(&e);
}

static void pad_frame(void) {
    zi_frame_advance();
    x1_xglPadRead();
}

/* ---- The player ---- */
static Actor *player;
static Actor *companion;

/* What Chr.setPlayer (main/chr.c) gives the player when the player's block is loaded. */
static void attach_player_block(void) {
    unsigned char *block = x1_GameCfPlayerBlock();

    ACTOR_RESOURCES(player)[0] = block + 0x0;
    ACTOR_RESOURCES(player)[1] = block + 0x70800;
    ACTOR_RESOURCES(player)[2] = block + 0xb1000;
    ACTOR_RESOURCES(player)[3] = block + 0xe7000;
    x1_ACT_allocMatrix(player, 0xaa);
    x1_ACT_setModelWrapper(player, 0);
    companion = x1_ACT_create(-2, PLAYER_CHARACTER + 0x10000);
    if (companion != 0) {
        ACTOR_RESOURCES(companion)[0] = block + 0xb4000;
        ACTOR_RESOURCES(companion)[2] = block + 0xe6000;
        ACTOR_RESOURCES(companion)[1] = 0;
        x1_ACT_allocMatrix(companion, 0x33);
        x1_ACT_setModelWrapper(companion, 0);
        companion->shadow_kind = 0;
        companion->flags &= ~0x20;
        x1_ACT_initMotion(companion);
        x1_ACT_setRelation(companion, player, 0x8000 | 0x200, 1);
    }
    x1_ACT_setHumanHand(player, 0);
    x1_ACT_setMotion(player, 0x8000);
    player->update = 0;
}

static int all_finite(const JntMatrix *matrices, int count) {
    int index;
    int element;

    for (index = 0; index < count; index++)
        for (element = 0; element < 16; element++)
            if (!isfinite(matrices[index].flat[element]))
                return 0;
    return 1;
}

static float floor_at(float x, float z) {
    return x1_UnduGet(x, z);
}

static float wrap_angle(float angle) {
    while (angle > PI)
        angle -= 2.0f * PI;
    while (angle < -PI)
        angle += 2.0f * PI;
    return angle;
}

static void wait_reads(void) {
    int rounds = 0;

    while (x1_xglCdSync() && rounds < 100000) {
        x1_xglSleep();
        rounds++;
    }
}

static unsigned int file_word(const unsigned char *bytes) {
    unsigned int word;

    memcpy(&word, bytes, 4);
    return word;
}

/* ---- The field camera ---- */
static int map_slot = -1;

/* Loads the scene, creates the player and puts it at the first entrance of the map. */
static int field_setup(int scene, int map) {
    unsigned char *block;
    int i;

    map_slot = -1;
    x1_GameResourceInit(0, AREA);
    memset(&x1_GameLoopState, 0, sizeof(x1_GameLoopState));
    x1_SaveData[0x100a4] = PLAYER_CHARACTER;
    x1_SaveData[0x100a5] = 0;
    x1_ACT_init();
    x1_GameCfPlayerMoveInit();
    player = x1_ACT_create(0, PLAYER_ID);
    x1_GameLoopState.controlled_actor = player;
    x1_ACT_initMotion(player);
    x1_Player_System_Init(player);
    x1_GameResourceLoad(scene);
    wait_reads();
    block = x1_GameCfPlayerBlock();
    CHECK(block != 0);
    for (i = 0; i < GAME_RESOURCE_COUNT; i++)
        if (x1_GameResource[i].state == RES_TYPE_MAP && (map < 0 || x1_GameResource[i].handle == map))
            map_slot = i;
    CHECK(map_slot >= 0);
    if (block == 0 || map_slot < 0)
        return 0;
    attach_player_block();
    x1_GameLoopState.flags &= ~0x8000u;
    x1_MapChangeResource(map_slot, 0);
    x1_tsk.state = 0;
    x1_sRender.final_packet_callback[3] = 0;
    x1_xglPadInitial();
    for (i = 0; i < 10; i++)
        pad_frame();
    return 1;
}

/* The view block of studio camera 0: GameCamera writes the point it looks at to +0x120. */
static const Vector4 *camera_look_at(const StudioCamera *camera) {
    return &camera->chasePosition.vector;
}

/* One frame of the field mode: the pad, the player, then the camera callback. */
static void field_frame(void) {
    pad_frame();
    x1_GameCfPlayerMove();
    if (x1_xglStudioGetCamera2(0)->state == STUDIO_CAMERA_STATE_GAME && x1_GameLoopState.camera_callback != 0)
        x1_GameLoopState.camera_callback();
}

static float horizontal_distance(const Vector4 *a, const Vector4 *b) {
    return hypotf(a->x - b->x, a->z - b->z);
}

/* The camera's distance in x and z from where it looks at the player (1.2 above the feet). */
static float look_at_error(void) {
    const Vector4 *look_at = camera_look_at(&test_cameras[0]);

    return horizontal_distance(look_at, &player->position);
}

static void test_field_camera(void) {
    StudioCamera *camera = &test_cameras[0];
    const Vector4 *look_at = camera_look_at(camera);
    int i;
    int frames;
    int settled = -1;
    int other_id = -1;
    float worst = 0.0f;
    float first_error;

    if (!field_setup(FIRST_FIELD_SCENE, MAP_VOK21))
        return;

    /* GameCameraReset: the defaults of every definition, mode 1, the callback, the snap flag. */
    x1_GameCameraReset();
    CHECK(x1_GameLoopState.camera_callback == x1_GameCamera);
    CHECK_INT(x1_GameLoopState.camera_mode, GAME_CAMERA_MODE_TYPE1);
    CHECK_INT(camera->state, STUDIO_CAMERA_STATE_GAME);
    CHECK_NEAR(x1_CfCameraDefine[5].perspective, 40.0 * PI / 180.0, 1e-6);
    CHECK_NEAR(x1_CfCameraDefine[5].angles.values[0], -22.5 * PI / 180.0, 1e-6);
    CHECK_NEAR(x1_CfCameraDefine[5].angles.values[3], 3.0, 0.0);
    CHECK_NEAR(x1_CfCameraDefine[5].interpolation[0], 0.03, 1e-7);
    /* GameCameraChangeID(0) found a camera floor for id 0, or took the default. */
    printf("camera floor ids of MC_VOK21 (list 0x100):");
    for (i = 0; i < 40; i++) {
        if (x1_UnduDataGetHeader(0x100, (unsigned int)i) != 0) {
            printf(" %d", i);
            if (i != 0 && other_id < 0)
                other_id = i;
        }
    }
    printf(", default %s\n", x1_UnduDataGetHeader(0x100, GAME_CAMERA_ID_DEFAULT) != 0 ? "present" : "absent");
    CHECK(x1_GameLoopState.camera_id == 0 || x1_GameLoopState.camera_id == GAME_CAMERA_ID_DEFAULT);

    /* The first frame rescans the ground: the camera snaps to the player. */
    x1_GameLoopState.flags |= GAME_FLAG_RESCAN_GROUND;
    stick(0, 0);
    field_frame();
    x1_GameLoopState.flags &= ~GAME_FLAG_RESCAN_GROUND;
    printf("frame 1: player (%.4f, %.4f, %.4f), look-at (%.4f, %.4f, %.4f), camera (%.4f, %.4f, %.4f), mode %d, "
           "index %d, id %#x\n",
           player->position.x, player->position.y, player->position.z, look_at->x, look_at->y, look_at->z,
           camera->position.vector.x, camera->position.vector.y, camera->position.vector.z,
           x1_GameLoopState.camera_mode, x1_GameLoopState.camera_index, x1_GameLoopState.camera_id);
    CHECK_NEAR(look_at_error(), 0.0, 1e-4);
    CHECK_NEAR(look_at->y, player->position.y + 1.2, 1e-4);
    CHECK((x1_GameLoopState.camera_flags & (GAME_CAMERA_FLAG_SNAP | GAME_CAMERA_FLAG_MODE_CHANGED)) == 0);
    CHECK(x1_GameLoopState.camera_mode == GAME_CAMERA_MODE_FLOOR_FOLLOW ||
          x1_GameLoopState.camera_mode == GAME_CAMERA_MODE_PEDESTAL);
    /* The camera stands back from the point it looks at, at most the definition's distance. */
    CHECK(horizontal_distance(&camera->position.vector, look_at) <= 3.0f + 1e-3f);
    CHECK(horizontal_distance(&camera->position.vector, look_at) > 0.5f);

    /* Walking: the camera follows the player in the same frame once no interpolation runs. */
    stick(16384, -16384);
    for (frames = 0; frames < 90; frames++) {
        field_frame();
        if (look_at_error() > worst)
            worst = look_at_error();
        CHECK_NEAR(look_at->y, player->position.y + 1.2, 1e-3);
        CHECK(isfinite(camera->position.vector.x) && isfinite(camera->rotation.vector.y));
    }
    printf("walk 90 frames: player at (%.4f, %.4f, %.4f), look-at (%.4f, %.4f, %.4f), camera (%.4f, %.4f, %.4f) "
           "yaw %.4f pitch %.4f, largest look-at error %.5f\n",
           player->position.x, player->position.y, player->position.z, look_at->x, look_at->y, look_at->z,
           camera->position.vector.x, camera->position.vector.y, camera->position.vector.z,
           camera->rotation.vector.y, camera->rotation.vector.x, worst);
    CHECK_NEAR(worst, 0.0, 1e-3);
    /* The camera turns to the point it looks at. */
    {
        float dx = look_at->x - camera->position.vector.x;
        float dy = look_at->y - camera->position.vector.y;
        float dz = look_at->z - camera->position.vector.z;

        CHECK_NEAR(wrap_angle(camera->rotation.vector.y - (atan2f(dx, dz) + PI)), 0.0, 1e-3);
        CHECK_NEAR(camera->rotation.vector.x, atan2f(dy, hypotf(dx, dz)), 1e-3);
    }

    /* GameCameraChangeID with an id without a camera floor takes the default camera and starts
     * a new interpolation. Together with a jump of the player back along its path the camera
     * lags behind and catches up within 1 / 0.03 frames. */
    stick(0, 0);
    for (frames = 0; frames < 5; frames++)
        field_frame();
    player->position.x -= 1.5f * 0.70710678f;
    player->position.z += 1.5f * 0.70710678f;
    x1_GameCameraChangeID(0x7ff0, 0, 0);
    CHECK_INT(x1_GameLoopState.camera_id, GAME_CAMERA_ID_DEFAULT);
    CHECK((x1_GameLoopState.camera_flags & GAME_CAMERA_FLAG_MODE_CHANGED) != 0);
    first_error = -1.0f;
    for (frames = 1; frames <= 60; frames++) {
        field_frame();
        if (frames == 1)
            first_error = look_at_error();
        if (frames == 10)
            printf("default camera: look-at error %.5f after 10 frames\n", look_at_error());
        if (settled < 0 && look_at_error() < 1e-4f)
            settled = frames;
    }
    printf("default camera: look-at error %.5f in the first frame, on target from frame %d\n", first_error, settled);
    CHECK(first_error > 0.5f && first_error < 1.5f + 1e-3f);
    CHECK(settled > 10 && settled <= 34);
    CHECK_NEAR(look_at_error(), 0.0, 1e-4);
    CHECK_INT(x1_GameLoopState.camera_id, GAME_CAMERA_ID_DEFAULT);
    /* Back to the camera floor of the current index. */
    x1_GameCameraChangeID(x1_GameLoopState.camera_index, 0, 0);
    CHECK_INT(x1_GameLoopState.camera_id, x1_GameLoopState.camera_index);
    CHECK((x1_GameLoopState.camera_flags & GAME_CAMERA_FLAG_MODE_CHANGED) != 0);
    for (frames = 0; frames < 40; frames++)
        field_frame();
    CHECK_NEAR(look_at_error(), 0.0, 1e-4);

    /* Saving and resetting keep the angles and the callback. */
    x1_GameCameraStateSave();
    CHECK(x1_GameLoopState.saved_camera_callback == x1_GameCamera);
    CHECK_NEAR(x1_GameLoopState.saved_camera_angles[3], x1_CfCameraDefine[0].angles.values[3], 0.0);

    stick(0, 0);
    x1_ACT_init();
    x1_GameLoopState.controlled_actor = 0;
    x1_UnduInit(0);
}

/* ---- Camera zones whose normals only the console reads as numbers ---- */

/*
 * Field scene 1050 uses the map MC_UTK05. Every triangle of its camera zone layer (list
 * 0x302 of MC_UTK05.id) is flat at y 0 but carries the normal (0xffc00000, 0xffc00000,
 * 0xffc00000) and a plane offset of 0 or the same pattern. The console's float unit has no
 * NaN: it reads the pattern as -1.5 * 2^128, clamps the products, and the plane height at
 * the player's start
 * (-12.5, 0, -6) is -(2 - 2^-23) * 2^128 / (-1.5 * 2^128), about 4/3. So the zone under the
 * player is found and selects camera 5 (attribute 0x20400000), whose camera floor lies over
 * the room. With NaN heights no zone is ever found, the camera keeps index 0 and its floor 1,
 * 12 units away behind a wall.
 */
#define UTK05_SCENE 1050
#define UTK05_ZONE_LIST 0x302
#define UTK05_START_CAMERA 5

static void test_console_normal_zones(void) {
    StudioCamera *camera = &test_cameras[0];
    const Vector4 *look_at = camera_look_at(camera);
    const UnduDataHeader *zones;
    const UnduTriangle *first;
    unsigned int normal_bits[3];
    UnduParam query;
    float sample[4];
    float height;
    int index;
    int frames;

    if (!field_setup(UTK05_SCENE, -1))
        return;
    zones = (const UnduDataHeader *)x1_UnduDataGetHeader(UTK05_ZONE_LIST, UNDU_HEADER_DIRECT);
    CHECK(zones != 0);
    if (zones == 0)
        return;
    /* The premise: the zone layer's normals have an exponent field of all ones. */
    {
        const unsigned char *file = (const unsigned char *)x1_GameLoopState.map->id_file;

        first = (const UnduTriangle *)(file + zones->subList);
        memcpy(normal_bits, file + zones->normalData + first->normalOffset, sizeof(normal_bits));
        printf("MC_UTK05 zone layer: %d triangles, normal of the first %08x %08x %08x, offset %g\n",
               zones->subCount, normal_bits[0], normal_bits[1], normal_bits[2], first->planeOffset);
        CHECK_INT(normal_bits[0], 0xffc00000u);
        CHECK_INT(normal_bits[1], 0xffc00000u);
        CHECK_INT(normal_bits[2], 0xffc00000u);
    }

    /* The probe of GameCamera (attribute mask 0x810, height limit 1) at the start point. */
    x1_UnduParamInit(&query);
    query.header = (LayoutHeader *)zones;
    query.attrMask = 0x810;
    sample[0] = -12.5f;
    sample[1] = 0.0f;
    sample[2] = -6.0f;
    sample[3] = 1.0f;
    height = x1_UnduCheck(sample, 0, &query);
    index = (int)((query.attribute >> 20) & 0x7f) + 1;
    printf("zone probe at (-12.5, 0, -6): height %.7g, attribute %#llx, camera %d\n", height,
           (unsigned long long)query.attribute, index);
    CHECK(isfinite(height));
    CHECK_NEAR(height, (2.0 - 0x1p-23) / 1.5, 1e-6);
    CHECK_INT(query.attribute & 0x38000000u, 0x20000000u);
    CHECK_INT(index, UTK05_START_CAMERA);

    /* The camera of the first frame: zone 5, its camera floor, looking at the player. */
    player->position.x = -12.5f;
    player->position.y = 0.0f;
    player->position.z = -6.0f;
    x1_GameCameraReset();
    x1_GameLoopState.flags |= GAME_FLAG_RESCAN_GROUND;
    stick(0, 0);
    field_frame();
    x1_GameLoopState.flags &= ~GAME_FLAG_RESCAN_GROUND;
    for (frames = 0; frames < 40; frames++)
        field_frame();
    printf("cf1050 start: player (%.4f, %.4f, %.4f), look-at (%.4f, %.4f, %.4f), camera (%.4f, %.4f, %.4f), "
           "index %d, id %#x\n",
           player->position.x, player->position.y, player->position.z, look_at->x, look_at->y, look_at->z,
           camera->position.vector.x, camera->position.vector.y, camera->position.vector.z,
           x1_GameLoopState.camera_index, x1_GameLoopState.camera_id);
    CHECK_INT(x1_GameLoopState.camera_index, UTK05_START_CAMERA);
    CHECK_INT(x1_GameLoopState.camera_id, UTK05_START_CAMERA);
    /* Camera floor 5 spans x -12 to -5: the look-at point is held at its edge, half a unit
     * from the player. Without the zone it was more than 12 units away. */
    CHECK(look_at_error() < 1.0f);
    CHECK(isfinite(camera->position.vector.x) && isfinite(camera->rotation.vector.x));

    stick(0, 0);
    x1_ACT_init();
    x1_GameLoopState.controlled_actor = 0;
    x1_UnduInit(0);
}

/* ---- Event cameras ---- */

/* A row vector times a matrix whose fourth row is the translation (the game's convention). */
static void transform_point(float out[3], const float m[4][4], const float p[3]) {
    int j;

    for (j = 0; j < 3; j++)
        out[j] = p[0] * m[0][j] + p[1] * m[1][j] + p[2] * m[2][j] + m[3][j];
}

static void normalize(float v[3]) {
    float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

    v[0] /= length;
    v[1] /= length;
    v[2] /= length;
}

static void cross(float out[3], const float a[3], const float b[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

/*
 * The world-to-camera matrix of a camera at eye that looks at target with y up, for row
 * vectors: the camera looks along its -z axis, x points to the right of the picture.
 */
static void look_at_matrix(float m[4][4], const float eye[3], const float target[3]) {
    float z[3] = {eye[0] - target[0], eye[1] - target[1], eye[2] - target[2]};
    float up[3] = {0.0f, 1.0f, 0.0f};
    float x[3];
    float y[3];
    int i;

    normalize(z);
    cross(x, up, z);
    normalize(x);
    cross(y, z, x);
    for (i = 0; i < 3; i++) {
        m[i][0] = x[i];
        m[i][1] = y[i];
        m[i][2] = z[i];
        m[i][3] = 0.0f;
    }
    m[3][0] = -(eye[0] * x[0] + eye[1] * x[1] + eye[2] * x[2]);
    m[3][1] = -(eye[0] * y[0] + eye[1] * y[1] + eye[2] * y[2]);
    m[3][2] = -(eye[0] * z[0] + eye[1] * z[1] + eye[2] * z[2]);
    m[3][3] = 1.0f;
}

static void check_event_camera(StudioCamera *camera, const float eye[3], const float target[3]) {
    float expected[4][4];
    float in_view[3];
    float largest = 0.0f;
    int i;
    int j;

    x1_TCAMERA_setTranslate((TCamera *)camera, eye[0], eye[1], eye[2]);
    x1_TCAMERA_setView((TCamera *)camera, target[0], target[1], target[2]);
    x1_TCAMERA_setRoll((TCamera *)camera, 0.0f);
    x1_TCAMERA_setFov((TCamera *)camera, 50.0f);
    CHECK_NEAR(camera->fov, 50.0 * PI / 180.0, 1e-6);
    x1_xglCameraMove(camera);
    look_at_matrix(expected, eye, target);
    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            if (fabsf(camera->occlusionTransform[i][j] - expected[i][j]) > largest)
                largest = fabsf(camera->occlusionTransform[i][j] - expected[i][j]);
    /* The target lies on the camera's -z axis at its distance. */
    transform_point(in_view, camera->occlusionTransform, target);
    printf("event camera at (%g, %g, %g) to (%g, %g, %g): yaw %.5f pitch %.5f, largest view matrix difference %.2e, "
           "target in view space (%.5f, %.5f, %.5f)\n",
           eye[0], eye[1], eye[2], target[0], target[1], target[2], camera->rotation.vector.y,
           camera->rotation.vector.x, largest, in_view[0], in_view[1], in_view[2]);
    CHECK_NEAR(largest, 0.0, 1e-4);
    CHECK_NEAR(in_view[0], 0.0, 1e-4);
    CHECK_NEAR(in_view[1], 0.0, 1e-4);
    CHECK_NEAR(in_view[2],
               -sqrtf((eye[0] - target[0]) * (eye[0] - target[0]) + (eye[1] - target[1]) * (eye[1] - target[1]) +
                      (eye[2] - target[2]) * (eye[2] - target[2])),
               1e-4);
}

static void test_event_cameras(void) {
    StudioCamera *camera = &test_cameras[1];
    static const float cases[4][6] = {
        {0.0f, 1.6f, 5.0f, 0.0f, 1.0f, 0.0f},
        {-3.0f, 4.0f, -2.0f, 1.5f, 0.5f, 2.5f},
        {10.0f, 2.0f, 0.5f, -4.0f, 3.0f, 1.0f},
        {0.25f, 6.0f, -7.0f, 0.0f, 0.0f, 0.0f},
    };
    int i;

    memset(test_cameras, 0, sizeof(test_cameras));
    x1_xglCameraInit(camera);
    for (i = 0; i < 4; i++)
        check_event_camera(camera, &cases[i][0], &cases[i][3]);

    /* setRotate gives the angles in degrees. */
    x1_TCAMERA_setRotate((TCamera *)camera, -30.0f, 90.0f, 10.0f);
    CHECK_NEAR(camera->rotation.vector.x, -PI / 6.0, 1e-6);
    CHECK_NEAR(camera->rotation.vector.y, PI / 2.0, 1e-6);
    CHECK_NEAR(camera->rotation.vector.z, PI / 18.0, 1e-6);

    /* GAME_initCamera: camera 0 follows actor 0 from 2 above and 4 behind and looks at 1.4
     * above it, through the constant channels of TCAMERA_update. */
    x1_ACT_init();
    player = x1_ACT_create(0, PLAYER_ID);
    player->position.x = 3.0f;
    player->position.y = 0.5f;
    player->position.z = -2.0f;
    x1_GAME_initCamera();
    CHECK_INT(test_cameras[0].active, 1);
    CHECK_INT(test_cameras[1].active, 0);
    test_cameras[0].state = 0;
    x1_TCAMERA_update();
    {
        const float eye[3] = {3.0f, 2.5f, 2.0f};
        const float target[3] = {3.0f, 1.9f, -2.0f};
        float dx = eye[0] - target[0];
        float dy = eye[1] - target[1];
        float dz = eye[2] - target[2];

        printf("GAME_initCamera: camera 0 at (%.4f, %.4f, %.4f) yaw %.5f pitch %.5f\n", test_cameras[0].position.vector.x,
               test_cameras[0].position.vector.y, test_cameras[0].position.vector.z, test_cameras[0].rotation.vector.y,
               test_cameras[0].rotation.vector.x);
        CHECK_NEAR(test_cameras[0].position.vector.x, eye[0], 1e-6);
        CHECK_NEAR(test_cameras[0].position.vector.y, eye[1], 1e-6);
        CHECK_NEAR(test_cameras[0].position.vector.z, eye[2], 1e-6);
        CHECK_NEAR(test_cameras[0].rotation.vector.y, atan2f(dx, dz), 1e-5);
        CHECK_NEAR(test_cameras[0].rotation.vector.x, -atan2f(dy, hypotf(dx, dz)), 1e-5);
    }
    /* A translation spline of one key, as event scene ev2140 sets for camera 1 at about its
     * frame 582: last_key is 0, so every easing curve divides by zero. On the console 1 / 0 is
     * the largest float and frame 0 times it is 0, so the camera stands on the key. An IEEE
     * infinity made the position NaN, and the alpha sort of the model flush never ended on
     * the NaN distances. */
    {
        static const float key[4] = {0.0f, -2.97f, 1.05f, -0.86f};
        CameraWork *work = &x1_tcamera[1];
        int easing;
        int frame;

        for (easing = 0; easing < 4; easing++) {
            x1_TCAMERA_init();
            memset(&work->translate, 0, sizeof(work->translate));
            work->mode[CAMERA_CHANNEL_TRANSLATE] = CAMERA_MODE_SPLINE;
            work->frame[CAMERA_CHANNEL_TRANSLATE] = 0;
            work->translate.spline.weight_mode = 2;
            work->translate.spline.first_key = (short)easing;
            work->translate.spline.last_key = 0;
            work->translate.spline.sample_count = 1;
            work->translate.spline.component_count = 3;
            work->translate.spline.samples = key;
            test_cameras[1].state = 0;
            for (frame = 0; frame < 3; frame++) {
                x1_TCAMERA_update();
                CHECK_NEAR(test_cameras[1].position.vector.x, key[1], 0.0);
                CHECK_NEAR(test_cameras[1].position.vector.y, key[2], 0.0);
                CHECK_NEAR(test_cameras[1].position.vector.z, key[3], 0.0);
            }
            printf("one-key spline, easing %d: camera 1 at (%.4f, %.4f, %.4f)\n", easing,
                   test_cameras[1].position.vector.x, test_cameras[1].position.vector.y,
                   test_cameras[1].position.vector.z);
        }
    }
    x1_TCAMERA_init();
    x1_ACT_init();
}

void x1_ControlEntry(void *argument) {
    (void)argument;
    x1_overlay_load(1);
    test_field_camera();
    test_console_normal_zones();
    test_event_cameras();
    x1_GameResourceInit(0, AREA);
    x1_resource_mem_close();
    zrt_coop_request_exit(0);
}

int main(void) {
    FILE *probe;
    ZfsSystem *files;
    ZpEvent added;

    zrt_float_mode_enter();
    probe = fopen(PACK_PATH, "rb");
    if (!probe) {
        printf("skipped: %s does not exist\n", PACK_PATH);
        return 77;
    }
    fclose(probe);
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, PACK_PATH, 0, 0) != 0) {
        printf("cannot mount %s\n", PACK_PATH);
        return 1;
    }
    zi_init();
    memset(&added, 0, sizeof(added));
    added.type = ZP_EVENT_GAMEPAD_ADDED;
    added.a = GAMEPAD_ID;
    zi_handle_event(&added);

    x1_files_set_system(files);
    x1_overlay_init();
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("%d checks, %d failures, %u limit events\n", checks, failures, x1_resource_limit_count());
    return failures ? 1 : 0;
}
