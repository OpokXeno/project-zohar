/* Player control and the player's resources (main/look_at_player.c) against the converted
 * pack, with the real resource system, map code, collision queries, actor table and motion
 * code.
 *
 * The test loads the resources of the first field scene, data\scene\cf0210.txt, through the
 * scene loader. Its first command, `player`, reads the party leader's model, textures,
 * skeletons and motion pack into the player's block. The scene also loads the first field
 * map, MC_VOK21. The player is created as the game creates it (ACT_create in slot 0 with id
 * 1, Player_System_Init) and given the files of the player's block as Chr.setPlayer does.
 * Pad input goes through the input module and the game's pad layer (main/xgl_pad.c).
 *
 * The expected values come from documentation/game/field.md ("The player"):
 *   - stick deflections below 32 of 128 stand still, 32 to 95 walk, 96 and more run, and
 *     the speed in world units per frame is the deflection times 0.0008
 *   - the stick direction is snapped to one of 16 directions and turned by the yaw of the
 *     field camera (CfCameraDefine[0] angles[1]), so up walks away from the camera
 *   - the player turns a quarter of the remaining angle per frame
 *   - gravity is -0.05 per frame and the floor mesh (UnduCheck) gives the height
 *   - the speed picks the idle (0), walk (1) or run (3) motion
 * and from documentation/game/map-and-units.md: UnduGet(x, z) is the floor height and
 * -1000 where there is no floor.
 *
 * Exit code 77 means that the pack is not there and the test was skipped.
 * The stand-ins below are weak, so that a build that links the real function of a file
 * ported later takes that one. */
#include "main/act_1.h"
#include "main/act_2.h"
#include "main/enemy_1.h"
#include "main/game_loop_state.h"
#include "main/get.h"
#include "main/jnt.h"
#include "main/look_at_player.h"
#include "main/near_dir.h"
#include "main/map_1.h"
#include "main/maptbl.h"
#include "main/Undulate.h"
#include "main/xgl_cd.h"
#include "main/xgl_pad.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "act_1.h"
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
#define RUN_STEP (127.0f * WALK_RATE)
#define PI 3.14159265f

void x1_overlay_init(void);
void x1_overlay_load(int overlay);
void x1_GameResourceInit(int unused_area, int size);
void x1_Player_System_Init(Actor *player_actor);
void x1_GameCfPlayerMove(void);
void x1_GameCfPlayerPiece(void);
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
/* A circle in the way while block_radius is not 0: the step is taken back as the real function
 * takes it back when no push clears the player of every unit. */
