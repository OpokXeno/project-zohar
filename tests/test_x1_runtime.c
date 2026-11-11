/* The game flow natives of xeno/util/Runtime (main/runtime.c): the flags, registers, game state,
 * jumps, party, items, money, mail and the natives that run screens, against the converted pack and
 * the party and inventory modules (main/party.c, main/data.c).
 *
 * The set-up follows tests/test_x1_natives.c: the game's cooperative threads with the real file
 * service thread, the script machine on the real volumes, and the real native table of
 * main/runtime.c (default_native), through which every native is called the way the interpreter
 * calls it, with argument slots built by the test. The functions of files this test does not link that the natives
 * reach are recorders here. Each records its arguments and its order, and reports the native that
 * called it, so that the end of the run lists the natives that still wait for a target this test does not link.
 *
 * What is checked:
 *   - the real volume SCE010OP, whose last call is Runtime.jumpEvent(1010). The test reads the jump
 *     request at the moment of the call (the destination with the event base, the stopped thread),
 *     then lets the machine run the reset hook and checks the scene that comes next
 *   - the flag natives with the documented range of the flag area, the registers, the game state word
 *   - jumpCF, jumpEvent and evsSetRetPoint/evsExit by direct calls, and the hook that performs them
 *   - the party natives against the party state in the save block, the party data selectors with
 *     every width and the bounds of the state, the item natives, the money, the mail
 *   - the natives that pass their arguments on (defocus, wind, lights, movie, shop, mail screen,
 *     capture, event timer, battle), with the order of the calls they make
 * Exit code 77 means that the pack is not there and the test was skipped.
 *
 * Build with -Wl,--allow-multiple-definition and this object first on the link line: the recorders
 * give way to nothing, and the stand-ins of the natives test that the game's library now has are
 * replaced by the real ones. The functions of files this test does not link that only the table of natives
 * names (the actors, units, cameras, effects and sound of other tasks) stay unresolved with
 * -Wl,--unresolved-symbols=ignore-in-object-files and are not called here. */
#include "jni.h"
#include "layout.h"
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
#include "main/data.h"
#include "main/game_loop_state.h"
#include "main/party.h"
#include "main/runtime.h"
#include "main/save_block.h"
#include "main/xgl_cd.h"
#include "main/xgl_flags.h"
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
#include "x1_test_data.h"

#undef printf

#define MARKER 0xA5
#define PACK_PATH X1_TEST_MAIN_PACK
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

/* A function of a file this test does not link, with nothing to do here. */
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
STANDIN(x1_GameMovieStop)
STANDIN(x1_GamePauseDispEvent)
STANDIN(x1_InitCfSystem)
STANDIN(x1_initCursor)
STANDIN(x1_initLight2)
STANDIN(x1_initLight3)
STANDIN(x1_JS_exec)
STANDIN(x1_LoadMap2)
STANDIN(x1_MAP_initUnit)
STANDIN(x1_MSG_init)
STANDIN(x1_nmlModelInit)
STANDIN(x1_nmlModelSendSignalEventFinish)
STANDIN(x1_nmlModelSetBackBufferToBattle)
STANDIN(x1_nmlModelSetFadeIn)
STANDIN(x1_nmlModelSetFadeOut)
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

STANDIN_VOID(x1_GameResourceReset, (int slot))
STANDIN_VOID(x1_RES_GetMdlFileName, (char *destination, int selector))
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
 * The resource system's loader (RES_loadFile of main/res_get_path.c). The script host asks
 * it for a plain file under data\ by name, and Toolkit.loadResource(Object, int, int) for a
 * resource by id. The stand-in reads a named file into the game's range through the file
 * layer, as tests/test_x1_script_host.c does, and has no resources by id.
 */
#define TEST_RES_TYPE_FILE 5
void *x1_RES_loadFile(int block, int type, intptr_t name_or_id, int flags) {
    const char *name = (const char *)name_or_id;
    char path[128];
    int size;
    void *data;

    (void)block;
    (void)flags;
    if (type != TEST_RES_TYPE_FILE) {
        standin_hit("x1_RES_loadFile");
        return 0;
    }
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
WEAK unsigned char x1_sRender[0x400];
WEAK unsigned char x1_tcamera[0x4000];
WEAK XglPadRecord x1_PadData[2];
WEAK Actor x1_actor[ACTOR_COUNT];
WEAK ActSequenceEntry x1_actSequence[ACTOR_COUNT];
WEAK MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];
WEAK UnitSequenceEntry x1_unitSequence[MAP_UNIT_COUNT];
GameLoopState x1_GameLoopState;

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


/* ---- The game's state that the natives of Runtime read and write ---- */
/* The party, inventory and mail functions of files this test does not link that main/party.c and main/data.c call
 * (the same stand-ins as tests/test_x1_save_block.c). */
unsigned short x1_itmBox[255];
unsigned short x1_wpnBox[255];
unsigned short x1_bltBox[255];
unsigned short x1_accBox[255];
unsigned short x1_evtBox[255];
unsigned long long x1_moneyBox;
int x1_UmnSimulationNo;
XglClock x1__CountTime;
static _Alignas(4096) unsigned char menu_work[8 * 1024 * 1024];
void *x1_MenuWorkEndGet(void) {
    return menu_work;
}
void x1_UmnMailBoxSet(int mail_id) {
    for (int index = 0; index < X1_SAVE_UMN_BOX_SLOTS; index++) {
        if ((signed char)x1_SaveData[X1_SAVE_UMN_WORK + index] == -1) {
            x1_SaveData[X1_SAVE_UMN_WORK + index] = (unsigned char)mail_id;
            return;
        }
    }
}
unsigned char *x1_UmnMailDataGet(int box_id) {
    return &x1_SaveData[X1_SAVE_UMN_MAIL + box_id * 2];
}
int x1_MenuMaryIdChange(int character_id) {
    return character_id;
}
short x1_dataCidGet(unsigned int party_id) {
    return party_id;
}
void x1_SsdSetOutputMode(int mode) {
    (void)mode;
}
int x1_xglHddMount(void) {
    return 0;
}
int x1_xglHddActivate(int on) {
    (void)on;
    return 0;
}
float x1_xglFRand(void) {
    return 1.5f;
}

/* The data that the natives of the light and defocus calls write. */
StudioLight x1_GameIdLight[16];
int x1_GameDefocusParam[16 * 17 + 4];
static Actor player_actor;
static int map_number;
int x1_MapGetNo(void) {
    return map_number;
}

/* ---- Recorders: the functions of files this test does not link that the natives reach ---- */
/* Each records its arguments and a serial number, so that the order of the calls is visible, and
 * reports itself with the native that was running. */
static struct {
    int calls;
    int serial;
    int a, b, c, d;
    float f[3];
    const void *pointer;
    char text[96];
} rec[32];
enum {
    R_GameStateSave,
    R_GameStateRestore,
    R_SaveCameraLight,
    R_RestoreCameraLight,
    R_mapNoSet,
    R_monsSetNoSet,
    R_battleProc,
    R_LoadMapOnly,
    R_MapChange2,
    R_MapChangeResource,
    R_CaptureStart,
    R_CaptureEnd,
    R_DefocusQuickSet,
    R_DefocusSet,
    R_CreateEvtItemGetTask,
    R_sefProgressEffect,
    R_MenuShopMain,
    R_UmnMailMain,
    R_setEventTimerTaskEntry,
    R_dataEtherTecSet,
    R_CharactorAllRecovery,
    R_AgwsAllRecovery,
    R_GameMpeg2Play,
    R_PlayerMoveParamSet,
    R_PlayerLoadResource,
    R_GameResourceLoad,
    R_GetItemName,
    R_COUNT
};
static int serial_counter;

