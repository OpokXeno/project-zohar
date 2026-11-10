/* The script natives of characters, map units and event cameras (main/chr.c, main/unit.c,
 * main/camera.c) on the script machine with 32-bit references, against the converted pack.
 *
 * Actors, map units and event cameras are engine records with real pointers that lie
 * outside the range of script references. A Chr or a Unit object names its record by a
 * peer handle in its "peer" field, and a Camera object is a small record in the range with
 * the camera's number (games/x1/include/x1_script_peers.h).
 *
 * What is checked:
 *   - direct calls of natives with argument slots built by the test: the round trip of
 *     Chr.childGetPeer and Chr.setPeer, Chr.setVisible, setTranslate, setRotate, getScale,
 *     Unit.setVisible, and the Camera natives of the opening scene, each by the fields of
 *     the engine record afterwards
 *   - a peer field that holds the handle of the wrong kind of record, a forgotten handle, a
 *     reference that is no handle and a null peer: each is reported and the native changes
 *     nothing
 *   - the opening chain SCE010OP -> SCE01001 for 300 frames with the trace on: the natives
 *     of the three classes run with their real bodies, and the test prints which of them
 *     ran and which functions of files that are not ported they reached
 *
 * The files behind the natives are not ported: the actor system, the map units' sequences,
 * the spline evaluator. Their functions are weak stand-ins here that count their calls by
 * name. Toolkit.getPeer is a native of the test that does what the game's does as far as
 * the scripts of the opening need it: it takes a free actor or map unit, stores its handle
 * in the object's peer field and makes the object's script thread.
 * Exit code 77 means that the pack is not there and the test was skipped. */
#include "jni.h"
#include "main/act_1.h"
#include "main/exm_2.h"
#include "main/find_native_method.h"
#include "main/init_class_db.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/jthread.h"
#include "main/near_dir.h"
#include "main/scene_1.h"
#include "main/script.h"
#include "main/stage_1.h"
#include "main/string_utf_get_hash.h"
#include "main/xgl_cd.h"
#include "main/xgl_thread.h"
#include "main/xheap.h"
#include "camera.h"
#include "script.h"
#include "x1_files.h"
#include "x1_script_mem.h"
#include "x1_script_peers.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef printf

#define PACK_PATH "/home/pc/project-zohar/out/x1/main.zpk"
#define OPENING_PATH "data\\scene\\SCE010OP.evt"
#define SECOND_PATH "data\\scene\\SCE01001.evt"
#define SECTOR 2048
#define FRAME_LIMIT 600
#define SECOND_FRAMES 300
#define CALLS_PER_FRAME_LIMIT 20000
#define STANDIN __attribute__((weak))

/* ---- Checks ---- */
static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, #condition);                                                      \
        }                                                                                                              \
    } while (0)

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (actual);                                                                             \
        long long expected_value = (expected);                                                                         \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value, expected_value);    \
        }                                                                                                              \
    } while (0)

#define CHECK_NEAR(actual, expected)                                                                                   \
    do {                                                                                                               \
        double actual_value = (actual);                                                                                \
        double expected_value = (expected);                                                                            \
        checks++;                                                                                                      \
        if (fabs(actual_value - expected_value) > 1e-4) {                                                              \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %f, expected %f\n", __LINE__, #actual, actual_value, expected_value);        \
        }                                                                                                              \
    } while (0)

/* ---- Stand-ins for game symbols of files that are not ported ---- */

/* Functions of unported files that the natives of this test can reach. Each counts its
 * calls under its name, and the test prints the names that were reached. */
#define REACHED_MAX 64
static struct {
    const char *name;
    int calls;
} reached[REACHED_MAX];
static int reached_count;

static void reach(const char *name) {
    for (int i = 0; i < reached_count; i++) {
        if (reached[i].name == name) {
            reached[i].calls++;
            return;
        }
    }
    if (reached_count < REACHED_MAX) {
        reached[reached_count].name = name;
        reached[reached_count++].calls = 1;
    }
}

static int reached_calls(const char *name) {
    for (int i = 0; i < reached_count; i++) {
        if (strcmp(reached[i].name, name) == 0)
            return reached[i].calls;
    }
    return 0;
}

#define TARGET(name)                                                                                                   \
    STANDIN void name() {                                                                                              \
        static const char text[] = #name;                                                                              \
        reach(text);                                                                                                   \
    }

/* The actor system (main/act_1.c, act_2.c, act_3.c, main/near_dir.c, set_motion.c). */
TARGET(x1_ACT_setVisible)
TARGET(x1_ACT_setHand)
TARGET(x1_ACT_setArms)
TARGET(x1_ACT_resetArms)
TARGET(x1_ACT_setModelWrapper)
TARGET(x1_ACT_setRelation)
TARGET(x1_ACT_setHumanHand)
TARGET(x1_ACT_setMotion)
TARGET(x1_ACT_setParent)
TARGET(x1_ACT_jointGetAccessories)
TARGET(x1_UnduDataGetHeader)
/* Update, draw and sequence handlers. The natives store their addresses in the records. The
 * actor and unit updates that would call them are not ported. */
TARGET(x1_ACT_updateDefault)
TARGET(x1_ACT_updatePlayer)
TARGET(x1_ACT_updateMPack)
TARGET(x1_ACT_updateSequence)
TARGET(x1_ACT_filterGuno)
TARGET(x1_ACT_filterStealth)
TARGET(x1_SEQ_moveXZ)
TARGET(x1_SEQ_moveChr)
TARGET(x1_SEQ_moveSPL)
TARGET(x1_SEQ_rotate)
TARGET(x1_SEQ_rotateSPL)
TARGET(x1_SEQ_motion)
TARGET(x1_SEQ_scale)
TARGET(x1_SEQ_scaleSPL)
/* The map units (main/map_create_unit_peer.c). */
TARGET(x1_MAP_callUnitGroup)
TARGET(x1_MAP_updateUnitDefault)
TARGET(x1_MAP_updateUnitMPack)
TARGET(x1_MAP_updateUnitSequence)
TARGET(x1_MAP_updateUnitPartsSequence)
TARGET(x1_MAP_updateUnitPartsSequence2)
TARGET(x1_SEQ_moveUnitXZ)
TARGET(x1_SEQ_moveUnitSPL)
TARGET(x1_SEQ_rotateUnit)
TARGET(x1_SEQ_rotateUnitSPL)
TARGET(x1_SEQ_motionUnit)
TARGET(x1_SEQ_scaleUnit)
TARGET(x1_SEQ_scaleUnitSPL)
TARGET(x1_SEQ_rotYCNSUnitChr)
TARGET(x1_SEQ_transCNSUnitChr)
/* The models (main/mdl.c is ported, the model library below it is not). */
TARGET(x1_MDL_setVisible)
/* The field camera (main/game_camera.c). */
STANDIN void x1_GameCameraChangeID(int id, int unused1, int unused2) {
    (void)id;
    (void)unused1;
    (void)unused2;
    reach("x1_GameCameraChangeID");
}
STANDIN int x1_ACT_allocMatrix(Actor *self, int count) {
    (void)self;
    (void)count;
    reach("x1_ACT_allocMatrix");
    return 0;
}

/* The spline evaluator (main/spl.c): the set-up of a spline record, as main/camera.h
 * documents the fields that SPL_init stores. */
STANDIN void x1_SPL_init(CameraSpline *spline, unsigned int weight_mode, const float *samples,
                         unsigned int sample_count, unsigned int component_count) {
    reach("x1_SPL_init");
    spline->weight_mode = (unsigned short)weight_mode;
    spline->sample_count = (unsigned short)sample_count;
    spline->component_count = component_count;
    spline->samples = samples;
}

/* Functions that the event path calls and that have nothing to do here. */
static int standin_calls;
#define IDLE(name)                                                                                                     \
    STANDIN void name() {                                                                                              \
        standin_calls++;                                                                                               \
    }

IDLE(x1_ACT_initMTNResource)
IDLE(x1_ACT_initScene)
IDLE(x1_actTalkAfter)
IDLE(x1_Before_Talk)
IDLE(x1_DB_cmode)
IDLE(x1_DB_println)
IDLE(x1_DB_reset)
IDLE(x1_drawBox2)
IDLE(x1_drawRect2)
IDLE(x1_EXM_ClearWindStruct)
IDLE(x1_EXM_GetWindPara)
IDLE(x1_EXM_SetWindPara)
IDLE(x1_EXM_SetWindStruct)
IDLE(x1_FX_ScreenMask)
IDLE(x1_GameDefocusSet)
IDLE(x1_GameMovieStop)
IDLE(x1_GamePauseDispEvent)
IDLE(x1_GameResourceReset)
IDLE(x1_InitCfSystem)
IDLE(x1_initCursor)
IDLE(x1_initLight2)
IDLE(x1_initLight3)
IDLE(x1_JS_exec)
IDLE(x1_LoadMap2)
IDLE(x1_MapChange2)
IDLE(x1_MAP_initUnit)
IDLE(x1_MSG_init)
IDLE(x1_nmlModelInit)
IDLE(x1_nmlModelSendSignalEventFinish)
IDLE(x1_nmlModelSetBackBufferToBattle)
IDLE(x1_nmlModelSetEffectWrite)
IDLE(x1_nmlModelSetFadeIn)
IDLE(x1_nmlModelSetFadeInCancel)
IDLE(x1_nmlModelSetFadeOut)
IDLE(x1_nmlModelSetFadeOutCancel)
IDLE(x1_nmlModelSetGlobalPointLightReset)
IDLE(x1_PartyTimePauseEnd)
IDLE(x1_PartyTimePauseStart)
IDLE(x1_PLAY_setupDefault)
IDLE(x1_RES_GetMdlFileName)
IDLE(x1_RSRC_init)
IDLE(x1_sefInitEffectCf)
IDLE(x1_TCAMERA_init)
IDLE(x1_UnduInit)
IDLE(x1_updateWind)
IDLE(x1_xglCameraClipRangeDefault)
IDLE(x1_xglRenderClearColor)
IDLE(x1_xglRenderCopyDisp2Draw)
IDLE(x1_xglSoundEffectNormalDirect)
IDLE(x1_xglSoundStreamMute)
IDLE(x1_xglSoundStreamStop)
IDLE(x1_ACT_init)
IDLE(x1_ACT_matrixInit)
IDLE(x1_ACT_loadMotion)
IDLE(x1_ACT_loadResource)
IDLE(x1_ACT_initExMotion)

STANDIN void x1_xglFontDebugPrintf(int x, int y, const char *format, ...) {
    (void)x;
    (void)y;
    (void)format;
}
STANDIN void x1_xglMatrixStackUnit(void) {}
STANDIN void x1_xglMatrixStackScale(const float scale[4]) {
    (void)scale;
}
STANDIN void x1_xglMatrixStackTrans(const float translation[4]) {
    (void)translation;
}
STANDIN void x1_xglMatrixStackSave(float matrix[4][4]) {
    (void)matrix;
}
STANDIN int x1_getScriptFlag() {
    return 0;
}
STANDIN int x1_MapGetNo() {
    return 0;
}
STANDIN const char *x1_MapGetName() {
    return "";
}
STANDIN const char *x1_MAP_getPath() {
    return "data\\map\\";
}
STANDIN void *x1_PLAY_getCurrent() {
    return 0;
}
STANDIN void *x1_RSRC_loadFile2() {
    return 0;
}
STANDIN void *x1_RSRC_getItem() {
    return 0;
}
STANDIN TComponent *x1_TMENU_create(int slot) {
    (void)slot;
    return 0;
}
STANDIN TComponent *x1_TSLIDER_create(int slot) {
    (void)slot;
    return 0;
}
STANDIN void x1_TMENU_addItem(TMenu *menu, const char *text) {
    (void)menu;
    (void)text;
}
STANDIN void x1_TMENU_setItem(TMenu *menu, int index, const char *text) {
    (void)menu;
    (void)index;
    (void)text;
}
STANDIN void x1_TWSYS_setGRPStatus(int group, int status) {
    (void)group;
    (void)status;
}
STANDIN int x1_updateLight() {
    return 0;
}
STANDIN int x1_xglFontLoad() {
    return 0;
}

STANDIN int x1_DebugMenuResourceSizeAdd;
STANDIN int x1_vmDebugMask;
STANDIN int x1_VMRegister[VM_REGISTER_COUNT];
STANDIN unsigned char x1_PadData[0x400];
STANDIN unsigned char x1_sRender[0x400];
STANDIN ScriptGameLoopState x1_GameLoopState;

/* The records of unported files that the natives work on: the actors' sequence entries
 * (main/near_dir.c) and the event cameras (main/act_2.c). The actors are defined by
 * main/unit.c, the map units and their sequence entries by main/exm_2.c. */
STANDIN ActSequenceEntry x1_actSequence[ACTOR_COUNT];
STANDIN CameraWork x1_tcamera[X1_SCRIPT_CAMERA_COUNT];
extern Actor x1_actor[ACTOR_COUNT];
extern MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];
extern UnitSequenceEntry x1_unitSequence[MAP_UNIT_COUNT];

/* Data of ported files whose objects would pull unported ones into this link. */
STANDIN struct {
    unsigned char *address;
    int size;
    int handle;
    int state;
} x1_GameResource[128];
STANDIN _Alignas(16) unsigned char x1_SaveData[0x20000];
STANDIN CfCameraDefinition x1_CfCameraDefine[CF_CAMERA_COUNT];

static ScriptGameLoopState *loop_state(void) {
    return &x1_GameLoopState;
}

STANDIN void x1_xglRenderEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}

