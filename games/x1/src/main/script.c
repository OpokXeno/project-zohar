#include "common.h"
#include "script.h"
#include "main/game_loop_state.h"
#include "jni.h"
#include "init_class_db.h"
#include "string_utf_get_hash.h"
#include "map_2.h"
#include "unit.h"
#include "shared.h"
#include "main/act_1.h"
#include "main/jni.h"
#include "x1_script_debug.h"
#include "main/xgl_cd.h"
#include "main/xgl_thread.h"
#include "main/xgl_render.h"
#include "main/xgl_2.h"
#include "main/Undulate.h"
#include "main/act_2.h"
#include "main/db_light_write.h"
#include "main/exm_2.h"
#include "main/find_native_method.h"
#include "main/fx_screen_mask.h"
#include "main/game.h"
#include "main/game_camera.h"
#include "main/game_debug_menu.h"
#include "main/game_init_camera.h"
#include "main/game_movie.h"
#include "main/game_pause_disp.h"
#include "main/jthread.h"
#include "main/map_1.h"
#include "main/map_2.h"
#include "main/msg_init.h"
#include "main/near_dir.h"
#include "main/stage_1.h"
#include "main/xgl_task.h"
#include "main/nml_model_set.h"
#include "main/party.h"
#include "main/res_get_path.h"
#include "main/rsrc.h"
#include "x1_original_defect.h"
#include "zohar/zlog.h"
#include "main/scene_1.h"
#include "main/sef_print.h"
#include "main/string_utf_get_hash.h"
#include "main/tcamera.h"
#include "main/twsys_init.h"
#include "main/tslider_create.h"
#include "main/xgl_font.h"
#include "main/xgl_pad.h"
#include "main/xgl_sound.h"

#define call_method_signature_void sig_2
#define call_method_signature_int sig_3
#define call_method_signature_int_int sig_4

#define SCRIPT_FADE_COLOR(red, green, blue)                                                                            \
    (0x7F000000 + ((int)((red) * 127.0f) << 16) + ((int)((green) * 127.0f) << 8) + (int)((blue) * 127.0f))

/* GameLoopState.flags bits tested or toggled by the script, talk and debug code. */
#define GAME_LOOP_FLAG_DEBUG_MENU 0x1           /* a debug menu task owns the screen */
#define GAME_LOOP_FLAG_TALK_BLOCKED 0x20        /* no talk task starts, running ones abort */
#define GAME_LOOP_FLAG_ENTERED_RUNNING 0x400    /* the "entered" handler is executing */
#define GAME_LOOP_FLAG_EVENT_SCENE 0x800        /* an event scene is playing */
#define GAME_LOOP_FLAG_TALKING 0x1000           /* an actor talk command is running */
#define GAME_LOOP_FLAG_ENTERED_PENDING 0x100000 /* "entered" call queued by SCRIPT_execEntered */
#define GAME_LOOP_FLAG_FUNC_CALLED 0x200000     /* funcObserver finished a script call */

/* GameLoopState.kind values set by the script system. */
enum GameLoopKind {
    GAME_MODE_FIELD = 2,     /* free-roaming field/map play */
    GAME_MODE_EVENT = 3,     /* an event scene is running */
    GAME_MODE_DEBUG_TOOL = 7 /* "Tool" debug menu entry (cursor tool) */
};

/* Debug menu entries, in the order of the SCRIPT_debugMenu item text. */
enum ScriptDebugMenuItem {
    DEBUG_MENU_SCRIPT_EXEC,
    DEBUG_MENU_BG_CHANGE,
    DEBUG_MENU_VIRTUAL_M,
    DEBUG_MENU_TOOL,
    DEBUG_MENU_LIGHT,
    DEBUG_MENU_MEMORY_INFO,
    DEBUG_MENU_WIND
};

/* VirtualM debug switches (vmSwitchStr pairs); item 4 is the event monitor. */
#define VM_DEBUG_ITEM_MONITOR 4
#define VM_DEBUG_MASK_MONITOR 0x10

/*
 * Scene system memory layout. The original carved the heap of the machine, two buffers of
 * 0x8000 bytes for system.evt and base.evt and two class images of 0x2D000 bytes out of the
 * work memory that SCRIPT_init was given, and its development loader read the motion pack
 * and the event data of a script to four fixed addresses above 32 MiB. In the port every
 * file image is its own allocation of the game's memory range, as large as the file, and the
 * heap comes from the same range (x1_script_mem.h).
 */
#define SCRIPT_JNI_HEAP_SIZE 0x40000 /* the size the heap reports as its limit */
#define SCRIPT_SECTOR_SIZE 2048      /* the file layer fills whole sectors */
/* JNI class database slots. */
#define JNI_CLASS_SLOT_SYSTEM 0
#define JNI_CLASS_SLOT_BASE 1
#define JNI_CLASS_SLOT_SCRIPT0 2
#define JNI_CLASS_SLOT_SCRIPT1 3
/* JNI_createThread frame sizes and VM counts. */
#define SCRIPT_VM_STACK_WORDS 8
#define SCRIPT_DEFAULT_VM_FRAME_WORDS 0x80
#define SCRIPT_STAGE_VM_FRAME_WORDS 0x46
#define SCRIPT_EVENT_VM_FRAME_WORDS 0x40
#define SCRIPT_EVENT_VM_COUNT 2
#define SCRIPT_JS_CLASS_CAPACITY 0x40
#define SCRIPT_JS_METHOD_CAPACITY 8

/* Scene change timing (frames). */
#define SCRIPT_DEFAULT_FADE_FRAMES 30
#define SCRIPT_SCENE_CHANGE_FRAMES 25
#define SCRIPT_CAMERA_PARK_POSITION 1000000.0f /* stage camera moved far away */
#define RENDER_CLEAR_COLOR_BLACK 0x80000000    /* opaque black, alpha 0x80 */

/* Talk cancel test on PadData.button_state: the "pressed" halfword sits at bits
 * 16-31, so the mask is PAD_CIRCLE | PAD_CROSS and the value PAD_CROSS alone. */
#define SCRIPT_TALK_CANCEL_MASK 0x600000
#define SCRIPT_TALK_CANCEL_CROSS 0x400000

/* Pause screen (START pauses, TRIANGLE skips the event): frames before the
 * pause button is read again. */
#define PAUSE_INPUT_DELAY 0x20
#define PAUSE_SKIP_INPUT_DELAY 0x40

/* Slider window state meaning the window has been answered. */
#define SCRIPT_WINDOW_STATE_DONE 2

/* Debug tool layout and limits. */
#define SCRIPT_PATH_MAX 0x100
#define DEBUG_MAP_NO_MAX 2000
#define DEBUG_SLIDER_X 256.0f
#define DEBUG_SLIDER_Y 224.0f
#define DEBUG_MEMORY_TOTAL_KB 0x100
#define LIGHT_FILE_COUNT 100
#define LIGHT_FILE_LAST 99

/* One 16-byte store clears the debug menu storage. */
typedef unsigned int Quadword __attribute__((mode(TI)));

typedef void (*JSNativeMethod)(void);

/* Longest name of a script's main class that a slot keeps. */
#define SCRIPT_CLASS_NAME_MAX 96

/* TU-local observer and CallMethod declarations. */
/*
 * One scriptDB element, indexed by currentScriptDB (0x1C bytes in the original).
 *
 * The class image is an allocation of the game's range that this file makes for each load
 * and releases when the next script is loaded into the slot. The motion pack and the event
 * data are either such allocations too (owns_motion_data, owns_pdb) or files of the
 * resource system.
 */
typedef struct ScriptDbEntry {
    void *class_image;  /* +0x0: class database image read from the script file */
    void *motion_data;  /* +0x4: extra-motion pack read next to the script file (.fpk) */
    void *pdb;          /* +0x8: event data used for resource lookup */
    const char *active; /* +0xC: first class name returned by JNI_searchClasses */
    JThread *thread;    /* +0x10: the JNI-created VM thread of the script's main object */
    int class_slot;     /* +0x14: class database slot the image is loaded into */
    int skip_count;     /* +0x18: class-name skip count JNI_searchClasses reported */
    unsigned char owns_motion_data;
    unsigned char owns_pdb;
    /* The class name that active points at. The original pointed into the class image. */
    char active_name[SCRIPT_CLASS_NAME_MAX];
} ScriptDbEntry;

typedef struct ScriptEventDebugState {
    int mode;
    unsigned int flags;
    int selected;
} ScriptEventDebugState;

typedef union ScriptPathPrefix {
    char bytes[16];
    unsigned long long words[2];
} ScriptPathPrefix;

enum ScriptDebugWord { SCRIPT_DEBUG_MODE, SCRIPT_DEBUG_FLAGS, SCRIPT_DEBUG_SELECTION };

/* The script folder of the development host, read by the development loader and listed by the
 * ScriptExec file dialog. The original shared the text with the script slider tool
 * (tsliderLiteralTable). The folder is not on the disc, so loads from it find nothing. */
static const char debugBaseDirPath[] = "host0:/home/xeno/script/";
extern const char x1_lightClassName[];
extern const char x1_systemEvtPath[];
extern const char x1_baseEvtPath[];
extern const char x1_memoryUsageFormat[];
/* The method that an event scene starts with. */
static const char scriptSceneStartName[] = "play";
extern const char x1_sceneStageClassPath[];
extern char x1_fpkExtension[];
extern char x1_arcExtension[];
extern const ScriptPathPrefix x1_mtnpackPathPrefix;
extern const char x1_evtMonitorLabel[];
extern const char x1_evtActorFormat[];
extern const char x1_evtFlagsFormat[];
extern const char x1_evtPositionFormat[];
extern const char x1_evtRotationFormat[];
extern const char x1_evtUnitFormat[];
extern char x1_unknownBaseName[];
extern char x1_cmdLabel[];
extern char x1_moveLabel[];
extern char x1_separatorLabel[];
extern const char x1_evtFrameFormat[];
extern char x1_classMethodFormat[];
extern const char x1_fileOffText[24];
extern const char x1_execOffText[24];
extern const char x1_execOnText[24];
extern const char x1_monitorOffText[24];
extern const char x1_initOnText[24];
extern const char x1_memoryOnText[24];
extern const char x1_memoryOffText[24];
extern const char x1_initOffText[24];
extern const char x1_monitorOnText[24];
extern const char x1_fileOnText[24];

extern void *x1_PLAY_getCurrent(void);
extern void x1_PLAY_setupDefault(void *play);
extern void x1_actTalkAfter(SceneObject object);
extern void x1_nmlModelSetFadeOut(int frames, int option);
extern void x1_nmlModelSendSignalEventFinish(void);
extern void x1_xglRenderClearColor(u32 color);
extern void x1_xglStudioGetCamera(StudioCamera **camera_out, int camera_index);
extern void x1_xglCameraClipRangeDefault(StudioCamera *camera);

void x1_createTalkTask(void *x1_actor, const char *method_name);
#include "main/js_init.h"

int x1_loadScriptCD(ScriptDbEntry *entry, const char *path);

int x1_loadScriptCD2(ScriptDbEntry *entry, const char *path);
static int PauseSkipCheck(void);
extern void x1_initCursor(void);
extern void x1_LoadMap2(int map_no, int entrance);
static char *getStrIndex(char *string, unsigned int length, int ch);
extern unsigned char x1_xglFontLoad(int font_id, int flags);
const char *x1_loadScript(ScriptDbEntry *entry, const char *path_base, const char *path);
extern void x1_PartyTimePauseStart(void);
extern void x1_xglRenderCopyDisp2Draw(void);
extern void x1_drawBox2(Matrix4 *matrix, int color);
extern void x1_drawRect2(Matrix4 *matrix, int color);
extern void x1_ACT_init(void);
extern void x1_nmlModelInit(void);
int x1_sceneObserver(XglTaskPrefix *prefix);
extern void *x1_RES_loadFileName(int command, int callback, const char *name, int flags);
extern void x1_DB_cmode(int mode);

/*
 * The table of the game's native methods (default_native of src/main/runtime.c), which
 * resolveNativeMethod searched directly in the original. SCRIPT_init registers it with the
 * machine. A file with natives of its own registers its table the same way, with one call
 * of x1_registerNativeTable.
 */
extern VMNativeBinding x1_default_native[];

const char x1_lightSetColorMethodName[] = "setColor";

const char x1_lightSetDirection2MethodName[] = "setDirection2";

/* EUC-JP text meaning "event in progress". */
const char x1_func_observer_debug_text[16] = "\xa5\xa4\xa5\xd9\xa5\xf3\xa5\xc8\xbc\xc2\xb9\xd4\xc3\xe6";

static char sig0_0[16];

static char sig1_1[34];

static const char *debugBasePath = debugBaseDirPath;

static unsigned int s_nScriptFadeOutTime = SCRIPT_DEFAULT_FADE_FRAMES;

static unsigned int s_nScriptFadeRequest = 0;

static unsigned char s_nScriptChangeTime = 0;

static unsigned int s_nScriptSequenceReset = 0;

static unsigned int s_nScriptFrameLockEntry = 0;

static unsigned int s_nScriptEventSkipEntry = 0;

static unsigned int s_nScriptCfTime = 0;

static unsigned int s_nScriptEventFin = 0;

static unsigned int s_nScriptEventActive = 0;

static unsigned int s_nScriptTalkLock = 0;

const char x1_lightClassName[8] = "light";

/* JNI method signatures; the original ELF symbols are sig.2, sig.3 and sig.4. */
static const char sig_2[4] = "()V";

static const char sig_3[5] = "(I)V";

static const char sig_4[6] = "(II)V";

static void *windowOwner = 0;

static const char *vmSwitchStr[12];

static char sig0_0[16] = "(Lxeno/Enepc;)V";

static char sig1_1[34] = "(Lxeno/Enepc;Lxeno/util/Window;)V";

static const char *vmSwitchStr[12] = {x1_memoryOffText,  x1_memoryOnText,  x1_initOffText, x1_initOnText,
                                      x1_fileOffText,    x1_fileOnText,    x1_execOffText, x1_execOnText,
                                      x1_monitorOffText, x1_monitorOnText, 0,           0};

JThread *x1_defaultVM;

int x1_UseVMFlag;

JThread *x1_stageVM;

JThread *x1_evtVM[SCRIPT_EVENT_VM_COUNT];

static int currentScriptDB;

static int resourceID;

static ScriptDbEntry scriptDB[2];

/* The resource arena that the debug dialogs load .rc files into. The original never set it
 * and ran RSRC_init and RSRC_loadFile2 on a manager at address 0. */
RsrcManager *x1_rcFile;

static int lightFileNum;

static ScriptEventDebugState evtDebug;

/* The totals of the heap's 32 categories, two words more as in the original record. */
static int heapInfo[34];

static int lightActFlags[4];

#include "main/script.h"
#include "main/game_defocus.h"

static int DB_light(XglTaskPrefix *prefix);
int x1_DB_memory(XglTaskPrefix *prefix);
void x1_XTK_setResourceID(int id);