static void record(int which, const char *name) {
    standin_hit(name);
    rec[which].calls++;
    rec[which].serial = ++serial_counter;
}

void x1_GameStateSave(void) {
    record(R_GameStateSave, "x1_GameStateSave");
}
void x1_GameStateRestore(void) {
    record(R_GameStateRestore, "x1_GameStateRestore");
}
void x1_GameStateSaveCameraLight(void) {
    record(R_SaveCameraLight, "x1_GameStateSaveCameraLight");
}
void x1_GameStateRestoreCameraLight(void) {
    record(R_RestoreCameraLight, "x1_GameStateRestoreCameraLight");
}
void x1_mapNoSet(int map) {
    record(R_mapNoSet, "x1_mapNoSet");
    rec[R_mapNoSet].a = map;
}
void x1_monsSetNoSet(int set) {
    record(R_monsSetNoSet, "x1_monsSetNoSet");
    rec[R_monsSetNoSet].a = set;
}
void x1_battleProc(void) {
    record(R_battleProc, "x1_battleProc");
}
void x1_LoadMapOnly(int map) {
    record(R_LoadMapOnly, "x1_LoadMapOnly");
    rec[R_LoadMapOnly].a = map;
}
void x1_MapChange2(int map) {
    record(R_MapChange2, "x1_MapChange2");
    rec[R_MapChange2].a = map;
}
void x1_MapChangeResource(int map, int resource) {
    record(R_MapChangeResource, "x1_MapChangeResource");
    rec[R_MapChangeResource].a = map;
    rec[R_MapChangeResource].b = resource;
}
void x1_tyaCaptureStart(const char *name, int mode) {
    record(R_CaptureStart, "x1_tyaCaptureStart");
    snprintf(rec[R_CaptureStart].text, sizeof(rec[R_CaptureStart].text), "%s", name);
    rec[R_CaptureStart].a = mode;
}
void x1_tyaCaptureEnd(void) {
    record(R_CaptureEnd, "x1_tyaCaptureEnd");
}
void x1_GameDefocusQuickSet(int a, int b, int c, int d) {
    record(R_DefocusQuickSet, "x1_GameDefocusQuickSet");
    rec[R_DefocusQuickSet].a = a;
    rec[R_DefocusQuickSet].b = b;
    rec[R_DefocusQuickSet].c = c;
    rec[R_DefocusQuickSet].d = d;
}
/* The settings GameDefocusSet received: it copies 16 words. */
static int defocus_settings[16];
void x1_GameDefocusSet(int mode, int strength, int *table) {
    record(R_DefocusSet, "x1_GameDefocusSet");
    rec[R_DefocusSet].a = mode;
    rec[R_DefocusSet].b = strength;
    rec[R_DefocusSet].pointer = table;
    if (table)
        memcpy(defocus_settings, table, sizeof(defocus_settings));
}
int x1_CreateEvtItemGetTask(int item, int count) {
    record(R_CreateEvtItemGetTask, "x1_CreateEvtItemGetTask");
    rec[R_CreateEvtItemGetTask].a = item;
    rec[R_CreateEvtItemGetTask].b = count;
    return 1;
}
void x1_sefProgressEffect(int frames) {
    record(R_sefProgressEffect, "x1_sefProgressEffect");
    rec[R_sefProgressEffect].a = frames;
}
void x1_MenuShopMain(int shop) {
    record(R_MenuShopMain, "x1_MenuShopMain");
    rec[R_MenuShopMain].a = shop;
}
void x1_UmnMailMain(int mail) {
    record(R_UmnMailMain, "x1_UmnMailMain");
    rec[R_UmnMailMain].a = mail;
}
void x1_setEventTimerTaskEntry(const char *method, int frames) {
    record(R_setEventTimerTaskEntry, "x1_setEventTimerTaskEntry");
    snprintf(rec[R_setEventTimerTaskEntry].text, sizeof(rec[R_setEventTimerTaskEntry].text), "%s", method);
    rec[R_setEventTimerTaskEntry].a = frames;
}
void x1_dataEtherTecSet(int value) {
    record(R_dataEtherTecSet, "x1_dataEtherTecSet");
    rec[R_dataEtherTecSet].a = value;
}
void x1_CharactorAllRecovery(void) {
    record(R_CharactorAllRecovery, "x1_CharactorAllRecovery");
}
void x1_AgwsAllRecovery(void) {
    record(R_AgwsAllRecovery, "x1_AgwsAllRecovery");
}
void x1_GameMpeg2Play(char *name, int mode) {
    record(R_GameMpeg2Play, "x1_GameMpeg2Play");
    snprintf(rec[R_GameMpeg2Play].text, sizeof(rec[R_GameMpeg2Play].text), "%s", name);
    rec[R_GameMpeg2Play].a = mode;
}
void x1_GameCfPlayerMoveParamSet(float walk, float run, float rate) {
    record(R_PlayerMoveParamSet, "x1_GameCfPlayerMoveParamSet");
    rec[R_PlayerMoveParamSet].f[0] = walk;
    rec[R_PlayerMoveParamSet].f[1] = run;
    rec[R_PlayerMoveParamSet].f[2] = rate;
}
void x1_GameCfPlayerLoadResource(int use_cache) {
    record(R_PlayerLoadResource, "x1_GameCfPlayerLoadResource");
    rec[R_PlayerLoadResource].a = use_cache;
}
const char *x1_GetItemName(int category, int id) {
    record(R_GetItemName, "x1_GetItemName");
    rec[R_GetItemName].a = category;
    rec[R_GetItemName].b = id;
    return "Test item";
}

/* The loader of the scene's resources: the event that comes next is the one it is asked for. The test
 * does not start that scene's script, whose natives (Chr, Unit, Camera) belong to other tasks. */
static ScriptDbEntry *start_event(const char *path);
static void drain_trace(void);
static unsigned int second_first;
static int resource_loads;
static int loaded_event = -1;
void x1_GameResourceLoad(int event_id) {
    record(R_GameResourceLoad, "x1_GameResourceLoad");
    resource_loads++;
    loaded_event = event_id;
    second_first = x1_script_trace_total();
}
static int jump_seen, jump_seen_destination, jump_seen_entrance;
static unsigned int jump_seen_flags;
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
    if (strcmp(name, "Java_xeno_util_Runtime_jumpEvent__I") == 0) {
        jump_seen = x1_RuntimeJumpPending(&jump_seen_destination, &jump_seen_entrance);
        jump_seen_flags = thread->flags;
    }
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
    "xeno/util/Runtime",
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


/* ---- Helpers of the tests ---- */
#define RUNTIME "xeno/util/Runtime"
static GameLoopState *state = &x1_GameLoopState;
static JThread block_thread;

static VMSlot rt(const char *name, const char *parameters) {
    return call_on(caller, RUNTIME, name, parameters);
}

static unsigned int faults_now(void) {
    return x1_script_fault_count();
}

static int flags_get(int offset, int count) {
    set_int(0, offset);
    set_int(1, count);
    return rt("getFlags", "(II)").i;
}

static void flags_set(int offset, int count, int value) {
    set_int(0, offset);
    set_int(1, count);
    set_int(2, value);
    rt("setFlags", "(III)");
}

static void reset_records(void) {
    memset(rec, 0, sizeof(rec));
}

static void new_game(void) {
    x1_xglFlagsInitial();
    x1_PartyDataInit();
    reset_records();
}

