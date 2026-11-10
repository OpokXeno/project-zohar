/* The script natives of the small classes, against the converted pack: xeno/vm/System,
 * Thread and Math, xeno/util/Format, Input, Toolkit, Spline, Layout, Window and Menu,
 * xeno/Scene, Stage, Sound, Light, PlayControl and Effect.
 *
 * The test runs on the game's cooperative threads with the real file service thread, like
 * tests/test_x1_script_host.c, whose set-up it follows. It registers a native table under
 * the name of the game's table (default_native) that holds the real functions of the
 * sixteen native files, bound by the names of the game's own table, and one native of the
 * test: Runtime.jumpEvent, which carries the opening scene over to the first event. Natives
 * of the other classes (Chr, Unit, Camera, Runtime) are not bound: the machine reports them
 * once and gives zero.
 *
 * The engine functions behind the natives that are not ported (actors, map units, effects,
 * the model library, the window toolkit) are weak stand-ins here. Each records its name
 * and the native that reached it, so that the run of a real scene gives the list of what
 * the natives still wait for. A stand-in gives way to the real function when the game's
 * library has one.
 *
 * What is checked:
 *   - the real volumes SCE010OP and SCE01001 run for a number of frames with the trace on.
 *     Nothing crashes, no thread is stopped by a guard, and every object that a native
 *     hands to a script lies in the game's range. The natives that ran are listed by class
 *     with the stand-ins that each reached
 *   - natives called one by one through the machine with argument slots built by the test:
 *     System, Thread, Math, Format, Input, Toolkit, Spline, Layout, Light, Sound, Window,
 *     Menu, Stage, PlayControl and Effect, with their results and their side effects
 * Exit code 77 means that the pack is not there and the test was skipped. */
#include "jni.h"
#include "layout.h"
#include "main/game_loop_state.h"
#include "main/act_1.h"
#include "main/exm_2.h"
#include "main/find_native_method.h"
#include "main/init_class_db.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/jthread.h"
#include "main/near_dir.h"
#include "main/play.h"
#include "main/scene_1.h"
#include "main/script.h"
#include "main/sef.h"
#include "main/spline.h"
#include "main/ssd_1.h"
#include "main/ssd_2.h"
#include "main/ssd_3.h"
#include "main/ssd_init.h"
#include "main/stage_1.h"
#include "main/string_utf_get_hash.h"
#include "main/toolkit.h"
#include "main/xgl_cd.h"
#include "main/xgl_pad.h"
#include "main/xgl_sound.h"
#include "main/xgl_thread.h"
#include "main/xheap.h"
#include "script.h"
#include "ssd/ssd_init.h"
#include "x1_files.h"
#include "x1_script_mem.h"
#include "x1_sound_hw.h"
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
/* Native calls of one frame after which the test takes the script for a loop that polls a
 * native and stops its thread. */
#define CALLS_PER_FRAME_LIMIT 20000

#define WEAK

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
        long long actual_value = (long long)(actual);                                                                  \
        long long expected_value = (long long)(expected);                                                              \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value, expected_value);    \
        }                                                                                                              \
    } while (0)