void x1_talkCancel(ScriptObserverTask *task);
int x1_sceneObserver2(XglTaskPrefix *prefix);
extern void x1_Before_Talk(Actor *x1_actor);
int x1_talktoObserver(XglTaskPrefix *prefix);
int x1_funcObserver(XglTaskPrefix *prefix);
int x1_getEmptyVM(ScriptObserverTask *observer);

extern XglPadRecord x1_PadData[2];

/* The game loop record is main/game_loop_state.h. */

extern XglRenderState x1_sRender;

/*
 * The file browser of the ScriptExec dialog and of the light editor's save dialog. The
 * original declared only the pointer and nothing assigned it: the dialogs wrote and read
 * through address 0, which the console tolerated. The port gives the pointer a browser record
 * set up as the effect viewer sets up its own (set_path.c), listing the script folder of the
 * development host, the folder that the .evt loads of the dialog read from.
 */
static CdFileSelect *fileSelect;

extern Actor x1_actor[ACTOR_COUNT];
int x1_attrObserver(XglTaskPrefix *prefix);

static u32 heapUsed;

/*
 * The count of machine resets. SCRIPT_reset empties the heap while observer tasks of the
 * scene that asked for the jump are still in the scheduler, holding the addresses of a
 * thread and of objects that are gone. The original left such a task running on whatever
 * the heap held at those addresses afterwards. In the port an observer notes the count when
 * it is made and removes itself when the count has moved on.
 */
static unsigned int scriptGeneration;

#define SCRIPT_OBSERVER_STALE(task) ((task)->generation != scriptGeneration)

static int lightSave;

/* Initializes the JS runtime and registers the light class with its native methods. */
static void initJS(struct RsrcManager *state) {
    JSClassRecord *light_class;

    x1_JS_init(state, SCRIPT_JS_CLASS_CAPACITY, SCRIPT_JS_METHOD_CAPACITY);
    light_class = x1_JS_loadClass(x1_lightClassName);
    x1_JS_classSetup(light_class, x1_JS_classLight_getPeer);
    x1_JS_classAddMethod(light_class, x1_lightSetColorMethodName, x1_JS_classLight_setColor);
    x1_JS_classAddMethod(light_class, x1_lightSetDirection2MethodName, x1_JS_classLight_setDirection2);
}

/* Calls method on the stage VM with argument, when method is not null. */
void x1_SCRIPT_test(SceneObject argument, JavaMethod *method) {
    x1_JNI_initThread(x1_stageVM);
    if (method != 0) {
        VMSlot arguments[1];

        x1_slotSetPtr(&arguments[0], argument);
        x1_JNI_callMethod(x1_stageVM, method, arguments, 0);
    }
}

void x1_SCRIPT_talkIgnoreSet(void) {
    s_nScriptTalkLock = 1;
}

void x1_SCRIPT_talkIgnoreClr(void) {
    s_nScriptTalkLock = 0;
}

int x1_SCRIPT_talkIgnoreGet(void) {
    return s_nScriptTalkLock;
}

void x1_SCRIPT_sceneChangeTimeInit(void) {
    s_nScriptChangeTime = 0;
}

int x1_SCRIPT_sceneChangeTimeGet(void) {
    return s_nScriptChangeTime;
}

void x1_SCRIPT_sceneChangeTimeSet(int value) {
    s_nScriptChangeTime = value;
}

void x1_SCRIPT_sceneChangeTimeDec(void) {
    if (s_nScriptChangeTime != 0)
        s_nScriptChangeTime -= 1;
    else
        s_nScriptChangeTime = 0;
}

void x1_SCRIPT_sendMovieSkipSignal(void) {
    GameLoopState *game_state = &x1_GameLoopState;

    if (game_state->kind == GAME_MODE_EVENT)
        s_nScriptEventFin = 1;
}

void x1_SCRIPT_clrEventActiveFlag(void) {
    s_nScriptEventActive = 0;
}

void x1_SCRIPT_setEventActiveFlag(void) {
    s_nScriptEventActive = 1;
}

int x1_SCRIPT_getEventActiveFlag(void) {
    return s_nScriptEventActive;
}

void x1_SCRIPT_eventFinish(void) {
    s_nScriptEventFin = 1;
}

void x1_SCRIPT_methodClearSet(void) {
    s_nScriptSequenceReset = 1;
}

int x1_SCRIPT_methodClearGet(void) {
    return s_nScriptSequenceReset;
}

void x1_SCRIPT_fade(int time) {
    s_nScriptFadeRequest = 1;
    if (time < 0)
        time = 0;
    s_nScriptFadeOutTime = time;
}

int x1_SCRIPT_getFadeTime(void) {
    return s_nScriptFadeOutTime;
}

int x1_SCRIPT_fadeGet(void) {
    if (s_nScriptFadeRequest == 0)
        return 0;
    return s_nScriptFadeOutTime;
}

int x1_SCRIPT_getCfTime(void) {
    return (int)s_nScriptCfTime;
}

void x1_SCRIPT_incCfTime(void) {
    s_nScriptCfTime += 1u;
}

void x1_SCRIPT_frameLock2Battle(void) {
    s_nScriptFrameLockEntry = 1;
}

/* The reference of a file image for the class database and the volume accessors: 0 for no
 * image and for one that lies outside the game's range. */
static int imageRef(void *image) {
    return image != 0 && x1_script_in_range(image) ? (int)zref_from_ptr(image) : 0;
}

/* The state of the one read that this file waits for. */
static volatile int scriptReadState;

enum { SCRIPT_READ_PENDING, SCRIPT_READ_DONE, SCRIPT_READ_FAILED };

static void scriptReadCallback(int event, int value) {
    (void)value;
    if (event == CD_EVENT_DONE) {
        scriptReadState = SCRIPT_READ_DONE;
    } else if (event < 0) {
        scriptReadState = SCRIPT_READ_FAILED;
    }
}

/*
 * Reads a whole file into a new image in the game's range and gives the image, or 0 when
 * the file does not exist or cannot be read. *size receives the bytes read, in whole
 * sectors, or the negative result of the file layer.
 *
 * The original read into a fixed buffer with the blocking read of the file layer. The port
 * sizes the image by the file and hands the read to the file service thread: the request is
 * queued behind a read that is under way, and the calling thread sleeps frame by frame
 * until its read is done.
 */
static void *readFileImage(const char *path, int *size) {
    int file_size = x1_xglCdGetFileSize(path);
    int rounded;
    int result;
    void *image;

    *size = -1;
    if (file_size <= 0) {
        return 0;
    }
    rounded = (file_size + SCRIPT_SECTOR_SIZE - 1) & -SCRIPT_SECTOR_SIZE;
    image = x1_script_image_alloc(rounded, path);
    if (image == 0) {
        return 0;
    }
    scriptReadState = SCRIPT_READ_PENDING;
    result = x1_xglCdReadFileCallback(path, image, 1, scriptReadCallback);
    if (result < 0) {
        x1_script_image_free(image);
        *size = result;
        return 0;
    }
    while (scriptReadState == SCRIPT_READ_PENDING) {
        x1_xglSleep();
        /* A read that was cancelled reports nothing more. */
        if (scriptReadState == SCRIPT_READ_PENDING && x1_xglCdSync() == 0) {
            scriptReadState = SCRIPT_READ_FAILED;
        }
    }
    if (scriptReadState != SCRIPT_READ_DONE) {
        x1_script_image_free(image);
        *size = -2;
        return 0;
    }
    *size = rounded;
    return image;
}

/* Stores the name of the slot's main class, or none for a null name. The name is interned
 * with a copy of its bytes when the class is loaded (loadConstString2), because this buffer
 * is written again by the next load into the slot. */
static void setActiveClass(ScriptDbEntry *entry, const char *name) {
    if (name == 0 || strlen(name) >= SCRIPT_CLASS_NAME_MAX) {
        entry->active = 0;
        return;
    }
    strcpy(entry->active_name, name);
    entry->active = entry->active_name;
}

/* Releases the files of a script slot. Nothing of the machine may refer to them any more:
 * the heap mark of the slot's classes has been popped when a new script is loaded into it. */
static void releaseScriptFiles(ScriptDbEntry *entry) {
    if (entry->class_image != 0) {
        if (x1_JNI_loadClassDB(entry->class_slot + VM_CLASS_DB_READ, 0) == imageRef(entry->class_image)) {
            x1_JNI_loadClassDB(entry->class_slot, 0);
        }
        x1_script_image_free(entry->class_image);
    }
    if (entry->owns_motion_data) {
        x1_script_image_free(entry->motion_data);
    }
    if (entry->owns_pdb) {
        x1_script_image_free(entry->pdb);
    }
    entry->class_image = 0;
    entry->motion_data = 0;
    entry->pdb = 0;
    entry->owns_motion_data = 0;
    entry->owns_pdb = 0;
    entry->active = 0;
    entry->skip_count = 0;
}

/* Recreates the default, stage and event VMs and loads the native class. */
void x1_SCRIPT_reset(void) {
    JThread **event_vm;
    int remaining_vms;

    event_vm = x1_evtVM;
    remaining_vms = 1;
    scriptGeneration++;
    x1_initVM();
    x1_defaultVM = x1_JNI_createThread(0, SCRIPT_VM_STACK_WORDS, SCRIPT_DEFAULT_VM_FRAME_WORDS);
    x1_stageVM = x1_JNI_createThread(0, SCRIPT_VM_STACK_WORDS, SCRIPT_STAGE_VM_FRAME_WORDS);
    do {
        --remaining_vms;
        *event_vm = x1_JNI_createThread(0, SCRIPT_VM_STACK_WORDS, SCRIPT_EVENT_VM_FRAME_WORDS);
        ++event_vm;
    } while (remaining_vms >= 0);
    x1_UseVMFlag = 0;
    /* The heap is empty again, so the threads of both script slots are gone with it. The
     * original left their addresses in the slots. */
    scriptDB[0].thread = 0;
    scriptDB[1].thread = 0;
    x1_JNI_pushFrame();
    x1_JNI_pushFrame();
    x1_JNI_loadNativeClass();
}

/* The two library volumes. They stay loaded for the whole session. */
static void *systemImage;
static void *baseImage;

/*
 * Sets up the JNI heap, the two library volumes and both script databases, creates the VMs
 * and loads the classes that natives need.
 *
 * The original took its memory from heap_base and returned the address after the class
 * images. The port takes none of it, so it returns heap_base unchanged.
 */
void *x1_SCRIPT_init(void *heap_base) {
    JThread **event_thread = &x1_evtVM[0];
    ScriptDbEntry *entry = scriptDB;
    int remaining_vms = 1;
    int size;

    evtDebug.flags = 0;
    scriptGeneration++;
    /* A second call finds the files of the first one. */
    releaseScriptFiles(&scriptDB[0]);
    releaseScriptFiles(&scriptDB[1]);
    x1_script_image_free(systemImage);
    x1_script_image_free(baseImage);

    entry->motion_data = 0;
    entry->pdb = 0;
    entry->class_slot = JNI_CLASS_SLOT_SCRIPT0;
    entry->skip_count = 0;
    entry->class_image = 0;
    entry->active = 0;
    entry->thread = 0;
    ++entry;
    currentScriptDB = 0;
    entry->active = 0;
    entry->thread = 0;
    entry->skip_count = 0;
    entry->class_image = 0;
    entry->motion_data = 0;
    entry->pdb = 0;
    entry->class_slot = JNI_CLASS_SLOT_SCRIPT1;

    systemImage = readFileImage(x1_systemEvtPath, &size);
    baseImage = readFileImage(x1_baseEvtPath, &size);
    x1_JNI_initSystem(0, SCRIPT_JNI_HEAP_SIZE);
    x1_JNI_loadClassDB(JNI_CLASS_SLOT_SYSTEM, imageRef(systemImage));
    x1_JNI_loadClassDB(JNI_CLASS_SLOT_BASE, imageRef(baseImage));
    x1_registerNativeTable(x1_default_native);
    x1_initVM();
    x1_defaultVM = x1_JNI_createThread(0, SCRIPT_VM_STACK_WORDS, SCRIPT_DEFAULT_VM_FRAME_WORDS);
    x1_stageVM = x1_JNI_createThread(0, SCRIPT_VM_STACK_WORDS, SCRIPT_STAGE_VM_FRAME_WORDS);
    while (remaining_vms >= 0) {
        --remaining_vms;
        event_thread[0] = x1_JNI_createThread(0, SCRIPT_VM_STACK_WORDS, SCRIPT_EVENT_VM_FRAME_WORDS);
        ++event_thread;
    }
    x1_UseVMFlag = 0;
    x1_JNI_pushFrame();
    x1_JNI_pushFrame();
    x1_JNI_loadNativeClass();
    return heap_base;
}

/* The class of the main object of the current script, or 0 when the script has none. The
 * original read the thread and its object without a test. */
static SceneObject currentScriptObject(void) {
    JThread *thread = scriptDB[currentScriptDB].thread;

    return thread != 0 ? thread->object : 0;
}

/* Starts the actor's talk method when talk is not locked, the scene is active and the actor is a Chr. */
void x1_SCRIPT_execTalkto(void *x1_actor) {
    Actor *record = (Actor *)x1_actor;
    ScriptDbEntry *entry = &scriptDB[currentScriptDB];

    if (record->talk_method_name != 0 && entry->active != 0 && s_nScriptTalkLock == 0 &&
        x1_JNI_isInstanceOf(record->java_object, x1_classJava_xeno_Chr) != 0) {
        do {
            if (!x1_JNI_isInstanceOf(currentScriptObject(), x1_classJava_xeno_Stage))
                break;
            x1_createTalkTask(x1_actor, record->talk_method_name);
        } while (0);
    }
}

/* Starts the actor's touch method under the same conditions as SCRIPT_execTalkto. */
void x1_SCRIPT_execTouchto(void *x1_actor) {
    Actor *record = (Actor *)x1_actor;
    ScriptDbEntry *entry = &scriptDB[currentScriptDB];

    if (record->talk_method_name != 0 && entry->active != 0 && s_nScriptTalkLock == 0 &&
        x1_JNI_isInstanceOf(record->java_object, x1_classJava_xeno_Chr) != 0) {
        do {
            if (!x1_JNI_isInstanceOf(currentScriptObject(), x1_classJava_xeno_Stage))
                break;
            x1_createTalkTask(x1_actor, record->touch_method_name);
        } while (0);
    }
}

/*
 * Creates the observer task that runs method_name on the actor. It uses the
 * (Enepc) signature when the class has it, else the (Enepc, Window) one with a new window.
 */
