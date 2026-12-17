/* The field enemies (main/enemy_system_init.c, enemy_1.c, enemy_2.c, enemy_3.c, set_motion.c)
 * against the converted pack: Game() entered the way the title's New Game enters it, with the
 * real script host, the real resource system and the real actors, run headless through the
 * opening chain until the scene SCE01001 (ev1010, map 38) creates its Enepc characters
 * through Toolkit.getPeer.
 *
 * The expected behaviour comes from documentation/game/field-enemies.md:
 *   - getPeer_Enepc calls ACT_createEnemy(-1, id), which takes the first actor slot with id 0,
 *     fills the parameters with their defaults (sight 4.0 at 90 degrees, hearing 10.0, body
 *     radius 0.35, move kind 1, light level 1000, monster sets -1), clears the homing graph and
 *     the action tables, installs ACT_updateEnemy and sets the action to ENEMY_ACT_INIT; then
 *     ACT_initMotion sets up the joint producer and the look limits of the enemy record
 *   - every enemy record enepc[n] belongs to actor[n]; creating an enemy writes nothing else
 *   - ACT_updateEnemy runs Enemy_Init on the first update, which starts the pause action
 *   - an enemy that sees the player inside its view cone runs Check_Discovery: the
 *     face-the-player flag is set and move kind 1 starts the found action, which turns into
 *     the chase after its 14 frames. A player outside the cone changes nothing.
 *
 * The script natives are the game's own (main/runtime.c and the others). Functions of
 * files this test does not link come from the weak stand-ins of the game (x1_pending.c) or from the test.
 *
 * Exit code 77 means that the pack is not there and the test was skipped. */
#include "main/act_1.h"
#include "main/act_2.h"
#include "main/exm_2.h"
#include "main/enemy_1.h"
#include "main/enemy_3.h"
#include "main/enemy_system_init.h"
#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/find_native_method.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/jthread.h"
#include "main/res_get_path.h"
#include "main/script.h"
#include "main/set_motion.h"
#include "main/xgl_cd.h"
#include "main/xgl_thread.h"
#include "main/control_entry.h"
#include "init_vm.h"
#include "jni.h"
#include "main/init_class_db.h"
#include "main/string_utf_get_hash.h"
#include "res_get_path.h"
#include "x1_files.h"
#include "x1_options.h"
#include "x1_script_mem.h"
#include "zohar/zcfg.h"
#include "zohar/zdbg.h"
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

#define PACK_PATH X1_TEST_MAIN_PACK
#define NEW_GAME_EVENT 0x100003E8 /* what the title stores for New Game: ev1000 */
#define EVENT_BASE 0x10000000
#define FRAME_LIMIT 6000
#define UPDATE_FRAMES 300 /* frames the enemies of the scene run before the discovery test */
#define CALLS_PER_FRAME_LIMIT 20000
#define MODEL_NAME_LIMIT 64
#define FOUND_FRAMES 14 /* the length of the found action */

extern Actor x1_actor[ACTOR_COUNT];
extern EnemyWorkEntry x1_enepc[ENEMY_COUNT];
void x1_ACT_updateEnemy(Actor *self);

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

/* ---- Stand-ins of init_uwamono_sys.c with the original meaning of their results ---- */
#define WEAK __attribute__((weak))

/* No map unit at the point: -1. */
WEAK int x1_HitCheckMapUnitPosSize(const Vector4 *position, float radius) {
    (void)position;
    (void)radius;
    return -1;
}
/* No map unit on the segment: -1. */
WEAK int x1_CrossCheckMapUnit(Vector4 *from, Vector4 *to) {
    (void)from;
    (void)to;
    return -1;
}
WEAK int x1_CheckBrokenMapUnit(MapUnitRecord *unit) {
    (void)unit;
    return 0;
}
WEAK void x1_SendBrokenSignal(MapUnitRecord *unit) {
    (void)unit;
}