/* ---- Flags ---- */
static void test_flags(void) {
    unsigned int faults;
    unsigned char marker[8];

    new_game();
    /* Single bits and fields: the first byte of the flag area is the byte at 0x74 of the block. */
    CHECK_INT(flags_get(3, 1), 0);
    flags_set(3, 1, 1);
    CHECK_INT(flags_get(3, 1), 1);
    CHECK_INT(flags_get(2, 1), 0);
    CHECK_INT(flags_get(4, 1), 0);
    CHECK_INT(x1_SaveData[X1_SAVE_FLAGS], 0x08);
    /* The field keeps its low bits only. */
    flags_set(8, 4, 0xFF);
    CHECK_INT(flags_get(8, 4), 0xF);
    CHECK_INT(flags_get(12, 4), 0);
    CHECK_INT(x1_SaveData[X1_SAVE_FLAGS + 1], 0x0F);
    /* A field across two bytes and the neighbours it leaves alone. */
    flags_set(21, 12, 0xABC);
    CHECK_INT(flags_get(21, 12), 0xABC);
    CHECK_INT(flags_get(20, 1), 0);
    CHECK_INT(flags_get(33, 1), 0);
    CHECK_INT(flags_get(21, 4), 0xC);
    CHECK_INT(flags_get(25, 8), 0xAB);
    /* The old value is overwritten with the new one. */
    flags_set(21, 12, 0x123);
    CHECK_INT(flags_get(21, 12), 0x123);
    /* Widths of 1 to 31 bits are exact. */
    for (int width = 1; width < 32; width++) {
        int value = (int)(0x5A5A5A5Au & ((1u << width) - 1u));

        flags_set(1000 + width * 40, width, value);
        CHECK_INT(flags_get(1000 + width * 40, width), value);
    }
    /* A field of 32 bits has the mask 0 in the game's flag functions, as on the console: reading gives 0 and
     * writing changes nothing. */
    flags_set(64, 32, 0x12345678);
    CHECK_INT(flags_get(64, 32), 0);
    CHECK_INT(x1_SaveData[X1_SAVE_FLAGS + 8], 0);
    CHECK_INT(x1_SaveData[X1_SAVE_FLAGS + 11], 0);
    /* The same width 0. */
    flags_set(72, 0, 5);
    CHECK_INT(flags_get(72, 0), 0);

    /* The last bytes of the flag area. */
    memset(marker, MARKER, sizeof(marker));
    memcpy(x1_SaveData + X1_SAVE_FLAGS + X1_SAVE_FLAGS_SIZE, marker, 4);
    faults = faults_now();
    flags_set(RUNTIME_FLAG_BITS - 8, 8, 0x81);
    CHECK_INT(flags_get(RUNTIME_FLAG_BITS - 8, 8), 0x81);
    CHECK_INT(x1_SaveData[X1_SAVE_FLAGS + X1_SAVE_FLAGS_SIZE - 1], 0x81);
    flags_set(RUNTIME_FLAG_BITS - 1, 1, 1);
    CHECK_INT(flags_get(RUNTIME_FLAG_BITS - 1, 1), 1);
    CHECK_INT(x1_SaveData[X1_SAVE_FLAGS + X1_SAVE_FLAGS_SIZE - 1], 0x81);
    CHECK_INT(faults_now(), faults);
    /* The bytes behind the area belong to the party state. */
    CHECK(memcmp(x1_SaveData + X1_SAVE_FLAGS + X1_SAVE_FLAGS_SIZE, marker, 4) == 0);

    /* Fields outside the area, and widths that the flag functions cannot do, do nothing and are reported. */
    faults = faults_now();
    flags_set(RUNTIME_FLAG_BITS - 1, 2, 3);
    CHECK_INT(flags_get(RUNTIME_FLAG_BITS - 1, 2), 0);
    flags_set(RUNTIME_FLAG_BITS, 1, 1);
    CHECK_INT(flags_get(RUNTIME_FLAG_BITS, 1), 0);
    flags_set(-1, 1, 1);
    CHECK_INT(flags_get(-1, 1), 0);
    flags_set(0x7FFFFFFF, 8, 1);
    CHECK_INT(flags_get(0x7FFFFFFF, 8), 0);
    flags_set(0, 33, 1);
    CHECK_INT(flags_get(0, 33), 0);
    flags_set(0, -1, 1);
    CHECK_INT(flags_get(0, -1), 0);
    CHECK_INT(faults_now() - faults, 12);
    CHECK(memcmp(x1_SaveData + X1_SAVE_FLAGS + X1_SAVE_FLAGS_SIZE, marker, 4) == 0);
    CHECK_INT(x1_SaveData[X1_SAVE_FLAGS + X1_SAVE_FLAGS_SIZE - 1], 0x81);
    CHECK_INT(flags_get(0, 1), 0);

    /* The reset at a new game clears the area. */
    x1_xglFlagsInitial();
    CHECK_INT(flags_get(3, 1), 0);
    CHECK_INT(flags_get(21, 12), 0);
    CHECK_INT(x1_SaveData[X1_SAVE_FLAGS + X1_SAVE_FLAGS_SIZE - 1], 0);
}

