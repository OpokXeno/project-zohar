/* The layer of the script machine above its core, against the converted pack: the JNI_*
 * functions, script threads, scene construction, script loading and the event path of
 * main/script.c, and the trace of native calls.
 *
 * The test runs on the game's cooperative threads with the real file service thread. It
 * starts the machine with SCRIPT_init, then starts events the way the resource script
 * keyword "script" does (SCRIPT_load2 and SCRIPT_exec2 of main/script.c) and runs frames in
 * the order of the game's event mode: the script threads (SCRIPT_update, which is
 * JTHREAD_cntl), then the task scheduler with the observers, then the end of the frame.
 *
 * The test replaces the natives of the game: it defines a table of its own under the name
 * of the game's table (default_native), which wins at link time, with the few natives that
 * carry a script
 * forward: the jump, the frame wait, the wait for a thread and the thread natives. They
 * follow the documented behavior of the originals. Every other native reports once and
 * gives zero, and all of them appear in the trace.
 *
 * What is checked:
 *   - the opening script SCE010OP, started as an event, makes its four native calls and
 *     asks for the jump to event 1010
 *   - the jump resets the machine, and the heap is back at its mark
 *   - SCE01001, loaded the same way, runs for a number of frames. Its first native calls
 *     are printed with decoded arguments, and a summary by class
 *   - a script thread suspends in a native and resumes behind it frames later
 *   - two script threads made by natives run side by side, and one waits for the other
 *   - a thread that a guard stops stays stopped while the others go on
 *   - the end of an event runs the scene's cleanup, and the next start drops the scene's
 *     classes and unregisters its volume
 *   - peer handles and engine records in the game's range
 * Exit code 77 means that the pack is not there and the test was skipped. */
#include "jni.h"
#include "main/game_loop_state.h"
#include "main/find_native_method.h"
#include "main/init_class_db.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/jthread.h"
#include "main/scene_1.h"
#include "main/script.h"
#include "main/stage_1.h"
#include "main/string_utf_get_hash.h"
#include "main/xgl_cd.h"
#include "main/xgl_thread.h"
#include "main/xheap.h"
#include "script.h"
#include "x1_files.h"
#include "x1_script_debug.h"
#include "x1_script_mem.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

#define PACK_PATH X1_TEST_MAIN_PACK
#define OPENING_PATH "data\\scene\\SCE010OP.evt"
#define SECOND_PATH "data\\scene\\SCE01001.evt"
#define MISSING_PATH "data\\scene\\NOSUCH00.evt"
#define SECTOR 2048
#define FRAME_LIMIT 600
#define SECOND_FRAMES 300
#define LISTED_CALLS 60
/* Native calls of one frame after which the test takes the script for a loop that polls a
 * native and stops its thread. */
#define CALLS_PER_FRAME_LIMIT 20000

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

/* ---- Stand-ins for game symbols of files this test does not link ---- */

/* Functions that the paths of this test call and that have nothing to do here. Each counts
 * its calls, so that the test can see that the event path reached it. */