/* ---- A defect outside the enemy code that this test steps around ----
 *
 * In the scene cf0210 the face model of the player character (resource 0x1000e) comes out of
 * the scene archive with a joint file pointer that points at the next .lex entry of the
 * archive. ACT_allocMatrix then takes a joint count of more than 20000 from it and clears a
 * block far larger than the matrix heap. The test drops such a joint file pointer, so that
 * the face gets one matrix, and reports each case. */
static int frames;
static int foreign_joint_defects;

void *__real_x1_RES_loadFile(int command, int callback, int resource_id, int flags);
void *__wrap_x1_RES_loadFile(int command, int callback, int resource_id, int flags) {
    ResourceFileSet *files = __real_x1_RES_loadFile(command, callback, resource_id, flags);

    if (files != 0 && (callback & 0xffff) == RES_TYPE_MODEL && files->third_file != 0 &&
        memcmp(files->third_file, "JNT", 4) != 0) {
        printf("frame %d: model resource %#x has a joint file that starts with \"%.3s\": dropped by the test\n",
               frames, resource_id, (const char *)files->third_file);
        foreign_joint_defects++;
        files->third_file = 0;
    }
    return files;
}

static int calls_this_frame;
static int runaway_threads;

static void current_scene(char *name, size_t size) {
    X1ScriptSlotInfo slot;

    x1_SCRIPT_getSlot(0, &slot);
    snprintf(name, size, "%s", slot.active ? slot.active : "(none)");
}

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

/* The movie player: a movie ends at once. */
void x1_GameMpeg2Play(char *name, int mode) {
    (void)name;
    (void)mode;
}

/* The capture of the shown picture that the map change fade takes needs a picture. */
void x1_xglRenderDrawFlipPk(void *packet) {
    (void)packet;
}

/* ---- The enemies created by the scripts ---- */
#define CREATED_MAX 32
typedef struct CreatedEnemy {
    int number;
    int id;
    int frame;
    char scene[32];
} CreatedEnemy;
static CreatedEnemy created[CREATED_MAX];
static int created_count;
static int create_failures;
static int last_created = -1;

/* Snapshots of the two tables and of the loop state around one ACT_createEnemy call. */
static Actor actors_before[ACTOR_COUNT];
static EnemyWorkEntry enemies_before[ENEMY_COUNT];
static GameLoopState loop_before;

/* A model name is a NUL-terminated printable string within MODEL_NAME_LIMIT bytes. */
static int valid_model_name(const void *model) {
    const char *name;
    int i;

    if (model == 0)
        return 1;
    name = (const char *)model + 0x10;
    for (i = 0; i < MODEL_NAME_LIMIT; i++) {
        if (name[i] == 0)
            return i > 0;
        if (name[i] < 0x20 || name[i] > 0x7e)
            return 0;
    }
    return 0;
}