STANDIN void x1_xglStudioEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}

/* The studio's cameras (main/xgl_studio.c is ported, and the test keeps the studio thread
 * out of its link with cameras of its own). */
static StudioCamera cameras[8];
STANDIN void x1_xglStudioGetCamera(StudioCamera **camera, int index) {
    *camera = &cameras[index & 7];
}
STANDIN StudioCamera *x1_xglStudioGetCamera2(int index) {
    return &cameras[index & 7];
}

/*
 * The setters of the event cameras (main/tcamera.c). The file is ported, and its object
 * would pull the studio, the fonts and the boot code into this link, so the test has the
 * five setters as the file defines them: degrees become radians, and the values land in
 * the studio camera.
 */
#define RADIANS(degrees) ((degrees) / 180.0f * 3.1415927f)
STANDIN void x1_TCAMERA_setTranslate(StudioCamera *camera, float x, float y, float z) {
    reach("x1_TCAMERA_setTranslate");
    camera->position.vector.x = x;
    camera->position.vector.y = y;
    camera->position.vector.z = z;
}
STANDIN void x1_TCAMERA_setRotate(StudioCamera *camera, float x, float y, float z) {
    reach("x1_TCAMERA_setRotate");
    camera->rotation.vector.x = RADIANS(x);
    camera->rotation.vector.y = RADIANS(y);
    camera->rotation.vector.z = RADIANS(z);
}
STANDIN void x1_TCAMERA_setRoll(StudioCamera *camera, float roll) {
    reach("x1_TCAMERA_setRoll");
    camera->rotation.vector.z = RADIANS(roll);
}
STANDIN void x1_TCAMERA_setFov(StudioCamera *camera, float fov) {
    reach("x1_TCAMERA_setFov");
    camera->fov = RADIANS(fov);
}
STANDIN void x1_TCAMERA_setView(StudioCamera *camera, float x, float y, float z) {
    (void)camera;
    (void)x;
    (void)y;
    (void)z;
    reach("x1_TCAMERA_setView");
}

/*
 * The actors of main/act_1.c as far as the natives and the test need them: a free slot of
 * the array with its number, as ACT_create leaves it.
 */
static int actors_made;

static Actor *take_actor(int kind) {
    Actor *actor;

    if (actors_made >= ACTOR_COUNT)
        return 0;
    actor = &x1_actor[actors_made];
    memset(actor, 0, sizeof(*actor));
    actor->number = (u8)actors_made++;
    actor->kind = (u8)kind;
    actor->flags = ACTOR_FLAGS_INITIAL;
    actor->scale.x = actor->scale.y = actor->scale.z = actor->scale.w = 1.0f;
    return actor;
}

STANDIN Actor *x1_ACT_create(int slot, int id) {
    (void)slot;
    (void)id;
    reach("x1_ACT_create");
    return take_actor(0);
}
STANDIN int x1_ACT_initMotion() {
    reach("x1_ACT_initMotion");
    return 0;
}
STANDIN void *x1_getPeer_Chr(SceneObject object) {
    (void)object;
    reach("x1_getPeer_Chr");
    return 0;
}

static int units_made;

static MapUnitRecord *take_unit(void) {
    MapUnitRecord *unit;

    if (units_made >= MAP_UNIT_COUNT)
        return 0;
    unit = &x1_MapUnit[units_made];
    memset(unit, 0, sizeof(*unit));
    unit->slot = (unsigned char)units_made++;
    unit->serial = unit->slot;
    return unit;
}

/* The window pool of main/twsys_init.c, in the game's range. */
#define WINDOW_COUNT 16
static TComponent *window_pool;
static int windows_made;

STANDIN TComponent *x1_TWIN_create2(int index) {
    (void)index;
    if (!window_pool || !x1_script_ptr_ok(window_pool, sizeof(TComponent)))
        window_pool = x1_script_record_alloc(WINDOW_COUNT * sizeof(TComponent), "test window pool");
    if (!window_pool)
        return 0;
    return &window_pool[windows_made++ % WINDOW_COUNT];
}
STANDIN void x1_TWIN_initScene(TComponent *window) {
    (void)window;
}
STANDIN void x1_TWIN_initCF(void *window) {
    (void)window;
}
STANDIN void x1_TWIN_dispose(TComponent *window) {
    (void)window;
}
STANDIN void x1_TWSYS_init(void) {
    windows_made = 0;
}

/* The resource system's file loader: a plain file under data\ by name, read into the game's
 * range. Null when the file does not exist. */