void x1_createTalkTask(void *x1_actor, const char *method_name) {
    SceneObject receiver;
    JavaClass *scene_class;
    JavaMethod *method;
    ScriptObserverTask *task;
    XglTaskScheduler *scheduler;

    if (x1_GameLoopState.flags & GAME_LOOP_FLAG_TALK_BLOCKED)
        return;
    receiver = currentScriptObject();
    scene_class = x1_JNI_getObjectClass(receiver);
    if (scene_class == 0)
        return;
    method = x1_findMethod(scene_class, x1_loadConstString(method_name, -1), x1_loadConstString(sig0_0, -1));
    if (method != 0) {
        scheduler = x1_GameLoopState.scheduler;
        task = (ScriptObserverTask *)x1_xglTaskEntryNext(scheduler, x1_talktoObserver,
                                                      scheduler != 0 ? scheduler->active_tail : 0);
        /* The original wrote into a null task when the pool was empty. */
        if (task == 0)
            return;
        task->state_flags = 0;
        task->owner = &x1_GameLoopState;
        task->object = 0;
        task->argument2 = 0;
        task->window = 0;
        task->generation = scriptGeneration;
        task->method_signature = sig0_0;
    } else {
        TComponent *window;

        method = x1_findMethod(scene_class, x1_loadConstString(method_name, -1), x1_loadConstString(sig1_1, -1));
        if (method == 0)
            return;
        scheduler = x1_GameLoopState.scheduler;
        task = (ScriptObserverTask *)x1_xglTaskEntryNext(scheduler, x1_talktoObserver,
                                                      scheduler != 0 ? scheduler->active_tail : 0);
        if (task == 0)
            return;
        task->state_flags = 0;
        task->owner = &x1_GameLoopState;
        task->object = 0;
        task->generation = scriptGeneration;
        task->method_signature = sig1_1;
        /* The talk window becomes a xeno/util/Window instance by its class word. */
        window = x1_TWIN_create2(-1);
        if (window == 0) {
            x1_xglTaskRemove(&task->task);
            return;
        }
        x1_JNI_bindRecord(window, x1_classJava_xeno_util_Window);
        x1_TWIN_initCF(window);
        window->flags &= ~0x40;
        window->flags &= ~0x80;
        task->argument2 = 1;
        task->window = window;
    }
    task->receiver = receiver;
    task->method_name = method_name;
    task->method = method;
    task->object = x1_actor;
    x1_Before_Talk(x1_actor);
    x1_GameLoopState.flags |= GAME_LOOP_FLAG_TALKING | GAME_LOOP_FLAG_PLAYER_LOCK;
    x1_XTK_setWindowOwner(x1_actor);
    x1_JNI_initThread(x1_stageVM);
    x1_talktoObserver(&task->task);
}

/*
 * Observer task step that calls the talk method on the stage VM. The task is
 * removed when the call finishes or the talk is cancelled.
 */
int x1_talktoObserver(XglTaskPrefix *prefix) {
    /* The task slot passes the task prefix, and the scheduler ignores the result. */
    ScriptObserverTask *task = (ScriptObserverTask *)prefix;
    unsigned int owner_flags = task->owner->flags;
    SceneObject receiver;
    void *object;
    JavaMethod *method;
    int script_flags;
    VMSlot arguments[3];

    if (SCRIPT_OBSERVER_STALE(task)) {
        x1_xglTaskRemove(&task->task);
        return 0;
    }
    if (owner_flags & GAME_LOOP_FLAG_EVENT_SCENE) {
        x1_xglTaskRemove(&task->task);
        return 0;
    }
    if (owner_flags & GAME_LOOP_FLAG_TALK_BLOCKED) {
        x1_xglTaskRemove(&task->task);
        return 0;
    }

    receiver = task->receiver;
    {
        JavaClass *scene_class = x1_JNI_getObjectClass(receiver);
        SceneString *name = x1_loadConstString(task->method_name, -1);
        SceneString *signature = x1_loadConstString(task->method_signature, -1);

        task->method = scene_class != 0 ? x1_findMethod(scene_class, name, signature) : 0;
    }
    if (task->method == 0) {
        x1_xglTaskRemove(&task->task);
        return 0;
    }

    object = task->object;
    script_flags = x1_getScriptFlag(object);
    if (task->argument2 != 0 && (script_flags & 8)) {
        if (x1_UseVMFlag != 0 || (x1_PadData[0].button_state & SCRIPT_TALK_CANCEL_MASK) == SCRIPT_TALK_CANCEL_CROSS) {
            x1_XTK_setWindowOwner(0);
            x1_talkCancel(task);
            return 0;
        }
    }

    /* The method is read from the task before the argument array is filled; the original keeps this order. */
    method = task->method;
    memset(arguments, 0, sizeof(arguments));
    x1_slotSetPtr(&arguments[0], receiver);
    x1_slotSetRef(&arguments[1], x1_script_record_ref(((Actor *)object)->java_object, "the script object of an actor"));
    if (task->argument2 != 0)
        x1_slotSetRef(&arguments[2], x1_script_record_ref(task->window, "a talk window"));
    x1_JNI_callMethod(x1_stageVM, method, arguments, 0);
    if (x1_stageVM->flags & SCENE_THREAD_CALL_PENDING) {
        x1_XTK_setWindowOwner(0);
        x1_actTalkAfter(object);
        x1_GameLoopState.flags &= ~GAME_LOOP_FLAG_TALKING;
        x1_GameLoopState.flags &= ~GAME_LOOP_FLAG_PLAYER_LOCK;
        x1_GameLoopState.flags &= ~0x10000;
        x1_xglTaskRemove(&task->task);
    }
    return 0;
}

/* Ends a talk early: closes its window, clears the talk flags and removes the observer task. */
void x1_talkCancel(ScriptObserverTask *task) {
    TComponent *window;
    GameLoopState *game_state;

    x1_actTalkAfter(task->object);
    window = task->window;
    game_state = &x1_GameLoopState;
    /* The original set the window's flags before its test for a null window. */
    if (window != 0) {
        window->flags |= 0x80;
        window->flags &= ~2;
    }
    game_state->flags &= ~GAME_LOOP_FLAG_TALKING;
    game_state->flags &= ~GAME_LOOP_FLAG_PLAYER_LOCK;
    game_state->flags &= ~0x10000;
    if (window != 0) {
        window->state = 2;
        x1_TWIN_dispose(window);
    }
    x1_xglTaskRemove(&task->task);
}

/* Queues an attrObserver task that calls the stage's entered method with attribute, unless one is running. */
void x1_SCRIPT_execEntered(int attribute) {
    ScriptDbEntry *entry = &scriptDB[currentScriptDB];

    if (entry->active != 0) {
        SceneObject object = currentScriptObject();

        if (!(x1_GameLoopState.flags & GAME_LOOP_FLAG_ENTERED_RUNNING) && x1_JNI_isInstanceOf(object, x1_classJava_xeno_Stage)) {
            XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
            ScriptObserverTask *task = (ScriptObserverTask *)x1_xglTaskEntryNext(
                scheduler, x1_attrObserver, scheduler != 0 ? scheduler->active_tail : 0);

            /* The original wrote into a null task when the pool was empty. */
            if (task == 0)
                return;
            task->owner = &x1_GameLoopState;
            task->state_flags = 0;
            task->generation = scriptGeneration;
            task->object = object;
            task->argument1 = attribute;
            x1_GameLoopState.flags |= GAME_LOOP_FLAG_ENTERED_PENDING;
        }
    }
}

/* Calls method_name with no arguments on the stage object, through a func observer task. */
void x1_CallMethod(const char *method_name) {
    ScriptDbEntry *entry = &scriptDB[currentScriptDB];

    if (entry->active != 0) {
        SceneObject object = currentScriptObject();

        if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Stage) != 0) {
            XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
            ScriptObserverTask *task = (ScriptObserverTask *)x1_xglTaskEntryNext(
                scheduler, x1_funcObserver, scheduler != 0 ? scheduler->active_tail : 0);
            unsigned char started;

            /* The original wrote into a null task when the pool was empty. */
            if (task == 0)
                return;
            task->owner = &x1_GameLoopState;
            task->state_flags = 0;
            task->generation = scriptGeneration;
            task->argument1 = 0;
            task->argument2 = 0;
            task->object = object;
            task->method_name = method_name;
            task->method_signature = call_method_signature_void;
            task->invocation_state = 0;
            x1_funcObserver(&task->task);
            /* The load after the call keeps funcObserver out of tail position, as in the original. */
            started = task->invocation_state;
        }
    }
}

/* Like CallMethod, passing argument1 as one int argument. */
void x1_CallMethod_I(const char *method_name, int argument1) {
    ScriptDbEntry *entry = &scriptDB[currentScriptDB];

    if (entry->active != 0) {
        SceneObject object = currentScriptObject();

        if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Stage) != 0) {
            XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
            ScriptObserverTask *task = (ScriptObserverTask *)x1_xglTaskEntryNext(
                scheduler, x1_funcObserver, scheduler != 0 ? scheduler->active_tail : 0);
            unsigned char started;

            /* The original wrote into a null task when the pool was empty. */
            if (task == 0)
                return;
            task->owner = &x1_GameLoopState;
            task->state_flags = 0;
            task->generation = scriptGeneration;
            task->argument1 = 0;
            task->argument2 = 0;
            task->object = object;
            task->method_name = method_name;
            task->method_signature = call_method_signature_int;
            task->argument1 = argument1;
            task->invocation_state = 0;
            x1_funcObserver(&task->task);
            /* The load after the call keeps funcObserver out of tail position, as in the original. */
            started = task->invocation_state;
        }
    }
}

/* Like CallMethod, passing argument1 and argument2 as two int arguments. */
void x1_CallMethod_II(const char *method_name, int argument1, int argument2) {
    ScriptDbEntry *entry = &scriptDB[currentScriptDB];

    if (entry->active != 0) {
        SceneObject object = currentScriptObject();

        if (x1_JNI_isInstanceOf(object, x1_classJava_xeno_Stage) != 0) {
            XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
            ScriptObserverTask *task = (ScriptObserverTask *)x1_xglTaskEntryNext(
                scheduler, x1_funcObserver, scheduler != 0 ? scheduler->active_tail : 0);
            unsigned char started;

            /* The original wrote into a null task when the pool was empty. */
            if (task == 0)
                return;
            task->owner = &x1_GameLoopState;
            task->state_flags = 0;
            task->generation = scriptGeneration;
            task->argument1 = 0;
            task->argument2 = 0;
            task->object = object;
            task->method_name = method_name;
            task->method_signature = call_method_signature_int_int;
            task->argument1 = argument1;
            task->argument2 = argument2;
            task->invocation_state = 0;
            x1_funcObserver(&task->task);
            /* The load after the call keeps funcObserver out of tail position, as in the original. */
            started = task->invocation_state;
        }
    }
}

/*
 * Observer task step that calls a script method on an event VM. Each early
 * exit removes the task; the do { } while (0) exits are kept as in the original.
 */
int x1_funcObserver(XglTaskPrefix *prefix) {
    /* The task slot passes the task prefix, and the scheduler ignores the result. */
    ScriptObserverTask *task = (ScriptObserverTask *)prefix;
    unsigned int owner_flags;
    ScriptDbEntry *entry;
    JThread *thread;
    signed char vm_slot;
    SceneObject object;

    x1_xglFontDebugPrintf(8, 24, x1_func_observer_debug_text);

    if (SCRIPT_OBSERVER_STALE(task)) {
        x1_xglTaskRemove(&task->task);
        return 0;
    }
    owner_flags = task->owner->flags;
    if (owner_flags & GAME_LOOP_FLAG_EVENT_SCENE)
        do {
            x1_xglTaskRemove(&(task)->task);
            return 0;
        } while (0);
    if ((task->state_flags & 1) == 0) {
        if (owner_flags & GAME_LOOP_FLAG_ENTERED_RUNNING)
            do {
                x1_xglTaskRemove(&(task)->task);
                return 0;
            } while (0);
        task->state_flags |= 1;
        if (x1_getEmptyVM(task) == 0)
            do {
                x1_xglTaskRemove(&(task)->task);
                return 0;
            } while (0);
    }

    entry = &scriptDB[currentScriptDB];
    vm_slot = task->vm_slot;
    if (entry->active == 0)
        return 0;

    /* The Stage object changed since CallMethod queued the task. */
    thread = entry->thread;
    object = thread != 0 ? thread->object : 0;
    if (object != task->object || object == 0)
        do {
            x1_xglTaskRemove(&(task)->task);
            return 0;
        } while (0);

    {
        JavaClass *scene_class = x1_JNI_getObjectClass(task->object);
        SceneString *name = x1_loadConstString(task->method_name, -1);
        SceneString *signature = x1_loadConstString(task->method_signature, -1);
        JavaMethod *method = scene_class != 0 ? x1_findMethod(scene_class, name, signature) : 0;
        VMSlot arguments[3];

        task->method = method;
        if (method == 0) {
            x1_UseVMFlag &= ~(1 << vm_slot);
            x1_xglTaskRemove(&task->task);
            return 0;
        }

        x1_slotSetPtr(&arguments[0], object);
        arguments[1].i = task->argument1;
        arguments[2].i = task->argument2;
        x1_JNI_callMethod(x1_evtVM[vm_slot], method, arguments, 0);
        if (x1_evtVM[vm_slot]->flags & SCENE_THREAD_CALL_PENDING) {
            x1_JNI_catchException();
            x1_UseVMFlag &= ~(1 << vm_slot);
            x1_xglTaskRemove(&task->task);
            return 0;
        }
    }
    x1_GameLoopState.flags |= GAME_LOOP_FLAG_FUNC_CALLED;
    return 0;
}

/* Assigns a free event VM to the observer and marks it in use. Returns 0 when none is free. */
int x1_getEmptyVM(ScriptObserverTask *observer) {
    int slot;

    observer->vm_slot = -1;
    for (slot = 0; slot < SCRIPT_EVENT_VM_COUNT; ++slot) {
        if (((x1_UseVMFlag >> slot) & 1) == 0) {
            x1_JNI_initThread(x1_evtVM[slot]);
            observer->state_flags |= 1;
            x1_UseVMFlag |= 1 << slot;
            observer->vm_slot = (signed char)slot;
            return 1;
        }
    }
    return observer->vm_slot != -1;
}

int x1_SCRIPT_load(const char *path) {
    return x1_loadScriptCD(&scriptDB[(currentScriptDB + 1) & 1], path);
}

int x1_SCRIPT_load2(const char *path) {
    return x1_loadScriptCD2(&scriptDB[(currentScriptDB + 1) & 1], path);
}

/* Loads the script at path into the inactive database with the development loader. The
 * original set the loader's fixed addresses for both databases first. */
void x1_SCRIPT_load_DBG(const char *path) {
    ScriptDbEntry *nextEntry;

    x1_xglFontLoad(0, 0);
    nextEntry = &scriptDB[(currentScriptDB + 1) & 1];
    x1_loadScript(nextEntry, debugBasePath, path);
}

/* Returns the last occurrence of ch in the first length bytes of string, or 0. */
static char *getStrIndex(char *string, unsigned int length, int ch) {
    int index = (int)(length - 1U);

    while (index >= 0) {
        char *x1_cursor = &string[index];
        x1_s64 current_character = *x1_cursor;

        --index;
        if (current_character == ch)
            return x1_cursor;
    }
    return 0;
}