/* ---- Registers, game state and the small natives ---- */
static void test_registers_and_state(void) {
    new_game();
    /* Thirty-two registers, the number taken modulo 32. */
    set_int(0, 5);
    set_int(1, 77);
    rt("setRegister", "(II)");
    set_int(0, 5);
    CHECK_INT(rt("getRegister", "(I)").i, 77);
    set_int(0, 37);
    CHECK_INT(rt("getRegister", "(I)").i, 77);
    set_int(0, -1);
    set_int(1, -9);
    rt("setRegister", "(II)");
    CHECK_INT(x1_VMRegister[31], -9);
    set_int(0, 63);
    CHECK_INT(rt("getRegister", "(I)").i, -9);
    set_int(0, 0);
    CHECK_INT(rt("getRegister", "(I)").i, 0);
    set_int(0, 32);
    set_int(1, 0x7FFFFFFF);
    rt("setRegister", "(II)");
    CHECK_INT(x1_VMRegister[0], 0x7FFFFFFF);
    memset(x1_VMRegister, 0, sizeof(x1_VMRegister));

    /* The game flag word. */
    state->flags = 0;
    set_int(0, 0x30);
    rt("enable", "(I)");
    CHECK_INT(rt("getGameState", "()").i, 0x30);
    set_int(0, 0x10);
    rt("disable", "(I)");
    CHECK_INT(rt("getGameState", "()").i, 0x20);
    set_int(0, (int)0x80000000u);
    rt("enable", "(I)");
    CHECK_INT((unsigned int)rt("getGameState", "()").i, 0x80000020u);
    set_int(0, -1);
    rt("disable", "(I)");
    CHECK_INT(rt("getGameState", "()").i, 0);

    /* The player's control: off sets a game flag, on clears it and sets the camera's flag. */
    state->flags = 0;
    state->camera_flags = 0;
    set_int(0, 0);
    rt("setPlayerControl", "(Z)");
    CHECK_INT(state->flags, RUNTIME_GAME_FLAG_PLAYER_CONTROL_OFF);
    CHECK_INT(state->camera_flags, 0);
    set_int(0, 1);
    rt("setPlayerControl", "(Z)");
    CHECK_INT(state->flags, 0);
    CHECK_INT(state->camera_flags, RUNTIME_PLAYER_FLAG_CONTROLLABLE);

    /* The shooting flags, each its own bit. */
    state->shoot_control = 0;
    set_int(0, 1);
    rt("setShootFlag", "(Z)");
    CHECK_INT(state->shoot_control, 1);
    rt("setShootHeightCheck", "(Z)");
    rt("setShootIDCheck", "(Z)");
    rt("setShootUwaCheck", "(Z)");
    CHECK_INT(state->shoot_control, 0xF);
    set_int(0, 0);
    rt("setShootIDCheck", "(Z)");
    CHECK_INT(state->shoot_control, 0xB);
    rt("setShootFlag", "(Z)");
    CHECK_INT(state->shoot_control, 0xA);
    set_float(0, 3.5f);
    rt("setShootRange", "(F)");
    CHECK_FLOAT(state->shoot_range, 3.5);

    /* The location and the entrance. */
    state->entrance = 7;
    CHECK_INT(rt("getEntrance", "()").i, 7);
    map_number = 36;
    CHECK_INT(rt("getLocation", "()").i, 36);

    /* setLocation: at once, or loaded while the thread is stopped for good. */
    reset_records();
    set_int(0, 1212);
    set_int(1, 2);
    set_int(2, 0);
    rt("setLocation", "(III)");
    CHECK_INT(rec[R_MapChange2].calls, 1);
    CHECK_INT(rec[R_MapChange2].a, 1212);
    CHECK_INT(rec[R_LoadMapOnly].calls, 0);
    memset(&block_thread, 0, sizeof(block_thread));
    block_thread.frame_depth = 3;
    set_int(0, 210);
    set_int(1, 1);
    set_int(2, 1);
    state->scheduler = 0;
    call_on(&block_thread, RUNTIME, "setLocation", "(III)");
    CHECK_INT(rec[R_MapChange2].calls, 2);
    CHECK_INT(rec[R_MapChange2].a, 210);
    CHECK_INT(block_thread.flags, 0);
    state->scheduler = &scheduler;
    set_int(0, 211);
    set_int(1, 1);
    set_int(2, 1);
    call_on(&block_thread, RUNTIME, "setLocation", "(III)");
    CHECK_INT(rec[R_LoadMapOnly].calls, 1);
    CHECK_INT(rec[R_LoadMapOnly].a, 211);
    CHECK_INT(rec[R_MapChange2].calls, 2);
    CHECK_INT(block_thread.flags, JTHREAD_FLAG_DONE | JTHREAD_FLAG_WAITING);
    CHECK_INT(block_thread.resume_frames, 3);
    set_int(0, 5);
    set_int(1, 6);
    rt("setMap", "(II)");
    CHECK_INT(rec[R_MapChangeResource].a, 5);
    CHECK_INT(rec[R_MapChangeResource].b, 6);

    /* Pass-through natives. */
    set_float(0, 1.5f);
    set_float(1, 2.5f);
    set_float(2, 0.25f);
    rt("setPlayerMoveParam", "(FFF)");
    CHECK_FLOAT(rec[R_PlayerMoveParamSet].f[0], 1.5);
    CHECK_FLOAT(rec[R_PlayerMoveParamSet].f[1], 2.5);
    CHECK_FLOAT(rec[R_PlayerMoveParamSet].f[2], 0.25);
    set_int(0, 1);
    set_int(1, 2);
    set_int(2, 3);
    set_int(3, 4);
    rt("setDefocusQuick", "(IIII)");
    CHECK(rec[R_DefocusQuickSet].a == 1 && rec[R_DefocusQuickSet].b == 2 && rec[R_DefocusQuickSet].c == 3 &&
          rec[R_DefocusQuickSet].d == 4);
    set_int(0, 42);
    rt("progressEffect", "(I)");
    CHECK_INT(rec[R_sefProgressEffect].a, 42);
    set_int(0, 9);
    rt("etherTecSet", "(I)");
    CHECK_INT(rec[R_dataEtherTecSet].a, 9);
    rt("charAllRecovery", "()");
    rt("AGWSAllRecovery", "()");
    CHECK_INT(rec[R_CharactorAllRecovery].calls, 1);
    CHECK_INT(rec[R_AgwsAllRecovery].calls, 1);

    /* The capture and the event timer take their text from a script String. */
    set_string(0, "shot");
    set_int(1, 3);
    rt("CaptureStart", "(Ljava/lang/String;I)");
    CHECK(strcmp(rec[R_CaptureStart].text, "shot") == 0 && rec[R_CaptureStart].a == 3);
    rt("CaptureEnd", "()");
    CHECK_INT(rec[R_CaptureEnd].calls, 1);
    set_string(0, "timeUp");
    set_int(1, 120);
    rt("setEventTimer", "(Ljava/lang/String;I)");
    CHECK(strcmp(rec[R_setEventTimerTaskEntry].text, "timeUp") == 0 && rec[R_setEventTimerTaskEntry].a == 120);
    {
        unsigned int before = faults_now();

        set_int(0, 0);
        set_int(1, 1);
        rt("CaptureStart", "(Ljava/lang/String;I)");
        rt("setEventTimer", "(Ljava/lang/String;I)");
        /* Each refusal is reported by the native, and the String reader reports the null reference too. */
        CHECK(faults_now() - before >= 2);
        CHECK_INT(rec[R_CaptureStart].calls, 1);
        CHECK_INT(rec[R_setEventTimerTaskEntry].calls, 1);
    }

    /* The shop and the mail screen run between the saving and the restoring of the camera and the light. */
    reset_records();
    set_int(0, 4);
    rt("enterShop", "(I)");
    CHECK_INT(rec[R_MenuShopMain].a, 4);
    CHECK(rec[R_SaveCameraLight].serial < rec[R_MenuShopMain].serial &&
          rec[R_MenuShopMain].serial < rec[R_RestoreCameraLight].serial);
    reset_records();
    set_int(0, 1);
    rt("mailExec", "(I)");
    CHECK_INT(rec[R_UmnMailMain].a, 1);
    CHECK(rec[R_SaveCameraLight].serial < rec[R_UmnMailMain].serial &&
          rec[R_UmnMailMain].serial < rec[R_RestoreCameraLight].serial);

    /* The movie: the folder and the extension are added, the mode follows the reservation of a cross fade. */
    reset_records();
    set_string(0, "ev_intro");
    rt("mpeg2", "(Ljava/lang/String;)");
    CHECK(strcmp(rec[R_GameMpeg2Play].text, "data\\movie\\mpeg2\\ev_intro.pss") == 0);
    CHECK_INT(rec[R_GameMpeg2Play].a, 3);
    set_int(0, 45);
    rt("mpeg2AfterCrossFade", "(I)");
    set_string(0, "ev_next");
    rt("mpeg2", "(Ljava/lang/String;)");
    CHECK(strcmp(rec[R_GameMpeg2Play].text, "data\\movie\\mpeg2\\ev_next.pss") == 0);
    CHECK_INT(rec[R_GameMpeg2Play].a, 4);
    set_string(0, "ev_again");
    rt("mpeg2", "(Ljava/lang/String;)");
    CHECK_INT(rec[R_GameMpeg2Play].a, 3);
    {
        unsigned int before = faults_now();

        set_string(0, "a_movie_name_that_is_much_longer_than_any_file_of_the_disc");
        rt("mpeg2", "(Ljava/lang/String;)");
        CHECK_INT(faults_now() - before, 1);
        CHECK_INT(rec[R_GameMpeg2Play].calls, 3);
        set_string(0, "a_movie_name_of_exactly_forty_chars_____");
        rt("mpeg2", "(Ljava/lang/String;)");
        CHECK_INT(faults_now() - before, 2);
        set_string(0, "a_name_that_still_fits_in_the_buffer");
        rt("mpeg2", "(Ljava/lang/String;)");
        CHECK_INT(faults_now() - before, 2);
        CHECK_INT(rec[R_GameMpeg2Play].calls, 4);
    }

    /* The menu lock arms the timer of the script scene change. */
    rt("setMenuLock", "()");
}