STANDIN void *x1_RES_loadFile(int block, int type, const char *name, int flags) {
    char path[128];
    int size;
    void *data;

    (void)block;
    (void)type;
    (void)flags;
    snprintf(path, sizeof(path), "data\\%s", name);
    size = x1_xglCdGetFileSize(path);
    if (size <= 0)
        return 0;
    data = x1_script_image_alloc((size_t)((size + SECTOR - 1) & -SECTOR), path);
    if (data && x1_xglCdReadFile(path, data, 0, CD_NOTIFY_NONE) < 0) {
        x1_script_image_free(data);
        data = 0;
    }
    return data;
}

/* The task scheduler of main/xgl_task.c: a pool of slots, each task's callback run once per
 * pass. A callback may remove its own task. */
#define TASK_COUNT 16
#define TASK_SLOT_SIZE 0x100
static XglTaskScheduler scheduler;
static _Alignas(16) unsigned char task_pool[TASK_COUNT][TASK_SLOT_SIZE];
static unsigned char task_used[TASK_COUNT];

STANDIN XglTaskPrefix *x1_xglTaskEntryNext(XglTaskScheduler *owner, int (*callback)(XglTaskPrefix *task),
                                           XglTaskPrefix *entry) {
    (void)entry;
    for (int i = 0; i < TASK_COUNT; i++) {
        if (!task_used[i]) {
            XglTaskPrefix *task = (XglTaskPrefix *)task_pool[i];

            memset(task_pool[i], 0, TASK_SLOT_SIZE);
            task_used[i] = 1;
            task->scheduler = owner;
            task->callback = callback;
            return task;
        }
    }
    return 0;
}

STANDIN int x1_xglTaskRemove(XglTaskPrefix *task) {
    for (int i = 0; i < TASK_COUNT; i++) {
        if ((XglTaskPrefix *)task_pool[i] == task)
            task_used[i] = 0;
    }
    return 0;
}

static void run_tasks(void) {
    for (int i = 0; i < TASK_COUNT; i++) {
        if (task_used[i]) {
            XglTaskPrefix *task = (XglTaskPrefix *)task_pool[i];

            task->callback(task);
        }
    }
}

/* ---- Reports of the base ---- */
static int reports[3];
static char last_report[256];

static bool on_assert(void *user, int kind, const char *file, int line, const char *text) {
    (void)user;
    (void)file;
    (void)line;
    if (kind >= 0 && kind < 3)
        reports[kind]++;
    snprintf(last_report, sizeof(last_report), "%s", text);
    return true;
}

/* ---- The natives ---- */

/* Every native of main/chr.c, main/unit.c and main/camera.c, by the name that binds it
 * without the prefix "Java_xeno_". */
#define ACTOR_NATIVES(X)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                             \
    X(Camera_getRotateX__)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                           \
    X(Camera_getRotateY__)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                           \
    X(Camera_getRotateZ__) X(Camera_getTranslateX__) X(Camera_getTranslateY__) X(Camera_getTranslateZ__) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          \
        Camera_fovSPL__aFI) X(Camera_change__) X(Camera_rotateSPL__aFI) X(Camera_rotateSPL__aFIII) X(Camera_setActive__Z)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            \
        X(Camera_create__I) X(Camera_transCNS__Ljava_lang_Object_FFF) X(Camera_transSPL__aFI) X(Camera_transSPL__aFIII) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                           \
            Camera_viewCNS__Ljava_lang_Object_FFF) X(Camera_viewSPL__aFI) X(Camera_viewSPL__aFIII) X(Camera_rollSPL__aFI)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            \
            X(Camera_setRotate__FFF) X(Camera_setRoll__F) X(Camera_setTranslate__FFF) X(Camera_setFov__F) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                         \
                Camera_getFov__) X(Camera_setView__FFF) X(Camera_start__ILjava_lang_Object_) X(Camera_setCFAngle__IFFFF)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                             \
                X(Camera_setCFAnglePers__IFFFFF) X(Camera_setCFHokan__IFF) X(Camera_setCFLock__IIFFF) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                             \
                    Camera_setCFOffset__IFFFIFIF) X(Camera_setMode__I) X(Camera_getMode__) X(Camera_setCFPedestal__IFFFFFFFF)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        \
                    X(Camera_setCFPedestalHokan__II) X(Camera_changeID__III) X(Camera_setFog__IFFFFIIII) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          \
                        Camera_resetFog__I) X(Camera_setClipRange__FF) X(Unit_rotYCNS__Ljava_lang_Object_IFFF)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                       \
                        X(Unit_transCNS__Ljava_lang_Object_IFFF) X(Unit_getRotate__) X(Unit_getSignal__) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          \
                            Unit_getTranslate__) X(Unit_invalidate__) X(Unit_move__FFFZ) X(Unit_move__IFFZ)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          \
                            X(Unit_move__Lxeno_util_Spline_IZ) X(Unit_rotate__Lxeno_util_Spline_IZ) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                               \
                                Unit_move__ILjava_lang_Object_Z) X(Unit_move__Ljava_lang_Object_FZ) X(Unit_mtn__IIFZ)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                \
                                X(Unit_mtn__IIIIIFZ) X(Unit_rotX__FFZ) X(Unit_rotX__IFZ) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          \
                                    Unit_rotX__ILjava_lang_Object_Z) X(Unit_rotX__Ljava_lang_Object_FZ)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                              \
                                    X(Unit_rotY__FFZ) X(Unit_rotY__IFZ) X(Unit_rotY__ILjava_lang_Object_Z) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        \
                                        Unit_rotY__Ljava_lang_Object_FZ) X(Unit_rotZ__FFZ) X(Unit_rotZ__IFZ)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                         \
                                        X(Unit_rotZ__ILjava_lang_Object_Z) X(Unit_rotZ__Ljava_lang_Object_FZ) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     \
                                            Unit_scale__Lxeno_util_Spline_IZ) X(Unit_sclX__FFZ) X(Unit_sclX__IFZ)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                    \
                                            X(Unit_sclY__FFZ) X(Unit_sclY__IFZ) X(Unit_sclZ__FFZ) X(Unit_sclZ__IFZ) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                               \
                                                Unit_setCollision__Z) X(Unit_setRotate__) X(Unit_setTranslate__)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     \
                                                X(Unit_setVisible__IZ) X(Unit_setVisible__Z) X(Unit_signal__I) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                    \
                                                    Unit_start__ILjava_lang_Object_) X(Unit_stop__) X(Unit_validate__)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                               \
                                                    X(Unit_setParent__Ljava_lang_Object_I) X(Unit_setArgs__III) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                   \
                                                        Unit_getArgs__II) X(Unit_setArgs__ILjava_lang_Object_I) X(Unit_setArgs__IIIII)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                               \
                                                        X(Unit_getScale__) X(Unit_setScale__FFF) X(Unit_getSerial__) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                              \
                                                            Unit_mtnSetMask__I) X(Unit_mtnGetRoot__ILxeno_util_Vector4f_)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            \
                                                            X(Unit_getState__) X(Unit_getPivot__Lxeno_util_Vector4f_) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                             \
                                                                Unit_setPivot__FFF) X(Unit_getAxis__Lxeno_util_Vector4f_)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            \
                                                                X(Unit_setAxis__FFFF) X(Unit_suspend__I) X(Unit_resume__I) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        \
                                                                    Unit_initElevatorFunc__) X(Unit_map_shadow__I)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                   \
                                                                    X(Unit_renderCommand__I) X(Unit_setFilter__I) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                 \
                                                                        Unit_setFilterParam__aF) X(Unit_setShadow__II) X(Unit_shadow_clip_scale__F)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                  \
                                                                        X(Unit_shadow_map_id__I) X(Unit_shadow_map_reset__) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                       \
                                                                            Unit_setSortOffset__F) X(Unit_setClip__I) X(Unit_setMonitorPrio__I)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                      \
                                                                            X(Chr_getPlayer__) X(Chr_setPlayer__) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                 \
                                                                                Chr_move__IFFZ) X(Chr_move__FFFZ) X(Chr_move__ILjava_lang_Object_Z)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                  \
                                                                                X(Chr_move__Ljava_lang_Object_FZ) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                 \
                                                                                    Chr_move__Lxeno_util_Spline_IZ) X(Chr_rotate__Lxeno_util_Spline_IZ)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                              \
                                                                                    X(Chr_rotX__FFZ) X(Chr_rotX__IFZ) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                             \
                                                                                        Chr_rotX__ILjava_lang_Object_Z) X(Chr_rotX__Ljava_lang_Object_FZ)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            \
                                                                                        X(Chr_rotY__FFZ) X(Chr_rotY__IFZ) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                         \
                                                                                            Chr_rotY__ILjava_lang_Object_Z)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          \
                                                                                            X(Chr_rotY__Ljava_lang_Object_FZ) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     \
                                                                                                Chr_rotZ__FFZ) X(Chr_rotZ__IFZ)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                      \
                                                                                                X(Chr_rotZ__ILjava_lang_Object_Z) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                 \
                                                                                                    Chr_rotZ__Ljava_lang_Object_FZ)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                  \
                                                                                                    X(Chr_start__ILjava_lang_Object_) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                             \
                                                                                                        Chr_stop__) X(Chr_mtn__IIIIIFZ)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                              \
                                                                                                        X(Chr_mtn__IIFZ) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          \
                                                                                                            Chr_signal__I)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                           \
                                                                                                            X(Chr_getSignal__) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                    \
                                                                                                                Chr_setRotate__)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     \
                                                                                                                X(Chr_setTranslate__)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                \
                                                                                                                    X(Chr_getRotate__)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                               \
                                                                                                                        X(Chr_getTranslate__)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        \
                                                                                                                            X(Chr_setVisible__Z)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     \
                                                                                                                                X(Chr_setVisible__IZ)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                \
                                                                                                                                    X(Chr_setCollision__Z) X(Chr_setHand__I) X(Chr_setArgs__III) X(Chr_getArgs__II) X(Chr_setArgs__ILjava_lang_Object_I) X(Chr_getSerial__) X(Chr_getState__) X(Chr_mtnGetRoot__ILxeno_util_Vector4f_) X(Chr_setScale__FFF) X(Chr_getScale__) X(Chr_scale__Lxeno_util_Spline_IZ) X(Chr_sclX__FFZ) X(Chr_sclX__IFZ) X(Chr_sclY__FFZ) X(Chr_sclY__IFZ) X(Chr_sclZ__FFZ) X(Chr_sclZ__IFZ) X(Chr_rotCNS__ILjava_lang_Object_) X(Chr_rotCNS__IFFF) X(Chr_setRotCNSParam__IFFFFF) X(Chr_relax__II) X(Chr_getFlags__) X(Chr_setFlags__I) X(Chr_setEdgeFall__I) X(Chr_setShadow__II) X(Chr_setShadow__aB) X(Chr_setID__I) X(Chr_setElevatorMode__I) X(Chr_setParent__Lxeno_Chr_III) X(Chr_setMotionFlags__IZ) X(Chr_setFilter__I) X(Chr_setFilterParam__aF) X(Chr_setClip__I) X(Chr_setSymmetryY__I) X(Chr_setSortOffset__F) X(Chr_setPointLightCol__IFFF) X(Chr_setPointLightPos__IFFF) X(Chr_setPointLightReset__) X(Chr_talkto__Ljava_lang_String_) X(Chr_touchto__Ljava_lang_String_) X( \
                                                                                                                                        Chr_childGetPeer__II) X(Chr_setPeer__Ljava_lang_Object_) X(Chr_dispRadar__Z) X(Chr_look_camera__) X(Chr_look_char__Ljava_lang_Object_) X(Chr_look_unit__Ljava_lang_Object_) X(Chr_look_default__) X(Chr_look_point__FFF) X(Chr_look_eye_set__FF) X(Chr_look_eye_control__I) X(Chr_look_speed__F) X(Chr_look_eye_speed__F) X(Chr_renderCommand__I) X(Chr_shadow_clip_scale__F) X(Chr_shadow_map_id__I) X(Chr_shadow_map_reset__)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                              \
                                                                                                                                        X(Chr_hairStop__II) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                       \
                                                                                                                                            Chr_pixelAlpha__I)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                       \
                                                                                                                                            X(Chr_pixelAlphaParts__II) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            \
                                                                                                                                                Chr_pixelAlphaPartsReset__)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          \
                                                                                                                                                X(Chr_setMotNoUpdate__I) X(                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          \
                                                                                                                                                    Chr_setWeaponR__Lxeno_Chr_)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                      \
                                                                                                                                                    X(Chr_resetWeaponR__Lxeno_Chr_)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                  \
                                                                                                                                                        X(Chr_resetHand__)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                           \
                                                                                                                                                            X(Chr_resetEnv__)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        \
                                                                                                                                                                X(Chr_ignoreShape__I)