static int standin_calls;
#define STANDIN(name)                                                                                                  \
    void name() {                                                                                                      \
        standin_calls++;                                                                                               \
    }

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
void x1_GameResourceReset(int slot) {
    (void)slot;
    standin_calls++;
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
STANDIN(x1_nmlModelSetEffectWrite)
STANDIN(x1_nmlModelSetFadeIn)
STANDIN(x1_nmlModelSetFadeInCancel)
STANDIN(x1_nmlModelSetFadeOut)
STANDIN(x1_nmlModelSetFadeOutCancel)
STANDIN(x1_nmlModelSetGlobalPointLightReset)
STANDIN(x1_PartyTimePauseEnd)
STANDIN(x1_PartyTimePauseStart)
STANDIN(x1_PLAY_setupDefault)
void x1_RES_GetMdlFileName(char *destination, int selector) {
    (void)destination;
    (void)selector;
    standin_calls++;
}
STANDIN(x1_RSRC_init)
STANDIN(x1_sefInitEffectCf)
STANDIN(x1_TCAMERA_init)
STANDIN(x1_updateWind)
STANDIN(x1_xglCameraClipRangeDefault)
STANDIN(x1_xglRenderClearColor)
STANDIN(x1_xglRenderCopyDisp2Draw)
STANDIN(x1_xglSoundEffectNormalDirect)
STANDIN(x1_xglSoundStreamMute)
STANDIN(x1_xglSoundStreamStop)

void x1_xglFontDebugPrintf(int x, int y, const char *format, ...) {
    (void)x;
    (void)y;
    (void)format;
}
void x1_xglMatrixStackUnit(void) {}
void x1_xglMatrixStackScale(const float scale[4]) {
    (void)scale;
}
void x1_xglMatrixStackTrans(const float translation[4]) {
    (void)translation;
}
void x1_xglMatrixStackSave(float matrix[4][4]) {
    (void)matrix;
}
void x1_ACT_init(void) {
    standin_calls++;
}
void x1_ACT_matrixInit(void) {
    standin_calls++;
}
void x1_TWSYS_init(void);

int x1_getScriptFlag() {
    return 0;
}
int x1_MapGetNo() {
    return 0;
}
const char *x1_MapGetName() {
    return "";
}
const char *x1_MAP_getPath() {
    return "data\\map\\";
}
void *x1_PLAY_getCurrent() {
    return 0;
}
void *x1_RSRC_loadFile2() {
    return 0;
}
void *x1_RSRC_getItem() {
    return 0;
}
TComponent *x1_TMENU_create(int slot) {
    (void)slot;
    return 0;
}
TComponent *x1_TSLIDER_create(int slot) {
    (void)slot;
    return 0;
}
void x1_TMENU_addItem(TMenu *menu, const char *text) {
    (void)menu;
    (void)text;
}
void x1_TMENU_setItem(TMenu *menu, int index, const char *text) {
    (void)menu;
    (void)index;
    (void)text;
}
void x1_TWSYS_setGRPStatus(int group, int status) {
    (void)group;
    (void)status;
}
int x1_updateLight() {
    return 0;
}
int x1_xglFontLoad() {
    return 0;
}

int x1_DebugMenuResourceSizeAdd;
int x1_vmDebugMask;
int x1_VMRegister[VM_REGISTER_COUNT];
unsigned char x1_PadData[0x400];
unsigned char x1_sRender[0x400];
unsigned char x1_MapUnit[0x100000];
unsigned char x1_unitSequence[0x100000];
unsigned char x1_tcamera[0x4000];
Actor x1_actor[ACTOR_COUNT];
GameLoopState x1_GameLoopState;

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

/* The actors of main/act_1.c and act_2.c, as far as script.c touches them. */
Actor *x1_ACT_create(int slot, int id) {
    (void)slot;
    (void)id;
    standin_calls++;
    return &x1_actor[0];
}
static int ex_motion_calls;
void x1_ACT_initExMotion(Actor *target, unsigned int slot, void *motion) {
    (void)target;
    (void)slot;
    (void)motion;
    ex_motion_calls++;
}
void x1_ACT_initMotion() {}
void x1_ACT_loadMotion() {}
void x1_ACT_loadResource() {}

/* The studio's cameras: script.c parks them at the start of a scene. */
static StudioCamera cameras[8];
void x1_xglStudioGetCamera(StudioCamera **camera, int index) {
    *camera = &cameras[index & 7];
}

/*
 * The window pool of main/twsys_init.c. Scripts hold references to windows, so the pool lies
 * in the game's range, as the real one has to once it is ported.
 */
#define WINDOW_COUNT 16
static TComponent *window_pool;
static int windows_made;
static int windows_disposed;

TComponent *x1_TWIN_create2(int index) {
    (void)index;
    if (!window_pool || !x1_script_ptr_ok(window_pool, sizeof(TComponent)))
        window_pool = x1_script_record_alloc(WINDOW_COUNT * sizeof(TComponent), "test window pool");
    if (!window_pool)
        return 0;
    return &window_pool[windows_made++ % WINDOW_COUNT];
}
void x1_TWIN_initScene(TComponent *window) {
    (void)window;
}
void x1_TWIN_initCF(void *window) {
    (void)window;
}
void x1_TWIN_dispose(TComponent *window) {
    (void)window;
    windows_disposed++;
}
void x1_TWSYS_init(void) {
    windows_made = 0;
}

/*
 * The resource system's file loader by name (RES_loadFileName of main/res_get_path.c): a
 * plain file under data\ by name. The stand-in reads it into the game's range through the
 * file layer and remembers what it was asked for. Null when the file does not exist.
 */
static char resource_names[8][64];
static int resource_requests;

void *x1_RES_loadFileName(int block, int type, const char *name, int flags) {
    char path[128];
    int size;
    void *data;

    (void)block;
    (void)type;
    (void)flags;
    snprintf(resource_names[resource_requests++ & 7], 64, "%s", name);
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

/*
 * The task scheduler of main/xgl_task.c: a pool of 0x80-byte slots, the active tasks as a
 * list, each task's callback run once per pass. A callback may remove its own task.
 */
#define TASK_COUNT 16
#define TASK_SLOT_SIZE 0x80
static XglTaskScheduler scheduler;
static _Alignas(16) unsigned char task_pool[TASK_COUNT][TASK_SLOT_SIZE];
static unsigned char task_used[TASK_COUNT];

XglTaskPrefix *x1_xglTaskEntryNext(XglTaskScheduler *owner, int (*callback)(XglTaskPrefix *task),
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

int x1_xglTaskRemove(XglTaskPrefix *task) {
    for (int i = 0; i < TASK_COUNT; i++) {
        if ((XglTaskPrefix *)task_pool[i] == task)
            task_used[i] = 0;
    }
    return 0;
}

static int active_tasks(void) {
    int count = 0;

    for (int i = 0; i < TASK_COUNT; i++)
        count += task_used[i];
    return count;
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

/* ---- The natives of the test ---- */
static int jump_requests;
static int jump_destination;
static int machine_resets;
static int sleep_calls;
static int threads_created;
static int threads_started;
static int thread_waits;
static JThread *created_threads[16];

/* What scriptReset_jump of main/runtime.c does to the machine: the reset and the start of
 * the destination. It runs when no script call is on the stack. */
static ScriptDbEntry *start_event(const char *path);
static void drain_trace(void);
static unsigned int opening_first, opening_calls, second_first;
static int jump_starts_second = 1;
static size_t heap_after_reset;

static void jump_reset(void) {
    drain_trace();
    opening_calls = x1_script_trace_total() - opening_first;
    machine_resets++;
    x1_SCRIPT_reset();
    heap_after_reset = x1_xheap_used();
    /* The game goes on to load the resources of the destination, whose resource script
     * names the scene to start. For event 1010 that is SCE01001. */
    second_first = x1_script_trace_total();
    if (jump_destination == 1010 && jump_starts_second)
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

/* System.sleep(int): suspends the thread for a number of frames, a negative count as 0. */
static void native_sleep(JThread *thread, VMSlot *arguments, VMSlot *result) {
    (void)result;
    sleep_calls++;
    thread->wait_kind = JTHREAD_WAIT_FRAMES;
    thread->wait_target.elapsed_frames = 0;
    thread->wait_parameter = arguments[0].i < 0 ? 0 : arguments[0].i;
    thread->resume_frames = thread->frame_depth;
    thread->flags |= JTHREAD_FLAG_CALL_RUNNING;
}

/* Thread.create(): a thread of kind DEFAULT with 4 frames and 64 slots. The script's Thread
 * object is the thread record itself. */
static void native_threadCreate(JThread *thread, VMSlot *arguments, VMSlot *result) {
    JThread *created = x1_JNI_createThread(JTHREAD_KIND_DEFAULT, 4, 64);

    (void)thread;
    (void)arguments;
    if (created && threads_created < 16)
        created_threads[threads_created] = created;
    threads_created++;
    /* The first word of a thread record is the class word of xeno/vm/Thread. */
    x1_slotSetRef(result, x1_JNI_bindRecord(created, x1_loadClass(x1_loadConstString("xeno/vm/Thread", -1), 0)));
}

/* Thread.setTarget(Object, String): the object, its method name()V and the hook that runs it. */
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

/* Thread.start(): resets the thread and makes it runnable from the next frame on. */
static void native_threadStart(JThread *thread, VMSlot *arguments, VMSlot *result) {
    JThread *target = x1_JNI_objectFromRef(x1_slotRef(&arguments[0]), sizeof(JThread));

    (void)thread;
    (void)result;
    if (!target)
        return;
    threads_started++;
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

/* The table that main/script.c registers at SCRIPT_init, with the name and the row layout of
 * the game's own table in main/runtime.c. */
VMNativeBinding x1_default_native[] = {
    {"Java_xeno_util_Runtime_jumpEvent__I", (void (*)())native_jumpEvent},
    {"Java_xeno_vm_System_sleep__I", (void (*)())native_sleep},
    {"Java_xeno_vm_Thread_create__", (void (*)())native_threadCreate},
    {"Java_xeno_vm_Thread_setTarget__Ljava_lang_Object_Ljava_lang_String_", (void (*)())native_threadSetTarget},
    {"Java_xeno_vm_Thread_start__", (void (*)())native_threadStart},
    {"Java_xeno_vm_Thread_stop__", (void (*)())native_threadStop},
    {0, 0},
};

/* A hook behind the trace: counts the calls of a frame and stops a thread that never comes
 * back, and stops one chosen thread through the machine's guard for the fault check. */
static int calls_this_frame;
static int runaway_threads;
static JThread *fault_target;
static int fault_injected;
static JThread *waiter;
static JThread *waited_for;
static int wait_injected;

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
    if (fault_target && thread == fault_target && !fault_injected) {
        fault_injected = 1;
        x1_JTHREAD_fault(thread, "stopped by the test");
        return 1;
    }
    /* What System.waitFor does for the thread of an object: the calling thread is suspended
     * until the other thread has finished its method. */
    if (waiter && thread == waiter && !wait_injected) {
        wait_injected = 1;
        thread->wait_kind = JTHREAD_WAIT_THREAD;
        thread->wait_target.thread = waited_for;
        thread->resume_frames = thread->frame_depth;
        thread->flags |= JTHREAD_FLAG_CALL_RUNNING;
        return 1;
    }
    return 0;
}

/* ---- The log of the test: the trace ring, emptied after every step ---- */
#define LOG_MAX 4096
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

static const X1ScriptTraceEntry *trace_at(unsigned int serial) {
    static X1ScriptTraceEntry none;

    return serial < logged && serial < LOG_MAX ? &trace_log[serial] : &none;
}

static void print_trace(unsigned int from, unsigned int limit) {
    for (unsigned int serial = from; serial < logged && serial < LOG_MAX && serial < from + limit; serial++) {
        const X1ScriptTraceEntry *entry = trace_at(serial);
        char line[400];

        x1_script_trace_format(entry, line, sizeof(line));
        printf("  %3u frame %3u thread %06x %s\n", serial - from + 1, entry->frame, (unsigned int)entry->thread, line);
    }
}

/* Starts an event the way the keyword "script" of a scene's resource script does. */
static ScriptDbEntry *start_event(const char *path) {
    ScriptDbEntry *entry;

    x1_SCRIPT_load2(path);
    entry = x1_SCRIPT_exec2();
    drain_trace();
    return entry;
}

static size_t base_mark;

static void test_start(void) {
    X1ScriptSlotInfo slot;

    x1_GameLoopState.scheduler = &scheduler;
    x1_setNativeHook(test_hook);
    x1_SCRIPT_traceNatives(1);
    CHECK(x1_SCRIPT_init(0) == 0);
    CHECK(x1_defaultVM != 0 && x1_stageVM != 0 && x1_evtVM[0] != 0 && x1_evtVM[1] != 0);
    CHECK(x1_classJava_xeno_Scene != 0 && x1_classJava_xeno_Stage != 0 && x1_classJava_xeno_util_Window != 0);
    CHECK(x1_JNI_loadClassDB(VM_CLASS_DB_READ + 0, 0) != 0 && x1_JNI_loadClassDB(VM_CLASS_DB_READ + 1, 0) != 0);
    base_mark = x1_xheap_used();
    x1_SCRIPT_getSlot(0, &slot);
    CHECK(slot.class_image == 0 && slot.thread == 0 && slot.registered == 0);
    printf("after SCRIPT_init: %zu heap bytes, %d threads\n", base_mark, x1_JTHREAD_count(0));
    CHECK_INT(x1_JTHREAD_count(0), 5);
}

/* The opening event: SCE010OP is a scene whose play() returns at once. The observer of the
 * scene waits out the fade time and runs the scene's cleanup(), which asks for the jump. */
static void test_opening(void) {
    ScriptDbEntry *entry;
    X1ScriptSlotInfo slot;
    int frames = 0;

    opening_first = x1_script_trace_total();
    entry = start_event(OPENING_PATH);
    CHECK(entry != 0);
    x1_SCRIPT_getSlot(0, &slot);
    CHECK(slot.class_image != 0 && x1_script_in_range(slot.class_image));
    CHECK(slot.active != 0 && strcmp(slot.active, "SCEDummy") == 0);
    CHECK_INT(slot.skip_count, 0);
    CHECK(slot.thread != 0 && slot.thread->kind == JTHREAD_KIND_STAGE);
    CHECK(slot.thread != 0 && x1_JNI_isInstanceOf(slot.thread->object, x1_classJava_xeno_Scene));
    CHECK(slot.registered != 0);
    CHECK(x1_GameLoopState.flags & 0x800);
    CHECK_INT(x1_GameLoopState.kind, 3);
    CHECK_INT(active_tasks(), 1);
    CHECK_INT(resource_requests, 2);
    CHECK_INT(ex_motion_calls, 1);
    CHECK_INT(windows_made, 1);
    printf("resource files asked for: %s, %s\n", resource_names[0], resource_names[1]);
    while (!machine_resets && frames < FRAME_LIMIT) {
        run_frame();
        frames++;
    }
    printf("SCE010OP: jump after %d frames, native calls:\n", frames);
    print_trace(opening_first, 4);
    CHECK_INT(jump_requests, 1);
    CHECK_INT(jump_destination, 1010);
    CHECK_INT(opening_calls, 4);
    CHECK(strcmp(trace_at(opening_first)->binding, "Java_xeno_util_Input_create__I") == 0);
    CHECK_INT(trace_at(opening_first)->arguments[0], 0);
    CHECK(strcmp(trace_at(opening_first)->text, "0") == 0);
    CHECK(strcmp(trace_at(opening_first + 1)->binding, "Java_xeno_vm_System_println__Ljava_lang_String_") == 0);
    CHECK(strcmp(trace_at(opening_first + 1)->text, "\"Event Out\"") == 0);
    CHECK(strcmp(trace_at(opening_first + 2)->binding, "Java_xeno_vm_System_println__Ljava_lang_String_") == 0);
    CHECK(strcmp(trace_at(opening_first + 2)->text, "\"XEVEJNAME:SCE01001\"") == 0);
    CHECK(strcmp(trace_at(opening_first + 3)->binding, "Java_xeno_util_Runtime_jumpEvent__I") == 0);
    CHECK(strcmp(trace_at(opening_first + 3)->class_name, "xeno/util/Runtime") == 0);
    CHECK(strcmp(trace_at(opening_first + 3)->method_name, "jumpEvent") == 0);
    CHECK(strcmp(trace_at(opening_first + 3)->text, "1010") == 0);
    CHECK_INT(trace_at(opening_first + 3)->bound, 1);
    CHECK_INT(trace_at(opening_first)->bound, 0);
    /* The reset emptied the heap down to its mark before the next scene was loaded. */
    CHECK_INT(machine_resets, 1);
    CHECK_INT(heap_after_reset, base_mark);
    /* The observer of the opening went on behind the jump and removed itself. The one of the
     * scene that the jump started is in the scheduler. */
    CHECK_INT(active_tasks(), 1);
}

/* Calls of one thread in the log from serial `from` on. */
static unsigned int calls_of(const JThread *thread, unsigned int from) {
    zref reference = zref_from_ptr(thread);
    unsigned int count = 0;

    for (unsigned int serial = from; serial < logged && serial < LOG_MAX; serial++)
        count += trace_log[serial].thread == reference;
    return count;
}

/* The natives that a script called, by class, with the number of calls of each. */
static void print_summary(unsigned int from) {
    static char done[LOG_MAX];

    memset(done, 0, sizeof(done));
    for (unsigned int first = from; first < logged && first < LOG_MAX; first++) {
        const char *class_name = trace_log[first].class_name;
        unsigned int total = 0;
        int listed = 0;

        if (done[first])
            continue;
        for (unsigned int serial = first; serial < logged && serial < LOG_MAX; serial++)
            total += strcmp(trace_log[serial].class_name, class_name) == 0;
        printf("  %s, %u calls:", class_name, total);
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
            printf("%s %s%s x%u%s", listed++ ? "," : "", trace_log[serial].method_name, trace_log[serial].descriptor,
                   count, trace_log[serial].bound ? " (test native)" : "");
        }
        printf("\n");
    }
}

/* The first event scene, which the jump started: its build, its threads, a suspended
 * thread that resumes, and a thread that is stopped while the others go on. */
static void test_second(void) {
    X1ScriptSlotInfo slot;
    JThread *scene_thread;
    JThread *clock_thread;
    JThread *service_thread;
    unsigned int sleep_serial = 0;
    unsigned int before;
    unsigned int faults;
    int faulted = 0;
    int sleep_frame = -1;
    int resume_frame = -1;
    int suspended_seen = 0;
    int waited;

    x1_SCRIPT_getSlot(0, &slot);
    CHECK(slot.active != 0 && strcmp(slot.active, "SCE01001") == 0);
    CHECK(slot.thread != 0);
    scene_thread = slot.thread;
    if (!scene_thread)
        return;
    /* The event mode is on. The flag of an event scene is not: the observer of the opening
     * went on behind the jump, which started this scene, and cleared the flag that the start
     * had set. The original does the same when cleanup() of a scene jumps to an event. */
    CHECK(x1_GameLoopState.kind == 3);
    CHECK(!(x1_GameLoopState.flags & 0x800));
    printf("SCE01001: %u native calls while the scene was built (constructor, members, init)\n",
           x1_script_trace_total() - second_first);
    /* The scene's init made two threads that it does not start. */
    CHECK_INT(threads_created, 2);
    CHECK_INT(x1_JTHREAD_count(0), 8);
    CHECK(created_threads[0] != 0 && created_threads[0]->method != 0 &&
          created_threads[0]->object == scene_thread->object);
    CHECK(created_threads[0] != 0 && x1_JNI_isInstanceOf(created_threads[0], x1_classObject));

    for (int frame = 0; frame < SECOND_FRAMES; frame++) {
        run_frame();
        /* The scene thread one frame after its first sleep: suspended inside play(). */
        if (frame == 1) {
            suspended_seen = (scene_thread->flags & JTHREAD_FLAG_CALL_RUNNING) && scene_thread->frame_depth > 0 &&
                             scene_thread->wait_kind == JTHREAD_WAIT_FRAMES;
        }
    }
    printf("SCE01001 after %d frames: %u native calls, %d threads, %d sleeps\n", SECOND_FRAMES,
           x1_script_trace_total() - second_first, x1_JTHREAD_count(0), sleep_calls);
    printf("first %d native calls of SCE01001:\n", LISTED_CALLS);
    print_trace(second_first, LISTED_CALLS);
    printf("natives that SCE01001 called in %d frames, by class:\n", SECOND_FRAMES);
    print_summary(second_first);
    CHECK_INT(log_lost, 0);
    CHECK_INT(runaway_threads, 0);

    /* Thread creation: play() made a clock thread, which made a service thread. Both run
     * every frame beside the scene thread. */
    CHECK_INT(threads_created, 4);
    CHECK_INT(x1_JTHREAD_count(0), 10);
    clock_thread = created_threads[2];
    service_thread = created_threads[3];
    CHECK(clock_thread != 0 && service_thread != 0);
    if (!clock_thread || !service_thread)
        return;
    CHECK(clock_thread->kind == JTHREAD_KIND_DEFAULT && clock_thread->reset == x1_JTHREAD_default);
    CHECK(strcmp(((JavaMethod *)clock_thread->method)->name->bytes, "Timechk_main") == 0);
    CHECK(strcmp(((JavaMethod *)service_thread->method)->name->bytes, "Timerchk_srv_main") == 0);
    CHECK(calls_of(clock_thread, second_first) >= (unsigned int)SECOND_FRAMES - 2);
    CHECK(calls_of(service_thread, second_first) >= (unsigned int)SECOND_FRAMES - 4);
    /* The clock thread stopped the service thread and started it again at the cut change. */
    CHECK(threads_started >= 3);

    /* Suspend and resume: the scene thread called sleep(60) and made its next native call
     * 60 frames later, from the instruction behind the call. */
    for (unsigned int serial = second_first; serial < logged && serial < LOG_MAX; serial++) {
        const X1ScriptTraceEntry *entry = &trace_log[serial];

        if (entry->thread != zref_from_ptr(scene_thread))
            continue;
        if (sleep_frame < 0) {
            if (strcmp(entry->method_name, "sleep") == 0 && entry->arguments[0] == 60) {
                sleep_frame = (int)entry->frame;
                sleep_serial = serial;
            }
        } else if (resume_frame < 0) {
            resume_frame = (int)entry->frame;
            printf("suspend and resume: sleep(60) in frame %d, next call of the thread in frame %d: %s.%s\n",
                   sleep_frame, resume_frame, entry->class_name, entry->method_name);
        }
    }
    CHECK(sleep_frame >= 0 && sleep_serial != 0);
    CHECK_INT(resume_frame - sleep_frame, 60);
    CHECK(suspended_seen);

    /* A guard stops the service thread at its next native call. It stays stopped, and the
     * clock thread and the scene thread go on. */
    faults = x1_script_fault_count();
    fault_target = service_thread;
    run_frame();
    CHECK(fault_injected);
    CHECK_INT(x1_script_fault_count(), faults + 1);
    CHECK(service_thread->flags & JTHREAD_FLAG_FAULTED);
    CHECK(!(service_thread->flags & JTHREAD_FLAG_RUNNABLE));
    printf("guard: %s\n", x1_script_last_fault());
    before = logged;
    waited = scene_thread->wait_target.elapsed_frames;
    for (int frame = 0; frame < 20; frame++)
        run_frame();
    CHECK_INT(calls_of(service_thread, before), 0);
    CHECK_INT(calls_of(clock_thread, before), 20);
    /* The scene thread is in a long sleep here: its count of waited frames goes on. */
    CHECK(scene_thread->flags & JTHREAD_FLAG_CALL_RUNNING);
    CHECK_INT(scene_thread->wait_target.elapsed_frames - waited, 20);
    CHECK_INT(x1_JTHREAD_count(&faulted), 10);
    CHECK_INT(faulted, 1);
    CHECK_INT(x1_script_fault_count(), faults + 1);
    CHECK(!(scene_thread->flags & JTHREAD_FLAG_FAULTED) && !(clock_thread->flags & JTHREAD_FLAG_FAULTED));
    printf("stopped thread: 0 calls in 20 frames, clock thread %u calls, scene thread %d frames further in its sleep\n",
           calls_of(clock_thread, before), scene_thread->wait_target.elapsed_frames - waited);
    fault_target = 0;
}

/* The end of the event: the observer runs the scene's cleanup() after the fade time, and the
 * next start drops the scene's classes, objects and threads. */
static void test_end(void) {
    X1ScriptSlotInfo slot;
    void *image;
    unsigned int before = logged;
    int frames = 0;
    int result;

    x1_SCRIPT_getSlot(0, &slot);
    image = slot.class_image;
    CHECK(image != 0 && x1_script_ptr_ok(image, 16));
    CHECK(x1_findConstString("Timechk_main", 12) != 0);
    CHECK(x1_xheap_used() > base_mark);
    CHECK_INT(active_tasks(), 1);
    x1_SCRIPT_eventFinish();
    while (active_tasks() != 0 && frames < FRAME_LIMIT) {
        run_frame();
        frames++;
    }
    printf("end of the event: %d frames, native calls of cleanup():\n", frames);
    for (unsigned int serial = before; serial < logged && serial < LOG_MAX; serial++) {
        if (trace_log[serial].thread == zref_from_ptr(x1_stageVM))
            print_trace(serial, 1);
    }
    CHECK(!(x1_GameLoopState.flags & 0x800));
    CHECK_INT(x1_GameLoopState.kind, 2);
    CHECK_INT(active_tasks(), 0);
    CHECK(frames > 30 && frames < 40);
    CHECK(calls_of(x1_stageVM, before) > 0);

    /* The next thing the game starts has no script: the scene's heap mark is popped. */
    result = x1_SCRIPT_load2(MISSING_PATH);
    CHECK(result < 0);
    x1_SCRIPT_exec2();
    CHECK_INT(x1_xheap_used(), base_mark);
    CHECK_INT(x1_JTHREAD_count(0), 5);
    CHECK(x1_findConstString("Timechk_main", 12) == 0);
    CHECK(x1_loadClass(x1_loadConstString2("SCE01001", -1), 0) == 0);
    x1_SCRIPT_getSlot(0, &slot);
    CHECK(slot.class_image == 0 && slot.active == 0 && slot.thread == 0 && slot.registered == 0);
    x1_SCRIPT_getSlot(1, &slot);
    CHECK_INT(slot.registered, 0);
    /* The volume's memory is released when the slot is loaded again, as the original reused
     * the slot's buffer. */
    CHECK(slot.class_image == image);
    x1_SCRIPT_load2(MISSING_PATH);
    x1_SCRIPT_getSlot(1, &slot);
    CHECK(slot.class_image == 0);
    CHECK(!x1_script_ptr_ok(image, 16));
    x1_SCRIPT_exec2();
    printf("after the event: %zu heap bytes, the mark is %zu\n", x1_xheap_used(), base_mark);
}

/*
 * One script thread waits for another. The opening scene is started again. Its scene thread
 * runs play(), which returns at once. A second thread runs the scene's constructor and is
 * suspended at its first native call with a wait for the scene thread. The wait ends in the
 * frame after the scene thread is done, takes that thread's DONE flag as the original does,
 * and the constructor goes on behind the call.
 */
static void test_wait(void) {
    X1ScriptSlotInfo slot;
    JThread *scene_thread;
    JThread *second;
    JavaClass *clazz;
    unsigned int before;
    int frames = 0;

    jump_starts_second = 0;
    start_event(OPENING_PATH);
    x1_SCRIPT_getSlot(0, &slot);
    scene_thread = slot.thread;
    CHECK(scene_thread != 0 && (scene_thread->flags & JTHREAD_FLAG_RUNNABLE));
    if (!scene_thread)
        return;
    clazz = x1_JNI_getObjectClass(scene_thread->object);
    second = x1_JNI_createThread(JTHREAD_KIND_DEFAULT, 4, 64);
    CHECK(clazz != 0 && second != 0);
    if (!clazz || !second)
        return;
    second->object = scene_thread->object;
    second->method = x1_findMethod(clazz, x1_NAME_Constructor, x1_TYPE_Void);
    second->reset = x1_JTHREAD_default;
    second->flags |= JTHREAD_FLAG_RUNNABLE;
    CHECK(second->method != 0);
    waiter = second;
    waited_for = scene_thread;
    wait_injected = 0;
    before = logged;

    /* Frame 1: the scene thread finishes, the second thread starts and is suspended. */
    run_frame();
    CHECK(wait_injected);
    CHECK(!(scene_thread->flags & JTHREAD_FLAG_RUNNABLE));
    CHECK(scene_thread->flags & JTHREAD_FLAG_DONE);
    CHECK(second->flags & JTHREAD_FLAG_CALL_RUNNING);
    CHECK(second->frame_depth > 0 && second->resume_frames == second->frame_depth);
    CHECK_INT(calls_of(second, before), 1);
    /* Frame 2: the wait is over. The frames are replayed and the constructor returns. */
    run_frame();
    CHECK(!(scene_thread->flags & JTHREAD_FLAG_DONE));
    CHECK(second->flags & JTHREAD_FLAG_DONE);
    CHECK(!(second->flags & (JTHREAD_FLAG_CALL_RUNNING | JTHREAD_FLAG_WOKEN | JTHREAD_FLAG_RUNNABLE)));
    CHECK_INT(second->frame_depth, 0);
    CHECK_INT(second->stack_offset, 0);
    CHECK_INT(calls_of(second, before), 1);
    printf("wait for a thread: suspended in frame 1, done in frame 2 with flags 0x%x\n", second->flags);
    waiter = 0;

    /* The wait took the DONE flag that the scene's observer looks for, so the scene does not
     * end by itself. The game's signal for the end of an event ends it: cleanup() asks for
     * the jump again, and the machine is reset from the observer. */
    for (int frame = 0; frame < 40; frame++)
        run_frame();
    CHECK(x1_GameLoopState.flags & 0x800);
    CHECK_INT(machine_resets, 1);
    x1_SCRIPT_eventFinish();
    while (machine_resets < 2 && frames < FRAME_LIMIT) {
        run_frame();
        frames++;
    }
    CHECK_INT(machine_resets, 2);
    CHECK_INT(jump_requests, 2);
    CHECK_INT(heap_after_reset, base_mark);
    CHECK_INT(x1_JTHREAD_count(0), 5);
    CHECK_INT(active_tasks(), 0);
}

/* A thread of a character: its hook finds the engine record through the "peer" field of the
 * script object. Here the record is a static one behind a peer handle. */
static void test_peers(void) {
    static struct {
        unsigned int flags;
    } actor_record, forgotten_record;
    static unsigned char outside_record[64];
    unsigned int faults = x1_script_fault_count();
    JavaField *field = x1_lookupClassField(x1_classJava_xeno_Chr, x1_loadConstString("peer", -1), 0);
    SceneObject chr = x1_newObject(x1_classJava_xeno_Chr);
    JThread *thread = x1_JNI_createThread(JTHREAD_KIND_CHR, 4, 48);
    StagePeerRecord *stage;
    TComponent *window;
    unsigned char *record;
    unsigned int before;
    char text[32];
    zref handle;
    zref reference;

    CHECK(field != 0 && chr != 0 && thread != 0);
    if (!field || !chr || !thread)
        return;

    /* Handles: stable, in the range, and followed only through x1_script_peer. */
    handle = x1_script_peer_register(&actor_record);
    CHECK(handle != 0 && handle < zmem_range_size());
    CHECK_INT(x1_script_peer_register(&actor_record), handle);
    CHECK(x1_script_peer(handle) == &actor_record);
    CHECK(x1_script_peer_register(&forgotten_record) != handle);
    reference = x1_script_peer_register(&forgotten_record);
    x1_script_peer_forget(&forgotten_record);
    CHECK(x1_script_peer(reference) == 0);
    CHECK_INT(x1_script_fault_count(), faults + 1);
    CHECK(x1_script_peer(0) == 0);
    CHECK_INT(x1_script_fault_count(), faults + 1);

    /* A record in the range is its own peer reference. One outside has no reference: it is
     * reported once. */
    record = x1_script_record_alloc(64, "test record");
    CHECK(record != 0 && x1_script_in_range(record) && record[63] == 0);
    reference = x1_script_record_ref(record, "a test record");
    CHECK(reference != 0 && x1_script_peer(reference) == record);
    CHECK_INT(x1_script_record_ref(outside_record, "a static test record"), 0);
    CHECK_INT(x1_script_record_ref(outside_record, "a static test record"), 0);
    CHECK_INT(x1_script_fault_count(), faults + 2);
    printf("guard: %s\n", x1_script_last_fault());

    /* The character's thread: not run while the record says busy, run when it is idle. */
    *(zref *)((unsigned char *)chr + field->offset) = handle;
    thread->object = chr;
    thread->method =
        x1_findMethod(x1_classJava_xeno_Chr, x1_loadConstString("init", -1), x1_loadConstString("(I)V", -1));
    thread->reset = x1_JTHREAD_defaultChr;
    thread->flags |= JTHREAD_FLAG_RUNNABLE;
    CHECK(thread->method != 0);
    actor_record.flags = 2;
    before = logged;
    run_frame();
    run_frame();
    CHECK_INT(calls_of(thread, before), 0);
    CHECK(thread->flags & JTHREAD_FLAG_RUNNABLE);
    actor_record.flags = 0;
    run_frame();
    CHECK(calls_of(thread, before) > 0);
    CHECK((thread->flags & JTHREAD_FLAG_DONE) && !(thread->flags & JTHREAD_FLAG_RUNNABLE));
    printf("character thread behind a peer handle: Chr.init(int) made %u native calls once its record was idle\n",
           calls_of(thread, before));
    /* A character without a peer: its thread is stopped with a report, alone. */
    *(zref *)((unsigned char *)chr + field->offset) = 0;
    x1_JNI_initThread(thread);
    thread->flags |= JTHREAD_FLAG_RUNNABLE;
    run_frame();
    CHECK(thread->flags & JTHREAD_FLAG_FAULTED);
    CHECK_INT(x1_script_fault_count(), faults + 3);

    /* Engine records as script objects: a window, the stage's peer record. */
    window = x1_TWIN_create2(-1);
    CHECK(x1_JNI_bindRecord(window, x1_classJava_xeno_util_Window) == zref_from_ptr(window));
    CHECK(x1_JNI_isInstanceOf(window, x1_classJava_xeno_util_Window));
    CHECK(!x1_JNI_isInstanceOf(window, x1_classJava_xeno_Chr));
    CHECK(x1_JNI_isInstanceOfRef(zref_from_ptr(window), x1_classObject));
    stage = x1_STAGE_create(7);
    CHECK(stage != 0 && x1_script_in_range(stage) && stage->words[STAGE_PEER_ID_INDEX] == 7);
    CHECK(x1_STAGE_create(9) == stage && stage->words[STAGE_PEER_ID_INDEX] == 9);

    /* Strings between C and scripts. */
    reference = zref_from_ptr(x1_JNI_newStringUTF("KOS-MOS", -1));
    CHECK(reference != 0 && x1_JNI_isInstanceOfRef(reference, x1_classString));
    CHECK_INT(x1_JNI_getStringUTF(reference, text, sizeof(text)), 7);
    CHECK(strcmp(text, "KOS-MOS") == 0);
    CHECK_INT(x1_JNI_getStringUTF(reference, text, 4), 3);
    CHECK(strcmp(text, "KOS") == 0);
    CHECK_INT(x1_JNI_getStringUTF(0, text, sizeof(text)), -1);
    CHECK_INT(x1_script_fault_count(), faults + 4);
    CHECK_INT(reports[ZDBG_KIND_INVARIANT], 0);
}

/* The debugger: the thread list, a breakpoint on the method that a thread is in, the stop that
 * holds the machine's update, the single step and the resume. */
static void test_debugger(void) {
    const JThread *thread;
    const JThread *found = 0;
    char name[96];
    char state[64];
    int listed = 0;
    unsigned int total;
    unsigned int updates;

    for (thread = x1_script_debug_first_thread(); thread != 0; thread = x1_script_debug_next_thread(thread)) {
        listed++;
        CHECK(x1_script_debug_thread_valid(thread));
        x1_script_debug_state_text(thread, state, sizeof(state));
        CHECK(state[0] != 0);
        CHECK(strcmp(x1_script_debug_kind_name(thread->kind), "?") != 0);
        if (!found && (thread->flags & JTHREAD_FLAG_RUNNABLE) && thread->kind != 0 &&
            x1_script_debug_current_method(thread, 0) != 0)
            found = thread;
    }
    CHECK_INT(listed, x1_JTHREAD_count(0));
    CHECK(!x1_script_debug_thread_valid((const JThread *)&state));
    CHECK(!x1_script_debug_stopped() && x1_script_debug_hold() == 0);
    CHECK(found != 0);
    if (!found)
        return;
    snprintf(name, sizeof(name), "%s.%s", x1_script_debug_class_name(x1_script_debug_current_method(found, 0)),
             x1_script_debug_method_name(x1_script_debug_current_method(found, 0)));
    printf("debugger: breakpoint %s\n", name);
    /* A name that no method has does not stop the machine. */
    x1_script_debug_set_break("NoSuchClass.noSuchMethod");
    CHECK_INT(x1_script_debug_hold(), 0);
    x1_script_debug_set_break(name);
    CHECK_INT(x1_script_debug_hold(), 1);
    CHECK(x1_script_debug_stopped());
    CHECK_INT(x1_script_debug_hit_count(), 1);
    CHECK(x1_script_debug_stopped_thread() != 0);
    CHECK(strcmp(x1_script_debug_method_name(x1_script_debug_current_method(x1_script_debug_stopped_thread(), 0)),
                 x1_script_debug_method_name(x1_script_debug_current_method(found, 0))) == 0);
    /* While it is stopped no script thread advances. */
    total = x1_script_trace_total();
    updates = x1_script_debug_update_count();
    for (int i = 0; i < 5; i++)
        x1_SCRIPT_update();
    CHECK_INT(x1_script_trace_total(), total);
    CHECK_INT(x1_script_debug_update_count(), updates);
    /* One step lets one update through. */
    x1_script_debug_step_frame();
    CHECK_INT(x1_script_debug_hold(), 0);
    CHECK_INT(x1_script_debug_hold(), 1);
    CHECK(x1_script_debug_stopped());
    /* A resume lets the machine run, and the thread that has not moved does not hit again. */
    x1_script_debug_resume();
    CHECK(!x1_script_debug_stopped());
    CHECK_INT(x1_script_debug_hold(), 0);
    CHECK_INT(x1_script_debug_hit_count(), 1);
    x1_script_debug_pause();
    CHECK(x1_script_debug_stopped() && x1_script_debug_stopped_thread() == 0);
    x1_script_debug_resume();
    x1_script_debug_set_break("");
    CHECK(!x1_script_debug_stopped());
    CHECK_INT(x1_script_debug_hold(), 0);
}

static ZpkPack *pack;
static ZfsSystem *files;

void x1_ControlEntry(void *argument) {
    (void)argument;
    test_start();
    test_opening();
    test_second();
    test_debugger();
    test_end();
    test_wait();
    test_peers();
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