/* ---- The wind, the defocus and the id lights ---- */
static void test_screen_natives(void) {
    static VMArrayHeader *table;
    unsigned int before;
    int i;

    reset_records();
    /* setDefocus passes the elements of the script's int array, or null without one. */
    table = x1_script_record_alloc(sizeof(VMArrayHeader) + 4 * sizeof(int), "test defocus table");
    CHECK(table != 0);
    if (!table)
        return;
    table->length = 4;
    table->data = zref_from_ptr((unsigned char *)table + sizeof(VMArrayHeader));
    for (i = 0; i < 4; i++)
        ((int *)((unsigned char *)table + sizeof(VMArrayHeader)))[i] = 100 + i;
    set_int(0, 6);
    set_int(1, 7);
    set_ref(2, table);
    rt("setDefocus", "(II[I)");
    CHECK_INT(rec[R_DefocusSet].a, 6);
    CHECK_INT(rec[R_DefocusSet].b, 7);
    /* The table's four elements, then 0 for the words the original read behind it. */
    CHECK(rec[R_DefocusSet].pointer != 0);
    for (i = 0; i < 16; i++)
        CHECK_INT(defocus_settings[i], i < 4 ? 100 + i : 0);
    set_int(0, 8);
    set_int(1, 9);
    set_int(2, 0);
    rt("setDefocus", "(II[I)");
    CHECK_INT(rec[R_DefocusSet].a, 8);
    CHECK(rec[R_DefocusSet].pointer == 0);
    CHECK_INT(rec[R_DefocusSet].calls, 2);

    /* setDefocusParam writes layer * 17 + field of the table, one word in. */
    memset(x1_GameDefocusParam, 0, sizeof(x1_GameDefocusParam));
    set_int(0, 2);
    set_int(1, 5);
    set_int(2, 1234);
    rt("setDefocusParam", "(III)");
    CHECK_INT(x1_GameDefocusParam[1 + 2 * 17 + 5], 1234);
    /* Field 16 is the first word of the next layer. The last layer has none: the original
     * wrote past the table, the port ignores the write (GameDefocusParamSet). */
    set_int(0, 14);
    set_int(1, 16);
    set_int(2, 99);
    rt("setDefocusParam", "(III)");
    CHECK_INT(x1_GameDefocusParam[1 + 14 * 17 + 16], 99);
    set_int(0, 15);
    rt("setDefocusParam", "(III)");
    CHECK_INT(x1_GameDefocusParam[1 + 15 * 17 + 16], 0);
    before = faults_now();
    set_int(0, 16);
    set_int(1, 0);
    rt("setDefocusParam", "(III)");
    set_int(0, 0);
    set_int(1, 17);
    rt("setDefocusParam", "(III)");
    set_int(0, -1);
    rt("setDefocusParam", "(III)");
    CHECK_INT(faults_now() - before, 3);
    CHECK_INT(x1_GameDefocusParam[0], 0);
    CHECK_INT(x1_GameDefocusParam[16 * 17 + 2], 0);

    /* The wind natives: each mode runs, none is reported. */
    before = faults_now();
    for (int mode = 0; mode <= 3; mode++) {
        set_int(0, mode);
        set_float(1, 0.5f);
        set_float(2, 30.0f);
        set_float(3, 1.0f);
        set_float(4, 2.0f);
        rt("setWindParam", "(IFFFF)");
    }
    CHECK_INT(faults_now(), before);

    /* The id lights: the slot is 1-based, 0 and 1 name the first, 17 and -1 do not exist. */
    before = faults_now();
    for (int slot = 0; slot <= 16; slot++) {
        set_int(0, slot);
        set_int(1, 0);
        set_float(2, 0.1f);
        set_float(3, 0.2f);
        set_float(4, 0.3f);
        rt("setIdLightCol", "(IIFFF)");
        set_int(1, 1);
        rt("setIdLightCol", "(IIFFF)");
        rt("setIdLightDir", "(IIFFF)");
        rt("setIdLightVec", "(IIFFF)");
    }
    CHECK_INT(faults_now(), before);
    for (int slot = -1; slot <= 17; slot += 18) {
        set_int(0, slot);
        set_int(1, 1);
        rt("setIdLightCol", "(IIFFF)");
        rt("setIdLightDir", "(IIFFF)");
        rt("setIdLightVec", "(IIFFF)");
    }
    CHECK_INT(faults_now() - before, 6);
}

/* ---- Items and money ---- */
static int item_call(const char *name, int category, int id) {
    set_int(0, category);
    set_int(1, id);
    return rt(name, "(II)").i;
}

static void test_items(void) {
    static const int categories[5] = {0, 1, 2, 3, 10};
    unsigned int before;

    new_game();
    for (int index = 0; index < 5; index++) {
        int category = categories[index];

        CHECK_INT(item_call("checkItem", category, 5), 0);
        for (int count = 1; count <= 99; count++)
            CHECK_INT(item_call("addItem", category, 5), 1);
        CHECK_INT(item_call("addItem", category, 5), 0);
        CHECK_INT(item_call("checkItem", category, 5), 99);
        CHECK_INT(item_call("removeItem", category, 5), 1);
        CHECK_INT(item_call("checkItem", category, 5), 98);
        for (int count = 0; count < 98; count++)
            item_call("removeItem", category, 5);
        CHECK_INT(item_call("removeItem", category, 5), 0);
        CHECK_INT(item_call("checkItem", category, 5), 0);
        /* The first and the last id, and the ones next to them. */
        CHECK_INT(item_call("addItem", category, 1), 1);
        CHECK_INT(item_call("addItem", category, 255), 1);
        CHECK_INT(item_call("checkItem", category, 1), 1);
        CHECK_INT(item_call("checkItem", category, 255), 1);
        CHECK_INT(item_call("addItem", category, 0), 0);
        CHECK_INT(item_call("addItem", category, 256), 0);
        CHECK_INT(item_call("addItem", category, -3), 0);
        CHECK_INT(item_call("removeItem", category, 256), 0);
        CHECK_INT(item_call("checkItem", category, 256), 0);
        CHECK_INT(item_call("checkItem", category, 0), 0);
    }
    /* The new game's weapon. */
    CHECK_INT(item_call("checkItem", 1, 19), 1);
    CHECK_INT(x1_wpnBox[18], 1);
    CHECK_INT(x1_itmBox[4], 0);
    /* The categories are the ones of the data module, and any other is refused. */
    before = faults_now();
    for (int category = -1; category <= 12; category++) {
        int exists = category == 0 || category == 1 || category == 2 || category == 3 || category == 10;

        if (!exists) {
            CHECK_INT(item_call("addItem", category, 1), 0);
            CHECK_INT(item_call("removeItem", category, 1), 0);
            CHECK_INT(item_call("checkItem", category, 1), 0);
        }
    }
    CHECK_INT(faults_now(), before);
    /* The pick-up window is created by the item task. */
    reset_records();
    CHECK_INT(item_call("addItemWin", 3, 17), 1);
    CHECK_INT(rec[R_CreateEvtItemGetTask].a, 3);
    CHECK_INT(rec[R_CreateEvtItemGetTask].b, 17);
    /* The name comes back as a new script String. */
    set_int(0, 3);
    set_int(1, 17);
    {
        VMSlot name = rt("getItemName", "(II)");

        CHECK_INT(rec[R_GetItemName].a, 3);
        CHECK_INT(rec[R_GetItemName].b, 17);
        CHECK(strcmp(string_text(x1_slotRef(&name)), "Test item") == 0);
    }

    /* Money. */
    new_game();
    CHECK_INT(rt("checkGold", "()").i, 1000);
    set_int(0, 500);
    CHECK_INT(rt("addGold", "(I)").i, 1);
    CHECK_INT(rt("checkGold", "()").i, 1500);
    set_int(0, 1501);
    CHECK_INT(rt("removeGold", "(I)").i, 0);
    CHECK_INT(rt("checkGold", "()").i, 1500);
    set_int(0, 1500);
    CHECK_INT(rt("removeGold", "(I)").i, 1);
    CHECK_INT(rt("checkGold", "()").i, 0);
    set_int(0, 999999999);
    CHECK_INT(rt("addGold", "(I)").i, 1);
    CHECK_INT(rt("checkGold", "()").i, 999999999);
    set_int(0, 1);
    CHECK_INT(rt("addGold", "(I)").i, 0);
    CHECK_INT(rt("checkGold", "()").i, 999999999);
    set_int(0, 0x7FFFFFFF);
    CHECK_INT(rt("addGold", "(I)").i, 0);
    CHECK_INT(rt("checkGold", "()").i, 999999999);
    CHECK_INT(x1_moneyBox, 999999999);
}