#define DECLARE_NATIVE(name) void x1_Java_xeno_##name();
ACTOR_NATIVES(DECLARE_NATIVE)

typedef void (*Native)(JThread *thread, VMSlot *arguments, VMSlot *result);
#define NATIVE(name) ((Native)x1_Java_xeno_##name)

static int jump_requests;
static int jump_destination;
static int machine_resets;
static int peers_made[2];
static unsigned int second_first;
static void drain_trace(void);

static void jump_reset(void) {
    drain_trace();
    machine_resets++;
    x1_SCRIPT_reset();
    actors_made = 0;
    units_made = 0;
    second_first = x1_script_trace_total();
    if (jump_destination == 1010) {
        x1_SCRIPT_load2(SECOND_PATH);
        x1_SCRIPT_exec2();
        drain_trace();
    }
}

/* Runtime.jumpEvent(int): stores the destination, leaves the reset for the end of the
 * thread walk and stops the calling thread for good. */
static void native_jumpEvent(JThread *thread, VMSlot *arguments, VMSlot *result) {
    (void)result;
    jump_requests++;
    jump_destination = arguments[0].i;
    x1_jthreadResetFunc = jump_reset;
    thread->resume_frames = thread->frame_depth;
    thread->flags |= JTHREAD_FLAG_DONE | JTHREAD_FLAG_WAITING;
}

/* System.sleep(int): suspends the thread for a number of frames, a negative count as 0. */
static void native_sleep(JThread *thread, VMSlot *arguments, VMSlot *result) {
    (void)result;
    thread->wait_kind = JTHREAD_WAIT_FRAMES;
    thread->wait_target.elapsed_frames = 0;
    thread->wait_parameter = arguments[0].i < 0 ? 0 : arguments[0].i;
    thread->resume_frames = thread->frame_depth;
    thread->flags |= JTHREAD_FLAG_CALL_RUNNING;
}

static void native_threadCreate(JThread *thread, VMSlot *arguments, VMSlot *result) {
    JThread *created = x1_JNI_createThread(JTHREAD_KIND_DEFAULT, 4, 64);

    (void)thread;
    (void)arguments;
    x1_slotSetRef(result, x1_JNI_bindRecord(created, x1_loadClass(x1_loadConstString("xeno/vm/Thread", -1), 0)));
}

static void native_threadSetTarget(JThread *thread, VMSlot *arguments, VMSlot *result) {
    JThread *target = x1_JNI_objectFromRef(x1_slotRef(&arguments[0]), sizeof(JThread));
    SceneObject object = x1_JNI_objectFromRef(x1_slotRef(&arguments[1]), sizeof(ObjectHeader));
    int length;
    const char *name = x1_JNI_getStringBytes(x1_slotRef(&arguments[2]), &length);
    JavaClass *clazz = object ? x1_JNI_getObjectClass(object) : 0;

    (void)thread;
    (void)result;
    if (!target || !clazz || !name)
        return;
    target->object = object;
    target->method = x1_findMethod(clazz, x1_loadConstString2(name, length), x1_TYPE_Void);
    target->reset = x1_JTHREAD_default;
}

static void native_threadStart(JThread *thread, VMSlot *arguments, VMSlot *result) {
    JThread *target = x1_JNI_objectFromRef(x1_slotRef(&arguments[0]), sizeof(JThread));

    (void)thread;
    (void)result;
    if (!target)
        return;
    x1_JNI_initThread(target);
    target->flags |= JTHREAD_FLAG_RUNNABLE;
}

static void native_threadStop(JThread *thread, VMSlot *arguments, VMSlot *result) {
    JThread *target = x1_JNI_objectFromRef(x1_slotRef(&arguments[0]), sizeof(JThread));

    (void)thread;
    (void)result;
    if (target)
        target->flags &= ~JTHREAD_FLAG_RUNNABLE;
}

/* The 4-byte cell of a field of a script object. */
static VMSlot *field_cell(SceneObject object, JavaClass *clazz, const char *name) {
    JavaField *field = x1_lookupClassField(clazz, x1_loadConstString(name, -1), 0);

    return field ? (VMSlot *)((unsigned char *)object + field->offset) : 0;
}

/*
 * Toolkit.getPeer(Object): what the game's native (main/toolkit.c, in work elsewhere) does
 * for a Chr and for a Unit, as far as the opening needs it. The object gets an engine
 * record, the record's peer handle in its "peer" field and a script thread of its kind.
 * A character also gets one child actor of kind 1, which Chr.childGetPeer finds. The
 * result is the peer.
 */
static void native_getPeer(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object = x1_JNI_objectFromRef(x1_slotRef(&arguments[0]), sizeof(ObjectHeader));
    JThread *created;

    (void)thread;
    x1_slotSetRef(result, 0);
    if (!object)
        return;
    if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Chr)) {
        Actor *actor = take_actor(0);
        Actor *child = take_actor(1);
        zref handle = x1_script_actor_ref(actor);

        if (!actor || !child)
            return;
        actor->children[0] = child;
        actor->childCount = 1;
        child->parent = actor;
        actor->java_object = object;
        field_cell(object, x1_classJava_xeno_Chr, "peer")->ref = handle;
        created = x1_JNI_createThread(JTHREAD_KIND_CHR, 4, 48);
        if (created)
            created->object = object;
        peers_made[0]++;
        x1_slotSetRef(result, handle);
    } else if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Unit)) {
        MapUnitRecord *unit = take_unit();
        zref handle = x1_script_unit_ref(unit);

        if (!unit)
            return;
        field_cell(object, x1_classJava_xeno_Unit, "peer")->ref = handle;
        created = x1_JNI_createThread(JTHREAD_KIND_UNIT, 4, 48);
        if (created)
            created->object = object;
        peers_made[1]++;
        x1_slotSetRef(result, handle);
    }
}