/* Replaces the text from the last '.' of path onward with ext. */
static char *replacePathExt(char *path, const char *ext) {
    char *dot = getStrIndex(path, strlen(path), '.');

    /* The original copied to a null address for a path without a dot. */
    if (dot == 0)
        dot = path + strlen(path);
    return strcpy(dot, ext);
}

/* Observer task step that calls the stage's entered method with the task's attribute. */
int x1_attrObserver(XglTaskPrefix *prefix) {
    /* The task slot passes the task prefix, and the scheduler ignores the result. */
    ScriptObserverTask *task = (ScriptObserverTask *)prefix;
    SceneObject object = task->object;
    JavaMethod *method;
    int vm_slot;
    VMSlot arguments[2];

    if (SCRIPT_OBSERVER_STALE(task)) {
        x1_xglTaskRemove(&task->task);
        return 0;
    }
    if ((task->state_flags & 1) == 0) {
        if (task->owner->flags & GAME_LOOP_FLAG_ENTERED_RUNNING) {
            x1_xglTaskRemove(&task->task);
            return 0;
        }
        task->owner->flags |= GAME_LOOP_FLAG_ENTERED_RUNNING;
        if (x1_getEmptyVM(task) == 0) {
            x1_xglTaskRemove(&task->task);
            return 0;
        }
        task->state_flags |= 1;
    }
    {
        JavaClass *scene_class = x1_JNI_getObjectClass(object);
        SceneString *name = x1_loadConstString("entered", -1);
        SceneString *signature = x1_loadConstString("(I)V", -1);

        method = scene_class != 0 ? x1_findMethod(scene_class, name, signature) : 0;
    }
    if (method == 0) {
        task->owner->flags &= ~GAME_LOOP_FLAG_ENTERED_RUNNING;
        x1_xglTaskRemove(&task->task);
        return 0;
    }
    x1_slotSetPtr(&arguments[0], object);
    vm_slot = task->vm_slot;
    arguments[1].i = task->argument1;
    x1_JNI_callMethod(x1_evtVM[vm_slot], method, arguments, 0);
    if (x1_evtVM[vm_slot]->flags & SCENE_THREAD_CALL_PENDING) {
        x1_JNI_catchException();
        task->owner->flags &= ~GAME_LOOP_FLAG_ENTERED_RUNNING;
        x1_UseVMFlag &= ~(1 << vm_slot);
        x1_xglTaskRemove(&task->task);
        x1_GameLoopState.flags &= ~GAME_LOOP_FLAG_ENTERED_PENDING;
    }
    return 0;
}

/* Runs the pause screen when START is pressed. Returns 1 when TRIANGLE skips the event, else 0. */
static int PauseSkipCheck(void) {
    if ((x1_GameLoopState.flags & 0x90000000) != 0)
        return 1;
    if (x1_GameLoopState.status != 0 || (x1_PadData[0].pressed & PAD_START) == 0)
        return 0;

    x1_GameLoopState.status = PAUSE_INPUT_DELAY;
    x1_xglSoundEffectNormalDirect(4);
    x1_sRender.scene_disabled = 1;
    x1_xglSleep();
    x1_xglRenderCopyDisp2Draw();
    x1_GamePauseDispKeep();
    x1_GamePauseDispEvent();
    x1_xglSleep();
    x1_GamePauseDispEvent();
    x1_xglSleep();
    x1_PartyTimePauseStart();

    /* Waits until START resumes the event or TRIANGLE skips it. */
    if (!(x1_PadData[0].pressed & PAD_TRIANGLE)) {
        for (;;) {
            if (x1_GameLoopState.status != 0) {
                x1_GameLoopState.status--;
            } else if ((x1_PadData[0].pressed & PAD_START) != 0) {
                break;
            }
            x1_GamePauseDispFollow();
            x1_xglSleep();
            if (x1_PadData[0].pressed & PAD_TRIANGLE)
                break;
        }
    }

    x1_PartyTimePauseEnd();
    x1_xglSoundEffectNormalDirect(4);
    x1_sRender.scene_disabled = 0;
    x1_GameLoopState.status = PAUSE_INPUT_DELAY;
    if (x1_PadData[0].pressed & PAD_TRIANGLE) {
        x1_GameLoopState.status = PAUSE_SKIP_INPUT_DELAY;
        if (s_nScriptFrameLockEntry == 0)
            s_nScriptEventSkipEntry = 1;
        x1_xglSoundStreamStop(0);
        return 1;
    }
    x1_xglSoundStreamMute();
    return 0;
}

/*
 * Scene observer step: fades out once the event is pending, then resets the
 * scene state and cameras and removes the task.
 */
int x1_sceneObserver2(XglTaskPrefix *prefix) {
    /* The task slot passes the task prefix, and the scheduler ignores the result. */
    ScriptSceneTask *task = (ScriptSceneTask *)prefix;
    JThread *thread;
    StudioCamera *camera;
    int camera_index;

    if (SCRIPT_OBSERVER_STALE(task) || task->thread == 0) {
        x1_xglTaskRemove(&task->task);
        return 0;
    }
    if (!(task->state_flags & 1)) {
        task->state_flags |= 1;
        task->fade_started = 0;
        task->elapsed_frames = 0;
    }
    thread = task->thread;
    if (PauseSkipCheck() != 0 || s_nScriptEventFin != 0) {
        thread->flags = (thread->flags & ~SCENE_THREAD_HAS_METHOD) | SCENE_THREAD_CALL_PENDING;
        s_nScriptEventFin = 0;
    }
    if (!(thread->flags & SCENE_THREAD_CALL_PENDING))
        return 0;
    if (task->fade_started == 0) {
        task->fade_started = 1;
        if (s_nScriptFrameLockEntry == 0) {
            if ((int)x1_GameLoopState.fade_out.frames > 0) {
                x1_nmlModelSetFadeOut((int)x1_GameLoopState.fade_out.frames, 0);
                x1_FX_ScreenMask(0,
                              SCRIPT_FADE_COLOR(x1_GameLoopState.fade_out.color[0], x1_GameLoopState.fade_out.color[1],
                                                x1_GameLoopState.fade_out.color[2]),
                              (int)x1_GameLoopState.fade_out.frames, 2);
            }
        } else {
            x1_GameLoopState.frame_countdown = s_nScriptFadeOutTime + 4;
        }
        if (s_nScriptEventSkipEntry != 0 && s_nScriptFrameLockEntry == 0)
            x1_nmlModelSetBackBufferToBattle(x1_sRender.draw_buffer_base);
        s_nScriptChangeTime = (int)x1_GameLoopState.fade_out.frames + 1;
    }
    task->elapsed_frames++;
    if ((int)s_nScriptFadeOutTime >= task->elapsed_frames)
        return 0;
    if (s_nScriptFrameLockEntry != 0) {
        x1_nmlModelSetBackBufferToBattle(x1_sRender.draw_buffer_base);
        x1_nmlModelSetFadeInCancel(30);
        x1_nmlModelSetFadeOutCancel(30);
    }
    if (s_nScriptEventSkipEntry != 0) {
        x1_nmlModelSendSignalEventFinish();
        s_nScriptEventSkipEntry = 0;
    }
    s_nScriptFadeOutTime = SCRIPT_DEFAULT_FADE_FRAMES;
    s_nScriptChangeTime = SCRIPT_SCENE_CHANGE_FRAMES;
    camera_index = 0;
    s_nScriptEventActive = 0;
    s_nScriptFrameLockEntry = 0;
    s_nScriptFadeRequest = 0;
    s_nScriptTalkLock = 0;
    x1_MAP_initUnit();
    x1_ACT_initScene();
    x1_ACT_initMTNResource();
    x1_TWSYS_init();
    x1_MSG_init();
    s_nScriptSequenceReset = 0;
    x1_xglRenderClearColor(RENDER_CLEAR_COLOR_BLACK);
    x1_GameLoopState.kind = GAME_MODE_FIELD;
    s_nScriptCfTime = 0;
    x1_nmlModelSetGlobalPointLightReset();
    x1_SCENE_cleanup(x1_stageVM, thread->object);
    x1_JNI_catchException();
    task->owner->flags &= ~GAME_LOOP_FLAG_EVENT_SCENE;
    do {
        x1_xglStudioGetCamera(&camera, camera_index);
        camera_index++;
        x1_xglCameraClipRangeDefault(camera);
    } while (camera_index < STUDIO_CAMERA_COUNT);
    x1_nmlModelSetGlobalPointLightReset();
    x1_nmlModelSetEffectWrite(1);
    x1_nmlModelSetFadeIn((int)x1_GameLoopState.fade_in.frames, 0);
    x1_FX_ScreenMask(0, SCRIPT_FADE_COLOR(x1_GameLoopState.fade_in.color[0], x1_GameLoopState.fade_in.color[1], x1_GameLoopState.fade_in.color[2]),
                  (int)x1_GameLoopState.fade_in.frames, 3);
    x1_xglTaskRemove(&task->task);
    return 0;
}

/*
 * Scene observer step. The first run creates the stage object and its VM. Later
 * runs fade out once the event is pending, then reset the scene and remove the task.
 */
int x1_sceneObserver(XglTaskPrefix *task_prefix) {
    /* The task slot passes the task prefix, and the scheduler ignores the result. */
    ScriptSceneTask *task = (ScriptSceneTask *)task_prefix;
    JThread *thread;
    ScriptDbEntry *entry;
    StudioCamera *camera;
    int camera_index;

    if (SCRIPT_OBSERVER_STALE(task)) {
        x1_xglTaskRemove(task_prefix);
        return 0;
    }
    if (!(task->state_flags & 1)) {
        SceneObject object;

        task->state_flags |= 1;
        task->fade_started = 0;
        task->elapsed_frames = 0;
        entry = &scriptDB[currentScriptDB];
        object = x1_newObject(x1_loadClass(x1_loadConstString2(entry->active, -1), 0));
        thread = x1_JNI_createThread(2, 6, SCRIPT_STAGE_VM_FRAME_WORDS);
        /* The original went on without a thread. A scene that cannot be built is treated as
         * a scene that has ended. */
        if (thread != 0) {
            SceneVm *instance_vm = x1_defaultVM;

            thread->object = object;
            entry->thread = thread;
            task->thread = entry->thread;
            x1_SCENE_instance(instance_vm, thread->object);
            x1_SCENE_start(x1_defaultVM, thread->object, 8, scriptSceneStartName);
            if (object == 0)
                thread->flags |= SCENE_THREAD_CALL_PENDING;
        }
    }

    thread = task->thread;
    if (thread == 0) {
        task->owner->flags &= ~GAME_LOOP_FLAG_EVENT_SCENE;
        x1_xglTaskRemove(task_prefix);
        return 0;
    }
    if (thread->stack == 0)
        x1_xglTaskRemove(task_prefix);
    if (PauseSkipCheck() != 0 || s_nScriptEventFin != 0) {
        thread->flags = (thread->flags & ~SCENE_THREAD_HAS_METHOD) | SCENE_THREAD_CALL_PENDING;
        s_nScriptEventFin = 0;
    }
    if (!(thread->flags & SCENE_THREAD_CALL_PENDING))
        return 0;

    /* Starts the fade out once, then waits until the fade time has elapsed. */
    if (task->fade_started == 0) {
        task->fade_started = 1;
        if (s_nScriptFrameLockEntry == 0) {
            if ((int)x1_GameLoopState.fade_out.frames > 0) {
                x1_nmlModelSetFadeOut((int)x1_GameLoopState.fade_out.frames, 0);
                x1_FX_ScreenMask(0,
                              SCRIPT_FADE_COLOR(x1_GameLoopState.fade_out.color[0], x1_GameLoopState.fade_out.color[1],
                                                x1_GameLoopState.fade_out.color[2]),
                              (int)x1_GameLoopState.fade_out.frames, 2);
            }
        } else {
            x1_GameLoopState.frame_countdown = s_nScriptFadeOutTime + 4;
        }
        if (s_nScriptEventSkipEntry != 0 && s_nScriptFrameLockEntry == 0)
            x1_nmlModelSetBackBufferToBattle(x1_sRender.draw_buffer_base);
        s_nScriptChangeTime = (int)x1_GameLoopState.fade_out.frames + 1;
    }
    task->elapsed_frames++;
    if ((int)s_nScriptFadeOutTime >= task->elapsed_frames)
        return 0;

    if (s_nScriptFrameLockEntry != 0) {
        x1_nmlModelSetBackBufferToBattle(x1_sRender.draw_buffer_base);
        x1_nmlModelSetFadeInCancel(30);
        x1_nmlModelSetFadeOutCancel(30);
    }
    if (s_nScriptEventSkipEntry != 0) {
        x1_nmlModelSendSignalEventFinish();
        s_nScriptEventSkipEntry = 0;
    }
    /* Resets the scene flags, then reloads the map, actor and message systems. */
    s_nScriptFadeOutTime = SCRIPT_DEFAULT_FADE_FRAMES;
    s_nScriptChangeTime = SCRIPT_SCENE_CHANGE_FRAMES;
    s_nScriptFrameLockEntry = 0;
    s_nScriptFadeRequest = 0;
    s_nScriptEventActive = 0;
    s_nScriptTalkLock = 0;
    x1_xglSoundStreamStop(0);
    x1_GameMovieStop();
    x1_GameDefocusSet(-1, 0, 0);
    x1_MAP_initUnit();
    x1_ACT_init();
    x1_ACT_initMTNResource();
    x1_TWSYS_init();
    x1_MSG_init();
    x1_sefInitEffectCf();
    x1_JNI_popFrame();
    x1_GameLoopState.kind = GAME_MODE_FIELD;
    entry = &scriptDB[currentScriptDB ^ 1];
    currentScriptDB ^= 1;
    x1_nmlModelSetGlobalPointLightReset();
    s_nScriptCfTime = 0;
    s_nScriptSequenceReset = 0;
    x1_xglRenderClearColor(RENDER_CLEAR_COLOR_BLACK);
    x1_nmlModelInit();
    x1_GameResourceReset(0);
    x1_GameLoopState.map = 0;
    x1_MapChange2(x1_MapGetNo());
    for (camera_index = 0; camera_index < STUDIO_CAMERA_COUNT; camera_index++) {
        StudioCamera *configured_camera;

        x1_xglStudioGetCamera(&camera, camera_index);
        x1_xglCameraClipRangeDefault(camera);
        configured_camera = camera;
        if (camera_index == 0) {
            configured_camera->state = 4;
            configured_camera->active = 1;
        } else {
            configured_camera->active = 0;
        }
    }
    if (entry->thread == 0) {
        task->owner->flags &= ~GAME_LOOP_FLAG_EVENT_SCENE;
        x1_JNI_loadClassDB(entry->class_slot, 0);
        entry = &scriptDB[(currentScriptDB + 1) & 1];
        entry->thread = 0;
    } else {
        x1_JNI_loadClassDB(entry->class_slot, imageRef(entry->class_image));
        task->owner->flags &= ~GAME_LOOP_FLAG_EVENT_SCENE;
        entry = &scriptDB[(currentScriptDB + 1) & 1];
        x1_JNI_loadClassDB(entry->class_slot, 0);
    }
    x1_nmlModelSetGlobalPointLightReset();
    x1_nmlModelSetEffectWrite(1);
    x1_nmlModelSetFadeIn((int)x1_GameLoopState.fade_in.frames, 0);
    x1_FX_ScreenMask(0, SCRIPT_FADE_COLOR(x1_GameLoopState.fade_in.color[0], x1_GameLoopState.fade_in.color[1], x1_GameLoopState.fade_in.color[2]),
                  (int)x1_GameLoopState.fade_in.frames, 3);
    x1_xglTaskRemove(task_prefix);
    return 0;
}