/* ---- Party ---- */
/* The table of the script's character ids: the number of the id in it, counted from 1, is the party
 * id that main/party.c uses. */
static const int cid_table[] = {0x0003, 0x0002, 0x0001, 0x0007, 0x0006, 0x0004, 0x0005, 0x0127, 0x0128,
                                0x010C, 0x0120, 0x0121, 0xF013, 0xF014, 0xF015, 0xF016, 0x2001, 0x2002,
                                0x2003, 0x2004, 0x2005, 0x2006, 0x2101, 0x2102, 0x2103, 0x2104, 0x2105,
                                0x210A, 0x2201, 0xF014, 0xF015, 0xF016};

static int cid_call(const char *name, int cid) {
    set_int(0, cid);
    return rt(name, "(I)").i;
}

static void test_party(void) {
    PartyDataPrefix *data;
    int party_id;

    new_game();
    data = x1_PartyDataGet();
    /* Friends: ids 1 to 7 except 4 have a bit. A character id that is not in the table is party id 0. */
    for (unsigned int index = 0; index < sizeof(cid_table) / sizeof(cid_table[0]); index++) {
        int cid = cid_table[index];

        party_id = (int)index + 1;
        /* The two entries that the table lists twice take the first number. */
        if (cid == 0xF014 && index >= 29)
            party_id = 14;
        if (cid == 0xF015 && index >= 29)
            party_id = 15;
        if (cid == 0xF016 && index >= 29)
            party_id = 16;
        data->friend_mask = data->lock_party_mask = data->out_friend_mask = data->take_agws_mask = 0;
        cid_call("setFriend", cid);
        cid_call("setLockParty", cid);
        cid_call("setOutFriend", cid);
        cid_call("setTakeAgws", cid);
        {
            int friend_valid = party_id >= 1 && party_id <= 7 && party_id != 4;
            int mask_valid = party_id >= 1 && party_id <= 12 && party_id != 4;
            int agws_valid = party_id >= 17 && party_id <= 32;

            CHECK_INT(data->friend_mask, friend_valid ? 1 << (party_id - 1) : 0);
            CHECK_INT(data->lock_party_mask, mask_valid ? 1 << (party_id - 1) : 0);
            CHECK_INT(data->out_friend_mask, mask_valid ? 1 << (party_id - 1) : 0);
            CHECK_INT(data->take_agws_mask, agws_valid ? 1 << (party_id - 17) : 0);
            CHECK_INT(cid_call("checkFriend", cid), friend_valid);
            CHECK_INT(cid_call("checkLockParty", cid), mask_valid);
            CHECK_INT(cid_call("checkOutFriend", cid), mask_valid);
            CHECK_INT(cid_call("checkTakeAgws", cid), agws_valid);
            cid_call("resetFriend", cid);
            cid_call("resetLockParty", cid);
            cid_call("resetOutFriend", cid);
            cid_call("resetTakeAgws", cid);
            CHECK_INT(data->friend_mask | data->lock_party_mask | data->out_friend_mask | data->take_agws_mask, 0);
        }
    }
    /* Ids that are not in the table are party id 0, which has no bit. */
    for (int cid = -1; cid <= 3; cid += 4) {
        cid_call("setFriend", cid + 100);
        cid_call("setLockParty", cid + 100);
        CHECK_INT(data->friend_mask | data->lock_party_mask, 0);
        CHECK_INT(cid_call("checkFriend", cid + 100), 0);
    }

    /* The leader, the attack line and the change of an attacker. */
    x1_PartyDataInit2();
    x1_PartyFriendOn(5);
    CHECK_INT(rt("getLeader", "()").i, 0);
    x1_PartyLeaderSet(3);
    CHECK_INT(rt("getLeader", "()").i, 3);
    /* Script character 3 is party id 1, which holds the second slot. */
    CHECK_INT(data->attack_slots[1].party_id, 1);
    cid_call("battleChangeParty", 3);
    CHECK_INT(data->attack_slots[1].party_id, 5);
    CHECK_INT(data->attack_slots[0].party_id, 3);
    CHECK_INT(rt("getLeader", "()").i, 3);
    /* The leader is replaced with its reserve: party id 3 is script character 1. The reserve is party id 1
     * now, and the new member also becomes the leader. */
    cid_call("battleChangeParty", 1);
    CHECK_INT(data->attack_slots[0].party_id, 1);
    CHECK_INT(rt("getLeader", "()").i, 1);
    /* A character that is not in the attack line changes nothing. */
    cid_call("battleChangeParty", 0x2001);
    cid_call("battleChangeParty", 12345);
    CHECK_INT(data->attack_slots[0].party_id, 1);
    CHECK_INT(data->attack_slots[1].party_id, 5);
    CHECK_INT(data->attack_slots[2].party_id, 2);
}

/* The leader's battle id in the party data selectors, and every width. */
#define PARTY_SELECTOR_LEADER 0x0100002C
static int party_get(unsigned int selector) {
    set_int(0, (int)selector);
    return rt("getPartyData", "(I)").i;
}

static void party_set(unsigned int selector, int value) {
    set_int(0, (int)selector);
    set_int(1, value);
    rt("setPartyData", "(II)");
}