#define NATIVE_ROW(name) {"Java_xeno_" #name, (void (*)())x1_Java_xeno_##name},

/* The table that main/script.c registers at SCRIPT_init, under the name of the game's own
 * table in main/runtime.c. */
STANDIN VMNativeBinding x1_default_native[] = {
    {"Java_xeno_util_Runtime_jumpEvent__I", (void (*)())native_jumpEvent},
    {"Java_xeno_vm_System_sleep__I", (void (*)())native_sleep},
    {"Java_xeno_vm_Thread_create__", (void (*)())native_threadCreate},
    {"Java_xeno_vm_Thread_setTarget__Ljava_lang_Object_Ljava_lang_String_", (void (*)())native_threadSetTarget},
    {"Java_xeno_vm_Thread_start__", (void (*)())native_threadStart},
    {"Java_xeno_vm_Thread_stop__", (void (*)())native_threadStop},
    {"Java_xeno_util_Toolkit_getPeer__Ljava_lang_Object_", (void (*)())native_getPeer},
    ACTOR_NATIVES(NATIVE_ROW){0, 0},
};

/* A hook behind the trace: stops a thread that never comes back from a frame. */
static int calls_this_frame;
static int runaway_threads;

static int test_hook(JThread *thread, JavaMethod *method, VMSlot *arguments, VMSlot *result, int bound) {
    (void)method;
    (void)arguments;
    (void)result;
    (void)bound;
    if (++calls_this_frame > CALLS_PER_FRAME_LIMIT) {
        runaway_threads++;
        x1_JTHREAD_fault(thread, "more than %d native calls in one frame", CALLS_PER_FRAME_LIMIT);
        return 1;
    }
    return 0;
}

/* ---- The log of the test: the trace ring, emptied after every step ---- */
#define LOG_MAX 8192
static X1ScriptTraceEntry trace_log[LOG_MAX];
static unsigned int logged;
static unsigned int log_lost;

static void drain_trace(void) {
    for (; logged < x1_script_trace_total(); logged++) {
        const X1ScriptTraceEntry *entry = x1_script_trace_get(logged);

        if (!entry)
            log_lost++;
        else if (logged < LOG_MAX)
            trace_log[logged] = *entry;
    }
}

static void run_frame(void) {
    calls_this_frame = 0;
    x1_SCRIPT_update();
    drain_trace();
    run_tasks();
    drain_trace();
    x1_xglSleep();
}

/* ---- Direct calls ---- */

static JThread *caller;

static void test_start(void) {
    loop_state()->task_scheduler = &scheduler;
    x1_setNativeHook(test_hook);
    x1_SCRIPT_traceNatives(1);
    CHECK(x1_SCRIPT_init(0) == 0);
    CHECK(x1_classJava_xeno_Chr != 0 && x1_classJava_xeno_Unit != 0 && x1_classJava_xeno_Camera != 0);
    CHECK(x1_classJava_xeno_util_Vector4f != 0);
    caller = x1_JNI_createThread(JTHREAD_KIND_DEFAULT, 4, 64);
    CHECK(caller != 0);
}

static void set_float_fields(SceneObject object, JavaClass *clazz, const char *names[3], float x, float y, float z) {
    field_cell(object, clazz, names[0])->f = x;
    field_cell(object, clazz, names[1])->f = y;
    field_cell(object, clazz, names[2])->f = z;
}

static const char *position_names[3] = {"px", "py", "pz"};
static const char *rotation_names[3] = {"rx", "ry", "rz"};