Actor *__real_x1_ACT_createEnemy(int number, int id);
Actor *__wrap_x1_ACT_createEnemy(int number, int id) {
    Actor *enemy;
    EnemyWorkEntry *work;
    int index;
    int changed_actors = 0;
    int changed_enemies = 0;
    int i;

    memcpy(actors_before, x1_actor, sizeof(actors_before));
    memcpy(enemies_before, x1_enepc, sizeof(enemies_before));
    loop_before = x1_GameLoopState;
    enemy = __real_x1_ACT_createEnemy(number, id);
    CHECK(enemy != 0);
    if (enemy == 0) {
        create_failures++;
        return enemy;
    }
    index = (int)(enemy - x1_actor);
    CHECK(index >= 0 && index < ENEMY_COUNT);
    if (index < 0 || index >= ENEMY_COUNT)
        return enemy;
    work = &x1_enepc[index];
    /* The slot was free and is the first free one. */
    CHECK_INT(actors_before[index].inUseId, 0);
    for (i = 0; i < index; i++)
        CHECK(actors_before[i].inUseId != 0);
    /* The actor and its record. */
    CHECK_INT(enemy->number, index);
    CHECK_INT(enemy->inUseId, (short)id);
    CHECK(enemy->update == x1_ACT_updateEnemy);
    CHECK(enemy->flags & ACTOR_FLAG_COLLIDABLE);
    CHECK(valid_model_name(enemy->modelResource));
    CHECK(enemy->enemy.sight_distance == 4.0f && enemy->enemy.sight_angle == 90.0f);
    CHECK(enemy->enemy.hearing_distance == 10.0f && enemy->enemy.body_radius == 0.35f);
    CHECK_INT(enemy->enemy.move_kind, ENEMY_MOVE_WANDER_A);
    CHECK_INT(enemy->enemy.light_level, ENEMY_LIGHT_LEVEL_FULL);
    CHECK_INT(enemy->enemy.preset_index, -1);
    CHECK_INT(enemy->enemy.monster_set_numbers[7], -1);
    CHECK_INT(enemy->look_at_target, -1);
    CHECK_INT(work->action, ENEMY_ACT_INIT);
    CHECK_INT(work->homing_count, 0);
    CHECK_INT(work->homing_neighbours[ENEMY_HOMING_MAX - 1][ENEMY_HOMING_NEIGHBOURS - 1], -1);
    CHECK_INT(work->action_motion_table[255][3], -1);
    CHECK_INT(work->escape_target.scale_frame, -1);
    CHECK(work->escape_target.scale == 1.0f);
    CHECK_INT(work->target_number, x1_GameLoopState.controlled_actor->number);
    CHECK(work->turn.frame == -1 && work->sac_move.frame == -1);
    /* Nothing else changed: the other actors, the other records and the loop state. */
    for (i = 0; i < ACTOR_COUNT; i++)
        changed_actors += i != index && memcmp(&x1_actor[i], &actors_before[i], sizeof(Actor)) != 0;
    for (i = 0; i < ENEMY_COUNT; i++)
        changed_enemies += i != index && memcmp(&x1_enepc[i], &enemies_before[i], sizeof(EnemyWorkEntry)) != 0;
    CHECK_INT(changed_actors, 0);
    CHECK_INT(changed_enemies, 0);
    CHECK(memcmp(&x1_GameLoopState, &loop_before, sizeof(loop_before)) == 0);
    if (created_count < CREATED_MAX) {
        CreatedEnemy *record = &created[created_count];

        record->number = index;
        record->id = id;
        record->frame = frames;
        current_scene(record->scene, sizeof(record->scene));
    }
    printf("frame %d: ACT_createEnemy(%d, %#x) gave slot %d\n", frames, number, id, index);
    created_count++;
    last_created = index;
    return enemy;
}

static int init_motion_checked;

void __real_x1_ACT_initMotion(Actor *x1_actor);
void __wrap_x1_ACT_initMotion(Actor *actor) {
    int index = (int)(actor - x1_actor);

    if (index != last_created) {
        __real_x1_ACT_initMotion(actor);
        return;
    }
    /* The crash of the 32-bit table views: ACT_initMotion reads the model name. */
    CHECK(valid_model_name(actor->modelResource));
    __real_x1_ACT_initMotion(actor);
    init_motion_checked++;
    CHECK(actor->jointProducer.count >= 3);
    CHECK(x1_enepc[index].look_limits.minimum != 0 && x1_enepc[index].look_limits.maximum != 0);
    CHECK(x1_enepc[index].look_target.lookat_point == 0);
    CHECK(x1_enepc[index].look_angles.x == 0.0f && x1_enepc[index].look_angles.y == 0.0f);
    last_created = -1;
}

/* ---- The frames with enemies ---- */
static int frames_with_enemies;
static int nonfinite_frames;
static int inconsistent_frames;
static int actions_seen[ENEMY_COUNT];  /* bit per action value */
static int discovery_done;
static int initialised_enemies;

static int is_finite_vector(const Vector4 *vector) {
    return isfinite(vector->x) && isfinite(vector->y) && isfinite(vector->z);
}

/* The created enemies whose actor still carries their id. */
static int live_enemy(int i) {
    const CreatedEnemy *record = &created[i];

    return x1_actor[record->number].inUseId == (short)record->id &&
           x1_actor[record->number].update == x1_ACT_updateEnemy;
}

