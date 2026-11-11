/* The pause and threat marks of a route enemy (main/enemy_1.c, Enemy_Route) past their rows.
 *
 * The work record holds two rows of 8 marks at +0x54, but Enemy_Route indexes a row with a
 * cursor that runs up to the pause or threat interval (up to 24 in the presets of the disc, for
 * example the drones of MC_ENS, the virtual mission). The original's byte loads and stores then
 * reach the members after the rows: the cursors (+0x64), encounter_side, encounter_value,
 * stiff_flag (+0x68 to +0x6b), chase_frame_limit, chase_frame, map_index (+0x6c to +0x73) and on
 * to the spline points (+0x80). The drone of cf0230 depends on it: when the port dropped those
 * accesses, the drone took another way and a recorded playthrough lost its path.
 *
 * Each case sets up one enemy at a route point (spline parameter a multiple of 128, no unique
 * action), runs Enemy_Route once and checks the bytes and the action the original would give.
 * Enemy_ActionReady and Get_Rnd are wrapped (the requested action is recorded, the random mark is
 * chosen by the case), and reaching the spline step after the marks ends the call, so that a mark
 * that is not found shows as a failed check. The test needs no game data. */
#include "common.h"
#include "main/act_1.h"
#include "main/enemy_1.h"
#include "enemy_1.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"

#include <setjmp.h>
#include <stdio.h>
#include <string.h>

/* The game's printf goes to the log: the test prints to the console. */
#undef printf

extern Actor x1_actor[ACTOR_COUNT];
extern EnemyWorkEntry x1_enepc[ENEMY_COUNT];

static int failures;
static int checks;
static int requested_action = -1;
static int random_mark;
static int original_bug_reports;
static jmp_buf past_marks;

#define CHECK(condition, ...)                                                                                          \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                                \
            printf(__VA_ARGS__);                                                                                       \
            printf("\n");                                                                                              \
        }                                                                                                              \
    } while (0)

void __wrap_x1_Enemy_ActionReady(Actor *actor, signed char action) {
    (void)actor;
    requested_action = action;
}

int __wrap_x1_Get_Rnd(int min, int max) {
    CHECK(min <= random_mark && random_mark <= max, "random mark %d outside %d..%d", random_mark, min, max);
    return random_mark;
}

/* The spline step that follows the marks: the case is over. */
void __wrap_x1_GetBSplineLoopDummy(short frame, short count, short period, const Vector4 *points,
                                   Vector4 *destination, const Actor *actor) {
    (void)frame, (void)count, (void)period, (void)points, (void)destination, (void)actor;
    longjmp(past_marks, 1);
}

void __wrap_x1_GetBSplineLoop(short frame, short count, int period, Vector4 *points, Vector4 *destination) {
    (void)frame, (void)count, (void)period, (void)points, (void)destination;
    longjmp(past_marks, 1);
}

static bool on_assert(void *user, int kind, const char *file, int line, const char *text) {
    (void)user, (void)file, (void)line, (void)text;
    if (kind == ZDBG_KIND_ORIGINAL_BUG)
        original_bug_reports++;
    return true;
}

/* An enemy at the first point of a four-point spline with the given intervals. */
static Actor *route_enemy(int pause_interval, int threat_interval) {
    Actor *self = &x1_actor[3];
    EnemyWorkEntry *work = &x1_enepc[3];

    memset(self, 0, sizeof(*self));
    memset(work, 0, sizeof(*work));
    self->number = 3;
    self->enemy.pause_interval = (short)pause_interval;
    self->enemy.threat_interval = (short)threat_interval;
    work->spline_point_count = 4;
    work->spline_parameter = 0;
    work->action_motion_table[0][0] = -1;
    requested_action = -1;
    return self;
}

/* Runs Enemy_Route once. Returns 1 when it returned at a mark, 0 when it went on past the marks. */
static int run_route(Actor *self) {
    if (setjmp(past_marks) != 0)
        return 0;
    x1_Enemy_Route(self);
    return 1;
}