static void test_chr(void) {
    JavaClass *clazz = x1_classJava_xeno_Chr;
    SceneObject chr = x1_newObject(clazz);
    SceneObject face = x1_newObject(clazz);
    SceneObject unit_object = x1_newObject(x1_classJava_xeno_Unit);
    Actor *parent = take_actor(0);
    Actor *child = take_actor(1);
    Actor *gone = take_actor(0);
    MapUnitRecord *unit = take_unit();
    VMSlot *peer_cell = field_cell(chr, clazz, "peer");
    VMSlot *face_cell = field_cell(face, clazz, "peer");
    VMSlot arguments[8];
    VMSlot result;
    struct {
        zref class_word;
        float z, y, x, w;
    } *vector;
    unsigned int faults;
    zref handle;
    zref stale;

    CHECK(chr != 0 && face != 0 && parent != 0 && child != 0 && unit != 0 && peer_cell != 0 && face_cell != 0);
    if (!chr || !face || !parent || !child || !unit || !peer_cell || !face_cell)
        return;
    /* The records lie outside the range, and their handles lie inside. */
    CHECK(!x1_script_in_range(parent) && !x1_script_in_range(unit));
    handle = x1_script_actor_ref(parent);
    CHECK(handle != 0 && handle < zmem_range_size() && x1_script_actor(handle) == parent);
    CHECK_INT(x1_script_actor_ref(parent), handle);
    peer_cell->ref = handle;
    parent->children[0] = child;
    parent->childCount = 1;

    /* childGetPeer gives the child of kind 1 as its peer handle, and setPeer takes it. */
    memset(arguments, 0, sizeof(arguments));
    arguments[0].ref = zref_from_ptr(chr);
    arguments[1].i = 0x1000000;
    result.i = -1;
    NATIVE(Chr_childGetPeer__II)(caller, arguments, &result);
    CHECK(result.ref != 0 && result.ref == x1_script_actor_ref(child));
    CHECK(x1_script_actor(result.ref) == child);
    arguments[1].i = 7;
    arguments[2].i = -1;
    NATIVE(Chr_childGetPeer__II)(caller, arguments, &arguments[2]);
    CHECK_INT(arguments[2].i, 0);

    x1_actSequence[child->number].state.state_flags = 0x55;
    child->signal = 9;
    arguments[0].ref = zref_from_ptr(face);
    arguments[1].ref = result.ref;
    NATIVE(Chr_setPeer__Ljava_lang_Object_)(caller, arguments, &result);
    CHECK(face_cell->ref == x1_script_actor_ref(child));
    CHECK(child->java_object == face);
    CHECK(child->update == (void (*)(Actor *))x1_ACT_updateSequence);
    CHECK_INT(child->signal, 0);
    CHECK_INT(x1_actSequence[child->number].state.state_flags, 0);
    /* The face object now reaches the child through its own natives. */
    arguments[1].i = 0;
    NATIVE(Chr_setVisible__Z)(caller, arguments, &result);
    CHECK(child->flags & 0x8);
    CHECK(!(parent->flags & 0x8));

    /* setVisible, setTranslate, setRotate and their readers on the parent. */
    arguments[0].ref = zref_from_ptr(chr);
    arguments[1].i = 0;
    NATIVE(Chr_setVisible__Z)(caller, arguments, &result);
    CHECK(parent->flags & 0x8);
    arguments[1].i = 1;
    NATIVE(Chr_setVisible__Z)(caller, arguments, &result);
    CHECK(!(parent->flags & 0x8));
    set_float_fields(chr, clazz, position_names, 1.5f, -2.0f, 30.25f);
    NATIVE(Chr_setTranslate__)(caller, arguments, &result);
    CHECK_NEAR(parent->position.x, 1.5);
    CHECK_NEAR(parent->position.y, -2.0);
    CHECK_NEAR(parent->position.z, 30.25);
    CHECK_NEAR(parent->translate_y, -2.0);
    CHECK(parent->status_flags & 0x1000);
    set_float_fields(chr, clazz, rotation_names, 90.0f, 180.0f, -45.0f);
    NATIVE(Chr_setRotate__)(caller, arguments, &result);
    CHECK_NEAR(parent->rotation.x, 3.1415927 / 2);
    CHECK_NEAR(parent->rotation.y, 3.1415927);
    CHECK_NEAR(parent->rotation.z, -3.1415927 / 4);
    parent->position.x = 8.0f;
    parent->rotation.y = 3.1415927f / 2;
    NATIVE(Chr_getTranslate__)(caller, arguments, &result);
    NATIVE(Chr_getRotate__)(caller, arguments, &result);
    CHECK_NEAR(field_cell(chr, clazz, "px")->f, 8.0);
    CHECK_NEAR(field_cell(chr, clazz, "ry")->f, 90.0);

    /* A few more that write plain fields of the actor. */
    arguments[1].i = 2;
    arguments[2].i = 5;
    NATIVE(Chr_setShadow__II)(caller, arguments, &result);
    CHECK((parent->flags & 0x20) && parent->shadow_kind == 2 && parent->shadowSize == 5);
    arguments[1].i = 0x30;
    arguments[2].i = 1;
    NATIVE(Chr_setMotionFlags__IZ)(caller, arguments, &result);
    CHECK_INT(parent->animation.slot.flags & 0x30, 0x30);
    arguments[1].i = 3;
    NATIVE(Chr_renderCommand__I)(caller, arguments, &result);
    CHECK_INT(parent->drawEnv.renderLevel, 3);
    arguments[1].i = 0;
    arguments[2].ref = 0;
    NATIVE(Chr_start__ILjava_lang_Object_)(caller, arguments, &result);
    CHECK(parent->update == (void (*)(Actor *))x1_ACT_updateDefault);
    result.i = -1;
    NATIVE(Chr_getSerial__)(caller, arguments, &result);
    CHECK_INT(result.i, parent->number);
    /* A part's visibility goes to the actor system. */
    arguments[1].i = 2;
    arguments[2].i = 1;
    NATIVE(Chr_setVisible__IZ)(caller, arguments, &result);
    CHECK_INT(reached_calls("x1_ACT_setVisible"), 1);

    /* getScale gives a Vector4f in the range that bytecode can read, the same one each time. */
    parent->scale.x = 2.0f;
    parent->scale.y = 3.0f;
    parent->scale.z = 4.0f;
    result.ref = 0;
    NATIVE(Chr_getScale__)(caller, arguments, &result);
    CHECK(result.ref != 0 && x1_JNI_isInstanceOfRef(result.ref, x1_classJava_xeno_util_Vector4f));
    vector = x1_JNI_objectFromRef(result.ref, sizeof(*vector));
    CHECK(vector != 0 && vector->x == 2.0f && vector->y == 3.0f && vector->z == 4.0f);
    stale = result.ref;
    NATIVE(Chr_getScale__)(caller, arguments, &result);
    CHECK_INT(result.ref, stale);

    /* The peer field holds the handle of a map unit: reported, and the actor stays. */
    faults = x1_script_fault_count();
    parent->flags = ACTOR_FLAGS_INITIAL;
    peer_cell->ref = x1_script_unit_ref(unit);
    arguments[1].i = 0;
    NATIVE(Chr_setVisible__Z)(caller, arguments, &result);
    CHECK_INT(x1_script_fault_count(), faults + 1);
    CHECK(strstr(x1_script_last_fault(), "does not name an actor") != 0);
    CHECK_INT(parent->flags, ACTOR_FLAGS_INITIAL);
    CHECK_INT(unit->flags, 0);
    printf("wrong kind of handle: %s\n", x1_script_last_fault());
    /* A handle that was forgotten. */
    stale = x1_script_actor_ref(gone);
    x1_script_peer_forget(gone);
    peer_cell->ref = stale;
    gone->flags = ACTOR_FLAGS_INITIAL;
    NATIVE(Chr_setVisible__Z)(caller, arguments, &result);
    set_float_fields(chr, clazz, position_names, 9.0f, 9.0f, 9.0f);
    NATIVE(Chr_setTranslate__)(caller, arguments, &result);
    CHECK_INT(x1_script_fault_count(), faults + 3);
    CHECK_INT(gone->flags, ACTOR_FLAGS_INITIAL);
    CHECK(gone->position.x == 0.0f && parent->position.x == 8.0f);
    printf("stale handle: %s\n", x1_script_last_fault());
    /* A reference that is no handle: a script object, and an address outside the range. */
    peer_cell->ref = zref_from_ptr(face);
    NATIVE(Chr_setVisible__Z)(caller, arguments, &result);
    CHECK_INT(x1_script_fault_count(), faults + 4);
    CHECK(strstr(x1_script_last_fault(), "does not name an actor") != 0);
    peer_cell->ref = 0xfffffff0u;
    NATIVE(Chr_setVisible__Z)(caller, arguments, &result);
    CHECK_INT(x1_script_fault_count(), faults + 5);
    printf("no handle: %s\n", x1_script_last_fault());
    /* No peer at all. */
    peer_cell->ref = 0;
    NATIVE(Chr_setVisible__Z)(caller, arguments, &result);
    CHECK_INT(x1_script_fault_count(), faults + 6);
    printf("null peer: %s\n", x1_script_last_fault());
    CHECK_INT(parent->flags, ACTOR_FLAGS_INITIAL);
    /* setPeer with the handle of a unit leaves the object without a peer. */
    arguments[1].ref = x1_script_unit_ref(unit);
    NATIVE(Chr_setPeer__Ljava_lang_Object_)(caller, arguments, &result);
    CHECK_INT(x1_script_fault_count(), faults + 7);
    CHECK_INT(peer_cell->ref, 0);
    /* A receiver of another class. */
    field_cell(unit_object, x1_classJava_xeno_Unit, "peer")->ref = handle;
    arguments[0].ref = zref_from_ptr(unit_object);
    arguments[1].i = 0;
    NATIVE(Chr_setVisible__Z)(caller, arguments, &result);
    CHECK_INT(x1_script_fault_count(), faults + 8);
    CHECK_INT(parent->flags, ACTOR_FLAGS_INITIAL);
    printf("wrong class: %s\n", x1_script_last_fault());
    peer_cell->ref = handle;
}

static void test_unit(void) {
    JavaClass *clazz = x1_classJava_xeno_Unit;
    SceneObject object = x1_newObject(clazz);
    MapUnitRecord *unit = take_unit();
    Actor *actor = take_actor(0);
    VMSlot *peer_cell = field_cell(object, clazz, "peer");
    VMSlot arguments[8];
    VMSlot result;
    unsigned int faults;

    CHECK(object != 0 && unit != 0 && actor != 0 && peer_cell != 0);
    if (!object || !unit || !actor || !peer_cell)
        return;
    peer_cell->ref = x1_script_unit_ref(unit);
    CHECK(peer_cell->ref != 0 && x1_script_unit(peer_cell->ref) == unit);
    memset(arguments, 0, sizeof(arguments));
    arguments[0].ref = zref_from_ptr(object);
    arguments[1].i = 0;
    NATIVE(Unit_setVisible__Z)(caller, arguments, &result);
    CHECK(unit->flags & 0x4);
    arguments[1].i = 1;
    NATIVE(Unit_setVisible__Z)(caller, arguments, &result);
    CHECK(!(unit->flags & 0x4));
    set_float_fields(object, clazz, position_names, 4.0f, 5.0f, 6.0f);
    NATIVE(Unit_setTranslate__)(caller, arguments, &result);
    CHECK(unit->position.x == 4.0f && unit->position.y == 5.0f && unit->position.z == 6.0f);
    set_float_fields(object, clazz, rotation_names, 0.0f, 90.0f, 0.0f);
    NATIVE(Unit_setRotate__)(caller, arguments, &result);
    CHECK_NEAR(unit->rotation.y, 3.1415927 / 2);
    arguments[1].f = 1.0f;
    arguments[2].f = 2.0f;
    arguments[3].f = 3.0f;
    NATIVE(Unit_setPivot__FFF)(caller, arguments, &result);
    CHECK(x1_unitSequence[unit->slot].pivot_x == 1.0f && x1_unitSequence[unit->slot].pivot_z == 3.0f);
    result.i = -1;
    NATIVE(Unit_getSerial__)(caller, arguments, &result);
    CHECK_INT(result.i, unit->slot);
    arguments[1].i = 0;
    arguments[2].ref = 0;
    NATIVE(Unit_start__ILjava_lang_Object_)(caller, arguments, &result);
    CHECK(unit->update == (void (*)(MapUnitRecord *))x1_MAP_updateUnitDefault);

    /* The handle of an actor in a Unit's peer field: reported, and neither record changes. */
    faults = x1_script_fault_count();
    peer_cell->ref = x1_script_actor_ref(actor);
    arguments[1].i = 0;
    NATIVE(Unit_setVisible__Z)(caller, arguments, &result);
    CHECK_INT(x1_script_fault_count(), faults + 1);
    CHECK(strstr(x1_script_last_fault(), "does not name a map unit") != 0);
    CHECK(!(unit->flags & 0x4));
    CHECK_INT(actor->flags, ACTOR_FLAGS_INITIAL);
    x1_script_peer_forget(unit);
    peer_cell->ref = x1_script_unit_ref(unit);
    x1_script_peer_forget(unit);
    NATIVE(Unit_setVisible__Z)(caller, arguments, &result);
    CHECK_INT(x1_script_fault_count(), faults + 2);
    CHECK(!(unit->flags & 0x4));
}

/* A Java float[] as bytecode lays it out, built by hand in the range. */
static zref make_float_array(const float *values, unsigned int count, const float **data) {
    JavaFloatArray *array = x1_script_record_alloc(sizeof(JavaFloatArray) + count * sizeof(float), "test float array");
    float *elements = (float *)(array + 1);

    memcpy(elements, values, count * sizeof(float));
    array->length = count;
    array->elements = zref_from_ptr(elements);
    *data = elements;
    return zref_from_ptr(array);
}