static void check_enemies_of_frame(void) {
    int live = 0;
    int nonfinite = 0;
    int inconsistent = 0;
    int i;

    for (i = 0; i < created_count && i < CREATED_MAX; i++) {
        Actor *enemy;
        EnemyWorkEntry *work;

        if (!live_enemy(i))
            continue;
        live++;
        enemy = &x1_actor[created[i].number];
        work = &x1_enepc[created[i].number];
        nonfinite += !is_finite_vector(&enemy->position) || !is_finite_vector(&enemy->rotation);
        inconsistent += enemy->number != created[i].number || (unsigned char)work->action > ENEMY_ACT_READY ||
                        work->spline_point_count < 0 || work->spline_point_count > 256 || work->homing_count < 0 ||
                        work->homing_count > ENEMY_HOMING_MAX || !valid_model_name(enemy->modelResource);
        if ((unsigned char)work->action < 32)
            actions_seen[created[i].number] |= 1 << work->action;
    }
    if (live == 0)
        return;
    frames_with_enemies++;
    nonfinite_frames += nonfinite != 0;
    inconsistent_frames += inconsistent != 0;
}

/* Runs ACT_updateEnemy on enemy until its action is `action`; returns the updates run, -1 if it never is. */
static int update_until(Actor *enemy, int action, int limit) {
    int i;

    for (i = 1; i <= limit; i++) {
        x1_ACT_updateEnemy(enemy);
        if (x1_enepc[enemy->number].action == action)
            return i;
    }
    return -1;
}

/* Prepares enemy for the sight test: released, not blocked, move kind 1, pausing, facing angle. */
static void prepare_sight(Actor *enemy) {
    EnemyWorkEntry *work = &x1_enepc[enemy->number];

    work->freeze_state = ENEMY_FREEZE_RELEASE;
    work->sense_block_timer = 0;
    work->pause_kind = ENEMY_MOVE_WANDER_A;
    work->chase_frame_limit = 0;
    work->target_number = x1_GameLoopState.controlled_actor->number;
    enemy->flags &= ~(ACTOR_FLAG_HIDDEN | ACTOR_FLAG_FACE_PLAYER | ACTOR_FLAG_HOMING);
    enemy->flags |= ACTOR_FLAG_COLLIDABLE;
    enemy->enemy.sight_distance = 4.0f;
    enemy->enemy.sight_angle = 90.0f;
    enemy->enemy.hearing_distance = 0.0f;
    x1_Enemy_ActionReady(enemy, ENEMY_ACT_PAUSE);
}

/* Puts the player `distance` units in front of enemy, at its height. */
static void place_player(Actor *enemy, float distance) {
    Actor *player = x1_GameLoopState.controlled_actor;

    player->position.x = enemy->position.x + sinf(enemy->rotation.y) * distance;
    player->position.y = enemy->position.y;
    player->position.z = enemy->position.z + cosf(enemy->rotation.y) * distance;
    player->position.w = 1.0f;
    player->flash_timer = 0;
    /* The player's move code writes the ground position the enemies chase. */
    x1_EnemyTarget.vector = player->position;
}