#define CHECK_FLOAT(actual, expected)                                                                                  \
    do {                                                                                                               \
        double actual_value = (actual);                                                                                \
        double expected_value = (expected);                                                                            \
        checks++;                                                                                                      \
        if (fabs(actual_value - expected_value) > 1e-4) {                                                              \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %f, expected %f\n", __LINE__, #actual, actual_value, expected_value);        \
        }                                                                                                              \
    } while (0)

/* ---- The record of the stand-ins that were reached ---- */

/* One pair of a stand-in and the native that was running when it was called. The native is
 * empty for a call from the machine's own paths. */
#define HIT_MAX 256
static struct {
    const char *standin;
    char native[128];
    unsigned int calls;
} hits[HIT_MAX];
static int hit_count;
static char current_native[128];
static const char *last_standin = "";

static void standin_hit(const char *name) {
    last_standin = name;
    for (int i = 0; i < hit_count; i++) {
        if (hits[i].standin == name && strcmp(hits[i].native, current_native) == 0) {
            hits[i].calls++;
            return;
        }
    }
    if (hit_count < HIT_MAX) {
        hits[hit_count].standin = name;
        snprintf(hits[hit_count].native, sizeof(hits[hit_count].native), "%s", current_native);
        hits[hit_count].calls = 1;
        hit_count++;
    }
}

/* Calls of a stand-in so far, from any native. */
static unsigned int standin_calls(const char *name) {
    unsigned int calls = 0;

    for (int i = 0; i < hit_count; i++) {
        if (strcmp(hits[i].standin, name) == 0)
            calls += hits[i].calls;
    }
    return calls;
}

/* A function of a file that is not ported, with nothing to do here. */
#define STANDIN(name)                                                                                                  \
    WEAK void name() {                                                                                                 \
        standin_hit(#name);                                                                                            \
    }

/* ---- Stand-ins that the machine's own paths call (see tests/test_x1_script_host.c) ---- */
STANDIN(x1_ACT_initMTNResource)
STANDIN(x1_ACT_initScene)
STANDIN(x1_actTalkAfter)
STANDIN(x1_Before_Talk)
STANDIN(x1_DB_cmode)
STANDIN(x1_DB_println)
STANDIN(x1_DB_reset)
STANDIN(x1_drawBox2)
STANDIN(x1_drawRect2)
STANDIN(x1_EXM_ClearWindStruct)
STANDIN(x1_EXM_GetWindPara)
STANDIN(x1_EXM_SetWindPara)
STANDIN(x1_EXM_SetWindStruct)
STANDIN(x1_FX_ScreenMask)
STANDIN(x1_GameDefocusSet)
STANDIN(x1_GameMovieStop)
STANDIN(x1_GamePauseDispEvent)
WEAK void x1_GameResourceReset(int slot) {
    (void)slot;
    standin_hit("x1_GameResourceReset");
}
STANDIN(x1_InitCfSystem)
STANDIN(x1_initCursor)
STANDIN(x1_initLight2)
STANDIN(x1_initLight3)
STANDIN(x1_JS_exec)
STANDIN(x1_LoadMap2)
STANDIN(x1_MapChange2)
STANDIN(x1_MAP_initUnit)
STANDIN(x1_MSG_init)
STANDIN(x1_nmlModelInit)
STANDIN(x1_nmlModelSendSignalEventFinish)
STANDIN(x1_nmlModelSetBackBufferToBattle)
STANDIN(x1_nmlModelSetFadeIn)
STANDIN(x1_nmlModelSetFadeOut)
STANDIN(x1_PartyTimePauseEnd)
STANDIN(x1_PartyTimePauseStart)
WEAK void x1_RES_GetMdlFileName(char *destination, int selector) {
    (void)destination;
    (void)selector;
    standin_hit("x1_RES_GetMdlFileName");
}
STANDIN(x1_RSRC_init)
STANDIN(x1_sefInitEffectCf)
STANDIN(x1_TCAMERA_init)
STANDIN(x1_updateWind)
STANDIN(x1_xglCameraClipRangeDefault)
STANDIN(x1_xglRenderCopyDisp2Draw)
STANDIN(x1_ACT_init)
STANDIN(x1_ACT_matrixInit)
STANDIN(x1_ACT_initExMotion)

/* ---- Stand-ins for the engine functions that the natives of this test call ---- */
/* The model library (main/nml_model_set.c). */
STANDIN(x1_nmlModelSetEffectWrite)
STANDIN(x1_nmlModelSetFadeInCancel)
STANDIN(x1_nmlModelSetFadeOutCancel)
STANDIN(x1_nmlModelSetFadeInInterrupt)
STANDIN(x1_nmlModelSetGlobalPointLightReset)
STANDIN(x1_nmlModelSetGlobalPointLightPos)
STANDIN(x1_nmlModelSetMapLastEntry)
STANDIN(x1_nmlModelSetMapLastInit)
STANDIN(x1_nmlModelSetBackBuffer)
STANDIN(x1_nmlModelSetBackBufferClear)
STANDIN(x1_nmlModelSetPartsVisible)
STANDIN(x1_nmlModelInitPartsVisible)
/* Actors (main/act_2.c, main/near_dir.c). */
STANDIN(x1_ACT_initMotion)
STANDIN(x1_ACT_updateNPC)
STANDIN(x1_ACT_loadMotion)
STANDIN(x1_ACT_loadResource)
/* Map units (main/map_2.c). */
STANDIN(x1_MAP_loadUnitResource)
/* Effects (main/sef.c, main/fx_screen_mask.c). */
STANDIN(x1_FX_call)
/* Others. */
STANDIN(x1_EnemySound_StopAll)
STANDIN(x1_GameBgDrawType1Entry)
STANDIN(x1_GameBgDrawType2Entry)
STANDIN(x1_TCAMERA_transMPack)
STANDIN(x1_TCAMERA_transMPack2)
/* Keeps the boot glue of the port, which names the title screen's files, out of the link. */
STANDIN(x1_WindowTexLoad)
STANDIN(x1_TWIN_initCF)
STANDIN(x1_TWIN_initScene)
STANDIN(x1_TMENU_addQuery2)

/* The same for functions that a header of the test declares with their parameters. */
#define STANDIN_VOID(name, parameters)                                                                                 \
    WEAK void name parameters {                                                                                        \
        standin_hit(#name);                                                                                            \
    }

STANDIN_VOID(x1_UnduInit, (union UnduColiBlob * data))
STANDIN_VOID(x1_TWSYS_setGRPStatus, (int group, int status))
STANDIN_VOID(x1_TWIN_dispose, (TComponent * window))
STANDIN_VOID(x1_TWIN_init2, (TComponent * window))
STANDIN_VOID(x1_nmlModelSetGlobalPointLightCol, (int index, const Vector4 *color))
STANDIN_VOID(x1_sefRewindEffectCf, (SchedulerState * scheduler))
STANDIN_VOID(x1_sefClearEffectCf, (SchedulerState * scheduler))
WEAK int x1_sefLoadEffectCf(int cf_id, int effect_no) {
    (void)cf_id;
    (void)effect_no;
    standin_hit("x1_sefLoadEffectCf");
    return 0;
}

static unsigned int clear_color;
WEAK void x1_xglRenderClearColor(u32 color) {
    standin_hit("x1_xglRenderClearColor");
    clear_color = color;
}

WEAK void x1_xglFontDebugPrintf(int x, int y, const char *format, ...) {
    (void)x;
    (void)y;
    (void)format;
}
WEAK void x1_xglMatrixStackUnit(void) {}
WEAK void x1_xglMatrixStackScale(const float scale[4]) {
    (void)scale;
}
WEAK void x1_xglMatrixStackTrans(const float translation[4]) {
    (void)translation;
}
WEAK void x1_xglMatrixStackSave(float matrix[4][4]) {
    (void)matrix;
}

WEAK int x1_getScriptFlag() {
    return 0;
}
WEAK int x1_MapGetNo() {
    return 0;
}
WEAK const char *x1_MapGetName() {
    return "";
}
WEAK const char *x1_MAP_getPath() {
    return "data\\map\\";
}
WEAK void *x1_RSRC_loadFile2() {
    return 0;
}
WEAK void *x1_RSRC_getItem() {
    return 0;
}
WEAK int x1_updateLight() {
    return 0;
}
WEAK int x1_xglFontLoad() {
    return 0;
}
WEAK void *x1_TCAMERA_get() {
    standin_hit("x1_TCAMERA_get");
    return 0;
}
WEAK void *x1_TCH_getInfo() {
    standin_hit("x1_TCH_getInfo");
    return 0;
}
/* The index of a time chart's entry: the test's chart has the entry "open" at index 2. */
static const void *chart_asked;
WEAK int x1_TCH_getInfoID(void *chart, const char *name, int length) {
    standin_hit("x1_TCH_getInfoID");
    chart_asked = chart;
    return length == 4 && memcmp(name, "open", 4) == 0 ? 2 : -1;
}

/* The two number helpers of main/twsys_init.c, so that the test does not draw the window
 * toolkit in: the digits of a number in a radix, and a number as decimal text with the
 * address of its end. */
WEAK int x1_PARSE_int(const char *text, int length, int radix) {
    int value = 0;
    int negative = 0;
    int index = 0;

    if (length > 0 && text[0] == '-') {
        negative = 1;
        index = 1;
    }
    for (; index < length; index++) {
        int digit = text[index] >= '0' && text[index] <= '9'   ? text[index] - '0'
                    : text[index] >= 'a' && text[index] <= 'f' ? text[index] - 'a' + 10
                    : text[index] >= 'A' && text[index] <= 'F' ? text[index] - 'A' + 10
                                                               : radix;

        if (digit >= radix)
            break;
        value = value * radix + digit;
    }
    return negative ? -value : value;
}
WEAK unsigned char *x1_STRING_int(unsigned char *destination, int value) {
    return destination + sprintf((char *)destination, "%d", value);
}

/*
 * The resource system's loaders (RES_loadFile and RES_loadFileName of main/res_get_path.c).
 * The script host asks for a plain file under data\ by name, and
 * Toolkit.loadResource(Object, int, int) for a resource by id. The stand-ins read a named file
 * into the game's range through the file layer, as tests/test_x1_script_host.c does, and have
 * no resources by id.
 */
void *x1_RES_loadFile(int block, int type, int resource_id, int flags) {
    (void)block;
    (void)type;
    (void)resource_id;
    (void)flags;
    standin_hit("x1_RES_loadFile");
    return 0;
}

void *x1_RES_loadFileName(int block, int type, const char *name, int flags) {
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

/* Data of the renderer and of the collision module that the studio's cameras read. Defined
 * here so that the two modules stay out of the link. */
WEAK unsigned char x1_DispEnv[0x400];
WEAK int x1_StudioEntrySkip;
WEAK unsigned char *x1_WorkEnd;
WEAK int x1_DebugMenuResourceSizeAdd;
WEAK int x1_vmDebugMask;
WEAK int x1_VMRegister[VM_REGISTER_COUNT];
WEAK unsigned char x1_sRender[0x400];
WEAK unsigned char x1_tcamera[0x4000];
WEAK XglPadRecord x1_PadData[2];
WEAK Actor x1_actor[ACTOR_COUNT];
WEAK ActSequenceEntry x1_actSequence[ACTOR_COUNT];
WEAK MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];
WEAK UnitSequenceEntry x1_unitSequence[MAP_UNIT_COUNT];
WEAK GameLoopState x1_GameLoopState;

WEAK void x1_xglRenderEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}

WEAK void x1_xglStudioEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}

/* The actors of main/act_1.c, main/near_dir.c and main/enemy_system_init.c: the next
 * element of the actor array, cleared, with its number set. */
static int actors_made;
static int last_actor_id;
static Actor *next_actor(int id) {
    int index = actors_made++ % ACTOR_COUNT;
    Actor *actor = &x1_actor[index];

    memset(actor, 0, sizeof(*actor));
    actor->number = index;
    last_actor_id = id;
    return actor;
}
WEAK Actor *x1_ACT_create(int slot, int id) {
    (void)slot;
    standin_hit("x1_ACT_create");
    return next_actor(id);
}
WEAK Actor *x1_ACT_createChr(int type, int id) {
    (void)type;
    standin_hit("x1_ACT_createChr");
    return next_actor(id);
}
WEAK Actor *x1_ACT_createEnemy(int number, int id) {
    (void)number;
    standin_hit("x1_ACT_createEnemy");
    return next_actor(id);
}

/* The map units of main/map_create_unit_peer.c and main/init_uwamono_sys.c. */
static int units_made;
static MapUnitRecord *next_unit(int id) {
    int index = units_made++ % MAP_UNIT_COUNT;
    MapUnitRecord *unit = &x1_MapUnit[index];

    memset(unit, 0, sizeof(*unit));
    unit->slot = index;
    unit->serial = id;
    return unit;
}
WEAK MapUnitRecord *x1_MAP_createUnitPeer(int slot, int serial) {
    (void)slot;
    standin_hit("x1_MAP_createUnitPeer");
    return next_unit(serial);
}
WEAK MapUnitRecord *x1_Unit_CreateUwamono(int index, int id) {
    (void)index;
    standin_hit("x1_Unit_CreateUwamono");
    return next_unit(id);
}

/* The effect schedulers of main/sef.c: a pool outside the game's range, as the original's
 * static table is. */
#define EFFECT_COUNT 8
static SchedulerState effect_pool[EFFECT_COUNT];
static int effects_made;
WEAK SchedulerState *x1_sefCreateEffectCf(int effect_no, const Vector4 *position, const Vector4 *orientation) {
    SchedulerState *effect = &effect_pool[effects_made++ % EFFECT_COUNT];

    standin_hit("x1_sefCreateEffectCf");
    memset(effect, 0, sizeof(*effect));
    effect->position = *position;
    effect->rotation = *orientation;
    effect->scale.x = effect->scale.y = effect->scale.z = effect->scale.w = 1.0f;
    effect->effectNo = effect_no;
    effect->display = 1;
    return effect;
}

/* The studio's cameras and its light set. */
static StudioCamera cameras[8];
WEAK void x1_xglStudioGetCamera(StudioCamera **camera, int index) {
    *camera = &cameras[index & 7];
}
static _Alignas(16) StudioLight studio_light;
WEAK void *x1_xglStudioGetLight2(void) {
    standin_hit("x1_xglStudioGetLight2");
    return &studio_light;
}

/* The locators of the map's .id data (main/Undulate.c): one locator, number 5 of group 3. */
static LayoutHeader locator = {{10.0f, 20.0f, 30.0f, 1.5707964f}};
WEAK LayoutHeader *x1_UnduDataGetHeader(int map_index, unsigned int unit_index) {
    standin_hit("x1_UnduDataGetHeader");
    return map_index == 0x200 + 3 && unit_index == 0x8000 + 5 ? &locator : 0;
}

/* The spline functions of main/spl.c. */
static struct {
    void *spline;
    int order;
    float *points;
    int point_count;
    unsigned int component_count;
} spline_init;
WEAK void x1_SPL_init2(void *spline, int order, float *control_points, int point_count, unsigned int component_count) {
    standin_hit("x1_SPL_init2");
    spline_init.spline = spline;
    spline_init.order = order;
    spline_init.points = control_points;
    spline_init.point_count = point_count;
    spline_init.component_count = component_count;
}
WEAK void x1_SPL_getValueXYZ(float *destination, void *spline, float frame) {
    (void)spline;
    standin_hit("x1_SPL_getValueXYZ");
    destination[0] = frame;
    destination[1] = frame * 2.0f;
    destination[2] = frame * 3.0f;
}

/*
 * The window toolkit (main/twsys_init.c and its neighbours). Scripts hold references to
 * windows and menus, so the pool lies in the game's range, as the real one does.
 */
#define WINDOW_COUNT 16
typedef union ToolkitSlot {
    TComponent window;
    TMenu menu;
} ToolkitSlot;
static ToolkitSlot *window_pool;
static int windows_made;
static char printed[512];
static int printed_length;
static int print_calls;
static char menu_text[512];

static ToolkitSlot *toolkit_slot(void) {
    ToolkitSlot *slot;

    if (!window_pool || !x1_script_ptr_ok(window_pool, sizeof(ToolkitSlot)))
        window_pool = x1_script_record_alloc(WINDOW_COUNT * sizeof(ToolkitSlot), "test window pool");
    if (!window_pool)
        return 0;
    slot = &window_pool[windows_made++ % WINDOW_COUNT];
    memset(slot, 0, sizeof(*slot));
    return slot;
}
WEAK TComponent *x1_TWIN_create2(int index) {
    (void)index;
    standin_hit("x1_TWIN_create2");
    return &toolkit_slot()->window;
}
WEAK TComponent *x1_TMENU_create(int slot) {
    (void)slot;
    standin_hit("x1_TMENU_create");
    return &toolkit_slot()->window;
}
WEAK TComponent *x1_TSLIDER_create(int slot) {
    (void)slot;
    return 0;
}
WEAK void x1_TWSYS_init(void) {
    windows_made = 0;
}
WEAK void x1_MSG_print2(struct TComponent *window, const char *text, int length) {
    (void)window;
    standin_hit("x1_MSG_print2");
    if (length < 0)
        length = (int)strlen(text);
    if (length > (int)sizeof(printed) - 1)
        length = sizeof(printed) - 1;
    memcpy(printed, text, length);
    printed[length] = 0;
    printed_length = length;
    print_calls++;
}
WEAK void x1_TMENU_addItem(TMenu *menu, const char *text) {
    (void)menu;
    standin_hit("x1_TMENU_addItem");
    snprintf(menu_text, sizeof(menu_text), "%s", text);
}
WEAK void x1_TMENU_setItem(TMenu *menu, int index, const char *text) {
    (void)menu;
    (void)index;
    (void)text;
}
WEAK void x1_TMENU_addQuery(TMenu *menu, const char *text) {
    (void)menu;
    standin_hit("x1_TMENU_addQuery");
    snprintf(menu_text, sizeof(menu_text), "%s", text);
}

/*
 * The task scheduler of main/xgl_task.c: a pool of 0x80-byte slots, the active tasks as a
 * list, each task's callback run once per pass. A callback may remove its own task.
 */
#define TASK_COUNT 16
#define TASK_SLOT_SIZE 0x80
static XglTaskScheduler scheduler;
static _Alignas(16) unsigned char task_pool[TASK_COUNT][TASK_SLOT_SIZE];
static unsigned char task_used[TASK_COUNT];

WEAK XglTaskPrefix *x1_xglTaskEntryNext(XglTaskScheduler *owner, int (*callback)(XglTaskPrefix *task),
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

WEAK int x1_xglTaskRemove(XglTaskPrefix *task) {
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
/* The different texts that were reported, with their numbers. */
#define REPORT_TEXTS 32
static struct {
    char text[200];
    unsigned int count;
} report_texts[REPORT_TEXTS];
static int report_text_count;

static bool on_assert(void *user, int kind, const char *file, int line, const char *text) {
    int index;

    (void)user;
    (void)file;
    (void)line;
    if (kind >= 0 && kind < 3)
        reports[kind]++;
    snprintf(last_report, sizeof(last_report), "%s", text);
    for (index = 0; index < report_text_count; index++) {
        if (strncmp(report_texts[index].text, text, sizeof(report_texts[index].text) - 1) == 0)
            break;
    }
    if (index < REPORT_TEXTS) {
        if (index == report_text_count)
            snprintf(report_texts[report_text_count++].text, sizeof(report_texts[0].text), "%s", text);
        report_texts[index].count++;
    }
    return true;
}

static void print_reports(const char *title) {
    printf("%s: %d different reports\n", title, report_text_count);
    for (int index = 0; index < report_text_count; index++)
        printf("  x%u %s\n", report_texts[index].count, report_texts[index].text);
    memset(report_texts, 0, sizeof(report_texts));
    report_text_count = 0;
}

/* ---- The native table ---- */
void x1_Java_xeno_vm_System_arraycopy__Ljava_lang_Object_ILjava_lang_Object_II(JThread *thread, VMSlot *arguments,
                                                                               VMSlot *result);
void x1_Java_xeno_vm_System_sleep__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_vm_System_println__Ljava_lang_String_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_vm_System_waitFor__Ljava_lang_Object_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_vm_System_methodSignal__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_vm_Thread_create__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_vm_Thread_setTarget__Ljava_lang_Object_Ljava_lang_String_(JThread *thread, VMSlot *arguments,
                                                                            VMSlot *result);
void x1_Java_xeno_vm_Thread_start__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_vm_Thread_stop__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_vm_Math_random__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_vm_Math_atan2__FF(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_vm_Math_cos__F(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_vm_Math_sin__F(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Format_floatToIntBits__F(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Format_intBitsToFloat__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Format_toInt__Ljava_lang_String_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Format_toString__C(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Format_toString__F(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Format_toString__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Format_toString__Z(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Input_create__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Input_getButton__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Input_getEdge__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Input_getRepeat__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Toolkit_getPeer__Ljava_lang_Object_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Toolkit_call__Ljava_lang_Object_Ljava_lang_String_(JThread *thread, VMSlot *arguments,
                                                                          VMSlot *result);
void x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_String_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_Ljava_lang_Object_I(JThread *thread, VMSlot *arguments,
                                                                                   VMSlot *result);
void x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_II(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Toolkit_peerSetGroup__II(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Scene_start__ILjava_lang_Object_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Scene_stop__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_start__ILjava_lang_Object_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_stop__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_play__Ljava_lang_String_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_setPartsLast__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_setPartsLastReset__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_setColor__FFF(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_setFade__IIFFF(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_setEventFade__IFFFIFFF(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_setFrameRender__II(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_setFadeCancel__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_setVisible__IZ(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_setCFBG__II_F(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_setEffectRender__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_renderCommand__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_setBgColor__FFF(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_setBgClip__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Stage_clrBackBuffer__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Sound_sequencePlay__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Sound_sequencePlay__II(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Sound_sequenceStop__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Sound_sequenceStop__II(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Sound_effectPlay__III(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Sound_effectStop__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Sound_streamPlay__IIII(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Window_getSignal__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Window_signal__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Window_clear__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Window_close__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Window_waitkey__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Window_wait__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Window_create__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Window_setSize__II(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Window_setLocation__II(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Window_print__Ljava_lang_String_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Window_print__aLjava_lang_String_I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Window_setName__Ljava_lang_String_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Window_closeWaitKey__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Menu_addQuery__Ljava_lang_String_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Menu_addQuery__aLjava_lang_String_I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Menu_addItem__Ljava_lang_String_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Menu_create__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Menu_getSelected__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Menu_setLocation__II(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Menu_setVisible__Z(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Menu_setCursor__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Light_setColor__FFF(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Light_setDirection__FFF(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Light_setDirection2__FFF(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Light_setGlobalPointLightCol__IFFF(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Light_setGlobalPointLightPos__IFFF(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Light_setGlobalPointLightReset__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Spline_create__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Spline_setCtrlVertex__aFIII(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Spline_getValue__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Layout_set__Ljava_lang_Object_I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Layout_getManager__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_PlayControl_create__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_PlayControl_getSignal__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_PlayControl_signal__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_PlayControl_init__II(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_PlayControl_init__IIIIF(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_PlayControl_loadCamera__Ljava_lang_Object_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_PlayControl_loadTimeChart__Ljava_lang_Object_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_PlayControl_start__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_PlayControl_stop__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_PlayControl_setObserver__IILjava_lang_Object_Ljava_lang_String_(JThread *thread, VMSlot *arguments,
                                                                                  VMSlot *result);
void x1_Java_xeno_PlayControl_setObserver__ILjava_lang_String_Ljava_lang_Object_Ljava_lang_String_(JThread *thread,
                                                                                                   VMSlot *arguments,
                                                                                                   VMSlot *result);
void x1_Java_xeno_PlayControl_getParams__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_call__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_disp__Z(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_setScale__FFF(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_getScale__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_getTranslate__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_setTranslate__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_getRotate__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_setRotate__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_setCaster__Lxeno_Chr_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_setTarget__Lxeno_Chr_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_setCaster__Lxeno_Unit_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_setTarget__Lxeno_Unit_(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_setTransOffset__FFF(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_getForceLoop__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_setForceLoop__Z(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_getClip__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_setClip__Z(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_clearEffect__(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_setMotion__Z(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_Effect_noAttach__Z(JThread *thread, VMSlot *arguments, VMSlot *result);

static int jump_requests;
static int jump_destination;
static int machine_resets;
static ScriptDbEntry *start_event(const char *path);
static void drain_trace(void);
static unsigned int second_first;

/* What scriptReset_jump of main/runtime.c does to the machine: the reset and the start of
 * the destination. It runs when no script call is on the stack. */
static void jump_reset(void) {
    drain_trace();
    machine_resets++;
    x1_SCRIPT_reset();
    second_first = x1_script_trace_total();
    if (jump_destination == 1010)
        start_event(SECOND_PATH);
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

/* The table that main/script.c registers at SCRIPT_init, with the name and the row layout of
 * the game's own table in main/runtime.c. */
VMNativeBinding x1_default_native[] = {
    {"Java_xeno_util_Runtime_jumpEvent__I", (void (*)())native_jumpEvent},
    {"Java_xeno_vm_System_arraycopy__Ljava_lang_Object_ILjava_lang_Object_II",
     (void (*)())x1_Java_xeno_vm_System_arraycopy__Ljava_lang_Object_ILjava_lang_Object_II},
    {"Java_xeno_vm_System_sleep__I", (void (*)())x1_Java_xeno_vm_System_sleep__I},
    {"Java_xeno_vm_System_println__Ljava_lang_String_", (void (*)())x1_Java_xeno_vm_System_println__Ljava_lang_String_},
    {"Java_xeno_vm_System_waitFor__Ljava_lang_Object_", (void (*)())x1_Java_xeno_vm_System_waitFor__Ljava_lang_Object_},
    {"Java_xeno_vm_System_methodSignal__I", (void (*)())x1_Java_xeno_vm_System_methodSignal__I},
    {"Java_xeno_vm_Thread_create__", (void (*)())x1_Java_xeno_vm_Thread_create__},
    {"Java_xeno_vm_Thread_setTarget__Ljava_lang_Object_Ljava_lang_String_",
     (void (*)())x1_Java_xeno_vm_Thread_setTarget__Ljava_lang_Object_Ljava_lang_String_},
    {"Java_xeno_vm_Thread_start__", (void (*)())x1_Java_xeno_vm_Thread_start__},
    {"Java_xeno_vm_Thread_stop__", (void (*)())x1_Java_xeno_vm_Thread_stop__},
    {"Java_xeno_vm_Math_random__", (void (*)())x1_Java_xeno_vm_Math_random__},
    {"Java_xeno_vm_Math_atan2__FF", (void (*)())x1_Java_xeno_vm_Math_atan2__FF},
    {"Java_xeno_vm_Math_cos__F", (void (*)())x1_Java_xeno_vm_Math_cos__F},
    {"Java_xeno_vm_Math_sin__F", (void (*)())x1_Java_xeno_vm_Math_sin__F},
    {"Java_xeno_util_Format_floatToIntBits__F", (void (*)())x1_Java_xeno_util_Format_floatToIntBits__F},
    {"Java_xeno_util_Format_intBitsToFloat__I", (void (*)())x1_Java_xeno_util_Format_intBitsToFloat__I},
    {"Java_xeno_util_Format_toInt__Ljava_lang_String_", (void (*)())x1_Java_xeno_util_Format_toInt__Ljava_lang_String_},
    {"Java_xeno_util_Format_toString__C", (void (*)())x1_Java_xeno_util_Format_toString__C},
    {"Java_xeno_util_Format_toString__F", (void (*)())x1_Java_xeno_util_Format_toString__F},
    {"Java_xeno_util_Format_toString__I", (void (*)())x1_Java_xeno_util_Format_toString__I},
    {"Java_xeno_util_Format_toString__Z", (void (*)())x1_Java_xeno_util_Format_toString__Z},
    {"Java_xeno_util_Input_create__I", (void (*)())x1_Java_xeno_util_Input_create__I},
    {"Java_xeno_util_Input_getButton__", (void (*)())x1_Java_xeno_util_Input_getButton__},
    {"Java_xeno_util_Input_getEdge__", (void (*)())x1_Java_xeno_util_Input_getEdge__},
    {"Java_xeno_util_Input_getRepeat__", (void (*)())x1_Java_xeno_util_Input_getRepeat__},
    {"Java_xeno_util_Toolkit_getPeer__Ljava_lang_Object_",
     (void (*)())x1_Java_xeno_util_Toolkit_getPeer__Ljava_lang_Object_},
    {"Java_xeno_util_Toolkit_call__Ljava_lang_Object_Ljava_lang_String_",
     (void (*)())x1_Java_xeno_util_Toolkit_call__Ljava_lang_Object_Ljava_lang_String_},
    {"Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_I",
     (void (*)())x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_I},
    {"Java_xeno_util_Toolkit_loadResource__Ljava_lang_String_",
     (void (*)())x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_String_},
    {"Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_Ljava_lang_Object_I",
     (void (*)())x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_Ljava_lang_Object_I},
    {"Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_II",
     (void (*)())x1_Java_xeno_util_Toolkit_loadResource__Ljava_lang_Object_II},
    {"Java_xeno_util_Toolkit_peerSetGroup__II", (void (*)())x1_Java_xeno_util_Toolkit_peerSetGroup__II},
    {"Java_xeno_Scene_start__ILjava_lang_Object_", (void (*)())x1_Java_xeno_Scene_start__ILjava_lang_Object_},
    {"Java_xeno_Scene_stop__", (void (*)())x1_Java_xeno_Scene_stop__},
    {"Java_xeno_Stage_start__ILjava_lang_Object_", (void (*)())x1_Java_xeno_Stage_start__ILjava_lang_Object_},
    {"Java_xeno_Stage_stop__", (void (*)())x1_Java_xeno_Stage_stop__},
    {"Java_xeno_Stage_play__Ljava_lang_String_", (void (*)())x1_Java_xeno_Stage_play__Ljava_lang_String_},
    {"Java_xeno_Stage_setPartsLast__I", (void (*)())x1_Java_xeno_Stage_setPartsLast__I},
    {"Java_xeno_Stage_setPartsLastReset__", (void (*)())x1_Java_xeno_Stage_setPartsLastReset__},
    {"Java_xeno_Stage_setColor__FFF", (void (*)())x1_Java_xeno_Stage_setColor__FFF},
    {"Java_xeno_Stage_setFade__IIFFF", (void (*)())x1_Java_xeno_Stage_setFade__IIFFF},
    {"Java_xeno_Stage_setEventFade__IFFFIFFF", (void (*)())x1_Java_xeno_Stage_setEventFade__IFFFIFFF},
    {"Java_xeno_Stage_setFrameRender__II", (void (*)())x1_Java_xeno_Stage_setFrameRender__II},
    {"Java_xeno_Stage_setFadeCancel__I", (void (*)())x1_Java_xeno_Stage_setFadeCancel__I},
    {"Java_xeno_Stage_setVisible__IZ", (void (*)())x1_Java_xeno_Stage_setVisible__IZ},
    {"Java_xeno_Stage_setCFBG__II_F", (void (*)())x1_Java_xeno_Stage_setCFBG__II_F},
    {"Java_xeno_Stage_setEffectRender__I", (void (*)())x1_Java_xeno_Stage_setEffectRender__I},
    {"Java_xeno_Stage_renderCommand__I", (void (*)())x1_Java_xeno_Stage_renderCommand__I},
    {"Java_xeno_Stage_setBgColor__FFF", (void (*)())x1_Java_xeno_Stage_setBgColor__FFF},
    {"Java_xeno_Stage_setBgClip__I", (void (*)())x1_Java_xeno_Stage_setBgClip__I},
    {"Java_xeno_Stage_clrBackBuffer__", (void (*)())x1_Java_xeno_Stage_clrBackBuffer__},
    {"Java_xeno_Sound_sequencePlay__I", (void (*)())x1_Java_xeno_Sound_sequencePlay__I},
    {"Java_xeno_Sound_sequencePlay__II", (void (*)())x1_Java_xeno_Sound_sequencePlay__II},
    {"Java_xeno_Sound_sequenceStop__I", (void (*)())x1_Java_xeno_Sound_sequenceStop__I},
    {"Java_xeno_Sound_sequenceStop__II", (void (*)())x1_Java_xeno_Sound_sequenceStop__II},
    {"Java_xeno_Sound_effectPlay__III", (void (*)())x1_Java_xeno_Sound_effectPlay__III},
    {"Java_xeno_Sound_effectStop__I", (void (*)())x1_Java_xeno_Sound_effectStop__I},
    {"Java_xeno_Sound_streamPlay__IIII", (void (*)())x1_Java_xeno_Sound_streamPlay__IIII},
    {"Java_xeno_util_Window_getSignal__", (void (*)())x1_Java_xeno_util_Window_getSignal__},
    {"Java_xeno_util_Window_signal__I", (void (*)())x1_Java_xeno_util_Window_signal__I},
    {"Java_xeno_util_Window_clear__", (void (*)())x1_Java_xeno_util_Window_clear__},
    {"Java_xeno_util_Window_close__", (void (*)())x1_Java_xeno_util_Window_close__},
    {"Java_xeno_util_Window_waitkey__I", (void (*)())x1_Java_xeno_util_Window_waitkey__I},
    {"Java_xeno_util_Window_wait__I", (void (*)())x1_Java_xeno_util_Window_wait__I},
    {"Java_xeno_util_Window_create__I", (void (*)())x1_Java_xeno_util_Window_create__I},
    {"Java_xeno_util_Window_setSize__II", (void (*)())x1_Java_xeno_util_Window_setSize__II},
    {"Java_xeno_util_Window_setLocation__II", (void (*)())x1_Java_xeno_util_Window_setLocation__II},
    {"Java_xeno_util_Window_print__Ljava_lang_String_", (void (*)())x1_Java_xeno_util_Window_print__Ljava_lang_String_},
    {"Java_xeno_util_Window_print__aLjava_lang_String_I",
     (void (*)())x1_Java_xeno_util_Window_print__aLjava_lang_String_I},
    {"Java_xeno_util_Window_setName__Ljava_lang_String_",
     (void (*)())x1_Java_xeno_util_Window_setName__Ljava_lang_String_},
    {"Java_xeno_util_Window_closeWaitKey__", (void (*)())x1_Java_xeno_util_Window_closeWaitKey__},
    {"Java_xeno_util_Menu_addQuery__Ljava_lang_String_",
     (void (*)())x1_Java_xeno_util_Menu_addQuery__Ljava_lang_String_},
    {"Java_xeno_util_Menu_addQuery__aLjava_lang_String_I",
     (void (*)())x1_Java_xeno_util_Menu_addQuery__aLjava_lang_String_I},
    {"Java_xeno_util_Menu_addItem__Ljava_lang_String_", (void (*)())x1_Java_xeno_util_Menu_addItem__Ljava_lang_String_},
    {"Java_xeno_util_Menu_create__", (void (*)())x1_Java_xeno_util_Menu_create__},
    {"Java_xeno_util_Menu_getSelected__", (void (*)())x1_Java_xeno_util_Menu_getSelected__},
    {"Java_xeno_util_Menu_setLocation__II", (void (*)())x1_Java_xeno_util_Menu_setLocation__II},
    {"Java_xeno_util_Menu_setVisible__Z", (void (*)())x1_Java_xeno_util_Menu_setVisible__Z},
    {"Java_xeno_util_Menu_setCursor__I", (void (*)())x1_Java_xeno_util_Menu_setCursor__I},
    {"Java_xeno_Light_setColor__FFF", (void (*)())x1_Java_xeno_Light_setColor__FFF},
    {"Java_xeno_Light_setDirection__FFF", (void (*)())x1_Java_xeno_Light_setDirection__FFF},
    {"Java_xeno_Light_setDirection2__FFF", (void (*)())x1_Java_xeno_Light_setDirection2__FFF},
    {"Java_xeno_Light_setGlobalPointLightCol__IFFF", (void (*)())x1_Java_xeno_Light_setGlobalPointLightCol__IFFF},
    {"Java_xeno_Light_setGlobalPointLightPos__IFFF", (void (*)())x1_Java_xeno_Light_setGlobalPointLightPos__IFFF},
    {"Java_xeno_Light_setGlobalPointLightReset__", (void (*)())x1_Java_xeno_Light_setGlobalPointLightReset__},
    {"Java_xeno_util_Spline_create__", (void (*)())x1_Java_xeno_util_Spline_create__},
    {"Java_xeno_util_Spline_setCtrlVertex__aFIII", (void (*)())x1_Java_xeno_util_Spline_setCtrlVertex__aFIII},
    {"Java_xeno_util_Spline_getValue__I", (void (*)())x1_Java_xeno_util_Spline_getValue__I},
    {"Java_xeno_util_Layout_set__Ljava_lang_Object_I", (void (*)())x1_Java_xeno_util_Layout_set__Ljava_lang_Object_I},
    {"Java_xeno_util_Layout_getManager__I", (void (*)())x1_Java_xeno_util_Layout_getManager__I},
    {"Java_xeno_PlayControl_create__", (void (*)())x1_Java_xeno_PlayControl_create__},
    {"Java_xeno_PlayControl_getSignal__", (void (*)())x1_Java_xeno_PlayControl_getSignal__},
    {"Java_xeno_PlayControl_signal__I", (void (*)())x1_Java_xeno_PlayControl_signal__I},
    {"Java_xeno_PlayControl_init__II", (void (*)())x1_Java_xeno_PlayControl_init__II},
    {"Java_xeno_PlayControl_init__IIIIF", (void (*)())x1_Java_xeno_PlayControl_init__IIIIF},
    {"Java_xeno_PlayControl_loadCamera__Ljava_lang_Object_",
     (void (*)())x1_Java_xeno_PlayControl_loadCamera__Ljava_lang_Object_},
    {"Java_xeno_PlayControl_loadTimeChart__Ljava_lang_Object_",
     (void (*)())x1_Java_xeno_PlayControl_loadTimeChart__Ljava_lang_Object_},
    {"Java_xeno_PlayControl_start__", (void (*)())x1_Java_xeno_PlayControl_start__},
    {"Java_xeno_PlayControl_stop__", (void (*)())x1_Java_xeno_PlayControl_stop__},
    {"Java_xeno_PlayControl_setObserver__IILjava_lang_Object_Ljava_lang_String_",
     (void (*)())x1_Java_xeno_PlayControl_setObserver__IILjava_lang_Object_Ljava_lang_String_},
    {"Java_xeno_PlayControl_setObserver__ILjava_lang_String_Ljava_lang_Object_Ljava_lang_String_",
     (void (*)())x1_Java_xeno_PlayControl_setObserver__ILjava_lang_String_Ljava_lang_Object_Ljava_lang_String_},
    {"Java_xeno_PlayControl_getParams__", (void (*)())x1_Java_xeno_PlayControl_getParams__},
    {"Java_xeno_Effect_call__I", (void (*)())x1_Java_xeno_Effect_call__I},
    {"Java_xeno_Effect_disp__Z", (void (*)())x1_Java_xeno_Effect_disp__Z},
    {"Java_xeno_Effect_setScale__FFF", (void (*)())x1_Java_xeno_Effect_setScale__FFF},
    {"Java_xeno_Effect_getScale__", (void (*)())x1_Java_xeno_Effect_getScale__},
    {"Java_xeno_Effect_getTranslate__", (void (*)())x1_Java_xeno_Effect_getTranslate__},
    {"Java_xeno_Effect_setTranslate__", (void (*)())x1_Java_xeno_Effect_setTranslate__},
    {"Java_xeno_Effect_getRotate__", (void (*)())x1_Java_xeno_Effect_getRotate__},
    {"Java_xeno_Effect_setRotate__", (void (*)())x1_Java_xeno_Effect_setRotate__},
    {"Java_xeno_Effect_setCaster__Lxeno_Chr_", (void (*)())x1_Java_xeno_Effect_setCaster__Lxeno_Chr_},
    {"Java_xeno_Effect_setTarget__Lxeno_Chr_", (void (*)())x1_Java_xeno_Effect_setTarget__Lxeno_Chr_},
    {"Java_xeno_Effect_setCaster__Lxeno_Unit_", (void (*)())x1_Java_xeno_Effect_setCaster__Lxeno_Unit_},
    {"Java_xeno_Effect_setTarget__Lxeno_Unit_", (void (*)())x1_Java_xeno_Effect_setTarget__Lxeno_Unit_},
    {"Java_xeno_Effect_setTransOffset__FFF", (void (*)())x1_Java_xeno_Effect_setTransOffset__FFF},
    {"Java_xeno_Effect_getForceLoop__", (void (*)())x1_Java_xeno_Effect_getForceLoop__},
    {"Java_xeno_Effect_setForceLoop__Z", (void (*)())x1_Java_xeno_Effect_setForceLoop__Z},
    {"Java_xeno_Effect_getClip__", (void (*)())x1_Java_xeno_Effect_getClip__},
    {"Java_xeno_Effect_setClip__Z", (void (*)())x1_Java_xeno_Effect_setClip__Z},
    {"Java_xeno_Effect_clearEffect__", (void (*)())x1_Java_xeno_Effect_clearEffect__},
    {"Java_xeno_Effect_setMotion__Z", (void (*)())x1_Java_xeno_Effect_setMotion__Z},
    {"Java_xeno_Effect_noAttach__Z", (void (*)())x1_Java_xeno_Effect_noAttach__Z},
    {0, 0},
};

/*
 * A hook behind the trace. It runs a bound native itself, so that the stand-ins know which
 * native reached them, and looks at what the native returned: an object has to be null or
 * lie in live memory of the game's range.
 */
static int calls_this_frame;
static int runaway_threads;
static unsigned int results_checked;
static unsigned int results_outside;
static char outside_native[128];

static int test_hook(JThread *thread, JavaMethod *method, VMSlot *arguments, VMSlot *result, int bound) {
    char name[160];
    VMNativeFunction function;
    const char *descriptor = method->descriptor != 0 ? method->descriptor->bytes : "";
    const char *returns = strchr(descriptor, ')');

    if (++calls_this_frame > CALLS_PER_FRAME_LIMIT) {
        runaway_threads++;
        x1_JTHREAD_fault(thread, "more than %d native calls in one frame", CALLS_PER_FRAME_LIMIT);
        return 1;
    }
    if (!bound || !x1_nativeMethodName(method, name, sizeof(name)))
        return 0;
    function = x1_findNativeMethod(name);
    if (!function)
        return 0;
    snprintf(current_native, sizeof(current_native), "%s", name);
    function(thread, arguments, result);
    current_native[0] = 0;
    /* A native that suspended its thread has no result yet. */
    if (returns && (returns[1] == 'L' || returns[1] == '[') && result && !(thread->flags & JTHREAD_FLAGS_BUSY)) {
        void *pointer;
        int status = x1_script_ref_check(x1_slotRef(result), 1, &pointer);

        results_checked++;
        if (status != X1_SCRIPT_REF_OK && status != X1_SCRIPT_REF_NULL) {
            results_outside++;
            snprintf(outside_native, sizeof(outside_native), "%s", name);
        }
    }
    return 1;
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

/* ---- Frames ---- */
static int frames_run;

/* One frame in the order of the game's event mode. */
static void run_frame(void) {
    calls_this_frame = 0;
    x1_SCRIPT_update();
    drain_trace();
    run_tasks();
    drain_trace();
    x1_xglSleep();
    frames_run++;
}

/* Starts an event the way the keyword "script" of a scene's resource script does. */
static ScriptDbEntry *start_event(const char *path) {
    ScriptDbEntry *entry;

    x1_SCRIPT_load2(path);
    entry = x1_SCRIPT_exec2();
    drain_trace();
    return entry;
}

/* The first logged call of a native from serial `from` on, or null. */
static const X1ScriptTraceEntry *first_call(const char *binding, unsigned int from) {
    for (unsigned int serial = from; serial < logged && serial < LOG_MAX; serial++) {
        if (strcmp(trace_log[serial].binding, binding) == 0)
            return &trace_log[serial];
    }
    return 0;
}

/* The classes of the sixteen native files. */
static const char *const owned_classes[] = {
    "xeno/vm/System",   "xeno/vm/Thread",    "xeno/vm/Math",     "xeno/util/Format",
    "xeno/util/Input",  "xeno/util/Toolkit", "xeno/Scene",       "xeno/Stage",
    "xeno/Sound",       "xeno/util/Window",  "xeno/util/Menu",   "xeno/Light",
    "xeno/util/Spline", "xeno/util/Layout",  "xeno/PlayControl", "xeno/Effect",
};
#define OWNED_CLASS_COUNT ((int)(sizeof(owned_classes) / sizeof(owned_classes[0])))

static int owned_class(const char *class_name) {
    for (int i = 0; i < OWNED_CLASS_COUNT; i++) {
        if (strcmp(owned_classes[i], class_name) == 0)
            return 1;
    }
    return 0;
}

/*
 * The natives that a script called from serial `from` on, by class: for a class of this
 * test each native with its number of calls and the stand-ins that it reached, for the other
 * classes the names only. Returns the number of calls of owned classes that were not bound.
 */
static unsigned int print_summary(unsigned int from) {
    static char done[LOG_MAX];
    unsigned int unbound_owned = 0;

    memset(done, 0, sizeof(done));
    for (unsigned int first = from; first < logged && first < LOG_MAX; first++) {
        const char *class_name = trace_log[first].class_name;
        int owned = owned_class(class_name);
        unsigned int total = 0;

        if (done[first])
            continue;
        for (unsigned int serial = first; serial < logged && serial < LOG_MAX; serial++)
            total += strcmp(trace_log[serial].class_name, class_name) == 0;
        printf("  %s, %u calls%s\n", class_name, total, owned ? "" : " (class of another task, not bound here)");
        for (unsigned int serial = first; serial < logged && serial < LOG_MAX; serial++) {
            unsigned int count = 0;
            int reached = 0;

            if (done[serial] || strcmp(trace_log[serial].class_name, class_name) != 0)
                continue;
            for (unsigned int other = serial; other < logged && other < LOG_MAX; other++) {
                if (!done[other] && strcmp(trace_log[other].binding, trace_log[serial].binding) == 0) {
                    done[other] = 1;
                    count++;
                }
            }
            if (owned && !trace_log[serial].bound)
                unbound_owned += count;
            printf("    %s%s x%u", trace_log[serial].method_name, trace_log[serial].descriptor, count);
            if (!owned) {
                printf("\n");
                continue;
            }
            for (int i = 0; i < hit_count; i++) {
                if (strcmp(hits[i].native, trace_log[serial].binding) == 0)
                    printf("%s %s x%u", reached++ ? "," : ": reached stand-in", hits[i].standin, hits[i].calls);
            }
            printf("%s\n", !trace_log[serial].bound ? ": NOT BOUND" : reached ? "" : ": real body, no stand-in");
        }
    }
    return unbound_owned;
}

/* Functions of the ported files that no shared header declares. */
int x1_SCRIPT_methodClearGet(void);
int x1_SCRIPT_getFadeTime(void);
void x1_xglSoundInitial(void);

/* ---- Calls of single natives through the machine ---- */
static JThread *caller;

static JavaClass *class_named(const char *name) {
    return x1_loadClass(x1_loadConstString(name, -1), 0);
}

/* The native method of a library class by its name and the parameter part of its descriptor
 * (the part that also selects the native's function), or null with a failed check. */
static JavaMethod *native_method(const char *class_name, const char *name, const char *descriptor) {
    JavaClass *clazz = class_named(class_name);
    JavaMethod *method = 0;
    size_t parameters =
        strchr(descriptor, ')') ? (size_t)(strchr(descriptor, ')') - descriptor) + 1 : strlen(descriptor);

    for (int index = 0; clazz && !method && index < clazz->methodCount; index++) {
        JavaMethod *candidate = &clazz->methods[index];

        if (candidate->name && candidate->descriptor && strcmp(candidate->name->bytes, name) == 0 &&
            strncmp(candidate->descriptor->bytes, descriptor, parameters) == 0)
            method = candidate;
    }
    if (!method || !(method->accessFlags & JVM_ACC_NATIVE)) {
        failures++;
        printf("FAILED: %s.%s%s is not a native method of the library\n", class_name, name, descriptor);
        return 0;
    }
    return method;
}

/* Calls a native the way the interpreter does: the arguments and the result share their
 * slots. Returns the first slot after the call. */
static VMSlot slots[16];
static VMSlot call_on(JThread *thread, const char *class_name, const char *name, const char *descriptor) {
    JavaMethod *method = native_method(class_name, name, descriptor);
    VMSlot none;

    none.i = 0;
    if (!method)
        return none;
    checks++;
    x1_callNativeMethod(thread, method, slots, slots);
    drain_trace();
    return slots[0];
}
static VMSlot call(const char *class_name, const char *name, const char *descriptor) {
    return call_on(caller, class_name, name, descriptor);
}

static void set_int(int index, int value) {
    slots[index].i = value;
}
static void set_float(int index, float value) {
    slots[index].f = value;
}
static void set_ref(int index, const void *pointer) {
    x1_slotSetPtr(&slots[index], pointer);
}

/* A new java.lang.String as an argument. */
static void set_string(int index, const char *text) {
    set_ref(index, x1_JNI_newStringUTF(text, -1));
}

/* The text of a String result. */
static const char *string_text(zref string) {
    static char text[256];

    if (x1_JNI_getStringUTF(string, text, sizeof(text)) < 0)
        return "<no string>";
    return text;
}

static VMSlot *field_of(SceneObject object, JavaClass *clazz, const char *name) {
    return x1_XTK_field(object, clazz, name);
}

static void test_system(void) {
    JThread *thread = x1_JNI_createThread(JTHREAD_KIND_DEFAULT, 4, 64);
    unsigned int faults = x1_script_fault_count();
    X1ScriptSlotInfo slot;

    CHECK(thread != 0);
    if (!thread)
        return;
    x1_JNI_initThread(thread);
    /* println shows nothing: plain text, a register marker, a marker that is not closed and
     * a slash without a bracket all come back. */
    set_string(0, "plain text");
    call("xeno/vm/System", "println", "(Ljava/lang/String;)V");
    set_string(0, "value /[#3] and /[$name] end");
    call("xeno/vm/System", "println", "(Ljava/lang/String;)V");
    set_string(0, "open /[#3");
    call("xeno/vm/System", "println", "(Ljava/lang/String;)V");
    set_string(0, "a/b");
    call("xeno/vm/System", "println", "(Ljava/lang/String;)V");
    CHECK_INT(x1_script_fault_count(), faults);
    /* A null string is reported and comes back too. */
    set_int(0, 0);
    call("xeno/vm/System", "println", "(Ljava/lang/String;)V");
    CHECK_INT(x1_script_fault_count(), faults + 1);

    /* sleep suspends the calling thread for a number of frames. */
    set_int(0, 5);
    call_on(thread, "xeno/vm/System", "sleep", "(I)V");
    CHECK(thread->flags & JTHREAD_FLAG_CALL_RUNNING);
    CHECK_INT(thread->wait_kind, JTHREAD_WAIT_FRAMES);
    CHECK_INT(thread->wait_parameter, 5);
    CHECK_INT(thread->wait_target.elapsed_frames, 0);
    /* While a call is running on the thread, a second sleep changes nothing. */
    set_int(0, 9);
    call_on(thread, "xeno/vm/System", "sleep", "(I)V");
    CHECK_INT(thread->wait_parameter, 5);
    x1_JNI_initThread(thread);
    set_int(0, -3);
    call_on(thread, "xeno/vm/System", "sleep", "(I)V");
    CHECK_INT(thread->wait_parameter, 0);
    x1_JNI_initThread(thread);

    /* methodSignal: zero does nothing, another value raises the script's sequence reset.
     * The scene may have raised it already. */
    {
        int raised = x1_SCRIPT_methodClearGet();

        set_int(0, 0);
        call("xeno/vm/System", "methodSignal", "(I)V");
        CHECK_INT(x1_SCRIPT_methodClearGet(), raised);
    }
    set_int(0, 1);
    call("xeno/vm/System", "methodSignal", "(I)V");
    CHECK_INT(x1_SCRIPT_methodClearGet(), 1);

    /* waitFor: a window makes the thread wait for the component, the scene's own object
     * (neither a Chr nor a Stage) and null do not suspend. */
    {
        TComponent *window = x1_TWIN_create2(-1);

        x1_JNI_bindRecord(window, x1_classJava_xeno_util_Window);
        set_ref(0, window);
        call_on(thread, "xeno/vm/System", "waitFor", "(Ljava/lang/Object;)V");
        CHECK(thread->flags & JTHREAD_FLAG_CALL_RUNNING);
        CHECK_INT(thread->wait_kind, JTHREAD_WAIT_COMPONENT);
        CHECK(thread->wait_target.object == window);
        x1_JNI_initThread(thread);
        x1_SCRIPT_getSlot(0, &slot);
        set_ref(0, slot.thread ? slot.thread->object : 0);
        call_on(thread, "xeno/vm/System", "waitFor", "(Ljava/lang/Object;)V");
        CHECK(!(thread->flags & JTHREAD_FLAG_CALL_RUNNING));
        set_int(0, 0);
        call_on(thread, "xeno/vm/System", "waitFor", "(Ljava/lang/Object;)V");
        CHECK(!(thread->flags & JTHREAD_FLAG_CALL_RUNNING));
    }

    /* arraycopy: three ints from index 1 of one array to index 2 of another. */
    {
        VMArrayHeader *source = x1_newArray(x1_classInt, 6);
        VMArrayHeader *destination = x1_newArray(x1_classInt, 6);
        int *from = source ? zref_to_ptr(source->data) : 0;
        int *to = destination ? zref_to_ptr(destination->data) : 0;

        CHECK(from != 0 && to != 0);
        if (from && to) {
            for (int i = 0; i < 6; i++) {
                from[i] = 10 + i;
                to[i] = 0;
            }
            set_ref(0, source);
            set_int(1, 1);
            set_ref(2, destination);
            set_int(3, 2);
            set_int(4, 3);
            call("xeno/vm/System", "arraycopy", "(Ljava/lang/Object;ILjava/lang/Object;II)V");
            CHECK(to[0] == 0 && to[1] == 0 && to[2] == 11 && to[3] == 12 && to[4] == 13 && to[5] == 0);
            /* A copy that runs past the heap is left out with a report. */
            faults = x1_script_fault_count();
            set_ref(0, source);
            set_int(1, 1);
            set_ref(2, destination);
            set_int(3, 2);
            set_int(4, 0x4000000);
            call("xeno/vm/System", "arraycopy", "(Ljava/lang/Object;ILjava/lang/Object;II)V");
            CHECK(x1_script_fault_count() > faults);
            CHECK(to[2] == 11 && to[5] == 0);
        }
    }
}

static void test_thread(void) {
    X1ScriptSlotInfo slot;
    SceneObject scene;
    JThread *made;
    int threads = x1_JTHREAD_count(0);
    VMSlot result;

    x1_SCRIPT_getSlot(0, &slot);
    scene = slot.thread ? slot.thread->object : 0;
    CHECK(scene != 0);
    result = call("xeno/vm/Thread", "create", "()Lxeno/vm/Thread;");
    made = x1_JNI_objectFromRef(x1_slotRef(&result), sizeof(JThread));
    CHECK(made != 0 && x1_script_in_range(made));
    CHECK_INT(x1_JTHREAD_count(0), threads + 1);
    if (!made || !scene)
        return;
    CHECK_INT(made->kind, JTHREAD_KIND_DEFAULT);
    CHECK_INT(made->frame_limit, 4);
    CHECK_INT(made->stack_limit, 0x40);
    /* setTarget: the object, its method cleanup()V and the default hook. */
    set_ref(0, made);
    set_ref(1, scene);
    set_string(2, "cleanup");
    call("xeno/vm/Thread", "setTarget", "(Ljava/lang/Object;Ljava/lang/String;)V");
    CHECK(made->object == scene);
    CHECK(made->method != 0 && strcmp(((JavaMethod *)made->method)->name->bytes, "cleanup") == 0);
    CHECK(made->reset == x1_JTHREAD_default);
    /* A method that the class does not have gives a null method, which the hook passes over. */
    set_ref(0, made);
    set_ref(1, scene);
    set_string(2, "noSuchMethod");
    call("xeno/vm/Thread", "setTarget", "(Ljava/lang/Object;Ljava/lang/String;)V");
    CHECK(made->method == 0);
    set_ref(0, made);
    call("xeno/vm/Thread", "start", "()V");
    CHECK(made->flags & JTHREAD_FLAG_RUNNABLE);
    set_ref(0, made);
    call("xeno/vm/Thread", "stop", "()V");
    CHECK(!(made->flags & JTHREAD_FLAG_RUNNABLE));
    /* A null thread does nothing. */
    set_int(0, 0);
    call("xeno/vm/Thread", "start", "()V");
}

static void test_math(void) {
    VMSlot first, second;

    first = call("xeno/vm/Math", "random", "()I");
    second = call("xeno/vm/Math", "random", "()I");
    CHECK(first.i != second.i);
    set_float(0, 1.0f);
    set_float(1, 1.0f);
    CHECK_FLOAT(call("xeno/vm/Math", "atan2", "(FF)F").f, 0.7853982);
    set_float(0, 1.0f);
    set_float(1, 0.0f);
    CHECK_FLOAT(call("xeno/vm/Math", "atan2", "(FF)F").f, 1.5707964);
    /* The two are swapped in the original: cos gives the sine and sin the cosine. */
    set_float(0, 0.0f);
    CHECK_FLOAT(call("xeno/vm/Math", "cos", "(F)F").f, 0.0);
    set_float(0, 0.0f);
    CHECK_FLOAT(call("xeno/vm/Math", "sin", "(F)F").f, 1.0);
    set_float(0, 0.5f);
    CHECK_FLOAT(call("xeno/vm/Math", "cos", "(F)F").f, sin(0.5));
}

static void test_format(void) {
    VMSlot result;
    zref shared;

    set_float(0, 1.0f);
    CHECK_INT(call("xeno/util/Format", "floatToIntBits", "(F)I").i, 0x3F800000);
    set_int(0, 3);
    CHECK_FLOAT(call("xeno/util/Format", "intBitsToFloat", "(I)F").f, 3.0);
    set_int(0, -1234);
    result = call("xeno/util/Format", "toString", "(I)Ljava/lang/String;");
    shared = x1_slotRef(&result);
    CHECK(shared != 0 && x1_JNI_isInstanceOfRef(shared, x1_classString));
    CHECK(strcmp(string_text(shared), "-1234") == 0);
    set_float(0, 1.5f);
    result = call("xeno/util/Format", "toString", "(F)Ljava/lang/String;");
    CHECK_INT(x1_slotRef(&result), shared);
    CHECK(strcmp(string_text(shared), "1.500000") == 0);
    set_int(0, 1);
    result = call("xeno/util/Format", "toString", "(Z)Ljava/lang/String;");
    CHECK_INT(x1_slotRef(&result), shared);
    CHECK(strcmp(string_text(shared), "1") == 0);
    /* The char form makes a new String each time. */
    set_int(0, 65);
    result = call("xeno/util/Format", "toString", "(C)Ljava/lang/String;");
    CHECK(x1_slotRef(&result) != 0 && x1_slotRef(&result) != shared);
    CHECK(strcmp(string_text(x1_slotRef(&result)), "65") == 0);
    CHECK(strcmp(string_text(shared), "1") == 0);
    /* The value of the shared String is a byte array that bytecode can read. */
    {
        VMStringObject *string = x1_JNI_objectFromRef(shared, sizeof(VMStringObject));
        VMArrayHeader *value = string ? x1_JNI_objectFromRef(string->value, sizeof(VMArrayHeader)) : 0;

        CHECK(value != 0 && value->length == 1 && value->classPointer != 0);
        CHECK(value != 0 && x1_script_ref(value->data, 2) != 0);
    }
    /* toInt is empty: the slot keeps its argument. */
    set_string(0, "12");
    result = slots[0];
    CHECK_INT(call("xeno/util/Format", "toInt", "(Ljava/lang/String;)I").i, result.i);
}

static void test_input(void) {
    VMSlot result;
    SceneObject input;
    unsigned int faults;

    set_int(0, 1);
    result = call("xeno/util/Input", "create", "(I)Lxeno/util/Input;");
    input = x1_JNI_objectFromRef(x1_slotRef(&result), sizeof(ObjectHeader));
    CHECK(input != 0 && x1_JNI_isInstanceOf(input, x1_classJava_xeno_util_Input));
    if (!input)
        return;
    CHECK_INT(field_of(input, x1_classJava_xeno_util_Input, "id")->i, 1);
    x1_PadData[1].buttons = 0x4040;
    x1_PadData[1].pressed = 0x0040;
    x1_PadData[1].repeated = 0x4000;
    x1_PadData[0].buttons = 0x0001;
    set_ref(0, input);
    CHECK_INT(call("xeno/util/Input", "getButton", "()I").i, 0x4040);
    set_ref(0, input);
    CHECK_INT(call("xeno/util/Input", "getEdge", "()I").i, 0x0040);
    set_ref(0, input);
    CHECK_INT(call("xeno/util/Input", "getRepeat", "()I").i, 0x4000);
    /* An id that names no controller reads nothing. */
    faults = x1_script_fault_count();
    field_of(input, x1_classJava_xeno_util_Input, "id")->i = 7;
    set_ref(0, input);
    CHECK_INT(call("xeno/util/Input", "getButton", "()I").i, 0);
    CHECK_INT(x1_script_fault_count(), faults + 1);
    memset(x1_PadData, 0, sizeof(x1_PadData));
}

/* The objects that the Toolkit test makes and the later tests use. */
static SceneObject chr_object;
static Actor *chr_actor;
static SceneObject unit_object;
static MapUnitRecord *unit_record;
static SceneObject effect_object;
static SchedulerState *effect_record;

static void test_toolkit(const char *resource_name) {
    JavaClass *chr = x1_classJava_xeno_Chr;
    JavaClass *unit = x1_classJava_xeno_Unit;
    JavaClass *effect = x1_classJava_xeno_Effect;
    JavaClass *stage = x1_classJava_xeno_Stage;
    SceneObject stage_object;
    SceneObject light;
    StagePeerRecord *stage_record;
    VMSlot result;
    int threads = x1_JTHREAD_count(0);
    unsigned int calls;
    JThread *thread;

    /* A character: an actor behind a peer handle, a script thread, a light object. */
    chr_object = x1_newObject(chr);
    CHECK(chr_object != 0);
    if (!chr_object)
        return;
    field_of(chr_object, chr, "id")->i = 21;
    field_of(chr_object, chr, "algorithm")->i = 0x100;
    field_of(chr_object, chr, "px")->f = 1.0f;
    field_of(chr_object, chr, "py")->f = 2.0f;
    field_of(chr_object, chr, "pz")->f = 3.0f;
    field_of(chr_object, chr, "ry")->f = 90.0f;
    set_ref(0, chr_object);
    result = call("xeno/util/Toolkit", "getPeer", "(Ljava/lang/Object;)Ljava/lang/Object;");
    chr_actor = x1_script_peer(x1_slotRef(&result));
    CHECK(chr_actor != 0 && chr_actor >= x1_actor && chr_actor < x1_actor + ACTOR_COUNT);
    CHECK_INT(last_actor_id, 21);
    CHECK(x1_slotRef(&result) != 0 && x1_script_ref(x1_slotRef(&result), 1) != 0);
    CHECK_INT(x1_slotRef(field_of(chr_object, chr, "peer")), x1_slotRef(&result));
    if (!chr_actor)
        return;
    CHECK(chr_actor->java_object == chr_object);
    CHECK_FLOAT(chr_actor->position.x, 1.0);
    CHECK_FLOAT(chr_actor->position.y, 2.0);
    CHECK_FLOAT(chr_actor->position.z, 3.0);
    CHECK_FLOAT(chr_actor->rotation.y, 1.5707964);
    CHECK(chr_actor->update == x1_ACT_updateNPC);
    CHECK_FLOAT(x1_actSequence[chr_actor->number].anchor.x, 1.0);
    CHECK_FLOAT(x1_actSequence[chr_actor->number].anchor.z, 3.0);
    CHECK_INT(x1_JTHREAD_count(0), threads + 1);
    thread = x1_JTHREAD_get(chr_object);
    CHECK(thread != 0 && thread->kind == JTHREAD_KIND_CHR && thread->frame_limit == 4 && thread->stack_limit == 48);
    light = x1_JNI_objectFromRef(x1_slotRef(field_of(chr_object, chr, "light")), sizeof(ObjectHeader));
    CHECK(light != 0 && x1_JNI_isInstanceOf(light, x1_classJava_xeno_Light));
    CHECK(light != 0 && x1_XTK_peer(light, x1_classJava_xeno_Light, "peer") == &chr_actor->light);

    /* A unit with its position in its fields. */
    unit_object = x1_newObject(unit);
    CHECK(unit_object != 0);
    if (!unit_object)
        return;
    set_int(0, 1);
    set_int(1, 7);
    call("xeno/util/Toolkit", "peerSetGroup", "(II)V");
    CHECK_INT(x1_XTK_peerGroup[1], 7);
    set_int(0, 6);
    set_int(1, 0x10009);
    call("xeno/util/Toolkit", "peerSetGroup", "(II)V");
    CHECK_INT(x1_XTK_peerGroup[2], 9);
    field_of(unit_object, unit, "id")->i = 33;
    field_of(unit_object, unit, "px")->f = 4.0f;
    field_of(unit_object, unit, "rz")->f = 180.0f;
    set_ref(0, unit_object);
    result = call("xeno/util/Toolkit", "getPeer", "(Ljava/lang/Object;)Ljava/lang/Object;");
    unit_record = x1_script_peer(x1_slotRef(&result));
    CHECK(unit_record != 0 && unit_record >= x1_MapUnit && unit_record < x1_MapUnit + MAP_UNIT_COUNT);
    if (!unit_record)
        return;
    CHECK(x1_XTK_peer(unit_object, unit, "peer") == unit_record);
    CHECK_INT(unit_record->serial, 33);
    CHECK(unit_record->sequence == unit_object);
    CHECK_FLOAT(unit_record->position.x, 4.0);
    CHECK_FLOAT(unit_record->rotation.z, 3.1415927);
    {
        unsigned short group;

        memcpy(&group, x1_unitSequence[unit_record->slot].unmodeled_10, sizeof(group));
        CHECK_INT(group, 7);
    }
    thread = x1_JTHREAD_get(unit_object);
    CHECK(thread != 0 && thread->kind == JTHREAD_KIND_UNIT);

    /* An effect. */
    effect_object = x1_newObject(effect);
    CHECK(effect_object != 0);
    if (!effect_object)
        return;
    field_of(effect_object, effect, "id")->i = 12;
    field_of(effect_object, effect, "px")->f = 5.0f;
    field_of(effect_object, effect, "ry")->f = 0.25f;
    threads = x1_JTHREAD_count(0);
    set_ref(0, effect_object);
    result = call("xeno/util/Toolkit", "getPeer", "(Ljava/lang/Object;)Ljava/lang/Object;");
    effect_record = x1_script_peer(x1_slotRef(&result));
    CHECK(effect_record != 0 && effect_record >= effect_pool && effect_record < effect_pool + EFFECT_COUNT);
    CHECK_INT(x1_JTHREAD_count(0), threads);
    if (!effect_record)
        return;
    CHECK(effect_record->savedActive == effect_object);
    CHECK_FLOAT(effect_record->position.x, 5.0);
    CHECK_FLOAT(effect_record->rotation.y, 0.25);
    CHECK_INT(effect_record->effectNo, 12);
    CHECK(x1_XTK_peer(effect_object, effect, "peer") == effect_record);

    /* A stage: the stage record lies in the range and refers back to the object. */
    stage_object = x1_newObject(stage);
    CHECK(stage_object != 0);
    if (!stage_object)
        return;
    field_of(stage_object, stage, "id")->i = 210;
    set_ref(0, stage_object);
    result = call("xeno/util/Toolkit", "getPeer", "(Ljava/lang/Object;)Ljava/lang/Object;");
    stage_record = x1_JNI_objectFromRef(x1_slotRef(&result), sizeof(StagePeerRecord));
    CHECK(stage_record != 0 && x1_script_in_range(stage_record));
    CHECK(stage_record != 0 && stage_record->words[STAGE_PEER_ID_INDEX] == 210);
    CHECK(stage_record != 0 && stage_record->stage == zref_from_ptr(stage_object));
    thread = x1_JTHREAD_get(stage_object);
    CHECK(thread != 0 && thread->kind == JTHREAD_KIND_STAGE && thread->frame_limit == 8);

    /* An object of another class has no peer, and neither has null. */
    set_ref(0, x1_JNI_newStringUTF("text", -1));
    CHECK_INT(call("xeno/util/Toolkit", "getPeer", "(Ljava/lang/Object;)Ljava/lang/Object;").i, 0);
    set_int(0, 0);
    CHECK_INT(call("xeno/util/Toolkit", "getPeer", "(Ljava/lang/Object;)Ljava/lang/Object;").i, 0);

    /* loadResource(String): a file of the scene's volume by name, as a reference to its
     * data. A name that the volume does not have gives null. */
    if (resource_name[0]) {
        int length = 0;
        void *data = x1_XTK_findFileData(resource_name, &length);
        zref reference;

        set_string(0, resource_name);
        result = call("xeno/util/Toolkit", "loadResource", "(Ljava/lang/String;)Ljava/lang/Object;");
        reference = x1_slotRef(&result);
        CHECK(reference != 0 && data != 0 && length > 0);
        CHECK(x1_script_peer(reference) == data);
        CHECK(x1_script_ref(reference, (size_t)length) != 0);
        printf("Toolkit.loadResource(\"%s\"): %d bytes at reference 0x%08x\n", resource_name, length,
               (unsigned int)reference);
        /* loadResource(Object, Object, int): the data as a resource of the character and of
         * the unit. */
        set_ref(0, chr_object);
        x1_slotSetRef(&slots[1], reference);
        set_int(2, 2);
        call("xeno/util/Toolkit", "loadResource", "(Ljava/lang/Object;Ljava/lang/Object;I)V");
        CHECK(ACTOR_RESOURCES(chr_actor)[2] == data);
        set_ref(0, chr_object);
        x1_slotSetRef(&slots[1], reference);
        set_int(2, -1);
        call("xeno/util/Toolkit", "loadResource", "(Ljava/lang/Object;Ljava/lang/Object;I)V");
        set_ref(0, chr_object);
        x1_slotSetRef(&slots[1], reference);
        set_int(2, ACTOR_RESOURCE_COUNT);
        call("xeno/util/Toolkit", "loadResource", "(Ljava/lang/Object;Ljava/lang/Object;I)V");
        set_ref(0, unit_object);
        x1_slotSetRef(&slots[1], reference);
        set_int(2, 0);
        call("xeno/util/Toolkit", "loadResource", "(Ljava/lang/Object;Ljava/lang/Object;I)V");
        CHECK(unit_record->resourceModel == data);
        set_ref(0, unit_object);
        x1_slotSetRef(&slots[1], reference);
        set_int(2, 2);
        call("xeno/util/Toolkit", "loadResource", "(Ljava/lang/Object;Ljava/lang/Object;I)V");
        CHECK_INT(unit_record->cleared_d8[1], (int)reference);
    }
    set_string(0, "no_such_file.xyz");
    CHECK_INT(call("xeno/util/Toolkit", "loadResource", "(Ljava/lang/String;)Ljava/lang/Object;").i, 0);

    /* loadResource(Object, int) and (Object, int, int) reach the actor and the unit loaders. */
    calls = standin_calls("x1_ACT_loadResource");
    set_ref(0, chr_object);
    set_int(1, 21);
    call("xeno/util/Toolkit", "loadResource", "(Ljava/lang/Object;I)V");
    CHECK_INT(standin_calls("x1_ACT_loadResource"), calls + 1);
    set_ref(0, chr_object);
    set_int(1, 21);
    set_int(2, 4);
    call("xeno/util/Toolkit", "loadResource", "(Ljava/lang/Object;II)V");
    CHECK_INT(standin_calls("x1_ACT_loadResource"), calls + 2);
    CHECK_INT(standin_calls("x1_ACT_loadMotion"), calls + 2);
    calls = standin_calls("x1_MAP_loadUnitResource");
    set_ref(0, unit_object);
    set_int(1, 33);
    call("xeno/util/Toolkit", "loadResource", "(Ljava/lang/Object;I)V");
    CHECK_INT(standin_calls("x1_MAP_loadUnitResource"), calls + 1);
    /* A unit whose algorithm takes its place from the map loads nothing. */
    field_of(unit_object, unit, "algorithm")->i = 0x300;
    set_ref(0, unit_object);
    set_int(1, 33);
    call("xeno/util/Toolkit", "loadResource", "(Ljava/lang/Object;I)V");
    CHECK_INT(standin_calls("x1_MAP_loadUnitResource"), calls + 1);
    field_of(unit_object, unit, "algorithm")->i = 0;
}

static void test_spline(void) {
    VMSlot result;
    Spline *spline;
    VMArrayHeader *points = x1_newArray(x1_classFloat, 8);
    SplineValueVector4f *vector;
    zref first;

    result = call("xeno/util/Spline", "create", "()Lxeno/util/Spline;");
    spline = x1_JNI_objectFromRef(x1_slotRef(&result), sizeof(Spline));
    CHECK(spline != 0 && x1_script_in_range(spline));
    CHECK(spline != 0 && x1_JNI_isInstanceOf(spline, x1_classJava_xeno_util_Spline));
    CHECK(points != 0);
    if (!spline || !points)
        return;
    set_ref(0, spline);
    set_ref(1, points);
    set_int(2, 1);
    set_int(3, 2);
    set_int(4, 90);
    call("xeno/util/Spline", "setCtrlVertex", "([FIII)V");
    CHECK(spline_init.spline == spline);
    CHECK_INT(spline_init.order, 1);
    CHECK_INT(spline_init.point_count, 2);
    CHECK_INT(spline_init.component_count, 3);
    CHECK(spline_init.points == zref_to_ptr(points->data));
    CHECK_INT(spline->weight_mode, 2);
    CHECK_INT(spline->duration, 90);
    set_ref(0, spline);
    set_int(1, 4);
    result = call("xeno/util/Spline", "getValue", "(I)Lxeno/util/Vector4f;");
    first = x1_slotRef(&result);
    vector = x1_JNI_objectFromRef(first, sizeof(SplineValueVector4f));
    CHECK(vector != 0 && x1_script_in_range(vector));
    CHECK(vector != 0 && x1_JNI_isInstanceOf(vector, x1_classJava_xeno_util_Vector4f));
    if (!vector)
        return;
    CHECK_FLOAT(vector->x, 4.0);
    CHECK_FLOAT(vector->y, 8.0);
    CHECK_FLOAT(vector->z, 12.0);
    CHECK_FLOAT(vector->w, 1.0);
    /* The vector is shared: the next call returns the same object with new values. */
    set_ref(0, spline);
    set_int(1, 1);
    result = call("xeno/util/Spline", "getValue", "(I)Lxeno/util/Vector4f;");
    CHECK_INT(x1_slotRef(&result), first);
    CHECK_FLOAT(vector->z, 3.0);
    /* The fields as bytecode reads them: z, y, x, w in the cells behind the class word. */
    CHECK_FLOAT(field_of(vector, x1_classJava_xeno_util_Vector4f, "x")->f, 1.0);
    CHECK_FLOAT(field_of(vector, x1_classJava_xeno_util_Vector4f, "y")->f, 2.0);
    CHECK_FLOAT(field_of(vector, x1_classJava_xeno_util_Vector4f, "z")->f, 3.0);
    CHECK_FLOAT(field_of(vector, x1_classJava_xeno_util_Vector4f, "w")->f, 1.0);
}

static void test_layout(void) {
    VMSlot result;
    LayoutManager *manager;
    zref first;

    if (!chr_object || !chr_actor || !unit_object || !unit_record || !effect_object || !effect_record)
        return;
    set_int(0, 3);
    result = call("xeno/util/Layout", "getManager", "(I)Lxeno/util/Layout;");
    first = x1_slotRef(&result);
    manager = x1_JNI_objectFromRef(first, sizeof(LayoutManager));
    CHECK(manager != 0 && x1_script_in_range(manager));
    CHECK(manager != 0 && x1_JNI_isInstanceOf(manager, x1_classJava_xeno_util_Layout));
    if (!manager)
        return;
    CHECK_INT(manager->locator_group, 3);
    CHECK_INT(x1_layoutManagerId, 3);
    /* The character goes to locator 5 of group 3. */
    set_ref(0, manager);
    set_ref(1, chr_object);
    set_int(2, 5);
    call("xeno/util/Layout", "set", "(Ljava/lang/Object;I)V");
    CHECK_FLOAT(chr_actor->position.x, 10.0);
    CHECK_FLOAT(chr_actor->position.z, 30.0);
    CHECK_FLOAT(chr_actor->rotation.y, 1.5707964);
    CHECK_FLOAT(chr_actor->target_angle, 1.5707964);
    CHECK(chr_actor->status_flags & 0x1000);
    CHECK_FLOAT(field_of(chr_object, x1_classJava_xeno_Chr, "px")->f, 10.0);
    CHECK_FLOAT(field_of(chr_object, x1_classJava_xeno_Chr, "ry")->f, 90.0);
    set_ref(0, manager);
    set_ref(1, unit_object);
    set_int(2, 5);
    call("xeno/util/Layout", "set", "(Ljava/lang/Object;I)V");
    CHECK_FLOAT(unit_record->position.y, 20.0);
    CHECK_FLOAT(unit_record->rotation.y, 1.5707964);
    CHECK_FLOAT(field_of(unit_object, x1_classJava_xeno_Unit, "pz")->f, 30.0);
    set_ref(0, manager);
    set_ref(1, effect_object);
    set_int(2, 5);
    call("xeno/util/Layout", "set", "(Ljava/lang/Object;I)V");
    CHECK_FLOAT(effect_record->position.x, 10.0);
    CHECK_FLOAT(effect_record->rotation.y, 1.5707964);
    CHECK_FLOAT(field_of(effect_object, x1_classJava_xeno_Effect, "ry")->f, 90.0);
    /* A locator that the map does not have changes nothing. */
    set_ref(0, manager);
    set_ref(1, chr_object);
    set_int(2, 6);
    chr_actor->position.x = 77.0f;
    call("xeno/util/Layout", "set", "(Ljava/lang/Object;I)V");
    CHECK_FLOAT(chr_actor->position.x, 77.0);
    /* The manager is one object: another group goes into the same record. */
    set_int(0, 4);
    result = call("xeno/util/Layout", "getManager", "(I)Lxeno/util/Layout;");
    CHECK_INT(x1_slotRef(&result), first);
    CHECK_INT(manager->locator_group, 4);
}

static void test_light(void) {
    JavaClass *light_class = x1_classJava_xeno_Light;
    SceneObject light;
    SceneObject studio;
    float values[4];
    unsigned int calls;

    if (!chr_object || !chr_actor)
        return;
    light =
        x1_JNI_objectFromRef(x1_slotRef(field_of(chr_object, x1_classJava_xeno_Chr, "light")), sizeof(ObjectHeader));
    CHECK(light != 0);
    if (!light)
        return;
    /* The character's light, id 0: the ambient intensity of the actor's own light set. */
    field_of(light, light_class, "id")->i = 0;
    set_ref(0, light);
    set_float(1, 0.5f);
    set_float(2, 0.25f);
    set_float(3, 0.125f);
    call("xeno/Light", "setColor", "(FFF)V");
    memcpy(values, &chr_actor->light, sizeof(values));
    CHECK_FLOAT(values[0], 0.5);
    CHECK_FLOAT(values[1], 0.25);
    CHECK_FLOAT(values[2], 0.125);
    CHECK_FLOAT(values[3], 1.0);
    /* A light without a peer works on the studio's light set. */
    studio = x1_newObject(light_class);
    CHECK(studio != 0);
    if (!studio)
        return;
    field_of(studio, light_class, "id")->i = 0;
    calls = standin_calls("x1_xglStudioGetLight2");
    set_ref(0, studio);
    set_float(1, 0.75f);
    set_float(2, 0.5f);
    set_float(3, 0.25f);
    call("xeno/Light", "setColor", "(FFF)V");
    memcpy(values, &studio_light, sizeof(values));
    if (standin_calls("x1_xglStudioGetLight2") == calls + 1) {
        CHECK_FLOAT(values[0], 0.75);
        CHECK_FLOAT(values[2], 0.25);
    }
    /* The parallel lights take a direction in degrees and one as a vector. */
    field_of(light, light_class, "id")->i = 1;
    set_ref(0, light);
    set_float(1, 0.0f);
    set_float(2, 90.0f);
    set_float(3, 0.0f);
    call("xeno/Light", "setDirection", "(FFF)V");
    set_ref(0, light);
    set_float(1, 0.0f);
    set_float(2, -1.0f);
    set_float(3, 0.0f);
    call("xeno/Light", "setDirection2", "(FFF)V");
    /* The global point lights belong to the model library. */
    calls = standin_calls("x1_nmlModelSetGlobalPointLightCol");
    set_ref(0, light);
    set_int(1, 2);
    set_float(2, 1.0f);
    set_float(3, 1.0f);
    set_float(4, 1.0f);
    call("xeno/Light", "setGlobalPointLightCol", "(IFFF)V");
    CHECK_INT(standin_calls("x1_nmlModelSetGlobalPointLightCol"), calls + 1);
    /* A null light does nothing. */
    set_int(0, 0);
    call("xeno/Light", "setColor", "(FFF)V");
}

/* The game's sound on a voice bank of the test, as the boot starts it. The scenes play their
 * voice streams through it. */
static ZaBank *sound_bank;

static void sound_start(void) {
    sound_bank = za_bank_create(ZA_SOUND_MEMORY_SIZE, X1_SOUND_HW_VOICES);
    CHECK(sound_bank != 0);
    if (!sound_bank)
        return;
    CHECK_INT(x1_sound_hw_start_with_bank(sound_bank), 0);
    memset(&x1_SsdWork, 0, sizeof(x1_SsdWork));
    x1_xglSoundInitial();
    CHECK_INT(x1_SoundWork.stream.playback.type, SOUND_STREAM_NONE);
}

static void sound_stop(void) {
    if (!sound_bank)
        return;
    x1_SsdQuit();
    x1_sound_hw_stop();
    za_bank_destroy(sound_bank);
    sound_bank = 0;
}

static void test_sound(const X1ScriptTraceEntry *stream_call) {
    int packets;

    if (!sound_bank)
        return;
    x1_xglSoundStreamStop(0);
    CHECK_INT(x1_SoundWork.stream.playback.type, SOUND_STREAM_NONE);
    /* An effect of a bank that is not loaded is not played. One of a loaded bank is queued
     * for the end of the frame. No bank is loaded here: the test marks bank 1 as loaded. */
    packets = x1_SoundWork.packet_count;
    set_int(0, 0x10005);
    set_int(1, 100);
    set_int(2, 64);
    call("xeno/Sound", "effectPlay", "(III)V");
    CHECK_INT(x1_SoundWork.packet_count, packets);
    x1_SoundWork.effect_banks[1].handle = 3;
    set_int(0, 0x10005);
    set_int(1, 100);
    set_int(2, 64);
    call("xeno/Sound", "effectPlay", "(III)V");
    CHECK_INT(x1_SoundWork.packet_count, packets + 1);
    x1_SoundWork.effect_banks[1].handle = SOUND_HANDLE_NONE;
    x1_SoundWork.packet_count = packets;
    set_int(0, 0x10005);
    call("xeno/Sound", "effectStop", "(I)V");
    /* The music calls with no music loaded. */
    set_int(0, 100);
    call("xeno/Sound", "sequencePlay", "(I)V");
    set_int(0, 0);
    set_int(1, 100);
    call("xeno/Sound", "sequencePlay", "(II)V");
    set_int(0, 30);
    call("xeno/Sound", "sequenceStop", "(I)V");
    set_int(0, 0);
    set_int(1, 30);
    call("xeno/Sound", "sequenceStop", "(II)V");
    /* A voice stream: the one that the scene asked for, opened from the pack. */
    if (stream_call) {
        char path[64];
        int id = stream_call->arguments[0];

        snprintf(path, sizeof(path), "data\\sound\\vda\\s%06d.%s", id % 1000000, id < 1000000 ? "vdm" : "vds");
        for (int i = 0; i < 4; i++)
            set_int(i, stream_call->arguments[i]);
        call("xeno/Sound", "streamPlay", "(IIII)V");
        printf("Sound.streamPlay(%d, %d, %d, %d): %s, %d bytes, stream type %d\n", stream_call->arguments[0],
               stream_call->arguments[1], stream_call->arguments[2], stream_call->arguments[3], path,
               x1_xglCdGetFileSize(path), x1_SoundWork.stream.playback.type);
        if (x1_xglCdGetFileSize(path) > 0) {
            CHECK_INT(x1_SoundWork.stream.playback.type,
                      id < 1000000 ? SOUND_STREAM_VAG_MULTI : SOUND_STREAM_VAG_STEREO);
            CHECK_INT(x1_SoundWork.stream.cd.file_byte_count, x1_xglCdGetFileSize(path));
        }
    }
    /* A stream that the pack does not have opens nothing. */
    set_int(0, 999999);
    set_int(1, 48000);
    set_int(2, 127);
    set_int(3, 64);
    call("xeno/Sound", "streamPlay", "(IIII)V");
    CHECK_INT(x1_SoundWork.stream.playback.type, SOUND_STREAM_NONE);
}

static void test_window(void) {
    VMSlot result;
    TComponent *window;
    TMenu *menu;
    VMArrayHeader *array;
    zref *elements;
    int prints;

    set_int(0, 1);
    result = call("xeno/util/Window", "create", "(I)Lxeno/util/Window;");
    window = x1_JNI_objectFromRef(x1_slotRef(&result), sizeof(TComponent));
    CHECK(window != 0 && x1_script_in_range(window));
    CHECK(window != 0 && x1_JNI_isInstanceOf(window, x1_classJava_xeno_util_Window));
    if (!window)
        return;
    prints = print_calls;
    set_ref(0, window);
    set_string(1, "Hello");
    call("xeno/util/Window", "print", "(Ljava/lang/String;)V");
    if (print_calls == prints + 1) {
        CHECK(strcmp(printed, "Hello") == 0 && printed_length == 5);
        set_ref(0, window);
        set_int(1, 3);
        call("xeno/util/Window", "waitkey", "(I)V");
        CHECK(strcmp(printed, "/[waitkey(3)]") == 0);
        set_ref(0, window);
        set_int(1, 45);
        call("xeno/util/Window", "wait", "(I)V");
        CHECK(strcmp(printed, "/[wait(45)]") == 0);
        set_ref(0, window);
        call("xeno/util/Window", "clear", "()V");
        CHECK(strcmp(printed, "/[clear()]") == 0);
        set_ref(0, window);
        call("xeno/util/Window", "closeWaitKey", "()V");
        CHECK(strcmp(printed, "/[waitkey(0);close()]") == 0);
        set_ref(0, window);
        call("xeno/util/Window", "close", "()V");
        CHECK(strcmp(printed, "/[close()]") == 0);
        /* An array of strings is printed element by element. */
        array = x1_newArray(x1_classString, 2);
        CHECK(array != 0);
        if (array) {
            elements = zref_to_ptr(array->data);
            elements[0] = zref_from_ptr(x1_JNI_newStringUTF("one", -1));
            elements[1] = zref_from_ptr(x1_JNI_newStringUTF("two", -1));
            prints = print_calls;
            set_ref(0, window);
            set_ref(1, array);
            set_int(2, 0);
            call("xeno/util/Window", "print", "([Ljava/lang/String;I)V");
            CHECK_INT(print_calls, prints + 2);
            CHECK(strcmp(printed, "two") == 0);
        }
    }
    /* The close state is the window's signal: read once, then clear. */
    set_ref(0, window);
    set_int(1, 0x100FF);
    call("xeno/util/Window", "signal", "(I)V");
    CHECK_INT(window->closeState, 0xFF);
    set_ref(0, window);
    CHECK_INT(call("xeno/util/Window", "getSignal", "()I").i, 0xFF);
    CHECK_INT(window->closeState, 0);
    window->flags |= TCOMP_FLAG_FOLLOW_OWNER;
    set_ref(0, window);
    set_int(1, 32);
    set_int(2, 300);
    call("xeno/util/Window", "setLocation", "(II)V");
    CHECK_FLOAT(window->x, 32.0);
    CHECK_FLOAT(window->y, 300.0);
    CHECK(!(window->flags & TCOMP_FLAG_FOLLOW_OWNER));
    set_ref(0, window);
    set_int(1, 2);
    set_int(2, 0x30);
    call("xeno/util/Window", "setSize", "(II)V");
    CHECK_INT(window->line_count, 2);
    CHECK_INT(window->layout_offset, 0x30);
    /* A null window does nothing. */
    set_int(0, 0);
    call("xeno/util/Window", "clear", "()V");

    /* A menu. */
    result = call("xeno/util/Menu", "create", "()Lxeno/util/Menu;");
    menu = x1_JNI_objectFromRef(x1_slotRef(&result), sizeof(TMenu));
    CHECK(menu != 0 && x1_script_in_range(menu));
    CHECK(menu != 0 && x1_JNI_isInstanceOf(menu, x1_classJava_xeno_util_Menu));
    if (!menu)
        return;
    set_ref(0, menu);
    set_string(1, "Yes\nNo");
    call("xeno/util/Menu", "addItem", "(Ljava/lang/String;)V");
    if (standin_calls("x1_TMENU_addItem"))
        CHECK(strcmp(menu_text, "Yes\nNo") == 0);
    set_ref(0, menu);
    set_string(1, "Sure?");
    call("xeno/util/Menu", "addQuery", "(Ljava/lang/String;)V");
    if (standin_calls("x1_TMENU_addQuery"))
        CHECK(strcmp(menu_text, "Sure?") == 0);
    menu->selectedItem = 1;
    menu->selectionResult = 0;
    set_ref(0, menu);
    CHECK_INT(call("xeno/util/Menu", "getSelected", "()I").i, 1);
    menu->selectionResult = -1;
    set_ref(0, menu);
    CHECK_INT(call("xeno/util/Menu", "getSelected", "()I").i, -1);
    set_ref(0, menu);
    set_int(1, 3);
    call("xeno/util/Menu", "setCursor", "(I)V");
    CHECK_INT(menu->requestedSelection, 3);
    CHECK(menu->flags & TCOMP_FLAG_PRESELECT);
    set_ref(0, menu);
    set_int(1, 40);
    set_int(2, 60);
    call("xeno/util/Menu", "setLocation", "(II)V");
    CHECK_FLOAT(menu->x, 40.0);
    CHECK_FLOAT(menu->y, 60.0);
}

/* The game loop state as the Stage natives see it (src/main/stage_2.h is not included here
 * because it declares the record with its own view). */
static void test_stage(void) {
    X1ScriptSlotInfo slot;

    set_float(0, 1.0f);
    set_float(1, 0.5f);
    set_float(2, 0.0f);
    call("xeno/Stage", "setBgColor", "(FFF)V");
    if (standin_calls("x1_xglRenderClearColor"))
        CHECK_INT(clear_color, 0x007FFF);
    /* setFade: mode 1, 30 frames, a colour that is clamped to 0..1. */
    set_int(0, 1);
    set_int(1, 30);
    set_float(2, 2.0f);
    set_float(3, -1.0f);
    set_float(4, 0.5f);
    call("xeno/Stage", "setFade", "(IIFFF)V");
    CHECK_FLOAT(x1_GameLoopState.fade_out.color[0], 1.0);
    CHECK_FLOAT(x1_GameLoopState.fade_out.color[1], 0.0);
    CHECK_FLOAT(x1_GameLoopState.fade_out.color[2], 0.5);
    CHECK_FLOAT(x1_GameLoopState.fade_out.frames, 30.0);
    CHECK_FLOAT(x1_GameLoopState.fade_in.color[0], 1.0);
    CHECK_FLOAT(x1_GameLoopState.fade_in.frames, 30.0);
    CHECK_INT(x1_SCRIPT_getFadeTime(), 30);
    /* No map is shown: the natives of the map's parts do nothing. */
    set_int(0, 2);
    set_int(1, 1);
    call("xeno/Stage", "setVisible", "(IZ)V");
    set_int(0, 2);
    call("xeno/Stage", "setPartsLast", "(I)V");
    CHECK_INT(standin_calls("x1_nmlModelSetPartsVisible"), 0);
    set_int(0, 0);
    call("xeno/Stage", "setFadeCancel", "(I)V");
    /* start and stop on the scene object, which is no Stage: the result slot gets zero. */
    x1_SCRIPT_getSlot(0, &slot);
    if (slot.thread && slot.thread->object) {
        set_ref(0, slot.thread->object);
        set_int(1, 1);
        set_string(2, "play");
        CHECK_INT(call("xeno/Stage", "start", "(ILjava/lang/Object;)V").i, 0);
    }
}

static void test_playcontrol(const char *resource_name) {
    VMSlot result;
    Play *play;
    TCHParams *params;
    X1ScriptSlotInfo slot;
    zref first;

    result = call("xeno/PlayControl", "create", "()Lxeno/PlayControl;");
    first = x1_slotRef(&result);
    play = x1_JNI_objectFromRef(first, sizeof(Play));
    CHECK(play != 0 && x1_script_in_range(play));
    if (!play)
        return;
    result = call("xeno/PlayControl", "create", "()Lxeno/PlayControl;");
    CHECK_INT(x1_slotRef(&result), first);
    set_ref(0, play);
    set_int(1, -1);
    set_int(2, 0);
    set_int(3, 30);
    set_int(4, 90);
    set_float(5, 2.0f);
    call("xeno/PlayControl", "init", "(IIIIF)V");
    CHECK_INT(play->cameraIndex, -1);
    CHECK_FLOAT(play->startTime, 1.0);
    CHECK_FLOAT(play->endTime, 3.0);
    CHECK_FLOAT(play->currentTime, 1.0);
    CHECK_FLOAT(play->frameStep, 2.0 / 30.0);
    set_ref(0, play);
    set_int(1, 9);
    call("xeno/PlayControl", "signal", "(I)V");
    set_ref(0, play);
    CHECK_INT(call("xeno/PlayControl", "getSignal", "()I").i, 9);
    set_ref(0, play);
    call("xeno/PlayControl", "start", "()V");
    CHECK(play->flags & PLAY_FLAG_ENABLED);
    set_ref(0, play);
    call("xeno/PlayControl", "stop", "()V");
    CHECK(!(play->flags & PLAY_FLAG_ENABLED));
    /* The parameter object is part of the controller and a TCHParams instance. */
    set_ref(0, play);
    result = call("xeno/PlayControl", "getParams", "()Lxeno/util/TCHParams;");
    params = x1_JNI_objectFromRef(x1_slotRef(&result), sizeof(TCHParams));
    CHECK(params == &play->callbackParams);
    CHECK(params != 0 && x1_JNI_isInstanceOf(params, x1_classJava_xeno_util_TCHParams));
    /* A file of the scene's volume as the time chart, and an observer on its entry. */
    x1_SCRIPT_getSlot(0, &slot);
    if (resource_name[0] && slot.thread && slot.thread->object) {
        void *data = x1_XTK_findFileData(resource_name, 0);

        set_ref(0, play);
        set_ref(1, data);
        call("xeno/PlayControl", "loadTimeChart", "(Ljava/lang/Object;)V");
        CHECK(play->timeChart == data && data != 0);
        set_ref(0, play);
        set_ref(1, data);
        call("xeno/PlayControl", "loadCamera", "(Ljava/lang/Object;)V");
        CHECK((void *)play->source == data);
        play->source = 0;
        set_ref(0, play);
        set_int(1, 1);
        set_string(2, "open");
        set_ref(3, slot.thread->object);
        set_string(4, "cleanup");
        call("xeno/PlayControl", "setObserver", "(ILjava/lang/String;Ljava/lang/Object;Ljava/lang/String;)V");
        CHECK(chart_asked == data);
        CHECK(play->observers[0].argument == slot.thread->object);
        CHECK(play->observers[0].method != 0 && play->observers[0].keyIndex == 2 && play->observers[0].chartIndex == 1);
        set_ref(0, play);
        set_int(1, 0);
        set_int(2, 4);
        set_ref(3, slot.thread->object);
        set_string(4, "cleanup");
        call("xeno/PlayControl", "setObserver", "(IILjava/lang/Object;Ljava/lang/String;)V");
        CHECK(play->observers[1].argument == slot.thread->object && play->observers[1].keyIndex == 4);
        play->observers[0].argument = 0;
        play->observers[1].argument = 0;
    }
}

static void test_effect(void) {
    JavaClass *effect = x1_classJava_xeno_Effect;
    VMSlot result;
    SplineValueVector4f *scale;
    unsigned int calls;

    if (!effect_object || !effect_record || !chr_object || !unit_object)
        return;
    set_ref(0, effect_object);
    set_float(1, 2.0f);
    set_float(2, 3.0f);
    set_float(3, 4.0f);
    call("xeno/Effect", "setScale", "(FFF)V");
    CHECK_FLOAT(effect_record->scale.y, 3.0);
    set_ref(0, effect_object);
    result = call("xeno/Effect", "getScale", "()Lxeno/util/Vector4f;");
    scale = x1_JNI_objectFromRef(x1_slotRef(&result), sizeof(SplineValueVector4f));
    CHECK(scale != 0 && x1_script_in_range(scale));
    CHECK(scale != 0 && x1_JNI_isInstanceOf(scale, x1_classJava_xeno_util_Vector4f));
    if (scale) {
        CHECK_FLOAT(field_of(scale, x1_classJava_xeno_util_Vector4f, "x")->f, 2.0);
        CHECK_FLOAT(field_of(scale, x1_classJava_xeno_util_Vector4f, "z")->f, 4.0);
    }
    field_of(effect_object, effect, "px")->f = -1.0f;
    field_of(effect_object, effect, "rx")->f = 180.0f;
    set_ref(0, effect_object);
    call("xeno/Effect", "setTranslate", "()V");
    CHECK_FLOAT(effect_record->position.x, -1.0);
    set_ref(0, effect_object);
    call("xeno/Effect", "setRotate", "()V");
    CHECK_FLOAT(effect_record->rotation.x, 3.1415927);
    set_ref(0, effect_object);
    set_float(1, 1.0f);
    set_float(2, 1.0f);
    set_float(3, 1.0f);
    call("xeno/Effect", "setTransOffset", "(FFF)V");
    CHECK_FLOAT(effect_record->position.x, 0.0);
    set_ref(0, effect_object);
    call("xeno/Effect", "getTranslate", "()V");
    CHECK_FLOAT(field_of(effect_object, effect, "px")->f, 0.0);
    effect_record->rotation.y = 1.5707964f;
    set_ref(0, effect_object);
    call("xeno/Effect", "getRotate", "()V");
    CHECK_FLOAT(field_of(effect_object, effect, "ry")->f, 90.0);
    /* Caster and target. */
    set_ref(0, effect_object);
    set_ref(1, chr_object);
    call("xeno/Effect", "setCaster", "(Lxeno/Chr;)V");
    CHECK(effect_record->caster == chr_actor);
    set_ref(0, effect_object);
    set_ref(1, chr_object);
    call("xeno/Effect", "setTarget", "(Lxeno/Chr;)V");
    CHECK(effect_record->target == chr_actor);
    set_ref(0, effect_object);
    set_ref(1, unit_object);
    call("xeno/Effect", "setCaster", "(Lxeno/Unit;)V");
    CHECK(effect_record->casterUnit == unit_record);
    CHECK(x1_script_peer((zref)unit_record->effectCf[0]) == effect_record);
    set_ref(0, effect_object);
    set_ref(1, unit_object);
    call("xeno/Effect", "setTarget", "(Lxeno/Unit;)V");
    CHECK(effect_record->targetUnit == unit_record);
    /* The flags. */
    set_ref(0, effect_object);
    set_int(1, 1);
    call("xeno/Effect", "setForceLoop", "(Z)V");
    CHECK(effect_record->flags & SEF_SCHED_FORCE_LOOP);
    set_ref(0, effect_object);
    CHECK_INT(call("xeno/Effect", "getForceLoop", "()Z").b, SEF_SCHED_FORCE_LOOP);
    set_ref(0, effect_object);
    set_int(1, 0);
    call("xeno/Effect", "setForceLoop", "(Z)V");
    CHECK(!(effect_record->flags & SEF_SCHED_FORCE_LOOP));
    set_ref(0, effect_object);
    set_int(1, 1);
    call("xeno/Effect", "setClip", "(Z)Z");
    set_ref(0, effect_object);
    CHECK_INT(call("xeno/Effect", "getClip", "()Z").b, SEF_SCHED_CLIP);
    set_ref(0, effect_object);
    set_int(1, 1);
    call("xeno/Effect", "setMotion", "(Z)V");
    set_ref(0, effect_object);
    set_int(1, 1);
    call("xeno/Effect", "noAttach", "(Z)V");
    CHECK_INT(effect_record->flags, SEF_SCHED_CLIP | SEF_SCHED_MOTION | SEF_SCHED_NO_ATTACH);
    /* disp and clearEffect reach the effect library. */
    calls = standin_calls("x1_sefRewindEffectCf");
    effect_record->display = 0;
    set_ref(0, effect_object);
    set_int(1, 1);
    call("xeno/Effect", "disp", "(Z)V");
    CHECK_INT(effect_record->display, 1);
    CHECK_INT(standin_calls("x1_sefRewindEffectCf"), calls + 1);
    set_ref(0, effect_object);
    set_int(1, 0);
    call("xeno/Effect", "disp", "(Z)V");
    CHECK_INT(effect_record->display, 0);
    calls = standin_calls("x1_sefClearEffectCf");
    set_ref(0, effect_object);
    call("xeno/Effect", "clearEffect", "()V");
    CHECK_INT(standin_calls("x1_sefClearEffectCf"), calls + 1);
    /* An effect without a peer and a null effect do nothing. */
    field_of(effect_object, effect, "peer")->i = 0;
    set_ref(0, effect_object);
    call("xeno/Effect", "clearEffect", "()V");
    set_ref(0, effect_object);
    CHECK_INT(call("xeno/Effect", "getScale", "()Lxeno/util/Vector4f;").i, 0);
    set_int(0, 0);
    call("xeno/Effect", "setRotate", "()V");
    CHECK_INT(standin_calls("x1_sefClearEffectCf"), calls + 1);
}

/* ---- The run of the real scenes ---- */
static char resource_name[128];
static X1ScriptTraceEntry stream_call;
static int stream_called;

static void test_scenes(void) {
    X1ScriptSlotInfo slot;
    ScriptDbEntry *entry;
    const X1ScriptTraceEntry *found;
    unsigned int opening_first;
    unsigned int unbound;
    int frames = 0;
    int faulted = 0;

    x1_GameLoopState.scheduler = &scheduler;
    x1_setNativeHook(test_hook);
    x1_SCRIPT_traceNatives(1);
    CHECK(x1_SCRIPT_init(0) == 0);
    CHECK(x1_defaultVM != 0 && x1_classJava_xeno_Scene != 0 && x1_classJava_xeno_util_Window != 0);
    caller = x1_defaultVM;

    /* The opening: SCE010OP makes an Input, prints twice and jumps to event 1010. */
    opening_first = x1_script_trace_total();
    entry = start_event(OPENING_PATH);
    CHECK(entry != 0);
    while (!machine_resets && frames < FRAME_LIMIT) {
        run_frame();
        frames++;
    }
    CHECK_INT(jump_requests, 1);
    CHECK_INT(jump_destination, 1010);
    printf("SCE010OP: jump to event %d after %d frames. Natives by class:\n", jump_destination, frames);
    {
        /* The calls of the opening lie in front of those of the scene that the jump started. */
        unsigned int kept = logged;

        logged = second_first < logged ? second_first : logged;
        unbound = print_summary(opening_first);
        logged = kept;
    }
    CHECK_INT(unbound, 0);
    found = first_call("Java_xeno_util_Input_create__I", opening_first);
    CHECK(found != 0 && found->bound == 1);

    /* The first event scene. */
    x1_SCRIPT_getSlot(0, &slot);
    CHECK(slot.active != 0 && strcmp(slot.active, "SCE01001") == 0);
    CHECK(slot.thread != 0);
    for (int frame = 0; frame < SECOND_FRAMES; frame++)
        run_frame();
    printf("SCE01001 after %d frames: %u native calls, %d script threads, last report: %s\n", SECOND_FRAMES,
           x1_script_trace_total() - second_first, x1_JTHREAD_count(&faulted),
           x1_script_fault_count() ? x1_script_last_fault() : "none");
    print_reports("reports while the scenes ran");
    printf("natives that SCE01001 called, by class:\n");
    unbound = print_summary(second_first);
    CHECK_INT(unbound, 0);
    CHECK_INT(log_lost, 0);
    CHECK_INT(runaway_threads, 0);
    CHECK_INT(faulted, 0);
    printf("objects that natives returned: %u checked, %u outside live memory of the game range%s%s\n", results_checked,
           results_outside, results_outside ? ", last from " : "", outside_native);
    CHECK(results_checked > 0);
    CHECK_INT(results_outside, 0);
    printf("stand-ins reached from the machine's own paths:");
    for (int i = 0; i < hit_count; i++) {
        if (hits[i].native[0] == 0)
            printf(" %s x%u", hits[i].standin, hits[i].calls);
    }
    printf("\n");

    /* What the single calls below reuse from the scene: the first file that it asked its
     * volume for and its voice stream. */
    found = first_call("Java_xeno_util_Toolkit_loadResource__Ljava_lang_String_", second_first);
    if (found) {
        int length = (int)strlen(found->text);

        /* The trace shows a string argument in quotes. */
        if (length >= 2 && found->text[0] == '"')
            snprintf(resource_name, sizeof(resource_name), "%.*s", length - 2, found->text + 1);
    }
    found = first_call("Java_xeno_Sound_streamPlay__IIII", second_first);
    if (found) {
        stream_call = *found;
        stream_called = 1;
        printf("the scene's voice stream: Sound.streamPlay(%s), stream type %d after the run\n", found->text,
               x1_SoundWork.stream.playback.type);
    }
}

static ZpkPack *pack;
static ZfsSystem *files;

void x1_ControlEntry(void *argument) {
    unsigned int faults;

    (void)argument;
    sound_start();
    test_scenes();
    faults = x1_script_fault_count();
    hit_count = 0;
    test_system();
    test_thread();
    test_math();
    test_format();
    test_input();
    test_toolkit(resource_name);
    test_spline();
    test_layout();
    test_light();
    test_sound(stream_called ? &stream_call : 0);
    test_window();
    test_stage();
    test_playcontrol(resource_name);
    test_effect();
    printf("single calls: %u guard reports\n", x1_script_fault_count() - faults);
    print_reports("reports of the single calls, each one asked for by a check");
    printf("stand-ins that the single calls reached:");
    for (int i = 0; i < hit_count; i++) {
        int seen = 0;

        for (int j = 0; j < i; j++)
            seen |= strcmp(hits[j].standin, hits[i].standin) == 0;
        if (!seen)
            printf(" %s", hits[i].standin);
    }
    printf("\n");
    sound_stop();
    printf("reports of the base: %d invariant, %d limit, %d original bug. Last: %s\n", reports[0], reports[1],
           reports[2], last_report);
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