static void test_party_data(void) {
    PartyDataPrefix *data;
    unsigned int before;
    unsigned char *bytes;

    new_game();
    data = x1_PartyDataGet();
    bytes = (unsigned char *)data;
    /* The selector's bits 16 to 23 pick the base, bits 24 to 31 the width, the low 16 bits the offset. */
    data->friend_mask = 0x1234;
    data->take_agws_mask = 0x89AB;
    CHECK_INT(party_get(0x00000028), 0x34);
    CHECK_INT(party_get(0x01000028), 0x1234);
    CHECK_INT(party_get(0x02000028), (int)0x89AB1234u);
    CHECK_INT(party_get(0x0100002A), (short)0x89AB);
    data->attack_slots[1].party_id = 7;
    CHECK_INT(party_get(0x01010004), 7);
    data->tech_records[2].speed[3] = 0x66;
    CHECK_INT(party_get(0x00020000 + 2 * 32 + 8 + 3), 0x66);
    data->skill_levels.level_by_character[5] = 9;
    CHECK_INT(party_get(0x00030005), 9);
    data->next_level_points[1] = 0x1122334455667788ll;
    CHECK_INT(party_get(0x03030008 + 8), 0x55667788);
    CHECK_INT(party_get(0x0003000C + 8), 0x44);
    /* An unknown base is the base 0. */
    CHECK_INT(party_get(0x01090028), 0x1234);
    /* Writes at each width. */
    party_set(0x00000028, 0x1FF);
    CHECK_INT(data->friend_mask, 0x12FF);
    party_set(0x01000028, 0x7ABC);
    CHECK_INT(data->friend_mask, 0x7ABC);
    party_set(0x0100002A, -2);
    CHECK_INT(data->take_agws_mask, 0xFFFE);
    party_set(0x02000028, 0x01020304);
    CHECK_INT(data->friend_mask, 0x0304);
    CHECK_INT(data->take_agws_mask, 0x0102);
    party_set(0x03030010, -5);
    CHECK_INT(data->next_level_points[1], -5);
    party_set(0x00030003, 4);
    CHECK_INT(data->skill_levels.level_by_character[3], 4);
    /* The last byte of the state and the first one outside it. */
    before = faults_now();
    party_set(0x00000187, 0x5A);
    CHECK_INT(bytes[0x187], 0x5A);
    CHECK_INT(party_get(0x00000187), 0x5A);
    CHECK_INT(faults_now(), before);
    memset(x1_SaveData + X1_SAVE_EVENT_ID, MARKER, 16);
    party_set(0x00000188, 1);
    party_set(0x01000187, 1);
    party_set(0x02000185, 1);
    party_set(0x03000181, 1);
    party_set(0x0000FFFF, 1);
    party_set(0x00030048, 1);
    CHECK_INT(faults_now() - before, 6);
    for (int offset = 0; offset < 16; offset++)
        CHECK_INT(x1_SaveData[X1_SAVE_EVENT_ID + offset], MARKER);
    CHECK_INT(party_get(0x00000188), 0);
    CHECK_INT(party_get(0x0300FFF0), 0);
    CHECK_INT(faults_now() - before, 8);

    /* The selector that holds the leader's id also reloads the player's model when the value changes. */
    memset(&player_actor, 0, sizeof(player_actor));
    player_actor.inUseId = 3;
    player_actor.modelResource = (void *)&player_actor;
    state->controlled_actor = &player_actor;
    reset_records();
    party_set(PARTY_SELECTOR_LEADER, 3);
    CHECK_INT(rec[R_PlayerLoadResource].calls, 0);
    CHECK_INT(data->leader_battle_id, 3);
    party_set(PARTY_SELECTOR_LEADER, 4);
    CHECK_INT(rec[R_PlayerLoadResource].calls, 1);
    CHECK_INT(rec[R_PlayerLoadResource].a, 1);
    CHECK_INT(data->leader_battle_id, 4);
    CHECK(player_actor.modelResource == (void *)&player_actor);
    CHECK_INT(rt("getLeader", "()").i, 4);
    CHECK_INT(party_get(PARTY_SELECTOR_LEADER), 4);
    state->controlled_actor = 0;
}

/* ---- The mail ---- */
static int mail_call(int command, int mail) {
    set_int(0, (command << 24) | mail);
    return rt("mailFlag", "(I)").i;
}

static void test_mail(void) {
    unsigned int before;

    new_game();
    /* The new game leaves three mails in the box, with no data. */
    CHECK_INT(mail_call(5, 0), 3);
    CHECK_INT(mail_call(0, 78), 0);
    CHECK_INT(mail_call(1, 78), 0);
    /* Mail 5: flags 0x01 received, 0x02 read, 0x30 reply chosen, byte 1 the attachment with 0x80 once taken. */
    x1_UmnMailDataGet(5)[0] = 0x03 | 0x20;
    x1_UmnMailDataGet(5)[1] = 0;
    CHECK_INT(mail_call(0, 5), 1);
    CHECK_INT(mail_call(1, 5), 1);
    CHECK_INT(mail_call(2, 5), 0);
    CHECK_INT(mail_call(3, 5), 2);
    x1_UmnMailDataGet(5)[1] = 9;
    CHECK_INT(mail_call(2, 5), 1);
    x1_UmnMailDataGet(5)[1] = 0x89;
    CHECK_INT(mail_call(2, 5), 2);
    /* Delivering a mail marks it, adds it to the box and plays the sound. */
    CHECK_INT(mail_call(0, 12), 0);
    mail_call(4, 12);
    CHECK_INT(mail_call(0, 12), 1);
    CHECK_INT(mail_call(5, 0), 4);
    CHECK_INT(x1_SaveData[X1_SAVE_UMN_WORK + 3], 12);
    /* Unread mails of the box: 78 to 80 and 12 have no read flag. */
    CHECK_INT(mail_call(5, 1), 4);
    x1_UmnMailDataGet(12)[0] |= 2;
    CHECK_INT(mail_call(5, 1), 3);
    CHECK_INT(mail_call(5, 2), 0);
    /* The table has 128 mails. A mail past it is reported and answers 0 where the original read outside the block. */
    before = faults_now();
    CHECK_INT(mail_call(0, 127), 0);
    CHECK_INT(faults_now(), before);
    CHECK_INT(mail_call(0, 128), 0);
    CHECK_INT(mail_call(4, 128), 0);
    CHECK_INT(mail_call(3, 0xFFFFFF), 0);
    CHECK_INT(faults_now() - before, 3);
    CHECK_INT(mail_call(5, 0), 4);
    CHECK_INT(mail_call(6, 0), 0);
}

/* ---- The jumps ---- */
static void clear_jump(void) {
    x1_jthreadResetFunc = 0;
    memset(&block_thread, 0, sizeof(block_thread));
}

static void test_jump_natives(void) {
    int destination, entrance;

    clear_jump();
    CHECK_INT(x1_RuntimeJumpPending(&destination, &entrance), 0);
    block_thread.frame_depth = 5;
    block_thread.resume_frames = 0;

    /* jumpCF(destination, entrance): stores both, installs the hook and stops the thread for good. */
    set_int(0, 210);
    set_int(1, 1);
    call_on(&block_thread, RUNTIME, "jumpCF", "(II)");
    CHECK_INT(x1_RuntimeJumpPending(&destination, &entrance), 1);
    CHECK_INT(destination, 210);
    CHECK_INT(entrance, 1);
    CHECK(x1_jthreadResetFunc != 0);
    CHECK_INT(block_thread.flags, JTHREAD_FLAG_DONE | JTHREAD_FLAG_WAITING);
    CHECK_INT(block_thread.resume_frames, 5);

    /* jumpEvent(id): the event base is added. The entrance is the operand slot above the argument. */
    clear_jump();
    block_thread.frame_depth = 2;
    set_int(0, 1900);
    set_int(1, 4);
    call_on(&block_thread, RUNTIME, "jumpEvent", "(I)");
    CHECK_INT(x1_RuntimeJumpPending(&destination, &entrance), 1);
    CHECK_INT(destination, 0x10000000 + 1900);
    CHECK_INT(entrance, 4);
    CHECK_INT(block_thread.flags, JTHREAD_FLAG_DONE | JTHREAD_FLAG_WAITING);
    CHECK_INT(block_thread.resume_frames, 2);

    /* The hook runs the jump: the entrance and the scene are stored, the field is reset and the scene's
     * resources are asked for. Event ids lose the flag bits 16 to 19 and keep the event base. */
    reset_records();
    state->entrance = 0;
    state->current_event_id = 0;
    state->kindDetail = 77;
    state->kind = 3;
    state->controlled_actor = 0;
    resource_loads = 0;
    x1_jthreadResetFunc();
    CHECK_INT(state->current_event_id, 0x10000000 + 1900);
    CHECK_INT(state->entrance, 4);
    CHECK_INT(state->kindDetail, 0);
    CHECK(state->map == 0);
    CHECK_INT(resource_loads, 1);
    CHECK_INT(loaded_event, 0x10000000 + 1900);
    CHECK_INT(rec[R_CaptureEnd].calls, 1);
    CHECK_INT(rec[R_DefocusSet].calls, 1);
    CHECK_INT(rec[R_DefocusSet].a, -1);

    /* A negative entrance keeps the old one. The bits 16 to 19 of the destination are flags. */
    clear_jump();
    set_int(0, 0x10000 + 9998);
    set_int(1, -1);
    call_on(&block_thread, RUNTIME, "jumpCF", "(II)");
    state->entrance = 12;
    state->flags = 0;
    x1_jthreadResetFunc();
    CHECK_INT(state->entrance, 12);
    CHECK_INT(state->current_event_id, 9998);
    CHECK_INT((unsigned int)state->flags & 0x88000000u, 0x88000000u);
    CHECK_INT(loaded_event, 9998);
    state->flags = 0;

    /* The return point of an event: evsSetRetPoint keeps the event and the player's position, evsExit jumps back. */
    clear_jump();
    memset(&player_actor, 0, sizeof(player_actor));
    player_actor.position.x = 1.0f;
    player_actor.position.y = 2.0f;
    player_actor.position.z = 3.0f;
    player_actor.position.w = 1.0f;
    state->controlled_actor = &player_actor;
    state->current_event_id = 0x100003F2;
    rt("evsSetRetPoint", "()");
    CHECK_INT(state->user_word, 0x100003F2);
    CHECK_FLOAT(state->user_position.y, 2.0);
    state->current_event_id = 210;
    player_actor.position.x = 50.0f;
    block_thread.frame_depth = 7;
    call_on(&block_thread, RUNTIME, "evsExit", "()");
    CHECK_INT(x1_RuntimeJumpPending(&destination, &entrance), 1);
    CHECK_INT(destination, 0x100003F2);
    CHECK_INT(entrance, -1);
    CHECK_INT(block_thread.flags, JTHREAD_FLAG_DONE | JTHREAD_FLAG_WAITING);
    CHECK_INT(block_thread.resume_frames, 7);
    state->entrance = 3;
    state->kind = 3;
    x1_jthreadResetFunc();
    CHECK_INT(state->current_event_id, 0x100003F2);
    CHECK_INT(state->entrance, 3);
    CHECK_FLOAT(player_actor.position.x, 1.0);
    CHECK_FLOAT(player_actor.position.z, 3.0);
    CHECK((player_actor.status_flags & 0x1000) != 0);
    state->controlled_actor = 0;
    clear_jump();
    CHECK_INT(x1_RuntimeJumpPending(&destination, &entrance), 0);
}