/* The browser of the debug dialogs: the effect viewer's layout and a list of up to 64 KiB. */
#define SCRIPT_FILE_SELECT_X 8
#define SCRIPT_FILE_SELECT_Y 20
#define SCRIPT_FILE_SELECT_ROWS 20
#define SCRIPT_FILE_SELECT_LIST_SIZE 0x10000

/* The resource arena of the .rc files that the debug dialogs run. */
#define SCRIPT_RC_ARENA_SIZE 0x10000
#define SCRIPT_RC_ARENA_ITEMS 8

static CdFileSelect scriptFileSelect;
static char scriptFileSelectList[SCRIPT_FILE_SELECT_LIST_SIZE];
static _Alignas(16) char scriptRcArena[SCRIPT_RC_ARENA_SIZE];

/* Returns the browser of the debug dialogs, set up on the first call. */
static CdFileSelect *scriptFileSelectSetUp(void) {
    if (fileSelect == 0) {
        CdFileSelect *browser = &scriptFileSelect;

        browser->x = SCRIPT_FILE_SELECT_X;
        browser->y = SCRIPT_FILE_SELECT_Y;
        browser->rows = SCRIPT_FILE_SELECT_ROWS;
        browser->state = 0;
        snprintf(browser->directory, sizeof(browser->directory), "%s", debugBasePath);
        browser->list = scriptFileSelectList;
        browser->list_size = sizeof(scriptFileSelectList);
        browser->print = x1_xglFontDebugPrintf;
        fileSelect = browser;
        X1_ORIGINAL_DEFECT(
            B12, "DB_scriptFileSelect, DB_light: the file browser pointer was never set, the dialog used address 0");
    }
    return fileSelect;
}

/*
 * Loads directory + name as the only file of the .rc arena and runs it as script lines. The
 * original went on with the address 0 when the file could not be read and ran whatever lay
 * there. A file that is not there runs nothing here.
 */
static void runResourceScript(char *directory, char *name) {
    char *handle;
    RsrcItem *item;

    if (x1_rcFile == 0) {
        x1_rcFile = x1_RSRC_create(scriptRcArena, sizeof(scriptRcArena), SCRIPT_RC_ARENA_ITEMS);
        X1_ORIGINAL_DEFECT(
            B12, "DB_scriptFileSelect, DB_lightSave: the .rc resource arena was never set, RSRC_init ran on address 0");
    }
    x1_RSRC_init(x1_rcFile);
    handle = x1_RSRC_loadFile2(x1_rcFile, directory, name);
    item = x1_RSRC_getItem(x1_rcFile, handle);
    if (handle == 0 || item == 0) {
        X1_ORIGINAL_DEFECT(
            B12, "DB_scriptFileSelect, DB_lightSave: the chosen .rc file was not read, JS_exec ran from address 0");
        return;
    }
    x1_JS_exec(handle, handle + item->size);
}

int x1_DB_lightSave(CdFileSelect *state);
int x1_DB_evtMonitor(XglTaskPrefix *prefix);

/*
 * Debug light editor step. The first run picks the light set (SQUARE selects
 * the second) and saves and clears the actor light flags. TRIANGLE starts a
 * save; CROSS restores the flags and exits.
 */
static int DB_light(XglTaskPrefix *prefix) {
    /* The task slot passes the task prefix, and the scheduler ignores the result. */
    ScriptMenuTask *task = (ScriptMenuTask *)prefix;
    XglPadRecord *pad = x1_PadData;
    unsigned int state_flags;

    state_flags = task->state_flags;
    if (!(state_flags & 1)) {
        int i;
        unsigned short buttons = pad->buttons;

        task->state_flags = state_flags | 1;
        if (buttons & PAD_SQUARE)
            x1_initLight3();
        else
            x1_initLight2();

        for (i = 0; i < ACTOR_COUNT; i++) {
            int word = i >> 5;
            int shift = i & 31;
            if (x1_actor[i].flags & 0x8000)
                lightActFlags[word] |= 1U << shift;
            else
                lightActFlags[word] &= ~(1U << shift);
            x1_actor[i].flags &= ~0x8000;
        }
    }

    if (lightSave != 0) {
        int result = x1_DB_lightSave(scriptFileSelectSetUp());

        lightSave = result != 0 ? 0 : lightSave;
        pad->pressed = 0;
    } else {
        if (pad->pressed & PAD_TRIANGLE)
            lightSave = 1;
        x1_updateLight(0);
    }

    if (pad->pressed & PAD_CROSS) {
        int i;

        for (i = 0; i < ACTOR_COUNT; i++) {
            if ((lightActFlags[i >> 5] >> (i & 31)) & 1)
                x1_actor[i].flags |= 0x8000;
        }
        task->owner->flags &= ~1;
        task->owner->kind = task->owner->saved_kind;
        x1_TWSYS_setGRPStatus(0, 0);
        x1_xglTaskRemove(&task->task);
    }
    return 0;
}

/*
 * Debug menu step for the VirtualM switches: builds the item list on the first
 * run and toggles the selected switch. Cancel closes the menu.
 */
static int DB_vmSwitch(XglTaskPrefix *prefix) {
    /* The task slot passes the task prefix, and the scheduler ignores the result. */
    ScriptMenuTask *task = (ScriptMenuTask *)prefix;
    TMenu *menu = task->window;
    int item;
    int on;
    int i;
    int bit;
    int item_bit;

    if (!(task->state_flags & 1)) {
        menu = (TMenu *)x1_TMENU_create(-1);
        /* The original went on without a menu when the window table was full. */
        if (menu == 0) {
            task->owner->flags &= ~1;
            task->owner->kind = task->owner->saved_kind;
            x1_TWSYS_setGRPStatus(0, 0);
            x1_xglTaskRemove(&task->task);
            return 0;
        }
        menu->closePolicy = 0;
        menu->kindAndGroup |= 0x10;
        for (i = 0, bit = 1; i < 8 && vmSwitchStr[i * 2] != 0; i++, bit = 1 << (i & 0x1f)) {
            on = (x1_vmDebugMask & bit) != 0;
            x1_TMENU_setItem(menu, -1, vmSwitchStr[i * 2 + on]);
        }
        task->window = menu;
        task->state_flags |= 1;
    }
    if (menu->state != 0)
        return 0;
    item = menu->selectedItem;
    if (menu->selectionResult < 0) {
        menu->state = 2;
        task->owner->flags &= ~1;
        task->owner->kind = task->owner->saved_kind;
        x1_TWSYS_setGRPStatus(0, 0);
        x1_xglTaskRemove(&task->task);
        return 0;
    }
    item_bit = 1 << (item & 0x1f);
    if (x1_vmDebugMask & item_bit) {
        x1_vmDebugMask &= ~item_bit;
        on = 0;
    } else {
        x1_vmDebugMask |= item_bit;
        on = 1;
    }
    x1_TMENU_setItem(menu, item, vmSwitchStr[item * 2 + on]);
    menu->state = 0xe;
    if (item == VM_DEBUG_ITEM_MONITOR) {
        ScriptMenuTask *monitor;

        do {
            XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
            monitor = (ScriptMenuTask *)x1_xglTaskEntryNext(scheduler, x1_DB_evtMonitor,
                                                         scheduler != 0 ? scheduler->active_tail : 0);
            if (monitor != 0) {
                monitor->state_flags = 0;
                monitor->window = 0;
                monitor->owner = &x1_GameLoopState;
            }
        } while (0);
    }
    return 0;
}

/*
 * Debug stage select: a map slider, then an entrance slider. Confirming the
 * entrance loads that map at it. Cancelling a slider ends the step.
 */
static int DB_stageSelect(XglTaskPrefix *prefix) {
    /* The task slot passes the task prefix, and the scheduler ignores the result. */
    ScriptMenuTask *task = (ScriptMenuTask *)prefix;
    TComponent *slider;
    const char *map_name;
    int value;

    if (!(task->state_flags & 1)) {
        task->state_flags |= 1;
        slider = x1_TSLIDER_create(-1);
        /* The original went on without a slider when the window table was full. */
        if (slider == 0) {
            task->owner->flags &= ~1;
            task->owner->kind = task->owner->saved_kind;
            x1_TWSYS_setGRPStatus(0, 0);
            return x1_xglTaskRemove(&task->task);
        }
        slider->max_value = DEBUG_MAP_NO_MAX;
        slider->kindAndGroup |= 0x10;
        slider->x = DEBUG_SLIDER_X;
        slider->y = DEBUG_SLIDER_Y;
        slider->value = x1_MapGetNo();
        task->window = slider;
        task->phase = 0;
        task->loaded_map = 0;
    }
    slider = task->window;
    switch (task->phase) {
    case 0:
        if (slider->value >= 0) {
            map_name = x1_MapGetName(slider->value);
            if (map_name != 0)
                x1_xglFontDebugPrintf(8, 32, map_name);
        }
        if (slider->state == SCRIPT_WINDOW_STATE_DONE) {
            if (slider->value >= 0) {
                task->phase = 1;
                task->map_no = slider->value;
                slider = x1_TSLIDER_create(-1);
                task->window = slider;
                if (slider == 0) {
                    task->owner->flags &= ~1;
                    task->owner->kind = task->owner->saved_kind;
                    x1_TWSYS_setGRPStatus(0, 0);
                    return x1_xglTaskRemove(&task->task);
                }
                slider->x = DEBUG_SLIDER_X;
                slider->y = DEBUG_SLIDER_Y;
                slider->kindAndGroup |= 0x10;
                break;
            }
            task->owner->flags &= ~1;
            task->owner->kind = task->owner->saved_kind;
            x1_TWSYS_setGRPStatus(0, 0);
            return x1_xglTaskRemove(&task->task);
        }
        break;
    case 1:
        x1_xglFontDebugPrintf(8, 32, "Entrance:");
        if (slider->state == SCRIPT_WINDOW_STATE_DONE) {
            value = slider->value;
            /* The map slider runs to 2000 and many numbers name no map. The original loaded
             * them anyway and the loader copied the map's name from address 0. A number
             * without a name loads nothing here, as the slider showed no name for it. */
            if (value >= 0 && x1_MapGetName(task->map_no) == 0) {
                X1_ORIGINAL_DEFECT(B13, "DB_stageSelect: a map number without a map");
                value = -1;
            }
            if (value >= 0) {
                task->loaded_map = value;
                x1_LoadMap2(task->map_no, value);
            }
            task->owner->flags &= ~1;
            task->owner->kind = task->owner->saved_kind;
            x1_TWSYS_setGRPStatus(0, 0);
            return x1_xglTaskRemove(&task->task);
        }
    }
    /* The original left its result undefined on this path. The scheduler does not read it. */
    return 0;
}

/* Debug memory display: draws the heap usage bar and label each frame. CROSS closes it. */
int x1_DB_memory(XglTaskPrefix *prefix) {
    /* The task slot passes the task prefix, and the scheduler ignores the result. */
    ScriptMenuTask *task = (ScriptMenuTask *)prefix;
    XglPadRecord *pad = x1_PadData;
    char text[0x100];
    float matrix[4][4];
    float scale[4];
    float translation[4];
    float heap_bytes;

    if ((task->state_flags & 1) == 0) {
        task->state_flags = task->state_flags | 1;
        heapUsed = x1_xheap_info(heapInfo);
    }

    sprintf(text, x1_memoryUsageFormat, heapUsed >> 10, DEBUG_MEMORY_TOTAL_KB);
    x1_xglFontDebugPrintf(0x10, 0x40, text);
    heap_bytes = (float)heapUsed;
    scale[0] = heap_bytes * 128.0f * 0.0000038146973f;
    scale[2] = 1.0f;
    scale[3] = 1.0f;
    scale[1] = 24.0f;
    translation[0] = -64.0f;
    translation[1] = 64.0f;
    translation[2] = 0.0f;
    translation[3] = 1.0f;
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackTrans(translation);
    x1_xglMatrixStackScale(scale);
    x1_xglMatrixStackSave(matrix);
    if (heapUsed <= 0x2aaa9)
        x1_drawRect2(&matrix, 1);
    else
        x1_drawRect2(&matrix, 0);

    scale[0] = 132.0f;
    scale[1] = 28.0f;
    scale[2] = 1.0f;
    scale[3] = 1.0f;
    translation[0] = 0.0f;
    translation[1] = 52.0f;
    translation[2] = 0.0f;
    translation[3] = 1.0f;
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackTrans(translation);
    x1_xglMatrixStackScale(scale);
    x1_xglMatrixStackSave(matrix);
    x1_drawBox2(&matrix, 6);

    if (pad->pressed & PAD_CROSS) {
        task->owner->flags &= ~1;
        task->owner->kind = task->owner->saved_kind;
        x1_TWSYS_setGRPStatus(0, 0);
        x1_xglTaskRemove(&task->task);
    }
    return 0;
}

/*
 * Light file dialog: LEFT and RIGHT pick the lgtNN.rc number, CIRCLE loads it
 * and SQUARE saves the current lights into it. Returns 1 when the dialog closes.
 */
int x1_DB_lightSave(CdFileSelect *state) {
    int result;
    char *handle;
    XglPadRecord *pad = x1_PadData;

    result = x1_xglCdFileSelect(state);
    switch (result) {
    case 0: break;
    case 1:
        runResourceScript(state->directory, state->path);
        return 0;
    case 2: return 1;
    }
    if (pad->repeated & PAD_LEFT)
        lightFileNum--;
    if (pad->repeated & PAD_RIGHT)
        lightFileNum++;
    if (lightFileNum < 0)
        lightFileNum = LIGHT_FILE_LAST;
    if (lightFileNum >= LIGHT_FILE_COUNT)
        lightFileNum = 0;
    x1_DB_reset(32, 160);
    /* Circle button: load.
     * EN: Filled circle button: Load */
    x1_DB_println("\xa1\xfc\xa5\xdc\xa5\xbf\xa5\xf3\xa1\xa7\xa5\xed\xa1\xbc\xa5\xc9");
    /* Square button: save.
     * EN: Filled square button: Save */
    x1_DB_println("\xa2\xa3\xa5\xdc\xa5\xbf\xa5\xf3\xa1\xa7\xa5\xbb\xa1\xbc\xa5\xd6");
    x1_DB_println("lgt%02d.rc", lightFileNum);
    if (pad->pressed & PAD_SQUARE) {
        /* The development build opened lgtNN.rc of the chosen directory on the development
         * host and wrote the lights into it with DB_lightWrite. Game code of the port has no
         * file to write to: DB_lightWrite sends the same lines to the log, named by the file
         * number. The dialog closes as it did. */
        x1_DB_lightWrite(lightFileNum);
        return 1;
    }
    return 0;
}