static void test_camera(void) {
    static const float keys[8] = {0.0f, 1.0f, 2.0f, 3.0f, 1.0f, 4.0f, 5.0f, 6.0f};
    SceneObject chr = x1_newObject(x1_classJava_xeno_Chr);
    SceneObject unit_object = x1_newObject(x1_classJava_xeno_Unit);
    Actor *actor = take_actor(0);
    MapUnitRecord *unit = take_unit();
    CameraWork *work = &x1_tcamera[3];
    StudioCamera *studio = &cameras[3];
    const float *data;
    VMSlot arguments[8];
    VMSlot result;
    unsigned int faults;
    zref camera;
    zref array;
    float fov;

    CHECK(chr != 0 && unit_object != 0 && actor != 0 && unit != 0);
    if (!chr || !unit_object || !actor || !unit)
        return;
    field_cell(chr, x1_classJava_xeno_Chr, "peer")->ref = x1_script_actor_ref(actor);
    field_cell(unit_object, x1_classJava_xeno_Unit, "peer")->ref = x1_script_unit_ref(unit);
    CHECK(!x1_script_in_range(work));

    /* create: an object of the class in the range that names camera 3, the same each time. */
    memset(arguments, 0, sizeof(arguments));
    arguments[0].i = 3;
    result.ref = 0;
    NATIVE(Camera_create__I)(caller, arguments, &result);
    camera = result.ref;
    CHECK(camera != 0 && x1_JNI_isInstanceOfRef(camera, x1_classJava_xeno_Camera));
    CHECK_INT(x1_script_camera_id(camera), 3);
    CHECK(work->camera_id == 3 && work->fov_scale == 1.2f);
    NATIVE(Camera_create__I)(caller, arguments, &result);
    CHECK_INT(result.ref, camera);
    CHECK_INT(x1_script_camera_ref(0, x1_classJava_xeno_Camera) != camera, 1);

    /* The setters of the opening scene reach the studio camera, and the getters read it. */
    arguments[0].ref = camera;
    work->mode[CAMERA_CHANNEL_TRANSLATE] = CAMERA_MODE_SPLINE;
    arguments[1].f = 1.0f;
    arguments[2].f = 2.0f;
    arguments[3].f = 3.0f;
    NATIVE(Camera_setTranslate__FFF)(caller, arguments, &result);
    CHECK_INT(work->mode[CAMERA_CHANNEL_TRANSLATE], CAMERA_MODE_IDLE);
    CHECK(studio->position.vector.x == 1.0f && studio->position.vector.y == 2.0f && studio->position.vector.z == 3.0f);
    result.f = 0.0f;
    NATIVE(Camera_getTranslateZ__)(caller, arguments, &result);
    CHECK_NEAR(result.f, 3.0);
    arguments[1].f = 90.0f;
    arguments[2].f = 45.0f;
    arguments[3].f = 0.0f;
    NATIVE(Camera_setRotate__FFF)(caller, arguments, &result);
    CHECK_NEAR(studio->rotation.vector.x, 3.1415927 / 2);
    NATIVE(Camera_getRotateY__)(caller, arguments, &result);
    CHECK_NEAR(result.f, 45.0);
    arguments[1].f = 60.0f;
    NATIVE(Camera_setFov__F)(caller, arguments, &result);
    CHECK_NEAR(studio->fov, 3.1415927 / 3);
    NATIVE(Camera_getFov__)(caller, arguments, &result);
    CHECK_NEAR(result.f, 60.0);
    /* change: the only active studio camera. */
    cameras[0].active = 1;
    NATIVE(Camera_change__)(caller, arguments, &result);
    CHECK(studio->active == 1 && cameras[0].active == 0);
    arguments[1].i = 0;
    NATIVE(Camera_setActive__Z)(caller, arguments, &result);
    CHECK_INT(studio->active, 0);
    /* start: the state, and in the peer state the actor of a Chr. */
    arguments[1].i = 2;
    arguments[2].ref = 0;
    NATIVE(Camera_start__ILjava_lang_Object_)(caller, arguments, &result);
    CHECK_INT(studio->state, 2);
    arguments[1].i = STUDIO_CAMERA_STATE_PEER;
    arguments[2].ref = zref_from_ptr(chr);
    NATIVE(Camera_start__ILjava_lang_Object_)(caller, arguments, &result);
    CHECK(studio->state == STUDIO_CAMERA_STATE_PEER && work->peer == actor);
    arguments[2].ref = 0;
    NATIVE(Camera_start__ILjava_lang_Object_)(caller, arguments, &result);
    CHECK(work->peer == 0);
    /* The spline natives keep the floats of the script's array. */
    array = make_float_array(keys, 8, &data);
    arguments[1].ref = array;
    arguments[2].i = 1;
    NATIVE(Camera_transSPL__aFI)(caller, arguments, &result);
    CHECK_INT(work->mode[CAMERA_CHANNEL_TRANSLATE], CAMERA_MODE_SPLINE);
    CHECK(work->translate.spline.samples == data && work->translate.spline.sample_count == 2);
    CHECK(work->translate.spline.first_key == -1 && work->translate.spline.component_count == 3);
    arguments[3].i = 1;
    arguments[4].i = 2;
    NATIVE(Camera_rotateSPL__aFIII)(caller, arguments, &result);
    CHECK_INT(work->mode[CAMERA_CHANNEL_VIEW], CAMERA_MODE_ROTATE_SPLINE);
    CHECK(work->view.spline.samples == data && work->view.spline.first_key == 1 && work->view.spline.last_key == 2);
    CHECK_INT(reached_calls("x1_SPL_init"), 2);
    /* The constant channels follow the position of an actor or of a map unit. */
    arguments[1].ref = zref_from_ptr(chr);
    arguments[2].f = 0.5f;
    arguments[3].f = 1.5f;
    arguments[4].f = 2.5f;
    NATIVE(Camera_transCNS__Ljava_lang_Object_FFF)(caller, arguments, &result);
    CHECK_INT(work->mode[CAMERA_CHANNEL_TRANSLATE], CAMERA_MODE_CONSTANT);
    CHECK(work->translate.constant.reference_position == (Vector4 *)&actor->position);
    CHECK(work->translate.constant.offset.y == 1.5f && work->translate.constant.reference_mode == 1);
    arguments[1].ref = zref_from_ptr(unit_object);
    NATIVE(Camera_viewCNS__Ljava_lang_Object_FFF)(caller, arguments, &result);
    CHECK(work->view.constant.reference_position == &unit->position);
    CHECK_INT(work->mode[CAMERA_CHANNEL_VIEW], CAMERA_MODE_CONSTANT);
    arguments[1].f = 0.25f;
    arguments[2].f = 500.0f;
    NATIVE(Camera_setClipRange__FF)(caller, arguments, &result);
    CHECK(studio->nearClip == 0.25f && studio->farClip == 500.0f);

    /* A reference that is no camera object: reported, and the studio camera stays. */
    faults = x1_script_fault_count();
    fov = studio->fov;
    arguments[0].ref = zref_from_ptr(chr);
    arguments[1].f = 10.0f;
    NATIVE(Camera_setFov__F)(caller, arguments, &result);
    arguments[0].ref = camera + 4;
    NATIVE(Camera_setFov__F)(caller, arguments, &result);
    arguments[0].ref = 0;
    NATIVE(Camera_setFov__F)(caller, arguments, &result);
    CHECK_INT(x1_script_fault_count(), faults + 3);
    CHECK(studio->fov == fov && cameras[0].fov == 0.0f);
    printf("no camera object: %s\n", x1_script_last_fault());
    arguments[0].i = 9;
    result.ref = camera;
    NATIVE(Camera_create__I)(caller, arguments, &result);
    CHECK_INT(result.ref, 0);
    CHECK_INT(x1_script_fault_count(), faults + 4);
    /* A constant channel without anything to follow is not started. */
    arguments[0].i = 5;
    NATIVE(Camera_create__I)(caller, arguments, &result);
    arguments[0].ref = result.ref;
    arguments[1].ref = 0;
    x1_tcamera[5].mode[CAMERA_CHANNEL_TRANSLATE] = CAMERA_MODE_IDLE;
    x1_tcamera[5].translate.constant.reference_position = 0;
    NATIVE(Camera_transCNS__Ljava_lang_Object_FFF)(caller, arguments, &result);
    CHECK_INT(x1_tcamera[5].mode[CAMERA_CHANNEL_TRANSLATE], CAMERA_MODE_IDLE);
    CHECK_INT(x1_script_fault_count(), faults + 5);
}

/* ---- The opening chain with the real natives ---- */

static int is_actor_class(const char *class_name) {
    return strcmp(class_name, "xeno/Chr") == 0 || strcmp(class_name, "xeno/Unit") == 0 ||
           strcmp(class_name, "xeno/Camera") == 0;
}

