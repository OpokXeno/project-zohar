/* The field game loop (main/game.c) against the converted pack: Game() entered the way the
 * title's New Game enters it, with the real script host, the real resource system and the
 * real map loading, run headless for the opening chain of the game.
 *
 * The expected behaviour comes from documentation/game/field.md:
 *   - Game() prepares the session, then jumps to current_event_id (ev1000 for a new game)
 *     with Runtime.jump_sub, and runs one pass per frame: the frame hook, the pause signal,
 *     the scene change timer, Disp_Homing, the status countdown, the mode handler, the task
 *     scheduler, then GameDrawSync
 *   - the event mode handler updates the windows, the script threads, the time chart player,
 *     the event camera, the actors and the map units, in that order
 *   - GameDrawSync moves the studio cameras, then runs the draw passes: clear, windows, map,
 *     actors, shadows, map units, effects, movie and sound stream, then waits for the frame
 *   - a scene change goes through jump_sub: InitCfSystem, UnduInit(0), SCRIPT_reset and the
 *     scene's resource script, whose "script" line starts the next scene volume
 * The chain of a new game is ev1000 (the opening movies, which the stand-in of the movie
 * player ends at once, then the scene volume SCE010OP), Runtime.jumpEvent(1010), ev1010 with
 * SCE01001, then Runtime.jumpCF(210, 1) and on.
 *
 * The test does not link the game's natives (main/runtime.c): it defines a table of its own
 * under the name of the game's table (default_native), with the natives that carry the chain
 * forward: the two jumps, the frame wait and the thread natives, after the documented
 * behaviour of the originals. Every other native reports once and gives zero. The per-frame updates of other files are weak stand-ins that count their
 * calls. The order of the passes of a frame is recorded through stand-ins and through
 * wrappers of the game's functions (the link wraps them with --wrap).
 *
 * Exit code 77 means that the pack is not there and the test was skipped. */
#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/exm_2.h"
#include "main/stage_2.h"
#include "main/nml_model_set.h"
#include "main/play.h"
#include "main/sv_get_image_item.h"
#include "main/tya_display_setting.h"
#include "ov01/m_cam.h"
#include "ov01/m_ef_create.h"
#include "main/find_native_method.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/jthread.h"
#include "main/res_get_path.h"
#include "main/script.h"
#include "main/xgl_cd.h"
#include "main/xgl_thread.h"
#include "main/control_entry.h"
#include "init_vm.h"
#include "jni.h"
#include "main/init_class_db.h"
#include "main/string_utf_get_hash.h"
#include "res_get_path.h"
#include "x1_files.h"
#include "x1_script_mem.h"
#include "zohar/zdbg.h"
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
#define NEW_GAME_EVENT 0x100003E8 /* what the title stores for New Game: ev1000 */
#define EVENT_BASE 0x10000000
#define FRAME_LIMIT 6000
#define FRAMES_IN_SECOND_SCENE 300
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

/* ---- The record of the passes of a frame ---- */
#define PASS_MAX 64
static const char *passes[PASS_MAX];
static int pass_count;
static int recording;

static void pass(const char *name) {
    if (recording && pass_count < PASS_MAX)
        passes[pass_count++] = name;
}

/* ---- Stand-ins that count their calls ---- */
#define STANDIN_MAX 256
static const char *standin_names[STANDIN_MAX];
static int standin_counts[STANDIN_MAX];
static int standin_kinds;

static void note_standin(const char *name) {
    int i;

    for (i = 0; i < standin_kinds; i++) {
        if (standin_names[i] == name) {
            standin_counts[i]++;
            return;
        }
    }
    if (standin_kinds < STANDIN_MAX) {
        standin_names[standin_kinds] = name;
        standin_counts[standin_kinds++] = 1;
    }
}