static void wrap_of_the_pause_row(void) {
    /* Pause interval 24: the pause cursor wraps from 23 to 0, and the clearing loop writes 0 to
     * mark 0 to 23 of row 0, which are row 0, row 1, both cursors and the bytes +0x68 to +0x6b.
     * Get_Rnd's 9 then puts the new pause mark at row 1 index 1, which the threat cursor
     * (interval 2, now 0 again) reaches at once. */
    Actor *self = route_enemy(24, 2);
    EnemyWorkEntry *work = &x1_enepc[3];
    int returned;

    work->route_cursor[0] = 23;
    work->route_cursor[1] = 0x0101;
    work->route_marks[1][5] = 1;
    work->encounter_side = 5;
    work->encounter_value = 6;
    work->stiff_flag = 7;
    work->unmodeled_06b = 8;
    work->chase_frame_limit = 0x1234;
    random_mark = 9;
    returned = run_route(self);
    CHECK(returned && requested_action == ENEMY_ACT_THREAT, "pause row wrap: returned %d, action %d", returned,
          requested_action);
    CHECK(work->route_cursor[0] == 0, "pause row wrap: pause cursor %d", work->route_cursor[0]);
    CHECK(work->route_cursor[1] == 1, "pause row wrap: threat cursor %d", work->route_cursor[1]);
    CHECK(work->route_marks[1][5] == 0 && work->route_marks[1][1] == 0, "pause row wrap: row 1 not cleared");
    CHECK(work->encounter_side == 0 && work->encounter_value == 0 && work->stiff_flag == 0 &&
              work->unmodeled_06b == 0,
          "pause row wrap: +0x68..+0x6b are %d %d %d %d, the original clears them", work->encounter_side,
          work->encounter_value, work->stiff_flag, work->unmodeled_06b);
    CHECK(work->chase_frame_limit == 0x1234, "pause row wrap: chase_frame_limit %#x changed",
          (unsigned)work->chase_frame_limit);
}

static void threat_mark_in_the_collision_layer(void) {
    /* Threat interval 24: the threat cursor moves from 22 to 23, row 1 index 23 is +0x73, the
     * high byte of map_index. A 1 there is a threat mark: the enemy threatens, and the chained
     * store clears that byte and row 0 index 23 (+0x6b). */
    Actor *self = route_enemy(0, 24);
    EnemyWorkEntry *work = &x1_enepc[3];
    int returned;

    work->route_cursor[1] = 22;
    work->map_index = 0x01000300;
    work->unmodeled_06b = 9;
    returned = run_route(self);
    CHECK(returned && requested_action == ENEMY_ACT_THREAT, "map_index mark: returned %d, action %d", returned,
          requested_action);
    CHECK(work->map_index == 0x300, "map_index mark: map_index %#x, expected 0x300", (unsigned)work->map_index);
    CHECK(work->unmodeled_06b == 0, "map_index mark: +0x6b is %d", work->unmodeled_06b);
}

static void threat_row_wrap_through_the_chase_timers(void) {
    /* Threat interval 24, cursor 23 to 0: row 1 index 0 holds no mark, the clearing loop writes
     * 0 to +0x5c..+0x73 and Get_Rnd's 17 sets +0x6d, the high byte of chase_frame_limit. The
     * call then goes on to the spline step. */
    Actor *self = route_enemy(0, 24);
    EnemyWorkEntry *work = &x1_enepc[3];
    int returned;

    work->route_cursor[1] = 23;
    work->chase_frame_limit = 0x2222;
    work->chase_frame = 0x3333;
    work->map_index = 0x304;
    work->mark = 0x4444;
    random_mark = 17;
    returned = run_route(self);
    CHECK(!returned && requested_action == -1, "threat row wrap: returned %d, action %d", returned,
          requested_action);
    CHECK(work->route_cursor[1] == 0, "threat row wrap: threat cursor %d", work->route_cursor[1]);
    CHECK(work->chase_frame_limit == 0x0100, "threat row wrap: chase_frame_limit %#x, expected 0x100",
          (unsigned)work->chase_frame_limit);
    CHECK(work->chase_frame == 0 && work->map_index == 0, "threat row wrap: chase_frame %#x map_index %#x",
          (unsigned)work->chase_frame, (unsigned)work->map_index);
    CHECK(work->mark == 0x4444, "threat row wrap: mark %#x changed", (unsigned)work->mark);
}

static void threat_mark_in_a_spline_point(void) {
    /* Threat interval 40 (not on the disc, a script can set it): row 1 index 39 is +0x83, the
     * high byte of the first spline point's x. */
    Actor *self = route_enemy(0, 40);
    EnemyWorkEntry *work = &x1_enepc[3];
    unsigned int bits = 0x01000000u;
    int returned;

    work->route_cursor[1] = 38;
    memcpy(&work->spline_coordinates[0][0], &bits, sizeof(bits));
    returned = run_route(self);
    memcpy(&bits, &work->spline_coordinates[0][0], sizeof(bits));
    CHECK(returned && requested_action == ENEMY_ACT_THREAT, "spline mark: returned %d, action %d", returned,
          requested_action);
    CHECK(bits == 0, "spline mark: x bits %#x, expected 0", bits);
    CHECK(x1_Enemy_RouteMarkGet(work, 1, 39) == 0, "spline mark: read back");
}

int main(void) {
    setvbuf(stdout, 0, _IONBF, 0);
    zrt_float_mode_enter();
    zdbg_set_assert_handler(on_assert, 0);
    wrap_of_the_pause_row();
    threat_mark_in_the_collision_layer();
    threat_row_wrap_through_the_chase_timers();
    threat_mark_in_a_spline_point();
    CHECK(original_bug_reports > 0, "no original-bug report for a cursor past its row");
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