/* Debug file dialog: runs the chosen .evt file through SCRIPT_load_DBG and SCRIPT_exec, or the chosen .rc file through
 * JS_exec. */
static int DB_scriptFileSelect(XglTaskPrefix *prefix) {
    /* The task slot passes the task prefix, and the scheduler ignores the result. */
    ScriptMenuTask *task = (ScriptMenuTask *)prefix;
    CdFileSelect *browser;
    char *extension;

    if (!(task->state_flags & 1)) {
        CdFileSelect *opened = scriptFileSelectSetUp();

        opened->state = 0;
        task->window = opened;
        task->state_flags |= 1;
    }
    browser = task->window;
    switch (x1_xglCdFileSelect(browser)) {
    case 0: break;
    case 1:
        extension = strrchr(browser->path, '.');
        if (extension != 0) {
            if (strncmp(extension, ".evt", 4) == 0) {
                x1_SCRIPT_load_DBG(browser->path);
                x1_SCRIPT_exec();
            } else if (strncmp(extension, ".rc", 3) == 0) {
                runResourceScript(browser->directory, browser->path);
                task->owner->flags &= ~1;
                task->owner->kind = task->owner->saved_kind;
            }
        }
        task->owner->flags &= ~1;
        x1_TWSYS_setGRPStatus(0, 0);
        return x1_xglTaskRemove(&task->task);
    case 2:
        task->owner->flags &= ~1;
        task->owner->kind = task->owner->saved_kind;
        x1_TWSYS_setGRPStatus(0, 0);
        return x1_xglTaskRemove(&task->task);
    }
    /* The original left its result undefined on this path. The scheduler does not read it. */
    return 0;
}

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
static EXM_WindState dbgWind;

extern void x1_updateWind(EXM_WindState *params);
extern void x1_EXM_GetWindPara(EXM_WindState *params);
extern void x1_EXM_SetWindStruct(EXM_WindState *params);
extern void x1_EXM_SetWindPara(EXM_WindState *params);

/* Debug wind editor: loads the wind parameters on first run and updates them each frame. CROSS applies them and exits.
 */
static int DB_wind(XglTaskPrefix *prefix) {
    /* The task slot passes the task prefix, and the scheduler ignores the result. */
    ScriptMenuTask *task = (ScriptMenuTask *)prefix;
    XglPadRecord *pad = &x1_PadData[1];

    if (!(task->state_flags & 1)) {
        task->state_flags |= 1;
        x1_EXM_GetWindPara(&dbgWind);
        x1_EXM_SetWindStruct(&dbgWind);
        x1_GameLoopState.flags &= ~1;
        x1_GameLoopState.debug_menu.storage = 0;
        x1_GameLoopState.kind = x1_GameLoopState.saved_kind;
    }
    x1_updateWind(&dbgWind);
    if (pad->pressed & PAD_CROSS) {
        x1_EXM_ClearWindStruct();
        x1_EXM_SetWindPara(&dbgWind);
        task->owner->flags &= ~1;
        task->owner->kind = task->owner->saved_kind;
        x1_TWSYS_setGRPStatus(0, 0);
        return x1_xglTaskRemove(&task->task);
    }
    /* The original left its result undefined on this path. The scheduler does not read it. */
    return 0;
}

/*
 * Debug menu step: builds the item list on the first run. The selected item
 * queues its debug task or enters the cursor tool, then this task ends.
 */
void x1_SCRIPT_debugMenu(ScriptMenuTask *task) {
    TMenu *menu = task->window;
    ScriptMenuTask *created;

    if (!(task->state_flags & 1)) {
        x1_TWSYS_setGRPStatus(0, 3);
        menu = (TMenu *)x1_TMENU_create(-1);
        /* The original went on without a menu when the window table was full. */
        if (menu == 0) {
            task->owner->flags &= ~1;
            task->owner->kind = task->owner->saved_kind;
            x1_TWSYS_setGRPStatus(0, 0);
            x1_xglTaskRemove(&task->task);
            return;
        }
        menu->closePolicy = 0;
        menu->kindAndGroup |= 0x10;
        x1_TMENU_addItem(menu, "ScriptExec\nBgChange\nVirtualM\nTool\nLight\nMemoryInfo\nWind");
        menu->flags &= ~0x40;
        task->window = menu;
        task->state_flags |= 1;
    }
    if (menu->state != 0)
        return;
    menu->state = 2;
    switch (menu->selectedItem) {
    case DEBUG_MENU_SCRIPT_EXEC:
        do {
            XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
            (created) = (ScriptMenuTask *)x1_xglTaskEntryNext(scheduler, DB_scriptFileSelect,
                                                           scheduler != 0 ? scheduler->active_tail : 0);
            if ((created) != 0) {
                (created)->state_flags = 0;
                (created)->window = 0;
                (created)->owner = &x1_GameLoopState;
            }

        } while (0);
        break;
    case DEBUG_MENU_BG_CHANGE:
        do {
            XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
            (created) = (ScriptMenuTask *)x1_xglTaskEntryNext(scheduler, DB_stageSelect,
                                                           scheduler != 0 ? scheduler->active_tail : 0);
            if ((created) != 0) {
                (created)->state_flags = 0;
                (created)->window = 0;
                (created)->owner = &x1_GameLoopState;
            }

        } while (0);
        break;
    case DEBUG_MENU_VIRTUAL_M:
        do {
            XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
            (created) = (ScriptMenuTask *)x1_xglTaskEntryNext(scheduler, DB_vmSwitch,
                                                           scheduler != 0 ? scheduler->active_tail : 0);
            if ((created) != 0) {
                (created)->state_flags = 0;
                (created)->window = 0;
                (created)->owner = &x1_GameLoopState;
            }

        } while (0);
        break;
    case DEBUG_MENU_TOOL:
        x1_initCursor();
        task->owner->kind = GAME_MODE_DEBUG_TOOL;
        break;
    case DEBUG_MENU_LIGHT:
        do {
            XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
            (created) = (ScriptMenuTask *)x1_xglTaskEntryNext(scheduler, DB_light,
                                                           scheduler != 0 ? scheduler->active_tail : 0);
            if ((created) != 0) {
                (created)->state_flags = 0;
                (created)->window = 0;
                (created)->owner = &x1_GameLoopState;
            }

        } while (0);
        break;
    case DEBUG_MENU_MEMORY_INFO:
        do {
            XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
            (created) = (ScriptMenuTask *)x1_xglTaskEntryNext(scheduler, x1_DB_memory,
                                                           scheduler != 0 ? scheduler->active_tail : 0);
            if ((created) != 0) {
                (created)->state_flags = 0;
                (created)->window = 0;
                (created)->owner = &x1_GameLoopState;
            }

        } while (0);
        /* The original went on through a null task when the scheduler had no free slot, reading
         * the owner from address 0x1C. Both owners are the field loop record. */
        if (created != 0)
            created->owner->saved_kind = task->owner->saved_kind;
        break;
    case DEBUG_MENU_WIND:
        do {
            XglTaskScheduler *scheduler = x1_GameLoopState.scheduler;
            (created) = (ScriptMenuTask *)x1_xglTaskEntryNext(scheduler, DB_wind,
                                                           scheduler != 0 ? scheduler->active_tail : 0);
            if ((created) != 0) {
                (created)->state_flags = 0;
                (created)->window = 0;
                (created)->owner = &x1_GameLoopState;
            }

        } while (0);
        break;
    default:
        if (menu->selectionResult < 0) {
            task->owner->flags &= ~1;
            task->owner->kind = task->owner->saved_kind;
            x1_TWSYS_setGRPStatus(0, 0);
        }
        break;
    }
    x1_xglTaskRemove(&task->task);
}

/*
 * Loads a script's class image from path, then its motion pack (.fpk) and PDB
 * (.arc) beside it. Returns the skip count, or the negative read result when
 * the class image cannot be read.
 */
int x1_loadScriptCD(ScriptDbEntry *entry, const char *path) {
    char full_path[SCRIPT_PATH_MAX];
    int result;
    int resource_read_size;
    const char *active;
    int skip_count;

    x1_DebugMenuResourceSizeAdd = 0;
    snprintf(full_path, sizeof(full_path), "%s%s", x1_MAP_getPath(), path);
    releaseScriptFiles(entry);
    entry->class_image = readFileImage(full_path, &result);
    if (entry->class_image == 0) {
        entry->skip_count = (skip_count = 0);
        entry->active = 0;
        if (result >= 0)
            result = -1;
    } else {
        active = x1_JNI_searchClasses(imageRef(entry->class_image), x1_sceneStageClassPath, 2, &skip_count);
        replacePathExt(full_path, x1_fpkExtension);
        entry->motion_data = readFileImage(full_path, &resource_read_size);
        entry->owns_motion_data = entry->motion_data != 0;
        if (entry->motion_data == 0) {
            x1_ACT_initExMotion(0, 1, 0);
        } else {
            x1_DebugMenuResourceSizeAdd += resource_read_size;
            x1_ACT_initExMotion(0, 1, entry->motion_data);
        }

        replacePathExt(full_path, x1_arcExtension);
        entry->pdb = readFileImage(full_path, &resource_read_size);
        entry->owns_pdb = entry->pdb != 0;
        if (entry->pdb != 0)
            x1_DebugMenuResourceSizeAdd += resource_read_size;
        result = skip_count;
        setActiveClass(entry, active);
        entry->skip_count = result;
    }
    return result;
}

/*
 * Like loadScriptCD, but the motion pack and PDB are loaded from the mtnpack
 * path using the script's base name. Returns the negative read size when the
 * class image cannot be read. The original returned the PDB's address
 * otherwise, which no caller used: the port returns 1 with a PDB and 0 without.
 */
int x1_loadScriptCD2(ScriptDbEntry *entry, const char *path) {
    char resource_path[SCRIPT_PATH_MAX];
    const char *base_name;
    int read_size;
    int skip_count;
    const char *active;

    x1_DebugMenuResourceSizeAdd = 0;
    releaseScriptFiles(entry);
    entry->class_image = readFileImage(path, &read_size);
    if (entry->class_image == 0) {
        entry->skip_count = (skip_count = 0);
        entry->active = 0;
        return read_size < 0 ? read_size : -1;
    }
    active = x1_JNI_searchClasses(imageRef(entry->class_image), x1_sceneStageClassPath, 2, &skip_count);
    base_name = strrchr(path, '\\');
    if (base_name == 0)
        base_name = strrchr(path, '/');
    snprintf(resource_path, sizeof(resource_path), "%s%s", x1_mtnpackPathPrefix.bytes,
             base_name != 0 ? base_name + 1 : "");
    replacePathExt(resource_path, x1_fpkExtension);
    entry->motion_data = x1_RES_loadFileName(RES_LOAD_ANY_BLOCK, RES_TYPE_FILE, resource_path, 0);
    x1_ACT_initExMotion(0, 1, entry->motion_data);
    replacePathExt(resource_path, x1_arcExtension);
    entry->pdb = x1_RES_loadFileName(RES_LOAD_ANY_BLOCK, RES_TYPE_FILE, resource_path, 0);
    setActiveClass(entry, active);
    entry->skip_count = skip_count;
    return entry->pdb != 0;
}

/*
 * The loader of the development build: reads the class image of the script at
 * path_base + path into the entry, then its motion pack and PDB. Returns the
 * class search result, or 0 when the class image cannot be read.
 *
 * The original read the three files from the development host's file system into fixed
 * addresses. The port reads them through the game's file layer like the other loaders. With
 * a null path_base nothing is read and the entry's image is searched again.
 */
const char *x1_loadScript(ScriptDbEntry *entry, const char *path_base, const char *path) {
    char full_path[SCRIPT_PATH_MAX];
    const char *result = 0;
    int read_size;
    int skip_count;

    x1_DebugMenuResourceSizeAdd = 0;
    if (path_base != 0) {
        snprintf(full_path, sizeof(full_path), "%s%s", path_base, path);
        releaseScriptFiles(entry);
        entry->class_image = readFileImage(full_path, &read_size);
        if (entry->class_image == 0)
            return 0;
        replacePathExt(full_path, x1_fpkExtension);
        entry->motion_data = readFileImage(full_path, &read_size);
        entry->owns_motion_data = entry->motion_data != 0;
        if (entry->motion_data != 0) {
            x1_ACT_initExMotion(0, 1, entry->motion_data);
            x1_DebugMenuResourceSizeAdd += read_size;
        } else {
            x1_ACT_initExMotion(0, 1, 0);
        }
        replacePathExt(full_path, x1_arcExtension);
        entry->pdb = readFileImage(full_path, &read_size);
        entry->owns_pdb = entry->pdb != 0;
        if (entry->pdb != 0)
            x1_DebugMenuResourceSizeAdd += read_size;
    }

    result = x1_JNI_searchClasses(imageRef(entry->class_image), x1_sceneStageClassPath, 2, &skip_count);
    setActiveClass(entry, result);
    entry->skip_count = skip_count;
    return entry->active;
}

/*
 * Prints a thread for the event monitor: the class of its object and its method, then its
 * call frames from first_frame on with the bytecode offset and the method that each frame
 * is calling, or the class and the method once more for a thread without frames.
 */
static void monitorPrintThread(JThread *thread, SceneObject object, int first_frame) {
    JavaClass *debug_class = x1_script_ptr_ok(object, sizeof(ObjectHeader)) ? x1_objectClass(object) : 0;
    JavaMethod *debug_method = thread->method;
    const char *class_name = debug_class != 0 && debug_class->name != 0 ? debug_class->name->bytes : "?";

    if ((thread->flags & SCENE_THREAD_HAS_METHOD) && debug_method != 0) {
        x1_DB_println(x1_classMethodFormat, class_name, debug_method->name->bytes);
        if (thread->frame_depth > 0) {
            int frame_index;

            for (frame_index = first_frame; frame_index < thread->frame_depth && frame_index < thread->frame_limit;
                 ++frame_index) {
                VMFrame *frame = &thread->frames[frame_index];

                x1_DB_println(x1_evtFrameFormat, frame->pc,
                              frame->callee != 0 && frame->callee->name != 0 ? frame->callee->name->bytes : "?");
            }
        } else {
            x1_DB_println(x1_classMethodFormat, class_name, debug_method->name->bytes);
        }
    }
}

/*
 * Event monitor step, drawn while the monitor switch is on: prints the current
 * VM's method and frames, then the selected actor (mode 0) or map unit. R2
 * switches between the two lists; LEFT and RIGHT change the selection.
 */