/* The real opening scene: SCE010OP prints its text and asks for event 1010 at its end. */
static void test_opening(void) {
    ScriptDbEntry *entry;
    int frames = 0;
    unsigned int opening_first;
    unsigned int unbound;
    int faulted = 0;

    state->scheduler = &scheduler;
    state->kindDetail = 0;
    clear_jump();
    resource_loads = 0;
    loaded_event = -1;
    reset_records();
    x1_setNativeHook(test_hook);
    x1_SCRIPT_traceNatives(1);
    CHECK(x1_SCRIPT_init(0) == 0);
    CHECK(x1_defaultVM != 0);
    caller = x1_defaultVM;
    opening_first = x1_script_trace_total();
    entry = start_event(OPENING_PATH);
    CHECK(entry != 0);
    /* The machine runs the reset hook at the end of the frame in which the script asked for the jump,
     * so the request is read at the call, in the hook behind the trace. */
    while (resource_loads == 0 && frames < FRAME_LIMIT) {
        run_frame();
        frames++;
    }
    CHECK_INT(jump_seen, 1);
    CHECK_INT(jump_seen_destination, 0x10000000 + 1010);
    CHECK_INT(jump_seen_flags & (JTHREAD_FLAG_DONE | JTHREAD_FLAG_WAITING), JTHREAD_FLAG_DONE | JTHREAD_FLAG_WAITING);
    printf("SCE010OP: jump request for event %d (0x%08X) with entrance slot %d, the hook ran after %d frames\n",
           jump_seen_destination - 0x10000000, (unsigned int)jump_seen_destination, jump_seen_entrance, frames);
    {
        const X1ScriptTraceEntry *found = first_call("Java_xeno_util_Runtime_jumpEvent__I", opening_first);

        CHECK(found != 0 && found->bound == 1);
    }
    /* The hook is the jump itself: the scene's resources are asked for with the event id, which names the
     * scene of event 1010 (data\\scene\\ev1010.txt). */
    CHECK_INT(resource_loads, 1);
    CHECK_INT(loaded_event, 0x10000000 + 1010);
    CHECK_INT(state->current_event_id, 0x10000000 + 1010);
    CHECK_INT(state->kindDetail, 0);
    CHECK(x1_xglCdGetFileSize("data\\scene\\ev1010.txt") > 0);
    /* The machine was reset by the jump: nothing runs until the scene's resource list starts a script. */
    for (int frame = 0; frame < 30; frame++)
        run_frame();
    unbound = print_summary(opening_first);
    printf("natives of the two scenes: %u unbound calls of the classes of this test, %d script threads\n", unbound,
           x1_JTHREAD_count(&faulted));
    CHECK_INT(faulted, 0);
    CHECK_INT(runaway_threads, 0);
    CHECK_INT(log_lost, 0);
}

static void test_execbattle(void) {
    unsigned int reports_before = (unsigned int)reports[0];

    reset_records();
    state->fade_in.frames = 20.0f;
    set_int(0, 5);
    set_int(1, 6);
    rt("execBattle", "(II)");
    CHECK_INT(rec[R_mapNoSet].a, 5);
    CHECK_INT(rec[R_monsSetNoSet].a, 6);
    CHECK(rec[R_GameStateSave].serial < rec[R_mapNoSet].serial && rec[R_mapNoSet].serial < rec[R_monsSetNoSet].serial &&
          rec[R_monsSetNoSet].serial < rec[R_battleProc].serial &&
          rec[R_battleProc].serial < rec[R_GameStateRestore].serial);
    /* The overlay guard of the port reports the calls into overlay 1 made while no overlay is loaded. */
    printf("execBattle: %u overlay reports\n", (unsigned int)reports[0] - reports_before);
}

/* ---- The sound that the scenes play ---- */
static ZaBank *sound_bank;

static void sound_start(void) {
    sound_bank = za_bank_create(ZA_SOUND_MEMORY_SIZE, X1_SOUND_HW_VOICES);
    CHECK(sound_bank != 0);
    if (!sound_bank)
        return;
    CHECK_INT(x1_sound_hw_start_with_bank(sound_bank), 0);
    memset(&x1_SsdWork, 0, sizeof(x1_SsdWork));
    x1_xglSoundInitial();
}

static void sound_stop(void) {
    if (!sound_bank)
        return;
    x1_SsdQuit();
    x1_sound_hw_stop();
    za_bank_destroy(sound_bank);
    sound_bank = 0;
}

static ZpkPack *pack;
static ZfsSystem *files;

void x1_ControlEntry(void *argument) {
    (void)argument;
    sound_start();
    test_opening();
    printf("stand-ins reached by the scenes:");
    for (int i = 0; i < hit_count; i++)
        printf(" %s", hits[i].standin);
    printf("\n");
    hit_count = 0;
    new_game();
    test_flags();
    test_registers_and_state();
    test_screen_natives();
    test_items();
    test_party();
    test_party_data();
    test_mail();
    test_jump_natives();
    test_execbattle();
    print_reports("reports of the single calls, each one asked for by a check");
    printf("natives that reached a stand-in for an unported function:\n");
    for (int i = 0; i < hit_count; i++) {
        if (hits[i].native[0])
            printf("  %s -> %s (x%u)\n", hits[i].native, hits[i].standin, hits[i].calls);
    }
    sound_stop();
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