#define WEAK __attribute__((weak))
#define STANDIN(name)                                                                                                  \
    WEAK long name() {                                                                                                 \
        note_standin(#name);                                                                                           \
        return 0;                                                                                                      \
    }

/* Per-frame updates of other files, replaced by counters. */
WEAK void x1_ACT_DrawShadow(struct Actor *x1_actor) {
    note_standin("x1_ACT_DrawShadow");
}
WEAK void x1_ACT_DrawShadowEnd(void) {
    note_standin("x1_ACT_DrawShadowEnd");
}
WEAK void x1_ACT_updateEnemy(Actor *self) {
    note_standin("x1_ACT_updateEnemy");
}
WEAK void x1_battleProc(void) {
    note_standin("x1_battleProc");
}
WEAK int x1_battleRetCodeGet(void) {
    note_standin("x1_battleRetCodeGet");
    return (int){0};
}
WEAK int x1_CheckActorExist(Actor *x1_actor) {
    note_standin("x1_CheckActorExist");
    return (int){0};
}
WEAK void x1_ClearUwamonoEffect(struct MapUnitRecord *unit) {
    note_standin("x1_ClearUwamonoEffect");
}
WEAK void x1_CreateUwamonoCommon(struct MapUnitRecord *unit) {
    note_standin("x1_CreateUwamonoCommon");
}
WEAK int x1_CrossPointUwamono(const Vector4 *position, const Vector4 *previous, float radius, Vector4 *result) {
    note_standin("x1_CrossPointUwamono");
    return 0;
}
WEAK int x1_dataThinkDataSet(int thinkNo, const void *data) {
    note_standin("x1_dataThinkDataSet");
    return (int){0};
}
WEAK int x1_dataThinkNameGet(char *name, int thinkNo) {
    note_standin("x1_dataThinkNameGet");
    return (int){0};
}
WEAK void x1_DrawActiveCursol(struct MapUnitRecord *unit) {
    note_standin("x1_DrawActiveCursol");
}
WEAK void x1_drawBox2(Matrix4 *matrix, int color_index) {
    note_standin("x1_drawBox2");
}
WEAK void x1_drawRect2(Matrix4 *matrix, int color_index) {
    note_standin("x1_drawRect2");
}
WEAK void x1_Enemy_Command_Freeze(Actor *target, int command) {
    note_standin("x1_Enemy_Command_Freeze");
}
WEAK int x1_Enemy_Command_LookAt(Actor *enemy_actor, int target) {
    note_standin("x1_Enemy_Command_LookAt");
    return (int){0};
}
WEAK void x1_entryFirstInit(void) {
    note_standin("x1_entryFirstInit");
}
WEAK void x1_EvtTools(void) {
    note_standin("x1_EvtTools");
}
WEAK void x1_GameBgDrawType0(void) {
    note_standin("x1_GameBgDrawType0");
}
WEAK void x1_GameBgDrawType1Entry(void) {
    note_standin("x1_GameBgDrawType1Entry");
}
WEAK void x1_GameBgDrawType2Entry(int parameter, struct StageBackground *background) {
    note_standin("x1_GameBgDrawType2Entry");
}
WEAK void x1_GameCameraChangeID(int id, int unused1, int unused2) {
    note_standin("x1_GameCameraChangeID");
}
WEAK void x1_GameCameraReset(void) {
    note_standin("x1_GameCameraReset");
}
WEAK void x1_GameCameraStateRestore(void) {
    note_standin("x1_GameCameraStateRestore");
}
WEAK void x1_GameCameraStateSave(void) {
    note_standin("x1_GameCameraStateSave");
}
WEAK void x1_GameDebugMenu(void) {
    note_standin("x1_GameDebugMenu");
}
WEAK void x1_GameDefocusSet(int index, int type, const int *settings) {
    note_standin("x1_GameDefocusSet");
}
WEAK int x1_GameDiskChange(int disk_number) {
    note_standin("x1_GameDiskChange");
    return (int){0};
}
WEAK void x1_GameOver(void) {
    note_standin("x1_GameOver");
}
WEAK void x1_GamePauseDispBG(void) {
    note_standin("x1_GamePauseDispBG");
}
WEAK void x1_GamePauseDispEvent(void) {
    note_standin("x1_GamePauseDispEvent");
}
WEAK void x1_GameStateRestoreKoware(void) {
    note_standin("x1_GameStateRestoreKoware");
}
WEAK int x1_Get_ActorNumber(int target) {
    note_standin("x1_Get_ActorNumber");
    return 0;
}
WEAK int x1_Get_EffectCode(int attr) {
    note_standin("x1_Get_EffectCode");
    return 0;
}
WEAK const char * x1_GetItemName(int category, int id) {
    note_standin("x1_GetItemName");
    return (const char *){0};
}
WEAK int x1_HexToStr(int value, char *result) {
    note_standin("x1_HexToStr");
    return (int){0};
}
WEAK int x1_HitCheckMapUnit(struct Actor *x1_actor) {
    note_standin("x1_HitCheckMapUnit");
    return (int){0};
}
WEAK int x1_HitCheckMapUnitPos(const Vector4 *position) {
    note_standin("x1_HitCheckMapUnitPos");
    return 0;
}
WEAK int x1_HitCheckMapUnitPosSize(const Vector4 *position, float radius) {
    note_standin("x1_HitCheckMapUnitPosSize");
    return (int){0};
}
WEAK int x1_HitCheckMapUnitWithNyuru(struct Actor *x1_actor) {
    note_standin("x1_HitCheckMapUnitWithNyuru");
    return (int){0};
}
WEAK void x1_initCursor(void) {
    note_standin("x1_initCursor");
}
WEAK void x1_initLight2(void) {
    note_standin("x1_initLight2");
}
WEAK void x1_initLight3(void) {
    note_standin("x1_initLight3");
}
WEAK void x1_InitUwamonoSys(void) {
    note_standin("x1_InitUwamonoSys");
}
WEAK void x1_Intermission(int chapter) {
    note_standin("x1_Intermission");
}
WEAK void x1_MainMenu(void) {
    note_standin("x1_MainMenu");
}
WEAK void x1_mapDispOff(int value) {
    note_standin("x1_mapDispOff");
}
WEAK void x1_mapDispOn(int value) {
    note_standin("x1_mapDispOn");
}
WEAK Vector4 * x1_MCamGetCurrentCoord(Vector4 *coord, int point) {
    note_standin("x1_MCamGetCurrentCoord");
    return (Vector4 *){0};
}
WEAK void x1_MCamSet(unsigned int point, MCamPointParams *params) {
    note_standin("x1_MCamSet");
}
WEAK int x1_MEfCreate(MEfCreateParam *param) {
    note_standin("x1_MEfCreate");
    return (int){0};
}
WEAK void x1_MenuShopMain(int shopType) {
    note_standin("x1_MenuShopMain");
}
WEAK int x1_MMvIsPlaying(void) {
    note_standin("x1_MMvIsPlaying");
    return (int){0};
}
WEAK int x1_MMvPlay(const char *filename) {
    note_standin("x1_MMvPlay");
    return (int){0};
}
WEAK void x1_nmlFilterStealthMake(int partIndex, StudioCamera *camera, LayoutStore *model, float widthScale) {
    note_standin("x1_nmlFilterStealthMake");
}
WEAK int x1_nusumeGet(void) {
    note_standin("x1_nusumeGet");
    return (int){0};
}
WEAK void x1_PauseMenu(void) {
    note_standin("x1_PauseMenu");
}
WEAK void x1_ResetShootSys(void) {
    note_standin("x1_ResetShootSys");
}
WEAK void x1_sdvClearSpecialWork(void) {
    note_standin("x1_sdvClearSpecialWork");
}
WEAK void x1_sdvDestroyAlters(void) {
    note_standin("x1_sdvDestroyAlters");
}
WEAK void x1_sdvDrawSpecial(SefTimeline *special, SefSpecialWork *work) {
    note_standin("x1_sdvDrawSpecial");
}
WEAK void x1_sdvExecAlters(void) {
    note_standin("x1_sdvExecAlters");
}
WEAK void x1_sdvExecAmbient(void) {
    note_standin("x1_sdvExecAmbient");
}
WEAK void x1_sdvExecSpecial(SefTimeline *special, SefSpecialWork *work) {
    note_standin("x1_sdvExecSpecial");
}
WEAK void x1_sdvInitAlters(void) {
    note_standin("x1_sdvInitAlters");
}
WEAK void x1_sdvInitAmbient(void) {
    note_standin("x1_sdvInitAmbient");
}
WEAK void x1_sdvInitSpecialWork(void) {
    note_standin("x1_sdvInitSpecialWork");
}
WEAK void x1_sdvScheduleAlter(SefTimeline *alter, SefEffectRequest *request) {
    note_standin("x1_sdvScheduleAlter");
}
WEAK void x1_sdvScheduleCamera(SefCameraWork *camera) {
    note_standin("x1_sdvScheduleCamera");
}
WEAK void x1_sdvScheduleSound(SefTimeline *sound) {
    note_standin("x1_sdvScheduleSound");
}
WEAK int x1_sdvSelectCamera(SefCameraWork *choice, short *table, const unsigned short *cameraTable) {
    note_standin("x1_sdvSelectCamera");
    return (int){0};
}
WEAK void x1_sdvSetAmbState(int state, int effect_no) {
    note_standin("x1_sdvSetAmbState");
}
WEAK void x1_sdvSetAmbState2(int state, int effect_no) {
    note_standin("x1_sdvSetAmbState2");
}
WEAK void x1_SetContainerParam(MapUnitRecord *unit) {
    note_standin("x1_SetContainerParam");
}
WEAK void x1_SetHideObject(struct MapUnitRecord *created) {
    note_standin("x1_SetHideObject");
}
WEAK void x1_SetUwaWind(struct MapUnitRecord *unit) {
    note_standin("x1_SetUwaWind");
}
WEAK void x1_ShootMapUnit(void) {
    note_standin("x1_ShootMapUnit");
}
WEAK void x1_svAddImageMapper(int type, int width, void *chunk, int height) {
    note_standin("x1_svAddImageMapper");
}
WEAK void x1_svDeleteImageMapper(int type) {
    note_standin("x1_svDeleteImageMapper");
}
WEAK void x1_svDrawScheduler(void) {
    note_standin("x1_svDrawScheduler");
}
WEAK void x1_svDrawScheduler2D(void) {
    note_standin("x1_svDrawScheduler2D");
}
WEAK void x1_svDrawScheduler3D(void) {
    note_standin("x1_svDrawScheduler3D");
}
WEAK int x1_svFileLoadScript(int cfId, int effectNo) {
    note_standin("x1_svFileLoadScript");
    return (int){0};
}
WEAK void * x1_svGetImageListItem(int type, unsigned int flags) {
    note_standin("x1_svGetImageListItem");
    return (void *){0};
}
WEAK SvTypeListEntry * x1_svGetScript(int effectId) {
    note_standin("x1_svGetScript");
    return (SvTypeListEntry *){0};
}
WEAK void x1_svInitImageMapper(void) {
    note_standin("x1_svInitImageMapper");
}
WEAK PlayTCHCurveSet * x1_TCH_getInfo(void *time_chart, unsigned short key_index) {
    note_standin("x1_TCH_getInfo");
    return (PlayTCHCurveSet *){0};
}
WEAK void x1_tyaDisplaySetting(TyaDisplayMode mode) {
    note_standin("x1_tyaDisplaySetting");
}
WEAK void x1_unit6003_update(MapUnitRecord *unit) {
    note_standin("x1_unit6003_update");
}
WEAK struct MapUnitRecord * x1_Unit_CreateUwamono(int index, int resourceId) {
    note_standin("x1_Unit_CreateUwamono");
    return (struct MapUnitRecord *){0};
}
WEAK void x1_UnlockMapUnit(void) {
    note_standin("x1_UnlockMapUnit");
}
WEAK void x1_updateLight(int mode) {
    note_standin("x1_updateLight");
}
WEAK void x1_updateWind(EXM_WindState *wind) {
    note_standin("x1_updateWind");
}
WEAK void x1_UwamonoBgmFadeOut(void) {
    note_standin("x1_UwamonoBgmFadeOut");
}
WEAK void x1_UwamonoBrokenSe(struct MapUnitRecord *unit) {
    note_standin("x1_UwamonoBrokenSe");
}
WEAK void x1_UwamonoCommonFunc(struct MapUnitRecord *unit) {
    note_standin("x1_UwamonoCommonFunc");
}

/* Data of files this test does not link. */
WEAK void *x1_AdrsEnemy;
WEAK void *x1_AdrsEnemyExclamation;
WEAK void *x1_AdrsEnemyPreset;
WEAK void *x1_AdrsEnemyQuestion;
WEAK void *x1_AdrsEnemySphere;
WEAK void *x1_AdrsEnemySpline;
WEAK void *x1_AdrsEnemySquare;
WEAK signed char x1_collflg;
WEAK signed char x1_dispflg;
WEAK signed char x1_lineflg;
WEAK signed char x1_printflg;
WEAK int x1_DebugMenuResourceSizeAdd;
WEAK int x1_MenuDrillCall;
WEAK short x1_NowTester;
WEAK short x1_Times;
WEAK DoublewordVector4 x1_EnemyTarget;
WEAK _Alignas(64) unsigned char x1_enepc[0x80000];
WEAK _Alignas(64) unsigned char x1_EvtItemTbl[0x4000];
WEAK _Alignas(64) unsigned char x1_ItemBoxTbl[0x4000];
WEAK _Alignas(64) unsigned char x1_KowareKind_t[0x4000];
WEAK void *x1_uwares_tbl[64];
WEAK const char *x1_xtxres_tbl[64];
WEAK _Alignas(64) unsigned char x1_orgData[33][0x180];
WEAK _Alignas(64) unsigned char x1_plChaData[0x4000];
WEAK StudioLight x1_GameIdLight[16];
WEAK char x1_GameMovieAlpha;
WEAK short x1_GameMovieFrame;
WEAK char x1_GameMovieTransparent;
WEAK const float x1_McMathUnitMatrix[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
WEAK const Vector4 x1_McMathUnitVector = {0.0f, 0.0f, 0.0f, 1.0f};
WEAK const char x1_PauseMenuFieldObjectLabel[] = "";
WEAK int x1_VMRegister[VM_REGISTER_COUNT];

/* ---- The frame and the loop ---- */
static int frames;
static int frames_in_second;   /* frames run while SCE01001 is the current scene */
static int second_scene_frame; /* the frame SCE01001 became the current scene, -1 before */
static unsigned int trace_at_second_start;
static unsigned int trace_at_second_300;
static unsigned int trace_at_second_end;
static int calls_this_frame;
static int runaway_threads;

/* Modes seen by the frame hook, as runs: the mode and the number of frames. */
#define MODE_RUNS 64
static int mode_run_kind[MODE_RUNS];
static int mode_run_frames[MODE_RUNS];
static int mode_runs;

static void note_mode(int kind) {
    if (mode_runs > 0 && mode_run_kind[mode_runs - 1] == kind) {
        mode_run_frames[mode_runs - 1]++;
        return;
    }
    if (mode_runs < MODE_RUNS) {
        mode_run_kind[mode_runs] = kind;
        mode_run_frames[mode_runs++] = 1;
    }
}

/* The passes of one frame of the event mode and of the field mode, as the first frame of
 * each recorded them. */
static const char *event_frame[PASS_MAX];
static int event_frame_count;
static int event_flags;
static const char *field_frame[PASS_MAX];
static int field_frame_count;
static int field_flags;
static int frame_kind;

/* ---- Scene changes ---- */
#define JUMP_MAX 16
typedef struct JumpRecord {
    int destination;
    int entrance;
    int frame;
    int loaded_before;
    int loaded_after;
    int map_after; /* map_number after the load, -1 for none */
    int has_map_after;
    char scene_before[32];
    char scene_after[32];
    int handles_before[GAME_RESOURCE_COUNT];
    int handles_after[GAME_RESOURCE_COUNT];
} JumpRecord;
static JumpRecord jumps[JUMP_MAX];
static int jump_count;
static int pending_destination;
static int pending_entrance;

static void current_scene(char *name, size_t size) {
    X1ScriptSlotInfo slot;

    x1_SCRIPT_getSlot(0, &slot);
    snprintf(name, size, "%s", slot.active ? slot.active : "(none)");
}

static int resource_snapshot(int *handles) {
    int loaded = 0;
    int i;

    for (i = 0; i < GAME_RESOURCE_COUNT; i++) {
        handles[i] = x1_GameResource[i].state != GAME_RESOURCE_FREE ? x1_GameResource[i].handle : -1;
        loaded += x1_GameResource[i].state != GAME_RESOURCE_FREE;
    }
    return loaded;
}

/*
 * Runtime.jump_sub of main/runtime.c, after documentation/game/field.md, "Changing scenes":
 * the entrance and the scene id are stored, InitCfSystem resets the field, the floor
 * collision and the script machines are cleared, and the scene's resource script is loaded.
 * The stops of the sound stream, the movie and the music are left out.
 */
void x1_UnduInit(union UnduColiBlob *data);
void x1_SCRIPT_reset(void);
static void drain_trace(void);
void x1_Java_xeno_util_Runtime_jump_sub(int destination, int entrance) {
    JumpRecord *record = jump_count < JUMP_MAX ? &jumps[jump_count] : 0;

    /* The calls so far belong to the scene that is left. */
    drain_trace();
    jump_count++;
    if (record) {
        record->destination = destination;
        record->entrance = entrance;
        record->frame = frames;
        current_scene(record->scene_before, sizeof(record->scene_before));
        record->loaded_before = resource_snapshot(record->handles_before);
    }
    if (entrance >= 0)
        x1_GameLoopState.entrance = (short)entrance;
    x1_GameLoopState.current_event_id = destination;
    x1_InitCfSystem();
    x1_UnduInit(0);
    x1_SCRIPT_reset();
    if (destination == 9998 || destination == 9999)
        x1_GameLoopState.flags |= GAME_FLAG_QUIT | GAME_FLAG_GAME_OVER;
    x1_GameResourceLoad(destination);
    if (record) {
        current_scene(record->scene_after, sizeof(record->scene_after));
        record->loaded_after = resource_snapshot(record->handles_after);
        record->map_after = x1_GameLoopState.map_number;
        record->has_map_after = x1_GameLoopState.map != 0;
    }
}

/* The reset hook of the jump natives: runs when no script call is on the stack. */
static void jump_reset(void) {
    x1_Java_xeno_util_Runtime_jump_sub(pending_destination, pending_entrance);
}

static void request_jump(JThread *thread, int destination, int entrance) {
    pending_destination = destination;
    pending_entrance = entrance;
    x1_jthreadResetFunc = jump_reset;
    thread->resume_frames = thread->frame_depth;
    thread->flags |= JTHREAD_FLAG_DONE | JTHREAD_FLAG_WAITING;
}

/* Runtime.jumpEvent(int): an event scene, 0x10000000 added to the argument. */
static void native_jumpEvent(JThread *thread, VMSlot *arguments, VMSlot *result) {
    (void)result;
    request_jump(thread, EVENT_BASE + arguments[0].i, -1);
}

/* Runtime.jumpCF(int, int): a field scene and its entrance. The field's main menu calls it
 * as a function too. */
void x1_Java_xeno_util_Runtime_jumpCF__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    (void)result;
    request_jump(thread, arguments[0].i, arguments[1].i);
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

/* Thread.create(): a thread of kind DEFAULT with 4 frames and 64 slots, which is its own
 * script object. */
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

VMNativeBinding x1_default_native[] = {
    {"Java_xeno_util_Runtime_jumpEvent__I", (void (*)())native_jumpEvent},
    {"Java_xeno_util_Runtime_jumpCF__II", (void (*)())x1_Java_xeno_util_Runtime_jumpCF__II},
    {"Java_xeno_vm_System_sleep__I", (void (*)())native_sleep},
    {"Java_xeno_vm_Thread_create__", (void (*)())native_threadCreate},
    {"Java_xeno_vm_Thread_setTarget__Ljava_lang_Object_Ljava_lang_String_", (void (*)())native_threadSetTarget},
    {"Java_xeno_vm_Thread_start__", (void (*)())native_threadStart},
    {"Java_xeno_vm_Thread_stop__", (void (*)())native_threadStop},
    {0, 0},
};

/* Stops a thread that calls natives without end within one frame. */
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

/* ---- The movie player: a movie ends at once ---- */
#define MOVIE_MAX 16
static char movies[MOVIE_MAX][64];
static int movie_count;

void x1_GameMpeg2Play(char *name, int mode) {
    (void)mode;
    if (movie_count < MOVIE_MAX)
        snprintf(movies[movie_count], sizeof(movies[0]), "%s", name);
    movie_count++;
}

/* ---- The picture: the test runs without one ---- */
static int flip_captures;

/* The capture of the shown picture that the map change fade takes needs a picture. */
void x1_xglRenderDrawFlipPk(void *packet) {
    (void)packet;
    flip_captures++;
}

/* ---- Passes recorded by stand-ins and by wrappers of the ported functions ---- */
static int frame_hook_installed;
static void frame_hook(int stage);

/* GameRadarInit runs after Game() has cleared the frame hook: the test installs its own. */
void x1_GameRadarInit(void) {
    note_standin("x1_GameRadarInit");
    x1_GameLoopState.frame_hook = frame_hook;
    frame_hook_installed = 1;
}
void x1_GameRadarDraw(void *params) {
    (void)params;
    pass("radar");
}
void x1_ACT_DrawShadowBegin(void) {
    pass("shadows");
}
void x1_GameSnapShotCheck(void) {
    pass("snapshot");
}

#define WRAP_VOID(name, label)                                                                                         \
    void __real_##name(void);                                                                                          \
    void __wrap_##name(void) {                                                                                         \
        pass(label);                                                                                                   \
        __real_##name();                                                                                               \
    }
WRAP_VOID(x1_SCRIPT_update, "script update")
WRAP_VOID(x1_TWSYS_update, "windows")
WRAP_VOID(x1_PLAY_ctrl, "time chart")
WRAP_VOID(x1_TCAMERA_update, "event camera")
WRAP_VOID(x1_ACT_update, "actors")
WRAP_VOID(x1_MAP_updateUnit, "map units")
WRAP_VOID(x1_VibrationEngine, "vibration")
WRAP_VOID(x1_xglStudioMainCameraMove, "main camera")
WRAP_VOID(x1_xglStudioMove, "studio")
WRAP_VOID(x1_TWSYS_draw, "window draw")
WRAP_VOID(x1_MapDraw, "map draw")
WRAP_VOID(x1_ACT_draw, "actor draw")
WRAP_VOID(x1_MAP_drawUnit, "map unit draw")
WRAP_VOID(x1_sefExecEffect, "effects")
WRAP_VOID(x1_GameMovieMain, "movie")
WRAP_VOID(x1_xglSoundStreamMain, "sound stream")
WRAP_VOID(x1_SCRIPT_sceneChangeTimeDec, "scene change timer")
WRAP_VOID(x1_Disp_Homing, "homing")
WRAP_VOID(x1_xglSleep, "sleep")
WRAP_VOID(x1_xglSleepFrame, "sleep")

void __real_x1_xglTaskExecute(XglTaskScheduler *scheduler);
void __wrap_x1_xglTaskExecute(XglTaskScheduler *scheduler) {
    pass("tasks");
    __real_x1_xglTaskExecute(scheduler);
}
void __real_x1_nmlModelSendPauseSignal(int paused);
void __wrap_x1_nmlModelSendPauseSignal(int paused) {
    pass("pause signal");
    __real_x1_nmlModelSendPauseSignal(paused);
}

/* ---- The native calls of each scene, from the trace ring ---- */
#define NATIVE_MAX 512
typedef struct NativeCount {
    char binding[96];
    int scene; /* the number of jumps made before the call: 1 for the scene of ev1000 */
    int bound;
    int count;
    int last_frame;
} NativeCount;
static NativeCount natives[NATIVE_MAX];
static int native_kinds;
static unsigned int traced;
static unsigned int trace_lost;
static int scene_last_call_frame[JUMP_MAX + 1];

static void drain_trace(void) {
    for (; traced < x1_script_trace_total(); traced++) {
        const X1ScriptTraceEntry *entry = x1_script_trace_get(traced);
        int scene = jump_count < JUMP_MAX ? jump_count : JUMP_MAX;
        int i;

        if (!entry) {
            trace_lost++;
            continue;
        }
        scene_last_call_frame[scene] = frames;
        for (i = 0; i < native_kinds; i++)
            if (natives[i].scene == scene && strncmp(natives[i].binding, entry->binding, sizeof(natives[i].binding) - 1) == 0)
                break;
        if (i == native_kinds) {
            if (native_kinds == NATIVE_MAX)
                continue;
            native_kinds++;
            snprintf(natives[i].binding, sizeof(natives[i].binding), "%s", entry->binding);
            natives[i].scene = scene;
            natives[i].bound = entry->bound;
        }
        natives[i].count++;
        natives[i].last_frame = frames;
    }
}

static void print_natives(int scene, const char *name) {
    int i;
    int total = 0;
    int unbound = 0;

    for (i = 0; i < native_kinds; i++) {
        if (natives[i].scene != scene)
            continue;
        total += natives[i].count;
        unbound += natives[i].bound ? 0 : natives[i].count;
    }
    printf("%s: %d native calls (%d to natives without a function), last in frame %d:\n", name, total, unbound,
           scene_last_call_frame[scene]);
    for (i = 0; i < native_kinds; i++) {
        if (natives[i].scene == scene)
            printf("  %5d x %s%s, last in frame %d\n", natives[i].count, natives[i].binding,
                   natives[i].bound ? " (test native)" : "", natives[i].last_frame);
    }
}

static void copy_frame(const char **into, int *count) {
    int i;

    for (i = 0; i < pass_count; i++)
        into[i] = passes[i];
    *count = pass_count;
}

static void end_of_frame(void) {
    char scene[32];

    drain_trace();
    frames++;
    calls_this_frame = 0;
    if (frame_kind == GAME_MODE_CF_EVENT && event_frame_count == 0) {
        copy_frame(event_frame, &event_frame_count);
        event_flags = x1_GameLoopState.flags;
    }
    if (frame_kind == GAME_MODE_CF_MAIN && field_frame_count == 0) {
        copy_frame(field_frame, &field_frame_count);
        field_flags = x1_GameLoopState.flags;
    }
    current_scene(scene, sizeof(scene));
    if (strcmp(scene, "SCE01001") == 0) {
        if (second_scene_frame < 0) {
            second_scene_frame = frames;
            trace_at_second_start = x1_script_trace_total();
        }
        frames_in_second++;
        if (frames_in_second == FRAMES_IN_SECOND_SCENE)
            trace_at_second_300 = x1_script_trace_total();
        trace_at_second_end = x1_script_trace_total();
    }
    if (frames == 1) {
        /* Game() made the scheduler and the player actor before the first frame. */
        CHECK(x1_GameLoopState.scheduler != 0);
        CHECK(x1_GameLoopState.controlled_actor != 0);
        CHECK(x1_GameLoopState.saved_work_end != 0);
    }
    if (frames >= FRAME_LIMIT)
        x1_GameLoopState.flags |= GAME_FLAG_QUIT;
}

static void frame_hook(int stage) {
    switch (stage) {
    case GAME_HOOK_FRAME_START:
        pass_count = 0;
        recording = 1;
        pass("frame start");
        frame_kind = x1_GameLoopState.kind;
        note_mode(frame_kind);
        break;
    case GAME_HOOK_DRAW_BEGIN: pass("draw begin"); break;
    case GAME_HOOK_DRAW_END: pass("draw end"); break;
    case GAME_HOOK_FRAME_END:
        pass("frame end");
        recording = 0;
        end_of_frame();
        break;
    }
}

/* ---- The test ---- */
static int reports[3];
static char last_report[256];
#define REPORT_TEXTS 16
static char report_texts[REPORT_TEXTS][160];
static int report_count;

static bool on_assert(void *user, int kind, const char *file, int line, const char *text) {
    (void)user;
    (void)file;
    (void)line;
    if (kind >= 0 && kind < 3)
        reports[kind]++;
    snprintf(last_report, sizeof(last_report), "%s", text);
    if (report_count < REPORT_TEXTS)
        snprintf(report_texts[report_count], sizeof(report_texts[0]), "%d: %s", kind, text);
    report_count++;
    return true;
}

static void print_frame(const char *title, const char **list, int count, int flags) {
    int i;

    printf("%s (flags %08x):", title, flags);
    for (i = 0; i < count; i++)
        printf("%s %s", i ? "," : "", list[i]);
    printf("\n");
}

/* The index of name in a frame's passes from position from on, -1 when it is not there. */
static int find_pass(const char **list, int count, const char *name, int from) {
    int i;

    for (i = from; i < count; i++)
        if (strcmp(list[i], name) == 0)
            return i;
    return -1;
}

/* Checks that the names appear in the frame in this order. */
static int in_order(const char **list, int count, const char *const *names, int name_count) {
    int position = 0;
    int i;

    for (i = 0; i < name_count; i++) {
        position = find_pass(list, count, names[i], position);
        if (position < 0) {
            printf("  pass \"%s\" missing or out of order\n", names[i]);
            return 0;
        }
        position++;
    }
    return 1;
}

static void check_loop(void) {
    static const char *const loop_order[] = {"frame start", "pause signal", "scene change timer", "homing"};
    static const char *const event_order[] = {"windows", "script update", "time chart", "event camera", "actors",
                                              "map units", "tasks"};
    static const char *const field_order[] = {"windows", "script update", "event camera", "actors", "map units",
                                              "radar", "tasks"};
    static const char *const draw_order[] = {"vibration", "main camera", "studio", "draw begin", "window draw",
                                             "map draw", "actor draw", "shadows", "map unit draw", "effects",
                                             "movie", "sound stream", "draw end", "snapshot", "sleep", "frame end"};
    static const char *const no_draw_order[] = {"vibration", "main camera", "studio", "draw begin", "draw end",
                                                "snapshot", "sleep", "frame end"};
    int i;

    printf("frames run: %d, mode runs:", frames);
    for (i = 0; i < mode_runs; i++)
        printf(" %d x%d", mode_run_kind[i], mode_run_frames[i]);
    printf("\n");
    CHECK(frame_hook_installed);
    CHECK(mode_runs > 0);
    /* The new game starts with the event ev1000: the first frame runs the event mode, which
     * SCRIPT_exec2 set when the scene's resource script started SCE010OP. */
    CHECK(mode_runs > 0 && mode_run_kind[0] == GAME_MODE_CF_EVENT);

    if (event_frame_count) {
        print_frame("event mode frame", event_frame, event_frame_count, event_flags);
        CHECK(in_order(event_frame, event_frame_count, loop_order, 4));
        CHECK(in_order(event_frame, event_frame_count, event_order, 7));
        if (event_flags & GAME_FLAG_DRAW)
            CHECK(in_order(event_frame, event_frame_count, draw_order, 16));
        else
            CHECK(in_order(event_frame, event_frame_count, no_draw_order, 8));
        CHECK(find_pass(event_frame, event_frame_count, "radar", 0) < 0);
    }
    CHECK(event_frame_count > 0);
    if (field_frame_count) {
        print_frame("field mode frame", field_frame, field_frame_count, field_flags);
        CHECK(in_order(field_frame, field_frame_count, loop_order, 4));
        CHECK(in_order(field_frame, field_frame_count, field_order, 7));
        CHECK(find_pass(field_frame, field_frame_count, "time chart", 0) < 0);
    }
}

static void print_resources(const char *title, const int *handles, int loaded) {
    int i;

    printf("  %s: %d loaded:", title, loaded);
    for (i = 0; i < GAME_RESOURCE_COUNT; i++)
        if (handles[i] != -1)
            printf(" %d", handles[i]);
    printf("\n");
}

static void check_chain(void) {
    int i;

    printf("movies played by the resource scripts:");
    for (i = 0; i < movie_count && i < MOVIE_MAX; i++)
        printf(" %s", movies[i]);
    printf("\n");
    for (i = 0; i < jump_count && i < JUMP_MAX; i++) {
        JumpRecord *jump = &jumps[i];

        printf("jump %d at frame %d: scene %#x entrance %d, script %s -> %s, map %d%s\n", i, jump->frame,
               jump->destination, jump->entrance, jump->scene_before, jump->scene_after, jump->map_after,
               jump->has_map_after ? " (loaded)" : "");
        print_resources("resources before", jump->handles_before, jump->loaded_before);
        print_resources("resources after", jump->handles_after, jump->loaded_after);
    }
    /* Game() jumps to the scene the title chose. ev1000 plays the opening movies and starts
     * the scene volume SCE010OP, whose main class is SCEDummy. */
    CHECK(jump_count >= 1);
    CHECK_INT(jumps[0].destination, NEW_GAME_EVENT);
    CHECK_INT(jumps[0].frame, 0);
    CHECK(movie_count >= 1);
    CHECK(strcmp(jumps[0].scene_after, "SCEDummy") == 0);
    /* The script's jumpEvent(1010) unloads SCE010OP and loads SCE01001. */
    CHECK(jump_count >= 2);
    CHECK_INT(jumps[1].destination, EVENT_BASE + 1010);
    CHECK(jumps[1].frame > 0);
    CHECK(strcmp(jumps[1].scene_before, "SCEDummy") == 0);
    CHECK(strcmp(jumps[1].scene_after, "SCE01001") == 0);
    /* ev1000 loads no resources. ev1010 loads its map, characters and motions. */
    CHECK_INT(jumps[1].loaded_before, 0);
    CHECK(jumps[1].loaded_after > 0);
    CHECK(jumps[1].has_map_after);
    /* 300 frames into SCE01001 the script still makes native calls. */
    printf("SCE01001: %d frames, native calls %u at its start, %u after 300 frames, %u at the end\n",
           frames_in_second, trace_at_second_start, trace_at_second_300, trace_at_second_end);
    CHECK(frames_in_second >= FRAMES_IN_SECOND_SCENE);
    CHECK(trace_at_second_300 > trace_at_second_start);
    CHECK_INT(runaway_threads, 0);
    if (jump_count >= 3) {
        int same = 0;

        printf("the chain went on to scene %d, entrance %d\n", jumps[2].destination, jumps[2].entrance);
        /* SCE01001 ends with Runtime.jumpCF(210, 1): the field scene cf0210 replaces the
         * resources of ev1010 and the loop enters the field mode. */
        CHECK_INT(jumps[2].destination, 210);
        CHECK_INT(jumps[2].entrance, 1);
        CHECK_INT(x1_GameLoopState.entrance, 1);
        for (i = 0; i < GAME_RESOURCE_COUNT; i++)
            same += jumps[2].handles_after[i] != -1 && jumps[2].handles_after[i] == jumps[1].handles_after[i];
        CHECK(same < jumps[1].loaded_after);
        CHECK(mode_runs >= 2 && mode_run_kind[1] == GAME_MODE_CF_MAIN);
        CHECK(mode_runs >= 1 && mode_run_frames[0] >= jumps[2].frame);
        CHECK(field_frame_count > 0);
    }
    for (i = 1; i <= jump_count && i <= JUMP_MAX; i++)
        print_natives(i, jumps[i - 1].scene_after);
    if (trace_lost)
        printf("%u traced calls were lost from the ring\n", trace_lost);
}

static void print_standins(void) {
    int i;

    printf("stand-ins called:");
    for (i = 0; i < standin_kinds; i++)
        printf(" %s x%d", standin_names[i], standin_counts[i]);
    printf("\n");
}

void x1_TitleGameInit(void);
void x1_overlay_load(int overlay);

void x1_ControlEntry(void *argument) {
    u8 *work_start;

    (void)argument;
    x1_setNativeHook(test_hook);
    x1_SCRIPT_traceNatives(1);
    /* What the title's New Game does before the control thread enters Game(). */
    memset(&x1_GameLoopState, 0, sizeof(x1_GameLoopState));
    x1_GameLoopState.current_event_id = NEW_GAME_EVENT;
    x1_GameLoopState.kindDetail = 0;
    /* The control thread loads the overlay of the destination, OV01, before the call. */
    x1_overlay_load(1);
    work_start = x1_WorkEnd;
    x1_Game();
    /* Game() ended the session: the mode is back at INIT and the work area as it was. */
    CHECK_INT(x1_GameLoopState.kind, GAME_MODE_INIT);
    CHECK(x1_WorkEnd == work_start);
    check_loop();
    check_chain();
    print_standins();
    printf("reports: %d invariant, %d limit, %d original bug:\n", reports[0], reports[1], reports[2]);
    for (int i = 0; i < report_count && i < REPORT_TEXTS; i++)
        printf("  %s\n", report_texts[i]);
    zrt_coop_request_exit(0);
}

/* The render and studio threads have nothing to do without a picture. They wait through
 * the unwrapped function, so that their waits are not taken for passes of the frame. */
void x1_xglRenderEntry(void *argument) {
    (void)argument;
    for (;;)
        __real_x1_xglSleep();
}

void x1_xglStudioEntry(void *argument) {
    (void)argument;
    for (;;)
        __real_x1_xglSleep();
}

static ZpkPack *pack;
static ZfsSystem *files;

int main(void) {
    FILE *probe = fopen(PACK_PATH, "rb");
    ZmemScope *scope;

    if (!probe) {
        printf("skipped: %s does not exist\n", PACK_PATH);
        return 77;
    }
    fclose(probe);
    zrt_float_mode_enter();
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
    /* The work area that x1_InitializeSystem gives the session. */
    scope = zmem_scope_open(ZMEM_SESSION, "test work area");
    x1_WorkEnd = zmem_alloc(scope, WORK_AREA_SIZE, 64, "work area");
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();
    x1_script_mem_close();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