int x1_DB_evtMonitor(XglTaskPrefix *prefix) {
    /* The task slot passes the task prefix, and the scheduler ignores the result. */
    ScriptMenuTask *task = (ScriptMenuTask *)prefix;

    char model_path[256];
    ScriptEventDebugState *debug = &evtDebug;
    XglPadRecord *pad;
    unsigned short repeated;
    JThread *thread;
    int mode;
    int selected;

    x1_DB_cmode(1);
    if (!(x1_vmDebugMask & VM_DEBUG_MASK_MONITOR)) {
        debug->flags &= ~1;
        x1_xglTaskRemove(&task->task);
        return 0;
    }
    if (!(task->state_flags & 1)) {
        if (debug->flags & 1) {
            x1_xglTaskRemove(&task->task);
            return 0;
        }
        task->state_flags |= 1;
        debug->flags |= 1;
    }
    x1_DB_reset(0, 0);
    x1_DB_println(x1_evtMonitorLabel);
    thread = scriptDB[currentScriptDB].thread;
    if (thread != 0 && thread->object != 0)
        monitorPrintThread(thread, thread->object, 0);

    /* Mode 0 lists actors; any other mode lists map units. */
    mode = debug->mode;
    switch (mode) {
    case 0: {
        Actor *actor_record;
        const char *base_name;
        float half_turn;
        SceneObject object;

        pad = x1_PadData;
        if (pad->pressed & PAD_R2)
            debug->mode = 1;
        repeated = pad->repeated;
        if (repeated & PAD_LEFT)
            --debug->selected;
        if (repeated & PAD_RIGHT)
            ++debug->selected;
        if (debug->selected < 0)
            debug->selected = ACTOR_COUNT - 1;
        if (debug->selected >= ACTOR_COUNT)
            debug->selected = 0;
        selected = debug->selected;
        actor_record = &x1_actor[selected];
        x1_RES_GetMdlFileName(model_path, actor_record->inUseId);
        base_name = strrchr(model_path, '\\');
        if (base_name == 0)
            base_name = x1_unknownBaseName;
        ++base_name;
        x1_DB_reset(0, 10);
        x1_DB_println(x1_evtActorFormat, debug->selected, actor_record->inUseId, base_name);
        half_turn = 3.1415927f;
        x1_DB_println(x1_evtFlagsFormat, actor_record->flags);
        x1_DB_println(x1_evtPositionFormat, actor_record->position.x, actor_record->position.y, actor_record->position.z);
        x1_DB_println(x1_evtRotationFormat, actor_record->rotation.x / half_turn * 180.0f,
                   actor_record->rotation.y / half_turn * 180.0f, actor_record->rotation.z / half_turn * 180.0f);
        object = actor_record->java_object;
        if (object != 0) {
            thread = x1_JTHREAD_get(object);
            if (thread != 0) {
                object = thread->object;
                if (object != 0) {
                    monitorPrintThread(thread, object, mode);
                }
            }
        }
        break;
    }
    default: {
        MapUnitRecord *unit;
        UnitSequenceEntry *sequence;
        SceneObject object;
        float half_turn;

        pad = x1_PadData;
        if (pad->pressed & PAD_R2)
            debug->mode = (mode + 1) & 1;
        repeated = pad->repeated;
        if (repeated & PAD_LEFT)
            --debug->selected;
        if (repeated & PAD_RIGHT)
            ++debug->selected;
        if (debug->selected < 0)
            debug->selected = MAP_UNIT_COUNT - 1;
        if (debug->selected >= MAP_UNIT_COUNT)
            debug->selected = 0;
        selected = debug->selected;
        unit = &x1_MapUnit[selected];
        x1_DB_reset(0, 10);
        sequence = &x1_unitSequence[unit->slot];
        x1_DB_println(x1_evtUnitFormat, debug->selected, unit->serial);
        x1_DB_println(x1_evtFlagsFormat, unit->flags);
        x1_DB_println(x1_cmdLabel);
        if (sequence->state & 1)
            x1_DB_println(x1_moveLabel);
        else
            x1_DB_println(x1_separatorLabel);
        half_turn = 3.1415927f;
        x1_DB_println(x1_evtPositionFormat, unit->position.x, unit->position.y, unit->position.z);
        x1_DB_println(x1_evtRotationFormat, unit->rotation.x / half_turn * 180.0f, unit->rotation.y / half_turn * 180.0f,
                   unit->rotation.z / half_turn * 180.0f);
        object = unit->sequence;
        if (object != 0) {
            thread = x1_JTHREAD_get(object);
            if (thread != 0) {
                object = thread->object;
                if (object != 0) {
                    monitorPrintThread(thread, object, 0);
                }
            }
        }
        break;
    }
    }
    x1_DB_cmode(0);
    return 0;
}

/*
 * Switches to the script loaded into the other database and starts its scene.
 * Returns 0 when that script has no active class.
 */
ScriptDbEntry *x1_SCRIPT_exec(void) {
    ScriptDbEntry *entry;
    SceneObject object;
    JThread *thread;
    ScriptSceneTask *task;
    XglTaskScheduler *scheduler;
    JThread *vm;
    StudioCamera *stage_camera;
    StudioCamera *scene_camera;
    int camera_index;

    x1_XTK_setWindowOwner(0);
    currentScriptDB ^= 1;
    entry = &scriptDB[(currentScriptDB + 1) & 1];
    x1_JNI_loadClassDB(entry->class_slot, 0);
    entry = &scriptDB[currentScriptDB];
    x1_PLAY_setupDefault(x1_PLAY_getCurrent());
    /* Without an active class, only the main actor is created. */
    if (entry->active == 0) {
        Actor *x1_actor;

        x1_JNI_popFrame();
        x1_XTK_setResourceID(1);
        x1_GameLoopState.kind = GAME_MODE_FIELD;
        x1_nmlModelSetGlobalPointLightReset();
        s_nScriptCfTime = 0;
        x1_TCAMERA_init();
        x1_TWSYS_init();
        x1_MSG_init();
        x1_ACT_init();
        x1_MAP_initUnit();
        x1_InitCfSystem();
        x1_actor = x1_ACT_create(0, 1);
        x1_ACT_initMotion(x1_actor);
        x1_ACT_loadMotion(x1_actor, x1_actor->inUseId, 1);
        x1_ACT_loadResource(x1_actor, x1_actor->inUseId);
        x1_GameLoopState.controlled_actor = x1_actor;
        entry->skip_count = 1;
        entry->thread = 0;
        x1_JNI_loadClassDB(entry->class_slot, 0);
        x1_JNI_pushFrame();
        x1_JNI_loadNativeClass();
        return 0;
    }
    if (x1_GameLoopState.flags & GAME_LOOP_FLAG_EVENT_SCENE) {
        x1_JNI_popFrame();
        x1_TCAMERA_init();
        x1_TWSYS_init();
        x1_MSG_init();
        x1_ACT_init();
        x1_MAP_initUnit();
        x1_JNI_pushFrame();
        x1_JNI_loadNativeClass();
    }
    /* A skip count of 1 parks the cameras and starts the stage from the class image. */
    if (entry->skip_count != 0) {
        if (entry->skip_count == 1) {
            Actor *x1_actor;
            int camera_index;

            camera_index = 0;
            x1_JNI_popFrame();
            x1_XTK_setResourceID(1);
            x1_GameLoopState.kind = GAME_MODE_FIELD;
            x1_nmlModelSetGlobalPointLightReset();
            s_nScriptCfTime = 0;
            while (camera_index < STUDIO_CAMERA_COUNT) {
                StudioCamera *configured_camera;

                x1_xglStudioGetCamera(&stage_camera, camera_index);
                x1_xglCameraClipRangeDefault(stage_camera);
                configured_camera = stage_camera;
                if (camera_index == 0) {
                    configured_camera->state = 4;
                    configured_camera->active = 1;
                } else {
                    configured_camera->active = 0;
                }
                ++camera_index;
                configured_camera->position.vector.z = SCRIPT_CAMERA_PARK_POSITION;
                configured_camera->position.vector.y = SCRIPT_CAMERA_PARK_POSITION;
                configured_camera->position.vector.x = SCRIPT_CAMERA_PARK_POSITION;
                configured_camera->rotation.vector.y = 1.5707964f;
                configured_camera->rotation.vector.x = 0.0f;
                configured_camera->rotation.vector.z = 0.0f;
            }
            s_nScriptTalkLock = 0;
            x1_TCAMERA_init();
            x1_TWSYS_init();
            x1_MSG_init();
            x1_nmlModelInit();
            x1_ACT_init();
            x1_MAP_initUnit();
            x1_InitCfSystem();
            s_nScriptSequenceReset = 0;
            x1_xglRenderClearColor(RENDER_CLEAR_COLOR_BLACK);
            x1_actor = x1_ACT_create(0, 1);
            x1_ACT_initMotion(x1_actor);
            x1_ACT_loadMotion(x1_actor, x1_actor->inUseId, 1);
            x1_ACT_loadResource(x1_actor, x1_actor->inUseId);
            x1_GameLoopState.controlled_actor = x1_actor;
            x1_JNI_pushFrame();
            x1_JNI_loadNativeClass();
            x1_JNI_loadClassDB(entry->class_slot, imageRef(entry->class_image));
            object = x1_newObject(x1_loadClass(x1_loadConstString2(entry->active, -1), 0));
            thread = x1_JNI_createThread(2, 6, SCRIPT_STAGE_VM_FRAME_WORDS);
            vm = x1_defaultVM;
            entry->thread = thread;
            /* The original went on without a thread or an object when the heap was full or
             * the class was missing. */
            if (thread != 0 && object != 0) {
                thread->object = object;
                x1_STAGE_instance(vm, object);
            }
        }
        return entry;
    }

    /* Otherwise the scene fades in and its cameras are reset. */
    x1_XTK_setResourceID(2);
    x1_nmlModelSetGlobalPointLightReset();
    x1_nmlModelSetFadeIn((int)x1_GameLoopState.fade_in.frames, 0);
    x1_FX_ScreenMask(0, SCRIPT_FADE_COLOR(x1_GameLoopState.fade_in.color[0], x1_GameLoopState.fade_in.color[1], x1_GameLoopState.fade_in.color[2]),
                  (int)x1_GameLoopState.fade_in.frames, 3);
    {
        int camera_index = 0;

        while (camera_index < STUDIO_CAMERA_COUNT) {
            StudioCamera *configured_camera;

            x1_xglStudioGetCamera(&scene_camera, camera_index);
            x1_xglCameraClipRangeDefault(scene_camera);
            configured_camera = scene_camera;
            if (camera_index == 0) {
                configured_camera->state = 4;
                configured_camera->active = 1;
            } else {
                configured_camera->active = 0;
            }
            ++camera_index;
            configured_camera->position.vector.z = SCRIPT_CAMERA_PARK_POSITION;
            configured_camera->position.vector.y = SCRIPT_CAMERA_PARK_POSITION;
            configured_camera->position.vector.x = SCRIPT_CAMERA_PARK_POSITION;
            configured_camera->rotation.vector.y = 1.5707964f;
            configured_camera->rotation.vector.x = 0.0f;
            configured_camera->rotation.vector.z = 0.0f;
        }
    }
    s_nScriptTalkLock = 0;
    x1_TCAMERA_init();
    x1_TWSYS_init();
    x1_MSG_init();
    {
        unsigned int *event_active = &s_nScriptEventActive;
        unsigned int *sequence_reset = &s_nScriptSequenceReset;
        x1_GameLoopState.kind = GAME_MODE_EVENT;
        *event_active = 1;
        x1_GameLoopState.flags |= GAME_LOOP_FLAG_EVENT_SCENE;
        *sequence_reset = 0;
    }
    x1_xglRenderClearColor(RENDER_CLEAR_COLOR_BLACK);
    x1_nmlModelInit();
    x1_GameResourceReset(0);
    x1_GameLoopState.map = 0;
    x1_UnduInit(0);
    x1_ACT_matrixInit();
    x1_ACT_initScene();
    x1_MAP_initUnit();
    x1_JNI_pushFrame();
    x1_JNI_loadNativeClass();
    x1_JNI_loadClassDB(entry->class_slot, imageRef(entry->class_image));
    scheduler = x1_GameLoopState.scheduler;
    task = (ScriptSceneTask *)x1_xglTaskEntryNext(scheduler, x1_sceneObserver,
                                               scheduler != 0 ? scheduler->active_tail : 0);
    if (task != 0) {
        task->thread = 0;
        task->owner = &x1_GameLoopState;
        task->state_flags = 0;
        task->generation = scriptGeneration;
    }
    return entry;
}

/*
 * Like SCRIPT_exec, but the scene that is not skipped runs under a
 * sceneObserver2 task.
 */
