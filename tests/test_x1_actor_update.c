/* The update hooks and the sequence handlers of the actors (main/near_dir.c) on a real
 * character, against the converted pack.
 *
 * The test makes the actor of character 2, the way Toolkit.getPeer and
 * Toolkit.loadResource do (ACT_createChr, ACT_initMotion, ACT_loadMotion, ACT_loadResource)
 * and then fills the actor's entry of actSequence the way the Chr natives of main/chr.c do
 * for mtn, rotX/Y/Z, sclX/Y, move and start. Each frame is ACT_update and ACT_draw.
 *
 * The expected behaviour comes from documentation/scripting/scenes-and-timecharts.md and
 * documentation/libraries/actors.md:
 *   - a native sets a channel's bit in state_flags, the handler clears it when the channel
 *     is done, and ACT_updateSequence clears the handlers and the actor's busy flag 0x2
 *     once no channel runs
 *   - SEQ_motion starts the motion in its first frame and ends when the motion clock
 *     reports its end (flag 0x1000), which the handler sees in the frame after the clock
 *     passed the end. A looping motion reports its wrap with the same bit (ANM_RESTART),
 *     so the handler ends after the first pass while the clock goes on looping
 *   - the spline handlers sample frames 0 to last_frame of their spline, one per update
 *   - SEQ_rotate turns by nearDir(start, goal) / frames each frame and lands on the goal,
 *     SEQ_scale steps by (goal - start) / frames, SEQ_moveXZ walks equal steps along the
 *     line to the target while the facing follows by a tenth of the difference each frame
 *   - the hooks: ACT_updateDefault follows the ground with flag 0x40, ACT_updatePlayer is
 *     the pad-driven debug player, ACT_updateMPack takes the motion's frame from the time
 *     chart, ACT_updateNPC picks idle motions and short walks
 * The model library is not linked: weak stand-ins take what the draw gives it.
 * Exit code 77 means that the pack is not there and the test was skipped. */
#include "main/game_loop_state.h"
#include "main/act_1.h"
#include "main/act_2.h"
#include "main/anm.h"
#include "main/enemy_1.h"
#include "main/jnt.h"
#include "main/matrix_print.h"
#include "main/mdl.h"
#include "main/near_dir.h"
#include "main/play.h"
#include "main/xgl_pad.h"
#include "main/nml_model_set.h"
#include "main/rsrc.h"
#include "main/xgl_cd.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "act_1.h"
#include "act_2.h"
#include "mdl.h"
#include "near_dir.h"
#include "res_get_path.h"
#include "x1_files.h"
#include "x1_resource.h"
#include "zohar/zfs.h"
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
#define KOSMOS_ID 2
#define FRAMES 60
#define FRAME_TIME (1.0f / 30.0f)
#define BUSY 0x2u /* Actor.flags: a waiting sequence runs */

void x1_overlay_init(void);

/* ---- Checks ---- */
static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            if (failures < 40)                                                                                         \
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
            if (failures < 40)                                                                                         \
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
            if (failures < 40)                                                                                         \
                printf("FAILED line %d: %s is %.7g, expected %.7g\n", __LINE__, #actual, actual_value,                 \
                       expected_value);                                                                                \
        }                                                                                                              \
    } while (0)

/* ---- Stand-ins for game symbols of files that this test does not link ---- */
#define STAND_IN __attribute__((weak))

STAND_IN GameLoopState x1_GameLoopState;
STAND_IN EnemyWorkEntry x1_enepc[ENEMY_COUNT];

STAND_IN DoublewordVector4 x1_EnemyTarget;
STAND_IN int x1_Get_EffectCode(int attr) {
    (void)attr;
    return 0;
}

/* The studio: one light and one camera at the origin. The real studio is not linked because
 * it brings the renderer and with it the model library. */
void x1_xglLightInit(StudioLight *light);
static StudioLight studio_light;
static StudioCamera studio_camera;
static int camera_flushes;
STAND_IN void x1_xglStudioFlushActiveCamera(void) {
    camera_flushes++;
}
STAND_IN StudioLight *x1_xglStudioGetLight2(void) {
    return &studio_light;
}
STAND_IN StudioCamera *x1_xglStudioSelectGetActiveCamera(int studio_index) {
    (void)studio_index;
    return &studio_camera;
}
STAND_IN StudioCamera *x1_xglStudioGetActiveCamera(void) {
    return &studio_camera;
}
STAND_IN void x1_xglStudioGetCamera(StudioCamera **camera, int camera_index) {
    (void)camera_index;
    *camera = &studio_camera;
}
STAND_IN StudioCamera *x1_xglStudioGetCamera2(int camera_id) {
    (void)camera_id;
    return &studio_camera;
}
/* The system threads of the studio and the renderer are defined below. */

/* The debug text of the actor code. */
STAND_IN void x1_DB_reset(int x, int y) {
    (void)x;
    (void)y;
}
STAND_IN void x1_DB_println(const char *format, ...) {
    (void)format;
}
STAND_IN void x1_DB_params(const char *params) {
    (void)params;
}

/* The resource system names the files below. This test loads a model and a motion pack by
 * number and reaches none of them. */
static int fade_set_calls;
static int map_reset_calls;
static int script_exec_calls;
static char script_loaded[256];
static int sound_effect_sends;
static int font_prints;
static int think_number = -1; /* the think file that the stand-in names, or none */
static char effect_loaded[64];
static int effect_memory_size = -1;
static unsigned int effect_memory_word;
static char preset_loaded[64];