static void discovery_test(void) {
    Actor *enemy = 0;
    Actor *player = x1_GameLoopState.controlled_actor;
    Vector4 player_saved = player->position;
    EnemyWorkEntry *work;
    int i;
    int found_after;
    int chase_after;

    for (i = 0; i < created_count && i < CREATED_MAX && enemy == 0; i++) {
        if (live_enemy(i) && x1_actor[created[i].number].modelResource != 0 &&
            x1_enepc[created[i].number].action != ENEMY_ACT_INIT && x1_actor[created[i].number].body_radius > 0.0f)
            enemy = &x1_actor[created[i].number];
    }
    CHECK(enemy != 0);
    if (enemy == 0)
        return;
    work = &x1_enepc[enemy->number];
    x1_enepc[player->number].encount_lock = 0;
    printf("discovery test on enemy %d (id %#x, model %s) at (%.3f, %.3f, %.3f), facing %.3f\n", enemy->number,
           (unsigned short)enemy->inUseId, (const char *)enemy->modelResource + 0x10, enemy->position.x,
           enemy->position.y, enemy->position.z, enemy->rotation.y);

    /* Far: 40 units ahead, outside the 4-unit sight. Nothing reacts. */
    prepare_sight(enemy);
    place_player(enemy, 40.0f);
    for (i = 0; i < 5; i++)
        x1_ACT_updateEnemy(enemy);
    printf("player far: action %d, flags %08x\n", work->action, enemy->flags);
    CHECK(work->action != ENEMY_ACT_FOUND && work->action != ENEMY_ACT_CHASE);
    CHECK((enemy->flags & ACTOR_FLAG_FACE_PLAYER) == 0);
    CHECK(is_finite_vector(&enemy->position));

    /* Near with game.x1.cheat.no_encounters on: the player is not found. */
    {
        ZcfgRegistry *registry = zcfg_registry_create();
        ZcfgOption *cheat;

        x1_options_register(registry);
        cheat = zcfg_find(registry, x1_option_key(X1_OPTION_CHEAT_NO_ENCOUNTERS));
        CHECK(cheat != 0 && zcfg_set_bool(cheat, true) == Z_OK);
        prepare_sight(enemy);
        place_player(enemy, 1.5f);
        CHECK_INT(update_until(enemy, ENEMY_ACT_FOUND, 3), -1);
        CHECK((enemy->flags & ACTOR_FLAG_FACE_PLAYER) == 0);
        x1_options_register(0);
        zcfg_registry_destroy(registry);
    }

    /* Near: 1.5 units ahead, inside the cone. Found at once, chase after the found action. */
    prepare_sight(enemy);
    place_player(enemy, 1.5f);
    found_after = update_until(enemy, ENEMY_ACT_FOUND, 3);
    printf("player near: found after %d updates, flags %08x\n", found_after, enemy->flags);
    CHECK_INT(found_after, 1);
    CHECK(enemy->flags & ACTOR_FLAG_FACE_PLAYER);
    CHECK(work->last_player_position.vector.x == player->position.x &&
          work->last_player_position.vector.z == player->position.z);
    /* Keep the player out of reach of an encounter while the found action runs out. */
    place_player(enemy, 3.5f);
    chase_after = update_until(enemy, ENEMY_ACT_CHASE, FOUND_FRAMES + 5);
    printf("found turned into the chase after %d more updates\n", chase_after);
    CHECK(chase_after >= FOUND_FRAMES - 1 && chase_after <= FOUND_FRAMES + 1);
    for (i = 0; i < 30; i++)
        x1_ACT_updateEnemy(enemy);
    printf("after 30 chase updates: action %d at (%.3f, %.3f, %.3f)\n", work->action, enemy->position.x,
           enemy->position.y, enemy->position.z);
    CHECK(is_finite_vector(&enemy->position));

    player->position = player_saved;
    x1_EnemyTarget.vector = player_saved;
}

static char last_scene[32];

static void end_of_frame(void) {
    char scene[32];

    frames++;
    calls_this_frame = 0;
    current_scene(scene, sizeof(scene));
    if (strcmp(scene, last_scene) != 0) {
        printf("frame %d: scene %s, map %d\n", frames, scene, x1_GameLoopState.map_number);
        snprintf(last_scene, sizeof(last_scene), "%s", scene);
    }
    check_enemies_of_frame();
    if (frames_with_enemies >= UPDATE_FRAMES && !discovery_done) {
        int i;

        for (i = 0; i < created_count && i < CREATED_MAX; i++)
            initialised_enemies += live_enemy(i) && x1_enepc[created[i].number].action != ENEMY_ACT_INIT;
        current_scene(scene, sizeof(scene));
        printf("after %d frames with enemies (frame %d, scene %s): %d of them left ENEMY_ACT_INIT\n",
               frames_with_enemies, frames, scene, initialised_enemies);
        discovery_test();
        discovery_done = 1;
        x1_GameLoopState.flags |= GAME_FLAG_QUIT;
    }
    if (frames >= FRAME_LIMIT)
        x1_GameLoopState.flags |= GAME_FLAG_QUIT;
}