ScriptDbEntry *x1_SCRIPT_exec2(void) {
    ScriptDbEntry *entry;
    SceneObject object;
    JThread *thread;
    ScriptSceneTask *task;
    XglTaskScheduler *scheduler;
    StudioCamera *camera;
    StudioCamera *target;
    int camera_index;
    JThread *vm;
    int (*callback)(XglTaskPrefix *);

    x1_XTK_setWindowOwner(0);
    currentScriptDB ^= 1;
    entry = &scriptDB[(currentScriptDB + 1) & 1];
    x1_JNI_loadClassDB(entry->class_slot, 0);
    entry = &scriptDB[currentScriptDB];
    x1_PLAY_setupDefault(x1_PLAY_getCurrent());
    if (entry->active == 0) {
        s_nScriptChangeTime = SCRIPT_SCENE_CHANGE_FRAMES;
        x1_JNI_popFrame();
        x1_XTK_setResourceID(1);
        x1_GameLoopState.kind = GAME_MODE_FIELD;
        x1_nmlModelSetGlobalPointLightReset();
        s_nScriptCfTime = 0;
        s_nScriptTalkLock = 0;
        x1_TCAMERA_init();
        x1_TWSYS_init();
        x1_MSG_init();
        entry->thread = 0;
        x1_JNI_loadClassDB(entry->class_slot, 0);
        x1_JNI_pushFrame();
        x1_JNI_loadNativeClass();
        return entry;
    }
    if (x1_GameLoopState.flags & GAME_LOOP_FLAG_EVENT_SCENE) {
        s_nScriptTalkLock = 0;
        x1_TCAMERA_init();
        x1_TWSYS_init();
        x1_MSG_init();
    }
    if (entry->skip_count != 0) {
        if (entry->skip_count == 1) {
            camera_index = 0;
            x1_JNI_popFrame();
            x1_XTK_setResourceID(1);
            x1_GameLoopState.kind = GAME_MODE_FIELD;
            x1_nmlModelSetGlobalPointLightReset();
            s_nScriptCfTime = 0;
            do {
                x1_xglStudioGetCamera(&camera, camera_index);
                target = camera;
                if (camera_index == 0) {
                    target->state = 4;
                    target->active = 1;
                } else {
                    target->active = 0;
                }
                camera_index++;
            } while (camera_index < STUDIO_CAMERA_COUNT);
            s_nScriptTalkLock = 0;
            x1_TCAMERA_init();
            x1_TWSYS_init();
            x1_MSG_init();
            s_nScriptChangeTime = SCRIPT_SCENE_CHANGE_FRAMES;
            x1_JNI_pushFrame();
            x1_JNI_loadNativeClass();
            x1_JNI_loadClassDB(entry->class_slot, imageRef(entry->class_image));
            object = x1_newObject(x1_loadClass(x1_loadConstString2(entry->active, -1), 0));
            thread = x1_JNI_createThread(2, 6, SCRIPT_STAGE_VM_FRAME_WORDS);
            entry->thread = thread;
            if (thread != 0 && object != 0) {
                thread->object = object;
                x1_STAGE_instance(x1_defaultVM, object);
            }
        }
        return entry;
    }
    /* Otherwise the event scene fades in and starts under a sceneObserver2 task. */
    x1_XTK_setResourceID(2);
    x1_GameLoopState.kind = GAME_MODE_EVENT;
    x1_GameLoopState.flags |= GAME_LOOP_FLAG_EVENT_SCENE;
    s_nScriptEventActive = 1;
    x1_nmlModelSetGlobalPointLightReset();
    x1_nmlModelSetFadeIn((int)x1_GameLoopState.fade_in.frames, 0);
    x1_FX_ScreenMask(0, SCRIPT_FADE_COLOR(x1_GameLoopState.fade_in.color[0], x1_GameLoopState.fade_in.color[1], x1_GameLoopState.fade_in.color[2]),
                  (int)x1_GameLoopState.fade_in.frames, 3);
    s_nScriptChangeTime = SCRIPT_SCENE_CHANGE_FRAMES;
    s_nScriptTalkLock = 0;
    x1_TCAMERA_init();
    x1_TWSYS_init();
    x1_MSG_init();
    x1_JNI_popFrame();
    x1_JNI_pushFrame();
    x1_JNI_loadNativeClass();
    x1_JNI_loadClassDB(entry->class_slot, imageRef(entry->class_image));
    object = x1_newObject(x1_loadClass(x1_loadConstString2(entry->active, -1), 0));
    thread = x1_JNI_createThread(2, 6, SCRIPT_STAGE_VM_FRAME_WORDS);
    callback = x1_sceneObserver2;
    scheduler = x1_GameLoopState.scheduler;
    entry->thread = thread;
    /* The original went on without a thread, an object or a task. A scene that cannot be
     * built ends the event at once. */
    if (thread == 0 || object == 0) {
        x1_script_fault("event scene %s cannot be built", entry->active);
        entry->thread = 0;
        x1_GameLoopState.kind = GAME_MODE_FIELD;
        x1_GameLoopState.flags &= ~GAME_LOOP_FLAG_EVENT_SCENE;
        s_nScriptEventActive = 0;
        return entry;
    }
    thread->object = object;
    task = (ScriptSceneTask *)x1_xglTaskEntryNext(scheduler, callback, scheduler != 0 ? scheduler->active_tail : 0);
    if (task != 0) {
        task->state_flags = 0;
        task->owner = &x1_GameLoopState;
        task->thread = thread;
        task->generation = scriptGeneration;
    }
    vm = x1_defaultVM;
    x1_SCENE_instance(vm, object);
    x1_SCENE_start(x1_defaultVM, object, 8, scriptSceneStartName);
    return entry;
}

void x1_XTK_setResourceID(int id) {
    resourceID = id;
}

int x1_XTK_getResourceID(void) {
    return resourceID;
}

void x1_XTK_setWindowOwner(void *owner) {
    windowOwner = owner;
}

void *x1_XTK_getWindowOwner(void) {
    return windowOwner;
}

/*
 * The data of the file at path in the current script's PDB and its length, or 0 when it is
 * missing or when the PDB does not lie in the game's range.
 */
void *x1_XTK_findFileData(const char *path, int *length) {
    int volume = imageRef(scriptDB[currentScriptDB].pdb);
    const PDBEntryRecord *file;

    if (length != 0)
        *length = 0;
    if (volume == 0)
        return 0;
    file = x1_PDB_findFile(volume, path);
    if (file == 0)
        return 0;
    if (length != 0)
        *length = file->data_length;
    return x1_PDB_entryData(volume, file);
}

/*
 * Returns the data of the file at path in the current script's PDB for a script, or 0 when
 * it is missing. The original returned the address of the data, which the volume held in the
 * file's record after its first use. A script gets the reference of the data.
 */
int x1_XTK_findFile(const char *path) {
    return (int)zref_from_ptr(x1_XTK_findFileData(path, 0));
}

/*
 * The host side of the machine for tools and tests.
 */

/* The hook that was set before the trace took the machine's native hook. */
static VMNativeHook traceNextHook;
static int traceHookSet;
static unsigned int scriptFrameCount;

/* Appends formatted text to an entry's argument text. */
static void traceAppend(X1ScriptTraceEntry *entry, const char *format, ...) {
    size_t used = strlen(entry->text);
    va_list arguments;

    if (used + 1 >= sizeof(entry->text))
        return;
    va_start(arguments, format);
    vsnprintf(entry->text + used, sizeof(entry->text) - used, format, arguments);
    va_end(arguments);
}

/* Appends one argument slot by its descriptor character: an object as its class name and
 * reference, a String as its text. */
static void traceArgument(X1ScriptTraceEntry *entry, const char *type, const VMSlot *slot) {
    void *object;

    switch (*type) {
    case 'I':
    case 'B':
    case 'S':
    case 'C': traceAppend(entry, "%d", slot->i); break;
    case 'Z': traceAppend(entry, "%s", slot->b ? "true" : "false"); break;
    case 'F': traceAppend(entry, "%g", (double)slot->f); break;
    case 'J':
    case 'D': traceAppend(entry, "0x%08x", (unsigned int)slot->i); break;
    default:
        if (x1_slotRef(slot) == 0) {
            traceAppend(entry, "null");
        } else if (x1_script_ref_check(x1_slotRef(slot), sizeof(ObjectHeader), &object) != X1_SCRIPT_REF_OK) {
            traceAppend(entry, "bad reference 0x%08x", (unsigned int)x1_slotRef(slot));
        } else if (strncmp(type, "Ljava/lang/String;", 18) == 0) {
            /* Read without the reports of the guards: a trace must not add faults. */
            VMStringObject *string = object;
            void *value;
            void *bytes;

            if (x1_script_ref_check(string->value, sizeof(VMStringValue), &value) == X1_SCRIPT_REF_OK &&
                ((VMStringValue *)value)->length >= 0 &&
                (((VMStringValue *)value)->length == 0 ||
                 x1_script_ref_check(((VMStringValue *)value)->bytes, ((VMStringValue *)value)->length, &bytes) ==
                     X1_SCRIPT_REF_OK)) {
                traceAppend(entry, "\"%.*s\"", ((VMStringValue *)value)->length,
                            ((VMStringValue *)value)->length ? (const char *)bytes : "");
            } else {
                traceAppend(entry, "bad string 0x%08x", (unsigned int)x1_slotRef(slot));
            }
        } else {
            JavaClass *clazz = x1_objectClass(object);

            traceAppend(entry, "%s@%08x", clazz != 0 && clazz->name != 0 ? clazz->name->bytes : "?",
                        (unsigned int)x1_slotRef(slot));
        }
        break;
    }
}

/* The machine's native hook while the trace is in use: records the call and hands it on. */
static int traceNativeHook(JThread *thread, JavaMethod *method, VMSlot *arguments, VMSlot *result, int bound) {
    if (x1_script_trace_enabled()) {
        X1ScriptTraceEntry *entry = x1_script_trace_add();
        const char *descriptor = method->descriptor != 0 ? method->descriptor->bytes : "()";
        const char *type = descriptor;
        int slot = 0;
        int count = method->parameterSize + ((method->accessFlags & JVM_ACC_STATIC) ? 0 : 1);

        entry->thread = x1_script_in_range(thread) ? zref_from_ptr(thread) : 0;
        entry->bound = bound;
        x1_nativeMethodName(method, entry->binding, sizeof(entry->binding));
        snprintf(entry->class_name, sizeof(entry->class_name), "%s",
                 method->owner != 0 && method->owner->name != 0 ? method->owner->name->bytes : "?");
        snprintf(entry->method_name, sizeof(entry->method_name), "%s", method->name != 0 ? method->name->bytes : "?");
        snprintf(entry->descriptor, sizeof(entry->descriptor), "%s", descriptor);
        entry->argument_count = count;
        if (arguments != 0) {
            for (slot = 0; slot < count && slot < X1_SCRIPT_TRACE_ARGUMENTS; slot++)
                entry->arguments[slot] = arguments[slot].i;
            slot = 0;
            if (!(method->accessFlags & JVM_ACC_STATIC)) {
                traceAppend(entry, "this=");
                traceArgument(entry, "L", &arguments[slot++]);
            }
            if (*type == '(')
                type++;
            while (*type != 0 && *type != ')' && slot < count) {
                if (slot != 0)
                    traceAppend(entry, ", ");
                traceArgument(entry, type, &arguments[slot]);
                /* A long or a double takes two slots. */
                slot += (*type == 'J' || *type == 'D') ? 2 : 1;
                while (*type == '[')
                    type++;
                if (*type == 'L') {
                    while (*type != 0 && *type != ';')
                        type++;
                }
                if (*type != 0)
                    type++;
            }
        }
    }
    return traceNextHook != 0 ? traceNextHook(thread, method, arguments, result, bound) : 0;
}

/*
 * Turns the trace of native calls on or off. The first call puts the trace in front of the
 * hook that was set for native calls. The entries are read with x1_script_trace_get.
 */
void x1_SCRIPT_traceNatives(int enabled) {
    if (!traceHookSet) {
        traceNextHook = x1_setNativeHook(traceNativeHook);
        traceHookSet = 1;
    }
    x1_script_trace_enable(enabled);
}

/*
 * The machine's part of a frame: runs the hook of every runnable script thread once
 * (JTHREAD_cntl), then the function that a jump native left for the end of the walk. The
 * game's mode functions call JTHREAD_cntl at this point of their frame. The observers of
 * this file run later in the frame, from the task scheduler.
 */
void x1_SCRIPT_update(void) {
    x1_script_trace_frame(++scriptFrameCount);
    /* The debugger holds the machine at a breakpoint: no script thread advances. */
    if (x1_script_debug_hold())
        return;
    x1_JTHREAD_cntl();
}

/* What a tool or a test may see of a script slot. index 0 is the current one, 1 the other. */
void x1_SCRIPT_getSlot(int index, X1ScriptSlotInfo *info) {
    const ScriptDbEntry *entry = &scriptDB[(currentScriptDB + (index & 1)) & 1];

    info->class_image = entry->class_image;
    info->motion_data = entry->motion_data;
    info->pdb = entry->pdb;
    info->active = entry->active;
    info->thread = entry->thread;
    info->class_slot = entry->class_slot;
    info->skip_count = entry->skip_count;
    info->registered = x1_JNI_loadClassDB(entry->class_slot + VM_CLASS_DB_READ, 0);
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_systemEvtPath[16] = "data\\system.evt";

const char x1_baseEvtPath[16] = "data\\base.evt";

/* JP: ＭＯＮＩＴＯＲ　ＯＮ
 * EN: MONITOR ON */
const char x1_monitorOnText[24] = "\243\315\243\317\243\316\243\311\243\324\243\317\243\322\241\241\243\317\243\316";

/* JP: ＭＯＮＩＴＯＲ　ＯＦＦ
 * EN: MONITOR OFF */
const char x1_monitorOffText[24] =
    "\243\315\243\317\243\316\243\311\243\324\243\317\243\322\241\241\243\317\243\306\243\306";

/* JP: ＥＸＥＣ  ＯＮ
 * EN: EXEC  ON */
const char x1_execOnText[24] = "\243\305\243\330\243\305\243\303\241\241\241\241\241\241\241\241\243\317\243\316";

/* JP: ＥＸＥＣ  ＯＦＦ
 * EN: EXEC  OFF */
const char x1_execOffText[24] = "\243\305\243\330\243\305\243\303\241\241\241\241\241\241\241\241\243\317\243\306\243\306";

/* JP: ＦＩＬＥ  ＯＮ
 * EN: FILE  ON */
const char x1_fileOnText[24] = "\243\306\243\311\243\314\243\305\241\241\241\241\241\241\241\241\243\317\243\316";

/* JP: ＦＩＬＥ  ＯＦＦ
 * EN: FILE  OFF */
const char x1_fileOffText[24] = "\243\306\243\311\243\314\243\305\241\241\241\241\241\241\241\241\243\317\243\306\243\306";

/* JP: ＩＮＩＴ  ＯＮ
 * EN: INIT  ON */
const char x1_initOnText[24] = "\243\311\243\316\243\311\243\324\241\241\241\241\241\241\241\241\243\317\243\316";

/* JP: ＩＮＩＴ  ＯＦＦ
 * EN: INIT  OFF */
const char x1_initOffText[24] = "\243\311\243\316\243\311\243\324\241\241\241\241\241\241\241\241\243\317\243\306\243\306";

/* JP: ＭＥＭＯＲＹ  ＯＮ
 * EN: MEMORY  ON */
const char x1_memoryOnText[24] = "\243\315\243\305\243\315\243\317\243\322\243\331\241\241\241\241\243\317\243\316";

/* JP: ＭＥＭＯＲＹ  ＯＦＦ
 * EN: MEMORY  OFF */
const char x1_memoryOffText[24] =
    "\243\315\243\305\243\315\243\317\243\322\243\331\241\241\241\241\243\317\243\306\243\306";

const char x1_memoryUsageFormat[16] = "MEM %3d / %d K\n";

const char x1_sceneStageClassPath[24] = "xeno/Scene:xeno/Stage";

const ScriptPathPrefix x1_mtnpackPathPrefix = {.bytes = "mtnpack\\"};

const char x1_evtMonitorLabel[16] = "evtMonitor";

const char x1_evtFrameFormat[16] = "%04x: %s ";

const char x1_evtActorFormat[24] = "CHR[%02x] %04x:%s";

const char x1_evtFlagsFormat[16] = "flags %08x";

const char x1_evtPositionFormat[32] = "pos(%6.3f, %6.3f, %6.3f)";

const char x1_evtRotationFormat[32] = "rot(%6.3f, %6.3f, %6.3f)";

const char x1_evtUnitFormat[16] = "UNIT[%02x] %04x";

static int lightSave = 0;

char x1_fpkExtension[8] = ".fpk";

char x1_arcExtension[8] = ".arc";

char x1_classMethodFormat[8] = "%s.%s";

char x1_unknownBaseName[8] = "\\\?\?\?\?";

char x1_cmdLabel[8] = "cmd";

char x1_moveLabel[8] = "move";

char x1_separatorLabel[8] = "----";

const char x1_DBCursorModeFcvLabel[8] = "FCV ";

const char x1_DBCursorModeXyLabel[8] = "XY  ";

const char x1_DBCursorModeXzLabel[8] = "XZ  ";

const char x1_DBCursorModeYzLabel[8] = "YZ  ";

const char x1_DBCursorModeFreeLabel[8] = "FREE";