static float block_radius;
static Vector4 block_at;
STAND_IN int x1_HitCheckMapUnitWithNyuru(void *actor) {
    Actor *stepped = actor;

    if (block_radius == 0.0f || hypotf(stepped->position.x - block_at.x, stepped->position.z - block_at.z) >= block_radius)
        return 1;
    stepped->position.x -= stepped->velocity.x;
    stepped->position.z -= stepped->velocity.z;
    stepped->velocity.x = 0.0f;
    stepped->velocity.z = 0.0f;
    return 0;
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

static void test_player(void) {
    unsigned char *block;
    int i;
    int slot = -1;
    float yaw = 0.7f;
    float x0;
    float z0;

    x1_GameResourceInit(0, AREA);
    memset(&x1_GameLoopState, 0, sizeof(x1_GameLoopState));
    /* The party leader: character 1, at +0x100a4 of the save block. */
    x1_SaveData[0x100a4] = PLAYER_CHARACTER;
    x1_SaveData[0x100a5] = 0;

    /* GameInit: the actor table, the move parameters and the player in slot 0. */
    x1_ACT_init();
    x1_GameCfPlayerMoveInit();
    player = x1_ACT_create(0, PLAYER_ID);
    CHECK(player == &x1_actor[0]);
    x1_GameLoopState.controlled_actor = player;
    x1_ACT_initMotion(player);
    x1_Player_System_Init(player);
    CHECK_INT(player->status_flags, 0x1910);

    /* The scene's resources: `player` in slot 0 is the player's block. */
    x1_GameResourceLoad(FIRST_FIELD_SCENE);
    wait_reads();
    block = x1_GameCfPlayerBlock();
    CHECK(block != 0);
    CHECK(block == x1_GameResource[0].address);
    CHECK_INT(x1_GameResource[0].size, 0x12a000);
    for (i = 0; i < GAME_RESOURCE_COUNT; i++)
        if (x1_GameResource[i].state == RES_TYPE_MAP && x1_GameResource[i].handle == MAP_VOK21)
            slot = i;
    CHECK(slot >= 0);
    printf("scene cf0210: player block %p, map MC_VOK21 in slot %d, script \"%s\", leader bank \"%s\"\n",
           (void *)block, slot, script_loaded, leader_bank);
    if (block == 0 || slot < 0)
        return;
    /* The files of the block carry their tags. */
    CHECK_INT(file_word(block + 0x0) & 0xffffff, 0x78656c);
    CHECK_INT(file_word(block + 0x70800) & 0xffffff, 0x585458);
    CHECK_INT(file_word(block + 0xb1000) & 0xffffff, 0x544e4a);
    CHECK_INT(file_word(block + 0xb4000) & 0xffffff, 0x78656c);
    CHECK_INT(file_word(block + 0xe6000) & 0xffffff, 0x544e4a);
    CHECK_INT(file_word(block + 0xe7000) & 0xffffff, 0x4b5046);
    /* A second `player` command finds the block loaded and reads nothing. */
    {
        unsigned char saved = block[0xe7004];

        block[0xe7004] = (unsigned char)(saved ^ 0x5a);
        x1_GameCfPlayerLoadResource(0);
        wait_reads();
        CHECK_INT(block[0xe7004], saved ^ 0x5a);
        block[0xe7004] = saved;
    }

    {
        char path[256];

        x1_RES_GetMdlFileName(path, PLAYER_CHARACTER);
        printf("player model \"%s\" (\"%.32s\"), skeleton %d joints, companion model \"%.32s\"\n", path,
               (const char *)block + 0x10, ((const JntHairIdSource *)(block + 0xb1000))->channel_limit,
               (const char *)block + 0xb4000 + 0x10);
    }
    attach_player_block();
    CHECK(player->modelResource == block);
    CHECK(player->move == block + 0xb1000);
    CHECK(player->animPackTables[0] == block + 0xe7000);

    /* The scene's `player_lock` command locks the pad until its event script lets go. */
    CHECK_INT(x1_GameLoopState.flags & 0x8000, 0x8000);
    x1_GameLoopState.flags &= ~0x8000u;

    /* Map change to the first entrance of the map. */
    x1_MapChangeResource(slot, 0);
    x1_tsk.state = 0;
    x1_sRender.final_packet_callback[3] = 0;
    printf("player at entrance 0: (%.4f, %.4f, %.4f) yaw %.4f, floor %.4f\n", player->position.x, player->position.y,
           player->position.z, player->rotation.y, floor_at(player->position.x, player->position.z));
    CHECK(floor_at(player->position.x, player->position.z) != UNDU_NO_HEIGHT);

    /* The pad layer with a connected gamepad. */
    x1_xglPadInitial();
    for (i = 0; i < 10; i++)
        pad_frame();

    /* Standing: idle motion, the player falls onto the floor. */
    x1_CfCameraDefine[0].angles.values[1] = yaw;
    stick(0, 0);
    for (i = 0; i < 30; i++) {
        pad_frame();
        x1_GameCfPlayerMove();
    }
    CHECK_INT(player->animation.slot.currentDataId, MOTION_ID_IDLE);
    CHECK_NEAR(player->position.y, floor_at(player->position.x, player->position.z), 1e-4);
    CHECK_NEAR(player->rotation.w, 0.0, 0.0);

    /* Walking: half a push straight up. */
    stick(0, -16384);
    pad_frame();
    printf("pad: axis %d %d, buttons %04x\n", x1_PadData[0].axis[2], x1_PadData[0].axis[3], x1_PadData[0].buttons);
    CHECK(x1_PadData[0].axis[3] < -32 && x1_PadData[0].axis[3] > -96);
    {
        int deflection = -x1_PadData[0].axis[3];
        float speed = (float)deflection * WALK_RATE;
        float heading = PI + yaw; /* up: atan2(0, -d) = pi, snapped to 8 * pi / 8 */
        int frames;

        x0 = player->position.x;
        z0 = player->position.z;
        x1_GameCfPlayerMove();
        printf("walk: deflection %d, speed %.5f per frame, first step (%.5f, %.5f)\n", deflection, speed,
               player->position.x - x0, player->position.z - z0);
        CHECK_NEAR(player->rotation.w, speed, 1e-6);
        CHECK_NEAR(player->target_angle, heading, 1e-5);
        CHECK_NEAR(player->position.x - x0, sinf(heading) * speed, 2e-4);
        CHECK_NEAR(player->position.z - z0, cosf(heading) * speed, 2e-4);
        for (frames = 1; frames < 20; frames++) {
            float before = wrap_angle(player->target_angle - player->rotation.y);

            pad_frame();
            x1_GameCfPlayerMove();
            /* The turn takes a quarter of the remaining angle. */
            if (frames < 4)
                CHECK_NEAR(wrap_angle(player->target_angle - player->rotation.y), before * 0.75f, 1e-3);
            CHECK_NEAR(player->position.y, floor_at(player->position.x, player->position.z), 1e-4);
        }
        CHECK_INT(player->animation.slot.currentDataId, MOTION_ID_WALK);
        printf("walk: 20 frames from (%.4f, %.4f) to (%.4f, %.4f)\n", x0, z0, player->position.x, player->position.z);
    }

    /* Running: a full push to the right. */
    stick(32767, 0);
    pad_frame();
    {
        int deflection = x1_PadData[0].axis[2];
        float speed = (float)deflection * WALK_RATE;
        float heading = floorf((atan2f((float)deflection, 0.0f) + 0.19634955f) / 0.3926991f) * 0.3926991f + yaw;

        x0 = player->position.x;
        z0 = player->position.z;
        x1_GameCfPlayerMove();
        printf("run: deflection %d, speed %.5f per frame, first step (%.5f, %.5f)\n", deflection, speed,
               player->position.x - x0, player->position.z - z0);
        CHECK(deflection >= 96);
        CHECK_NEAR(player->rotation.w, speed, 1e-6);
        CHECK_NEAR(player->target_angle, heading, 1e-5);
        CHECK_NEAR(player->position.x - x0, sinf(heading) * speed, 2e-4);
        CHECK_NEAR(player->position.z - z0, cosf(heading) * speed, 2e-4);
        for (i = 0; i < 10; i++) {
            pad_frame();
            x1_GameCfPlayerMove();
        }
        CHECK_INT(player->animation.slot.currentDataId, MOTION_ID_RUN);
        /* The motion pack drives the skeleton: the run motion is found and the pose is finite. */
        CHECK(player->animation.animData != 0);
        CHECK(all_finite(player->jointMatrices, ((const JntHairIdSource *)player->move)->channel_limit));
    }

    /* Releasing the stick: idle again. */
    stick(0, 0);
    for (i = 0; i < 20; i++) {
        pad_frame();
        x1_GameCfPlayerMove();
    }
    CHECK_INT(player->animation.slot.currentDataId, MOTION_ID_IDLE);

    /* Walls: 120 frames of running in each of eight directions from the entrance. The
     * player stays on the floor, and a run that ends at a wall stops there. */
    {
        int direction;
        int stopped = 0;

        for (direction = 0; direction < 8; direction++) {
            float angle = (float)direction * PI / 4.0f;
            int frame;
            int off_floor = 0;
            float tail_distance = 0.0f;
            float sx;
            float sz;

            x1_MapChangeResource(slot, 0);
            x1_tsk.state = 0;
            x1_sRender.final_packet_callback[3] = 0;
            x1_UnduParamInit(&player->ground_query);
            x1_CfCameraDefine[0].angles.values[1] = angle;
            stick(0, -32767);
            sx = player->position.x;
            sz = player->position.z;
            for (frame = 0; frame < 120; frame++) {
                float px = player->position.x;
                float pz = player->position.z;
                float height;

                pad_frame();
                x1_GameCfPlayerMove();
                height = floor_at(player->position.x, player->position.z);
                if (height == UNDU_NO_HEIGHT || fabsf(player->position.y - height) > 1e-3f)
                    off_floor++;
                if (frame >= 90)
                    tail_distance += hypotf(player->position.x - px, player->position.z - pz);
            }
            CHECK_INT(off_floor, 0);
            printf("wall run %d (heading %.3f): from (%.3f, %.3f) to (%.3f, %.3f, %.3f), %.3f units, last 30 frames "
                   "%.4f\n",
                   direction, angle + PI, sx, sz, player->position.x, player->position.y, player->position.z,
                   hypotf(player->position.x - sx, player->position.z - sz), tail_distance);
            /* Without a wall, 120 frames at 0.1016 units would be 12.2 units. */
            if (tail_distance < 0.1f)
                stopped++;
            stick(0, 0);
            for (frame = 0; frame < 5; frame++) {
                pad_frame();
                x1_GameCfPlayerMove();
            }
        }
        printf("wall runs that ended at a wall: %d of 8\n", stopped);
        CHECK(stopped >= 1);
    }

    /* Event lines with the player's steps on eight pieces of each logic frame: the ways of the
     * checks join, so a line anywhere on the run is crossed once. */
    {
        Vector4 checked;
        Vector4 first;
        Vector4 ends[2];
        int crossings = 0;
        int frame;
        int piece;

        x1_MapChangeResource(slot, 0);
        x1_tsk.state = 0;
        x1_sRender.final_packet_callback[3] = 0;
        x1_UnduParamInit(&player->ground_query);
        x1_CfCameraDefine[0].angles.values[1] = yaw;
        stick(0, -32767);
        x1_Step.dt = 0.125f;
        memset(ends, 0, sizeof(ends));
        for (frame = 0; frame < 12; frame++) {
            pad_frame();
            x1_GameCfPlayerMove();
            if (frame == 0) {
                first = player->position;
            } else {
                CHECK(player->previous_position.x == checked.x && player->previous_position.z == checked.z);
                if (frame == 1) {
                    /* Across the run, at a place that the player passes on a piece. */
                    float dx = player->position.x - first.x;
                    float dz = player->position.z - first.z;

                    CHECK(hypotf(dx, dz) > 0.05f);
                    ends[0] = ends[1] = first;
                    ends[0].x += dx * 0.5f - dz * 50.0f;
                    ends[0].z += dz * 0.5f + dx * 50.0f;
                    ends[1].x += dx * 0.5f + dz * 50.0f;
                    ends[1].z += dz * 0.5f - dx * 50.0f;
                }
                crossings += x1_Check_CrossingOver(&ends[0], &ends[1], &player->previous_position, &player->position) == 1;
            }
            checked = player->position;
            for (piece = 1; piece < 8; piece++)
                x1_GameCfPlayerPiece();
            CHECK(player->position.x != checked.x || player->position.z != checked.z);
        }
        CHECK_INT(crossings, 1);

        /* A player that a script puts elsewhere has no way from where it was: put there after the
         * pieces, and put there between the check and the pieces. */
        player->position.x = first.x;
        player->position.z = first.z;
        pad_frame();
        x1_GameCfPlayerMove();
        CHECK(player->previous_position.x == first.x && player->previous_position.z == first.z);
        player->position.x = first.x;
        player->position.z = first.z;
        for (piece = 1; piece < 8; piece++)
            x1_GameCfPlayerPiece();
        pad_frame();
        x1_GameCfPlayerMove();
        CHECK(player->previous_position.x == first.x && player->previous_position.z == first.z);
        x1_Step.dt = 1.0f;
        stick(0, 0);
        pad_frame();
        x1_GameCfPlayerMove();
    }

    /* A map unit in the way of a run whose steps are taken on eight pieces of each logic frame: the
     * unit stops the player, and no piece moves the player by more than its part of a step. */
    {
        const float step = RUN_STEP / 8.0f;
        float longest = 0.0f;
        float distance = 0.0f;
        int frame;
        int piece;

        x1_MapChangeResource(slot, 0);
        x1_tsk.state = 0;
        x1_sRender.final_packet_callback[3] = 0;
        x1_UnduParamInit(&player->ground_query);
        x1_CfCameraDefine[0].angles.values[1] = yaw;
        block_at = player->position;
        block_at.x += sinf(PI + yaw) * 1.5f;
        block_at.z += cosf(PI + yaw) * 1.5f;
        block_radius = 0.8f;
        stick(0, -32767);
        x1_Step.dt = 0.125f;
        for (frame = 0; frame < 30; frame++) {
            pad_frame();
            for (piece = 0; piece < 8; piece++) {
                const Vector4 before = player->position;
                float moved;

                if (piece == 0)
                    x1_GameCfPlayerMove();
                else
                    x1_GameCfPlayerPiece();
                moved = hypotf(player->position.x - before.x, player->position.z - before.z);
                longest = moved > longest ? moved : longest;
                distance += moved;
            }
        }
        printf("a unit in the way: %.4f units in 30 frames, the longest piece %.5f of %.5f\n", distance, longest, step);
        CHECK(distance > 0.3f && distance < 2.5f);
        CHECK(longest < step * 1.5f);
        x1_Step.dt = 1.0f;
        stick(0, 0);
        pad_frame();
        x1_GameCfPlayerMove();
        block_radius = 0.0f;
    }

    x1_ACT_init();
    x1_GameLoopState.controlled_actor = 0;
    x1_UnduInit(0);
}

void x1_ControlEntry(void *argument) {
    (void)argument;
    x1_overlay_load(1);
    test_player();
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