static void frame_hook(int stage) {
    if (stage == GAME_HOOK_FRAME_END)
        end_of_frame();
}

/* GameRadarInit runs after Game() has cleared the frame hook: the test installs its own. */
void x1_GameRadarInit(void) {
    x1_GameLoopState.frame_hook = frame_hook;
}

/* The scene's start ends the capture tool (Runtime.CaptureEnd), which puts back the frame
 * hook it found before a capture: none. No capture runs here, so the test's hook stays. */
void x1_tyaCaptureEnd(void) {}

/* ---- The test ---- */
static int reports[3];
#define REPORT_TEXTS 16
static char report_texts[REPORT_TEXTS][160];
static int report_count;

static bool on_assert(void *user, int kind, const char *file, int line, const char *text) {
    (void)user;
    (void)file;
    (void)line;
    if (kind >= 0 && kind < 3)
        reports[kind]++;
    if (report_count < REPORT_TEXTS)
        snprintf(report_texts[report_count], sizeof(report_texts[0]), "%d: %s", kind, text);
    report_count++;
    return true;
}

static void print_created(void) {
    int i;

    printf("enemies created: %d (%d failed), ACT_initMotion checked %d times\n", created_count, create_failures,
           init_motion_checked);
    for (i = 0; i < created_count && i < CREATED_MAX; i++) {
        const Actor *enemy = &x1_actor[created[i].number];
        const EnemyWorkEntry *work = &x1_enepc[created[i].number];

        printf("  slot %2d id %#06x at frame %d in %s: %s, action %d, actions seen %#x, model %s, motion %u\n",
               created[i].number, created[i].id, created[i].frame, created[i].scene,
               live_enemy(i) ? "live" : "gone", work->action, actions_seen[created[i].number],
               enemy->modelResource ? (const char *)enemy->modelResource + 0x10 : "(none)",
               enemy->animation.slot.currentDataId);
    }
}

void x1_overlay_load(int overlay);
void x1_InitializeSystem(void);

void x1_ControlEntry(void *argument) {
    (void)argument;
    x1_setNativeHook(test_hook);
    memset(&x1_GameLoopState, 0, sizeof(x1_GameLoopState));
    x1_GameLoopState.current_event_id = NEW_GAME_EVENT;
    x1_GameLoopState.kindDetail = 0;
    x1_overlay_load(1);
    x1_Game();

    print_created();
    printf("frames run: %d, frames with enemies %d (%d with a non-finite position, %d inconsistent)\n", frames,
           frames_with_enemies, nonfinite_frames, inconsistent_frames);
    CHECK(created_count > 0);
    CHECK_INT(create_failures, 0);
    CHECK(init_motion_checked == created_count);
    CHECK(frames_with_enemies >= UPDATE_FRAMES);
    CHECK_INT(nonfinite_frames, 0);
    CHECK_INT(inconsistent_frames, 0);
    CHECK(initialised_enemies > 0);
    CHECK(discovery_done);
    CHECK_INT(runaway_threads, 0);
    printf("model resources with a wrong joint file (outside the enemy code): %d\n", foreign_joint_defects);
    printf("reports: %d invariant, %d limit, %d original bug:\n", reports[0], reports[1], reports[2]);
    for (int i = 0; i < report_count && i < REPORT_TEXTS; i++)
        printf("  %s\n", report_texts[i]);
    zrt_coop_request_exit(0);
}

/* The render and studio threads have nothing to do without a picture. */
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

static ZpkPack *pack;
static ZfsSystem *files;

int main(void) {
    FILE *probe = fopen(PACK_PATH, "rb");
    setvbuf(stdout, 0, _IONBF, 0);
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
    /* The work area and the subsystems, as the boot of the game sets them up. */
    x1_InitializeSystem();
    x1_xglThreadInitial();
    x1_xglThreadRotate();
    x1_script_mem_close();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