/* Data of other files. The sizes are generous: the files that use them are not run. */
STAND_IN unsigned char x1_SaveData[0x20000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_SoundWork[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_PadData[0x100] __attribute__((aligned(16)));
STAND_IN unsigned char x1_MapUnit[0x20000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_UnduTest[0x100] __attribute__((aligned(16)));
STAND_IN unsigned char x1_UnduTemp[0x100] __attribute__((aligned(16)));
STAND_IN unsigned char x1_CfCameraDefine[0x4000] __attribute__((aligned(16)));
STAND_IN short x1_EfTab_Code[15];
STAND_IN short x1_EfTab_Intr[15];
STAND_IN short x1_EfTab_Loop[15];
STAND_IN int x1_EneTerritoryID;
STAND_IN const char x1_GameEmptyName[8] = "";
STAND_IN const char x1_GameMcTestName[16] = "";
STAND_IN char x1_EWDefaultResourcePath[23] = "data\\scene\\";
STAND_IN void *x1_AdrsEnemyPreset;

/* The map table: one group with the map of the test's scene script, which gets id 0. */
static char map_name[] = "MC_PRO04";
static char *map_names[] = {map_name};
typedef struct TestMapGroup {
    char **names;
    int count;
} TestMapGroup;
STAND_IN TestMapGroup x1_maptbl[20] = {{map_names, 1}};
STAND_IN char *x1_MapGetName(int map_no) {
    return map_no == 0 ? map_name : 0;
}
STAND_IN const char *x1_MAP_getPath(void) {
    return "data\\map\\";
}
STAND_IN int x1_dataThinkNameGet(char *path, int scene_id) {
    (void)scene_id;
    if (think_number < 0) {
        path[0] = 0;
        return 0;
    }
    sprintf(path, "data\\yamamoto\\think\\think%03d.bin", think_number);
    return 1;
}

STAND_IN void x1_MapChangeFadeSet(void) {
    fade_set_calls++;
}
STAND_IN void x1_MapReset(void) {
    map_reset_calls++;
}
STAND_IN int x1_SCRIPT_load2(const char *path) {
    snprintf(script_loaded, sizeof(script_loaded), "%s", path);
    return 0;
}
STAND_IN void *x1_SCRIPT_exec2(void) {
    script_exec_calls++;
    return 0;
}
STAND_IN void x1_SCRIPT_fade(int time) {
    (void)time;
}
STAND_IN void x1_SCRIPT_frameLock2Battle(void) {}
STAND_IN int x1_SCRIPT_getCfTime(void) {
    return 0;
}
STAND_IN int x1_GameDiskChange(int disk) {
    (void)disk;
    return 0;
}
STAND_IN void x1_Intermission(int number) {
    (void)number;
}
STAND_IN void x1_GameMpeg2Play(char *name, int mode) {
    (void)name;
    (void)mode;
}
STAND_IN void x1_Enemy_LoadPreset(void *address, const char *name) {
    (void)address;
    snprintf(preset_loaded, sizeof(preset_loaded), "%s", name);
}
STAND_IN int x1_sefLoadEffectCfName(int cf_id, char *effect_name) {
    (void)cf_id;
    snprintf(effect_loaded, sizeof(effect_loaded), "%s", effect_name);
    return 0;
}
STAND_IN int x1_sefLoadMemoryEffectCfName(void *data, char *effect_name, int size) {
    snprintf(effect_loaded, sizeof(effect_loaded), "%s", effect_name);
    effect_memory_size = size;
    effect_memory_word = 0;
    if (data != 0 && size >= 4)
        memcpy(&effect_memory_word, data, 4);
    return 0;
}
STAND_IN void x1_xglSoundLoadEffect(const char *name, void *address, int bank) {
    (void)name;
    (void)address;
    (void)bank;
}
STAND_IN void x1_xglSoundSendEffect(void *swd, void *sed, int bank) {
    (void)swd;
    (void)sed;
    (void)bank;
    sound_effect_sends++;
}
STAND_IN void x1_xglSoundSendSmd(void *smd) {
    (void)smd;
}
STAND_IN int x1_xglSoundSendSmd2(void *smd, int bank) {
    (void)smd;
    (void)bank;
    return 0;
}
STAND_IN void x1_xglSoundSequenceNormal(int volume) {
    (void)volume;
}
STAND_IN void x1_xglSoundSequenceNormal2(int channel, int volume) {
    (void)channel;
    (void)volume;
}
STAND_IN int x1_xglSoundEffectCheckID(int id) {
    (void)id;
    return 0;
}
STAND_IN void x1_xglSoundEffectStopID(int id) {
    (void)id;
}
STAND_IN int x1_SsdCheckPlayEffectFileID(int file_id) {
    (void)file_id;
    return 0;
}
STAND_IN int x1_SsdGetResultValue(int *value) {
    *value = 0;
    return 0;
}
STAND_IN int x1_SsdGetSeqPlayStatus(int sequence) {
    (void)sequence;
    return 0;
}
STAND_IN void x1_xglFontDebugPrintf(int x, int y, const char *format, ...) {
    (void)x;
    (void)y;
    (void)format;
    font_prints++;
}
STAND_IN void x1_xglMatrixUnit(float matrix[4][4]) {
    int row;
    int column;

    for (row = 0; row < 4; row++)
        for (column = 0; column < 4; column++)
            matrix[row][column] = row == column ? 1.0f : 0.0f;
}
STAND_IN unsigned short x1_xglSRand(void) {
    static unsigned short value = 0x1234;

    value = (unsigned short)(value * 31 + 7);
    return value;
}
/* The test does not link the spline library: the stand-in reads a straight line through the
 * points (x, y, z) = (frame, 2 frame, 3 frame) so that the spline handlers can be checked. */
STAND_IN void x1_SPL_getValueXYZ(float *destination, void *spline, float frame) {
    (void)spline;
    destination[0] = frame;
    destination[1] = 2.0f * frame;
    destination[2] = 3.0f * frame;
}
/* The time chart player brings the script machine: one play record stands in for it. */
static Play test_play;
STAND_IN Play *x1_PLAY_getCurrent(void) {
    return &test_play;
}
STAND_IN int x1_xglFlagsGet(int flag, int mode) {
    (void)flag;
    (void)mode;
    return 0;
}
STAND_IN char *x1_DB_pathGetShortPath(char *destination, const char *path, int size) {
    snprintf(destination, (size_t)size + 1, "%s", path);
    return destination;
}

/* Functions that the linked files name and this test never reaches. */
#define NOT_REACHED(name)                                                                                              \
    STAND_IN void name(void) {                                                                                         \
        printf("FAILED: the stand-in of %s was called\n", #name);                                                      \
        failures++;                                                                                                    \
    }
NOT_REACHED(x1_Actor_LookAt)
NOT_REACHED(x1_Actor_LookAt_Init)
NOT_REACHED(x1_Actor_LookAt_Release)
NOT_REACHED(x1_Actor_LookAt_Set)
NOT_REACHED(x1_Check_Actor)
NOT_REACHED(x1_CheckActorExist)
NOT_REACHED(x1_Check_EnemyBurn)
NOT_REACHED(x1_Check_EnemyElec)
NOT_REACHED(x1_Check_EnemyFound)
NOT_REACHED(x1_Check_Locater)
NOT_REACHED(x1_Enemy_FindByEar)
NOT_REACHED(x1_GameIdLightSet)
NOT_REACHED(x1_Get_MostNear_Actor)
NOT_REACHED(x1_HitCheckMapUnit)
NOT_REACHED(x1_HitCheckMapUnitPosSize)
NOT_REACHED(x1_HitCheckMapUnitWithNyuru)
NOT_REACHED(x1_Ladder_Main)
NOT_REACHED(x1_sefCreateEffectCf)
NOT_REACHED(x1_sefDeleteEffectCf)
NOT_REACHED(x1_Set_Shadow)
NOT_REACHED(x1_ShootMapUnit)

/* The same for the ones that a header of this test declares. */
static void not_reached(const char *name) {
    printf("FAILED: the stand-in of %s was called\n", name);
    failures++;
}
STAND_IN int x1_CheckPointLine(const Vector4 *first, const Vector4 *second, const Vector4 *point) {
    not_reached(__func__);
    return 0;
}
STAND_IN int x1_CrossPointUwamono(const Vector4 *position, const Vector4 *previous, float radius, Vector4 *result) {
    not_reached(__func__);
    return 0;
}
STAND_IN int x1_HitCheckMapUnitPos(const Vector4 *position) {
    not_reached(__func__);
    return 0;
}
STAND_IN int x1_F2I(float value) {
    not_reached(__func__);
    return 0;
}
STAND_IN float x1_I2F(int value) {
    not_reached(__func__);
    return 0.0f;
}
STAND_IN void x1_xglMatrixStackRotX(float angle) {
    not_reached(__func__);
}
STAND_IN void x1_xglMatrixStackRotY(float angle) {
    not_reached(__func__);
}
STAND_IN void x1_xglMatrixStackRotZ(float angle) {
    not_reached(__func__);
}
STAND_IN void x1_xglMatrixStackTrans(const float translation[4]) {
    not_reached(__func__);
}

/* What the model library was given since the last reset. */
#define MAX_ENTRIES 8
typedef struct EntryRecord {
    const void *model;
    const char *texture;
    Matrix4 place;
    int has_place;
    Vector4 scale;
    int face_model;
    int window;
    int pixel_alpha;
    int parts_reported;
} EntryRecord;

static EntryRecord entries[MAX_ENTRIES];
static int entry_count;
static EntryRecord pending;
static int light_calls;
static int clear_calls;
static int clip_calls;
static int global_position_calls;

static void reset_records(void) {
    memset(entries, 0, sizeof(entries));
    memset(&pending, 0, sizeof(pending));
    entry_count = 0;
    light_calls = 0;
    clear_calls = 0;
    global_position_calls = 0;
}

STAND_IN void x1_nmlModelSetTexture(const char *texture) {
    pending.texture = texture;
}
STAND_IN void x1_nmlModelSetPlace(Matrix4 *place) {
    memcpy(pending.place, place, sizeof(Matrix4));
    pending.has_place = 1;
}
STAND_IN void x1_nmlModelSetPartsVisible(NmlModel *model, int partId, int visible) {
    (void)model;
    (void)partId;
    (void)visible;
    pending.parts_reported++;
}
STAND_IN void x1_nmlModelEntry(NmlModel *model) {
    pending.model = model;
    if (entry_count < MAX_ENTRIES)
        entries[entry_count] = pending;
    entry_count++;
    memset(&pending, 0, sizeof(pending));
}
STAND_IN void x1_nmlModelGetGblPosition(Vector4 *position) {
    /* The library gives the place of the model that was entered last. */
    if (entry_count > 0 && entry_count <= MAX_ENTRIES) {
        position->x = entries[entry_count - 1].place[3][0];
        position->y = entries[entry_count - 1].place[3][1];
        position->z = entries[entry_count - 1].place[3][2];
    }
    global_position_calls++;
}
STAND_IN void x1_nmlModelSetLight(Matrix4 *colorMatrix, Matrix4 *normalMatrix) {
    (void)colorMatrix;
    (void)normalMatrix;
    light_calls++;
}
STAND_IN void x1_nmlModelSetScale(const Vector4 *scale) {
    pending.scale = *scale;
}
STAND_IN void x1_nmlModelSetFaceModel(int enabled) {
    pending.face_model = enabled;
}
STAND_IN void x1_nmlModelSetWindow(u32 window) {
    pending.window = (int)window;
}
STAND_IN void x1_nmlModelSetPixelAlpha(int alpha) {
    pending.pixel_alpha = alpha;
}
STAND_IN void x1_nmlModelClear(void) {
    clear_calls++;
}
/* The view test of the model library: everything is in view. */
STAND_IN int x1_nmlModelCalcClip(Vector4 *position) {
    (void)position;
    clip_calls++;
    return 0;
}
STAND_IN int x1_nmlModelAskNonLinearCamera(void) {
    return 0;
}
STAND_IN void x1_nmlModelSetZwrite(int enabled) {
    (void)enabled;
}
STAND_IN void x1_nmlModelSetStencil(int enabled) {
    (void)enabled;
}
STAND_IN void x1_nmlModelSetToumei(int enabled) {
    (void)enabled;
}
STAND_IN void x1_nmlModelSetAlpha(u64 alpha) {
    (void)alpha;
}
STAND_IN void x1_nmlModelSetTransparency(float transparency) {
    (void)transparency;
}
STAND_IN void x1_nmlModelSetFogCol(const Vector4 *color) {
    (void)color;
}
STAND_IN void x1_nmlModelSetFogDist(float fogNear, float fogFar, float fogMin, float fogMax) {
    (void)fogNear;
    (void)fogFar;
    (void)fogMin;
    (void)fogMax;
}
STAND_IN void x1_nmlModelSetPointLight(unsigned int index, const Vector4 *position, const Vector4 *color) {
    (void)index;
    (void)position;
    (void)color;
}
STAND_IN void x1_nmlModelSetShapeId(int shapeId, float weight) {
    (void)shapeId;
    (void)weight;
}
STAND_IN void x1_nmlModelSetParent(void *parent) {
    (void)parent;
}
STAND_IN int x1_nmlModelSetRenderLevel(int level) {
    (void)level;
    return 0;
}
STAND_IN int x1_nmlModelSetAxisSymmetry(float symmetry) {
    (void)symmetry;
    return 0;
}
STAND_IN void x1_nmlModelSetMapShadowParts(int partId) {
    (void)partId;
}
STAND_IN void x1_nmlModelSetTexMap(int mode, int size, float weight) {
    (void)mode;
    (void)size;
    (void)weight;
}
STAND_IN void x1_nmlModelSetShadowCaster(int kind, int size) {
    (void)kind;
    (void)size;
}
STAND_IN void x1_nmlModelSetHumanModel(int enabled) {
    (void)enabled;
}
STAND_IN void x1_nmlModelSetSortOffset(float offset) {
    (void)offset;
}
STAND_IN void x1_nmlModelSetPartsPixelAlpha(int partId, int alpha) {
    (void)partId;
    (void)alpha;
}
STAND_IN void x1_nmlModelSetClip(int clip) {
    (void)clip;
}
STAND_IN void x1_nmlModelSetShadowHeight(float height) {
    (void)height;
}

/* ---- Helpers ---- */
static unsigned int live_blocks(void) {
    ZmemInfo info;

    zmem_info(&info);
    return info.live_blocks;
}

static int in_use_count(void) {
    int count = 0;
    int index;

    for (index = 0; index < ACTOR_COUNT; index++)
        count += x1_ACT_getInUseId(&x1_actor[index]) != 0;
    return count;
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

/* Number of matrices that differ between two poses. */
static int changed_matrices(const JntMatrix *first, const JntMatrix *second, int count) {
    int changed = 0;
    int index;

    for (index = 0; index < count; index++)
        changed += memcmp(&first[index], &second[index], sizeof(JntMatrix)) != 0;
    return changed;
}

/* ---- The sequence calls of the Chr natives ---- */

/* One frame of the field loop's actor passes. */
static void run_frame(void) {
    reset_records();
    x1_ACT_update();
    x1_ACT_draw();
}

/* What Chr.mtn(number, flags, speed, wait) leaves in the actor's sequence entry. */
static void chr_motion(Actor *actor, int motion, unsigned int flags, float speed, int wait) {
    ActSequenceEntry *entry = &x1_actSequence[actor->number];
    MotionTrack *track = &entry->motion;

    entry->state.handler[2] = x1_SEQ_motion;
    entry->state.state_flags |= SEQ_CHANNEL_MOTION;
    track->motion = (u32)motion;
    track->flags = flags;
    track->speed = speed;
    track->loop_start = -1;
    track->loop_end = -1;
    track->blend = 8;
    if (wait)
        actor->flags |= BUSY;
}

/* What Chr.rotY(frames, degrees as radians here, wait) leaves. A negative frame count is the
 * rate form, which gives the step itself. */
static void chr_rotate(Actor *actor, int axis, int frames, float goal, float step, int wait) {
    ActSequenceEntry *entry = &x1_actSequence[actor->number];
    RotationTrack *track = &entry->rotation_channel.rotation;

    entry->state.handler[1] = x1_SEQ_rotate;
    entry->state.state_flags |= SEQ_CHANNEL_ROTATE_X << axis;
    track->duration[axis] = frames;
    track->face_flags &= ~(1u << axis);
    track->goal[axis] = goal;
    if (frames < 0)
        track->step[axis] = step;
    if (wait)
        actor->flags |= BUSY;
}

/* What Chr.sclX(frames, value, wait) leaves. */
static void chr_scale(Actor *actor, int axis, int frames, float goal, int wait) {
    ActSequenceEntry *entry = &x1_actSequence[actor->number];
    ScaleTrack *track = &entry->scale_channel.scale;

    entry->state.handler[3] = x1_SEQ_scale;
    entry->state.state_flags |= SEQ_CHANNEL_SCALE_X << axis;
    track->duration[axis] = frames;
    track->goal[axis] = goal;
    if (wait)
        actor->flags |= BUSY;
}

/* What Chr.move(frames, x, z, wait) and Chr.move(x, z, speed, wait) leave. */
static void chr_move(Actor *actor, int frames, float x, float z, float speed, int wait) {
    ActSequenceEntry *entry = &x1_actSequence[actor->number];
    MoveTrack *track = &entry->move_channel.move;

    entry->state.channel_mask = SEQ_CHANNEL_MOVE;
    entry->state.state_flags |= SEQ_CHANNEL_MOVE;
    track->frames = frames;
    track->target.x = x;
    track->target.z = z;
    if (frames < 0)
        track->target.w = speed / 30.0f;
    entry->state.handler[0] = x1_SEQ_moveXZ;
    if (wait)
        actor->flags |= BUSY;
}

/* Chr.start(4): the sequence update with nothing running. */
static void chr_start_sequence(Actor *actor) {
    SequenceState *state = &x1_actSequence[actor->number].state;

    state->cleared_on_init = 4;
    actor->update = x1_ACT_updateSequence;
    state->state_flags = 0;
}

static int actor_finite(const Actor *actor, int joints) {
    return isfinite(actor->position.x) && isfinite(actor->position.y) && isfinite(actor->position.z) &&
           isfinite(actor->rotation.x) && isfinite(actor->rotation.y) && isfinite(actor->rotation.z) &&
           isfinite(actor->scale.x) && isfinite(actor->scale.y) && isfinite(actor->scale.z) &&
           all_finite(actor->jointMatrices, joints);
}

/* Number of motion steps after which a clock that starts at `start` has passed `end`. */
static int steps_to_pass(float start, float end, float speed) {
    float frame = start;
    int steps = 0;

    do {
        frame += speed;
        steps++;
    } while (!(end < frame) && steps < 100000);
    return steps;
}

/*
 * Plays a waiting motion that does not loop and returns the number of frames until the busy
 * flag went away. The motion starts in the first frame. The clock passes the end after
 * `steps` motion steps and sets its finished flag. The sequence handler runs before the
 * motion step, so it sees the flag in the frame after that and the update drops the busy
 * flag there.
 */
static int play_waiting_motion(Actor *actor, int motion, int joints, int *length) {
    ActSequenceEntry *entry = &x1_actSequence[actor->number];
    ActorAnimSlot *slot = &actor->animation.slot;
    int expected = -1;
    int frame;

    chr_motion(actor, motion, 0, 1.0f, 1);
    CHECK(actor->flags & BUSY);
    for (frame = 1; frame <= 2000; frame++) {
        float before = slot->frame;
        unsigned int flags_before = slot->flags;

        run_frame();
        if (frame == 1) {
            CHECK_INT(slot->currentDataId, motion);
            CHECK(entry->state.flags & SEQ_CHANNEL_MOTION);
            CHECK(entry->motion.flags & 0x20000000);
            CHECK_NEAR(slot->speed, FRAME_TIME, 1e-7);
            CHECK_NEAR(actor->animation.blendDuration, 8 * FRAME_TIME, 1e-6);
            CHECK(slot->forwardLimit > slot->reverseLimit);
            CHECK(!(slot->flags & 8));
            /* The first frame starts the motion at its beginning and steps it once. */
            CHECK_NEAR(slot->frame, slot->reverseLimit + slot->speed, 1e-6);
            expected = steps_to_pass(slot->reverseLimit, slot->forwardLimit, slot->speed);
            *length = expected;
        } else if (!(flags_before & 0x1000) && !(slot->flags & 0x1000)) {
            CHECK_NEAR(slot->frame, before + slot->speed, 1e-6);
        }
        CHECK(actor_finite(actor, joints));
        if (frame < expected) {
            CHECK(!(slot->flags & 0x1000));
        }
        if (frame == expected) {
            CHECK(slot->flags & 0x1000);
            CHECK_NEAR(slot->frame, slot->forwardLimit, 0);
        }
        if (frame <= expected) {
            CHECK(actor->flags & BUSY);
            CHECK(entry->state.handler[2] == (void *)x1_SEQ_motion);
            CHECK(entry->state.state_flags & SEQ_CHANNEL_MOTION);
        }
        if (!(actor->flags & BUSY))
            break;
    }
    CHECK_INT(frame, expected + 1);
    CHECK(entry->state.handler[2] == 0);
    CHECK_INT(entry->state.state_flags, 0);
    CHECK_INT(entry->state.flags, 0);
    return frame;
}

static int filter_kind;
static float filter_start;
static float filter_end;
static float filter_reflection;
STAND_IN void x1_nmlModelSetFilter(int filter, float start, float end) {
    filter_kind = filter;
    filter_start = start;
    filter_end = end;
}
STAND_IN void x1_nmlModelSetReflTransparency(float transparency) {
    filter_reflection = transparency;
}

static void test_near_dir(void) {
    const float pi = 3.1415927f;

    CHECK_NEAR(x1_nearDir(0.0f, 0.5f), 0.5, 0);
    CHECK_NEAR(x1_nearDir(0.5f, 0.0f), -0.5, 0);
    /* Across the half turn the short way is taken. */
    CHECK_NEAR(x1_nearDir(3.0f, -3.0f), 2 * pi - 6.0, 1e-5);
    CHECK_NEAR(x1_nearDir(-3.0f, 3.0f), 6.0 - 2 * pi, 1e-5);
    CHECK_NEAR(x1_nearDir(0.0f, 7.0f), 7.0 - 2 * pi, 1e-5);
    CHECK_NEAR(x1_nearDir(1.0f, 1.0f), 0, 0);
}

static void test_sequences(void) {
    Actor *actor;
    Actor *other;
    ActSequenceEntry *entry;
    ActorAnimSlot *slot;
    JntHairIdSource *skeleton;
    FpkFcvPack *pack;
    int joints;
    int frame;
    int length = 0;
    int second_length = 0;
    int wraps = 0;
    int index;

    x1_GameResourceInit(0, AREA);
    x1_ACT_init();
    x1_ACT_initSequence();
    x1_xglLightInit(&studio_light);
    for (index = 0; index < ACTOR_COUNT; index++) {
        CHECK(x1_actor[index].update == x1_ACT_updateDefault && x1_actor[index].draw == 0);
        CHECK_INT(x1_actor[index].flags, ACTOR_FLAGS_INITIAL);
        CHECK_INT(x1_actor[index].shadow_kind, 1);
        CHECK_INT(x1_actor[index].shadowSize, 80);
        CHECK_NEAR(x1_actor[index].ground_query.height, -1000.0, 0);
    }
    x1_ACT_init();

    /* The character as Toolkit.getPeer and Toolkit.loadResource make it. */
    actor = x1_ACT_createChr(0, KOSMOS_ID);
    CHECK(actor == &x1_actor[0]);
    if (actor == 0)
        return;
    CHECK(actor->update == x1_ACT_updateSequence);
    CHECK_INT(actor->flags, ACTOR_FLAGS_INITIAL);
    CHECK_INT(actor->shadow_kind, 1);
    CHECK_INT(actor->shadowSize, 80);
    CHECK(actor->scale.x == 1.0f && actor->scale.y == 1.0f && actor->scale.z == 1.0f && actor->scale.w == 1.0f);
    entry = &x1_actSequence[actor->number];
    CHECK(entry == &x1_actSequence[0]);
    CHECK_INT(entry->state.flags, 0);
    CHECK_INT(entry->state.state_flags, 0);
    for (index = 0; index < SEQ_HANDLER_COUNT; index++)
        CHECK(entry->state.handler[index] == 0);
    x1_ACT_initMotion(actor);
    x1_ACT_loadMotion(actor, KOSMOS_ID, 1);
    pack = actor->animPackTables[0];
    x1_ACT_loadResource(actor, KOSMOS_ID);
    CHECK(pack != 0 && actor->modelResource != 0 && actor->move != 0 && actor->jointMatrices != 0);
    if (pack == 0 || actor->modelResource == 0 || actor->move == 0 || actor->jointMatrices == 0)
        return;
    skeleton = actor->move;
    joints = skeleton->channel_limit;
    slot = &actor->animation.slot;
    printf("character %d: %d joints, motion pack with %d entries\n", KOSMOS_ID, joints, pack->entry_count);

    /* Nothing queued: the update leaves the flags alone and the pose finite. */
    chr_start_sequence(actor);
    run_frame();
    CHECK(actor_finite(actor, joints));
    CHECK(!(actor->flags & BUSY));

    /* ---- A waiting motion plays to its end and frees the actor ---- */
    frame = play_waiting_motion(actor, 0, joints, &length);
    printf("motion 0 without loop: %d motion steps (%.4f to %.4f seconds), busy flag cleared in frame %d\n", length,
           slot->reverseLimit, slot->forwardLimit, frame);
    /* The finished motion stays on its last frame. */
    {
        float held = slot->frame;

        for (index = 0; index < 5; index++)
            run_frame();
        CHECK_NEAR(slot->frame, held, 0);
        CHECK(!(actor->flags & BUSY));
    }

    /* ---- Two motions one after the other, as a script thread queues them ---- */
    frame = play_waiting_motion(actor, 1, joints, &second_length);
    CHECK_INT(slot->currentDataId, 1);
    printf("motion 1 after it: %d motion steps, busy flag cleared in frame %d\n", second_length, frame);
    frame = play_waiting_motion(actor, 0, joints, &index);
    CHECK_INT(index, length);
    CHECK_INT(slot->currentDataId, 0);

    /* ---- A looping motion keeps running. A wrap of the clock reports ANM_RESTART, which
     * holds the finished bit 0x1000, so the waiting thread is freed after the first pass
     * (in the frame after the wrap) while the clock goes on looping without the handler. */
    chr_motion(actor, 0, 8, 1.0f, 1);
    {
        int freed = 0;

        for (frame = 1; frame <= 3 * length + 10; frame++) {
            float before = slot->frame;

            run_frame();
            if (frame > 1 && slot->frame < before)
                wraps++;
            CHECK(slot->flags & 8);
            CHECK_INT(slot->currentDataId, 0);
            if (frame <= length) {
                CHECK(actor->flags & BUSY);
                CHECK(entry->state.handler[2] == (void *)x1_SEQ_motion);
                CHECK(!(slot->flags & 0x1000) == (frame < length));
            } else {
                CHECK(!(actor->flags & BUSY));
                CHECK(entry->state.handler[2] == 0);
                CHECK_INT(entry->state.state_flags, 0);
            }
            if (freed == 0 && !(actor->flags & BUSY))
                freed = frame;
            CHECK(slot->frame >= slot->reverseLimit && slot->frame <= slot->forwardLimit + slot->speed);
            CHECK(actor_finite(actor, joints));
        }
        CHECK_INT(wraps, 3);
        CHECK_INT(freed, length + 1);
        printf("motion 0 with loop: %d frames, %d restarts, busy flag cleared in frame %d\n", frame - 1, wraps, freed);
    }

    /* ---- A turn beside the looping motion: the end of the turn frees the actor ---- */
    actor->rotation.y = 0.0f;
    chr_rotate(actor, 1, 8, 0.5f, 0.0f, 1);
    for (frame = 1; frame <= 8; frame++) {
        CHECK(actor->flags & BUSY);
        run_frame();
        /* A fixed step each frame: the short way from start to goal over the frame count. */
        CHECK_NEAR(actor->rotation.y, 0.0625 * frame, 0);
    }
    CHECK(!(actor->flags & BUSY));
    CHECK(entry->state.handler[1] == 0 && entry->state.handler[2] == 0);
    CHECK_INT(entry->state.state_flags, 0);
    /* The looping motion goes on without its handler. */
    {
        float before = slot->frame;

        run_frame();
        CHECK(slot->frame != before);
        CHECK(slot->flags & 8);
    }

    /* The short way across the half turn, and the three axes with their own frame counts. */
    actor->rotation.x = 1.0f;
    actor->rotation.y = 3.0f;
    actor->rotation.z = 0.0f;
    chr_rotate(actor, 0, 4, 0.0f, 0.0f, 1);
    chr_rotate(actor, 1, 16, -3.0f, 0.0f, 1);
    chr_rotate(actor, 2, 2, -0.25f, 0.0f, 1);
    for (frame = 1; frame <= 16; frame++) {
        float before = actor->rotation.y;

        CHECK(actor->flags & BUSY);
        run_frame();
        CHECK_NEAR(actor->rotation.x, frame < 4 ? 1.0 - 0.25 * frame : 0.0, 0);
        CHECK_NEAR(actor->rotation.z, frame < 2 ? -0.125 : -0.25, 0);
        if (frame < 16) {
            CHECK_NEAR(actor->rotation.y - before, (2 * 3.1415927 - 6.0) / 16, 1e-6);
        }
    }
    /* The handler lands on the goal when the rest is at most one step. After 15 steps the
     * rest equals the step up to rounding, so the goal is taken in frame 16 or, when the
     * rounded rest is a little larger, after the 16th step in frame 17. */
    if (actor->flags & BUSY) {
        CHECK_NEAR(actor->rotation.y, -3.0 + 2 * 3.1415927, 1e-5);
        run_frame();
    }
    CHECK_NEAR(actor->rotation.y, -3.0, 0);
    CHECK(!(actor->flags & BUSY));
    CHECK(entry->state.handler[1] == 0);

    /* The rate form: a given step until the goal is within one step. */
    actor->rotation.y = 0.0f;
    chr_rotate(actor, 1, -1, 0.35f, 0.1f, 1);
    for (frame = 1; frame <= 4; frame++) {
        CHECK(actor->flags & BUSY);
        run_frame();
        CHECK_NEAR(actor->rotation.y, frame < 4 ? 0.1 * frame : 0.35, 1e-6);
    }
    CHECK(!(actor->flags & BUSY));

    /* ---- Scale: a fixed step per axis ---- */
    chr_scale(actor, 0, 8, 2.0f, 1);
    chr_scale(actor, 1, 4, 0.5f, 1);
    for (frame = 1; frame <= 8; frame++) {
        CHECK(actor->flags & BUSY);
        run_frame();
        CHECK_NEAR(actor->scale.x, 1.0 + 0.125 * frame, 0);
        CHECK_NEAR(actor->scale.y, frame < 4 ? 1.0 - 0.125 * frame : 0.5, 0);
        CHECK_NEAR(actor->scale.z, 1.0, 0);
        CHECK(actor_finite(actor, joints));
    }
    CHECK(!(actor->flags & BUSY));
    CHECK(entry->state.handler[3] == 0);
    actor->scale.x = actor->scale.y = 1.0f;

    /* ---- A move over a frame count: equal steps along the line, the facing follows by a tenth ---- */
    actor->position.x = 0.0f;
    actor->position.y = 0.75f;
    actor->position.z = 0.0f;
    actor->rotation.x = actor->rotation.y = actor->rotation.z = 0.0f;
    slot->flags &= ~8u;
    chr_move(actor, 10, 3.0f, 4.0f, 0.0f, 1);
    {
        double facing = 0.0;
        double yaw = atan2(3.0, 4.0);

        for (frame = 1; frame <= 10; frame++) {
            CHECK(actor->flags & BUSY);
            run_frame();
            facing += (yaw - facing) * 0.1;
            CHECK_NEAR(actor->position.x, 0.3 * frame, 2e-3);
            CHECK_NEAR(actor->position.z, 0.4 * frame, 2e-3);
            CHECK_NEAR(actor->position.y, 0.75, 0);
            CHECK_NEAR(actor->rotation.y, facing, 2e-3);
            CHECK(actor_finite(actor, joints));
        }
    }
    /* The handler ends the move when the rest is at most one step and still takes that
     * step. After nine steps the rest equals the step up to rounding: when it rounds a
     * little larger, the tenth step reaches the target and the move ends in frame 11 with
     * one more step, aimed at the target's own position (the direction of a null vector). */
    if (actor->flags & BUSY) {
        CHECK_NEAR(actor->position.x, 3.0, 2e-3);
        CHECK_NEAR(actor->position.z, 4.0, 2e-3);
        run_frame();
        CHECK(hypotf(actor->position.x - 3.0f, actor->position.z - 4.0f) <= 0.5f + 1e-3f);
        printf("move over 10 frames ended in frame 11 at %.4f %.4f\n", actor->position.x, actor->position.z);
    }
    CHECK(!(actor->flags & BUSY));
    CHECK(entry->state.handler[0] == 0);
    CHECK_NEAR(entry->move_channel.move.target.w, 0.5, 1e-5);
    /* A move without a motion of its own marks the motion clock. */
    CHECK(slot->flags & 8);
    {
        float x = actor->position.x;

        run_frame();
        CHECK_NEAR(actor->position.x, x, 0);
    }

    /* The speed form: units per second. 5 units at 3 per second are 50 frames. */
    actor->position.x = 0.0f;
    actor->position.z = 0.0f;
    chr_move(actor, -1, 0.0f, -5.0f, 3.0f, 1);
    for (frame = 1; frame <= 200 && (actor->flags & BUSY); frame++) {
        run_frame();
        if (frame < 50)
            CHECK_NEAR(actor->position.z, -0.1 * frame, 3e-3);
    }
    CHECK(frame - 1 >= 49 && frame - 1 <= 51);
    CHECK_NEAR(actor->position.z, -5.0, 0.11);
    CHECK_NEAR(actor->position.x, 0.0, 2e-2);
    printf("move at 3 units per second over 5 units: %d frames, end at %.4f %.4f\n", frame - 1, actor->position.x,
           actor->position.z);

    /* ---- The spline forms, as Chr.move/rotate/scale(Spline, frames, wait) set them up. The
     * stand-in spline is (frame, 2 frame, 3 frame). A track samples frames 0 to last_frame,
     * one per update, and its channel ends in the update that takes the last sample. ---- */
    {
        static int dummy_spline;
        SplineTrack *move = &entry->move_channel.spline;
        SplineTrack *turn = &entry->rotation_channel.spline;
        SplineTrack *size = &entry->scale_channel.spline;

        entry->state.channel_mask = SEQ_CHANNEL_MOVE;
        entry->state.state_flags |= SEQ_CHANNEL_MOVE | SEQ_CHANNEL_ROTATE_ALL | SEQ_CHANNEL_SCALE_ALL;
        move->flags = 0;
        move->spline = &dummy_spline;
        move->last_frame = 5;
        entry->state.handler[0] = x1_SEQ_moveSPL;
        turn->flags = 0;
        turn->spline = &dummy_spline;
        turn->last_frame = 5;
        entry->state.handler[1] = x1_SEQ_rotateSPL;
        size->flags = 0;
        size->spline = &dummy_spline;
        size->last_frame = 5;
        entry->state.handler[3] = x1_SEQ_scaleSPL;
        actor->flags |= BUSY;
        for (frame = 0; frame <= 5; frame++) {
            CHECK(actor->flags & BUSY);
            run_frame();
            CHECK_NEAR(actor->position.x, frame, 0);
            CHECK_NEAR(actor->position.z, 3.0 * frame, 0);
            CHECK_NEAR(actor->rotation.x, frame / 180.0f * 3.1415927f, 1e-6);
            CHECK_NEAR(actor->rotation.y, 2.0f * frame / 180.0f * 3.1415927f, 1e-6);
            CHECK_NEAR(actor->scale.z, 3.0 * frame, 0);
        }
        CHECK(!(actor->flags & BUSY));
        CHECK_INT(entry->state.state_flags, 0);
        for (index = 0; index < SEQ_HANDLER_COUNT; index++)
            CHECK(entry->state.handler[index] == 0);
        actor->rotation.x = actor->rotation.y = actor->rotation.z = 0.0f;
        actor->scale.x = actor->scale.y = actor->scale.z = 1.0f;
        actor->position.x = actor->position.z = 0.0f;
    }

    /* ---- A move toward another actor ends within one step plus a half ---- */
    other = x1_ACT_create(5, 0x0300);
    CHECK(other != 0);
    if (other != 0) {
        MoveTrack *track = &entry->move_channel.move;

        other->update = 0;
        other->position.x = 6.0f;
        other->position.z = 8.0f;
        actor->position.x = 0.0f;
        actor->position.z = 0.0f;
        entry->state.state_flags |= SEQ_CHANNEL_MOVE;
        track->frames = 20;
        track->target_actor = other;
        entry->state.handler[0] = x1_SEQ_moveChr;
        actor->flags |= BUSY;
        for (frame = 1; frame <= 100 && (actor->flags & BUSY); frame++) {
            run_frame();
            CHECK(actor_finite(actor, joints));
        }
        CHECK_NEAR(track->target.w, 0.5, 1e-5);
        /* 10 units in steps of 0.5 until less than 1.0 is left. */
        CHECK(frame - 1 >= 19 && frame - 1 <= 20);
        CHECK(hypot(6.0 - actor->position.x, 8.0 - actor->position.z) < 1.0 + 1e-3);
        CHECK_NEAR(actor->rotation.y, atan2(6.0, 8.0), 2e-3);
        /* It walks with the run motion: the step is above the run threshold. */
        CHECK_INT(slot->currentDataId, MOTION_ID_RUN);
        printf("move toward an actor 10 units away in 20 frames: ended after %d frames, %.4f units left\n", frame - 1,
               hypot(6.0 - actor->position.x, 8.0 - actor->position.z));
        x1_ACT_dispose(other);
    }

    /* ---- The other update hooks ---- */
    /* The default hook: the ground height when the actor follows the ground. Without
     * collision data the ground is at 0. */
    x1_ACT_initSequenceAt(actor);
    actor->update = x1_ACT_updateDefault;
    actor->position.y = 0.75f;
    run_frame();
    CHECK_NEAR(actor->position.y, 0.75, 0);
    actor->flags |= 0x40;
    run_frame();
    CHECK_NEAR(actor->position.y, 0.0, 0);
    CHECK(actor_finite(actor, joints));
    actor->flags &= ~0x40u;

    /* The debug player: no input gives the idle motion, a direction walks along it. */
    memset(x1_PadData, 0, sizeof(x1_PadData));
    studio_camera.active = 1;
    x1_xglMatrixUnit(studio_camera.cameraToWorldMatrix);
    actor->update = x1_ACT_updatePlayer;
    actor->position.x = actor->position.z = 0.0f;
    actor->rotation.y = 0.0f;
    run_frame();
    CHECK_INT(slot->currentDataId, MOTION_ID_IDLE);
    CHECK_NEAR(actor->position.x, 0.0, 0);
    ((XglPadRecord *)x1_PadData)->buttons = PAD_RIGHT;
    for (frame = 0; frame < 60; frame++) {
        run_frame();
        CHECK(actor_finite(actor, joints));
    }
    CHECK_INT(slot->currentDataId, MOTION_ID_WALK);
    /* Right is a quarter turn: the actor has turned to it and walks at the walking speed. */
    CHECK_NEAR(actor->rotation.y, 1.5707963, 2e-2);
    {
        float x = actor->position.x;

        run_frame();
        CHECK_NEAR(actor->position.x - x, 0.06666667, 2e-3);
    }
    CHECK(actor->position.x > 2.0f && fabsf(actor->position.z) < 1.0f);
    ((XglPadRecord *)x1_PadData)->buttons = PAD_RIGHT | PAD_CROSS;
    run_frame();
    CHECK_INT(slot->currentDataId, MOTION_ID_RUN);
    memset(x1_PadData, 0, sizeof(x1_PadData));
    printf("debug player after 62 frames to the right: %.3f %.3f %.3f, facing %.4f\n", actor->position.x,
           actor->position.y, actor->position.z, actor->rotation.y);

    /* The time chart hook: the motion's frame is the chart's time. */
    {
        Play *play = x1_PLAY_getCurrent();

        CHECK(play != 0);
        if (play != 0) {
            x1_ACT_initSequenceAt(actor);
            actor->update = x1_ACT_updateMPack;
            entry->motion.motion = 0;
            entry->motion.flags = 0;
            entry->motion.speed = 1.0f;
            entry->motion.loop_start = -1;
            entry->motion.loop_end = -1;
            entry->motion.blend = 0;
            for (frame = 1; frame <= 10; frame++) {
                play->currentTime = 0.05f * frame;
                run_frame();
                CHECK_NEAR(slot->frame, 0.05f * frame, 0);
                CHECK(actor_finite(actor, joints));
            }
            CHECK_INT(slot->currentDataId, 0);
            CHECK_INT(actor->ground_query.queryFlags, 0);
        }
    }

    /* The wandering character: idle motions and short walks, never busy. */
    x1_ACT_dispose(actor);
    actor = x1_ACT_createNPC(0, KOSMOS_ID);
    CHECK(actor == &x1_actor[0]);
    if (actor != 0) {
        int walks = 0;
        int idles = 0;
        float reach = 0.0f;

        CHECK(actor->update == x1_ACT_updateNPC);
        x1_ACT_initMotion(actor);
        x1_ACT_loadMotion(actor, KOSMOS_ID, 1);
        x1_ACT_loadResource(actor, KOSMOS_ID);
        entry = &x1_actSequence[actor->number];
        entry->anchor.x = 1.0f;
        entry->anchor.z = 3.0f;
        actor->position.x = 1.0f;
        actor->position.z = 3.0f;
        for (frame = 0; frame < 900; frame++) {
            run_frame();
            walks += entry->state.handler[0] == (void *)x1_SEQ_moveNPC_XZ;
            idles += entry->state.handler[2] == (void *)x1_SEQ_motion;
            CHECK(!(actor->flags & BUSY));
            CHECK(actor_finite(actor, joints));
            reach = fmaxf(reach, hypotf(actor->position.x - 1.0f, actor->position.z - 3.0f));
        }
        CHECK(walks > 0 && idles > 0);
        /* The walk is applied through the ground query (UnduCheck with the step as its move).
         * The test loads no ground, and without collision data the query does not move the
         * point, so the character keeps its place and the ground height 0. */
        CHECK_NEAR(reach, 0.0, 0);
        CHECK_NEAR(actor->position.y, 0.0, 0);
        printf("wandering character over 900 frames: %d frames walking, %d on an idle motion, at most %.2f from its "
               "anchor\n",
               walks, idles, reach);
    }

    /* The draw filters hand the actor's filter values to the model library. */
    actor->drawEnv.transparency = 0.25f;
    actor->drawEnv.filter_param[0] = 0.5f;
    actor->drawEnv.filter_param[1] = 2.0f;
    actor->drawEnv.filter_param[2] = 3.0f;
    x1_ACT_filterGuno(actor);
    CHECK_INT(filter_kind, 1);
    CHECK(filter_start == 3.0f && filter_end == 2.0f && filter_reflection == 0.5f);
    x1_ACT_filterStealth(actor);
    CHECK_INT(filter_kind, 2);

    /* The resets. */
    actor->java_object = 0;
    x1_actor[3].flags = 0x1234;
    x1_actor[0].flags = 0x1234;
    x1_ACT_initVMObject(0);
    /* The loop of the original never leaves the first record. */
    CHECK_INT(x1_actor[0].flags, ACTOR_FLAGS_INITIAL);
    CHECK_INT(x1_actor[3].flags, 0x1234);
    x1_ACT_initScene();
    for (index = 0; index < ACTOR_COUNT; index++) {
        CHECK(x1_ACT_getInUseId(&x1_actor[index]) == 0 && x1_actor[index].update == 0);
        CHECK_INT(x1_actor[index].flags, ACTOR_FLAGS_INITIAL);
        CHECK_NEAR(x1_actor[index].position.w, 1.0, 0);
    }
    x1_ACT_init();
    x1_GameResourceInit(0, AREA);
}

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

void x1_ControlEntry(void *argument) {
    (void)argument;
    test_near_dir();
    test_sequences();
    x1_GameResourceInit(0, AREA);
    x1_resource_mem_close();
    zrt_coop_request_exit(0);
}

int main(void) {
    FILE *probe = fopen(PACK_PATH, "rb");
    ZfsSystem *files;
    ZmemInfo info;

    zrt_float_mode_enter();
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
    x1_files_set_system(files);
    x1_overlay_init();
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    zmem_info(&info);
    CHECK_INT(info.live_blocks, 0);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