/* The natives of the three classes that the scene called, by class, with their counts. */
static void print_summary(unsigned int from, unsigned int *total, unsigned int *unbound) {
    static char done[LOG_MAX];

    memset(done, 0, sizeof(done));
    for (unsigned int first = from; first < logged && first < LOG_MAX; first++) {
        const char *class_name = trace_log[first].class_name;
        unsigned int calls = 0;
        int listed = 0;

        if (done[first] || !is_actor_class(class_name))
            continue;
        for (unsigned int serial = first; serial < logged && serial < LOG_MAX; serial++)
            calls += strcmp(trace_log[serial].class_name, class_name) == 0;
        printf("  %s, %u calls:", class_name, calls);
        for (unsigned int serial = first; serial < logged && serial < LOG_MAX; serial++) {
            unsigned int count = 0;

            if (done[serial] || strcmp(trace_log[serial].class_name, class_name) != 0)
                continue;
            for (unsigned int other = serial; other < logged && other < LOG_MAX; other++) {
                if (!done[other] && strcmp(trace_log[other].binding, trace_log[serial].binding) == 0) {
                    done[other] = 1;
                    count++;
                }
            }
            *total += count;
            if (!trace_log[serial].bound)
                *unbound += count;
            printf("%s %s%s x%u%s", listed++ ? "," : "", trace_log[serial].method_name, trace_log[serial].descriptor,
                   count, trace_log[serial].bound ? "" : " [no function]");
        }
        printf("\n");
    }
}

/* The handlers of unported files whose addresses the natives store in the records. */
#define HANDLER(name) {#name, (void (*)())name},
static const struct {
    const char *name;
    void (*function)();
} handlers[] = {
    HANDLER(x1_ACT_updateDefault) HANDLER(x1_ACT_updatePlayer) HANDLER(x1_ACT_updateMPack)
        HANDLER(x1_ACT_updateSequence) HANDLER(x1_ACT_filterGuno) HANDLER(x1_ACT_filterStealth) HANDLER(x1_SEQ_moveXZ)
            HANDLER(x1_SEQ_moveChr) HANDLER(x1_SEQ_moveSPL) HANDLER(x1_SEQ_rotate) HANDLER(x1_SEQ_rotateSPL)
                HANDLER(x1_SEQ_motion) HANDLER(x1_SEQ_scale) HANDLER(x1_SEQ_scaleSPL) HANDLER(x1_MAP_updateUnitDefault)
                    HANDLER(x1_MAP_updateUnitMPack) HANDLER(x1_MAP_updateUnitSequence)
                        HANDLER(x1_MAP_updateUnitPartsSequence) HANDLER(x1_MAP_updateUnitPartsSequence2)
                            HANDLER(x1_SEQ_moveUnitXZ) HANDLER(x1_SEQ_moveUnitSPL) HANDLER(x1_SEQ_rotateUnit)
                                HANDLER(x1_SEQ_rotateUnitSPL) HANDLER(x1_SEQ_motionUnit) HANDLER(x1_SEQ_scaleUnit)
                                    HANDLER(x1_SEQ_scaleUnitSPL) HANDLER(x1_SEQ_rotYCNSUnitChr)
                                        HANDLER(x1_SEQ_transCNSUnitChr)};
#define HANDLER_COUNT ((int)(sizeof(handlers) / sizeof(handlers[0])))
static int installed[sizeof(handlers) / sizeof(handlers[0])];

static void note_handler(void (*function)()) {
    for (int i = 0; function != 0 && i < HANDLER_COUNT; i++)
        installed[i] += handlers[i].function == function;
}

static void test_scene(void) {
    unsigned int faults = x1_script_fault_count();
    unsigned int total = 0;
    unsigned int unbound = 0;
    int hidden = 0;
    int sequenced = 0;
    int with_object = 0;
    int cameras_made = 0;
    int frames = 0;

    reached_count = 0;
    memset(x1_tcamera, 0, sizeof(x1_tcamera));
    memset(cameras, 0, sizeof(cameras));
    x1_SCRIPT_load2(OPENING_PATH);
    CHECK(x1_SCRIPT_exec2() != 0);
    drain_trace();
    while (!machine_resets && frames < FRAME_LIMIT) {
        run_frame();
        frames++;
    }
    CHECK_INT(jump_requests, 1);
    CHECK_INT(jump_destination, 1010);
    CHECK_INT(machine_resets, 1);
    printf("SCE010OP: jump to event %d after %d frames\n", jump_destination, frames);
    printf("SCE01001: %u native calls while the scene was built, %d characters and %d units got peers\n",
           x1_script_trace_total() - second_first, peers_made[0], peers_made[1]);
    for (int frame = 0; frame < SECOND_FRAMES; frame++)
        run_frame();
    printf("SCE01001 after %d frames: %u native calls, %d script threads\n", SECOND_FRAMES,
           x1_script_trace_total() - second_first, x1_JTHREAD_count(0));
    printf("natives of Chr, Unit and Camera that SCE01001 called, all with their real bodies unless marked:\n");
    print_summary(second_first, &total, &unbound);
    CHECK(total > 60);
    CHECK_INT(unbound, 0);
    CHECK_INT(log_lost, 0);
    CHECK_INT(runaway_threads, 0);
    CHECK(peers_made[0] >= 6 && peers_made[1] >= 1);

    /* What the calls left in the engine records. */
    for (int i = 0; i < actors_made; i++) {
        hidden += (x1_actor[i].flags & 0x8) != 0;
        sequenced += x1_actor[i].update == (void (*)(Actor *))x1_ACT_updateSequence;
        with_object += x1_actor[i].java_object != 0;
    }
    for (int i = 0; i < X1_SCRIPT_CAMERA_COUNT; i++)
        cameras_made += x1_tcamera[i].fov_scale == 1.2f && x1_tcamera[i].camera_id == i;
    for (int i = 0; i < actors_made; i++) {
        note_handler((void (*)())x1_actor[i].update);
        note_handler((void (*)())x1_actor[i].draw);
        for (int channel = 0; channel < 4; channel++)
            note_handler((void (*)())x1_actSequence[i].state.handler[channel]);
    }
    for (int i = 0; i < units_made; i++) {
        note_handler((void (*)())x1_MapUnit[i].update);
        note_handler((void (*)())x1_unitSequence[i].transSequence);
        note_handler((void (*)())x1_unitSequence[i].rotateSequence);
        note_handler((void (*)())x1_unitSequence[i].motionSequence);
        note_handler((void (*)())x1_unitSequence[i].scaleSequence);
    }
    printf(
        "records: %d actors in use, %d hidden, %d on the sequence update, %d with a script object, unit 0 flags 0x%x, "
        "%d cameras created\n",
        actors_made, hidden, sequenced, with_object, x1_MapUnit[0].flags, cameras_made);
    CHECK(hidden >= 1 && sequenced >= 6 && with_object >= 12);
    CHECK(x1_MapUnit[0].flags & 0x4);
    CHECK(cameras_made >= 1);
    for (int i = 0; i < X1_SCRIPT_CAMERA_COUNT; i++) {
        if (x1_tcamera[i].fov_scale != 1.2f)
            continue;
        printf("camera %d: translate mode 0x%x (%u keys), view mode 0x%x (%u keys), studio state %u active %u, "
               "position %.2f %.2f %.2f, fov %.3f rad\n",
               i, x1_tcamera[i].mode[CAMERA_CHANNEL_TRANSLATE], x1_tcamera[i].translate.spline.sample_count,
               x1_tcamera[i].mode[CAMERA_CHANNEL_VIEW], x1_tcamera[i].view.spline.sample_count, cameras[i].state,
               cameras[i].active, cameras[i].position.vector.x, cameras[i].position.vector.y,
               cameras[i].position.vector.z, cameras[i].fov);
    }
    printf("functions that the natives called (unported files, and the camera setters of main/tcamera.c):\n ");
    for (int i = 0; i < reached_count; i++)
        printf(" %s x%d", reached[i].name, reached[i].calls);
    printf("\nhandlers of unported files that the natives left in the records:\n ");
    for (int i = 0; i < HANDLER_COUNT; i++) {
        if (installed[i])
            printf(" %s x%d", handlers[i].name, installed[i]);
    }
    printf("\n");
    printf("reports of the guards during the scene: %u", x1_script_fault_count() - faults);
    if (x1_script_fault_count() != faults)
        printf(", the last: %s", x1_script_last_fault());
    printf("\n");
}

static ZpkPack *pack;
static ZfsSystem *files;

STANDIN void x1_ControlEntry(void *argument) {
    (void)argument;
    test_start();
    test_chr();
    test_unit();
    test_camera();
    test_scene();
    printf("reports: %d invariant, %d limit, %d original bug. Last: %s\n", reports[0], reports[1], reports[2],
           last_report);
    zrt_coop_request_exit(0);
}

int main(void) {
    FILE *probe = fopen(PACK_PATH, "rb");

    if (!probe) {
        printf("skipped: %s does not exist\n", PACK_PATH);
        return 77;
    }
    fclose(probe);
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game range\n");
        return 1;
    }
    zdbg_set_assert_handler(on_assert, 0);
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, PACK_PATH, 0, &pack) != 0) {
        printf("cannot mount %s\n", PACK_PATH);
        return 1;
    }
    x1_files_set_system(files);
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();
    x1_script_mem_close();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
