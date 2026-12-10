/* Episode III's detectors (x3_detectors.h), without a window and without the game's data. Each is
 * fed the case that must report and the case that must not, through its step function (what the
 * detector saw in one turn) or its hook, and the problems hub is read back:
 *   - the hooks (a guard, a missing native, a missing file, a heap assertion, a save read failure)
 *     report while their detector is on, and stop once the detector is switched off and its arming
 *     runs out
 *   - script waits, a stalled place, a load that does not end, a battle that does not go on after
 *     an enemy turn, the heaps and tables of the original, invalid and runaway positions, a fall,
 *     a soft lock, voices
 *   - the battle tools feed the battle detector's hooks where a turn begins and ends and where the
 *     battle ends
 *   - the switch action turns every registered detector off and on
 * Every problem title and advice and every detector and watch label has its English and Spanish text. */
#include "x3_detectors.h"
#include "x3_battle_report.h"
#include "x3_battle_tools.h"
#include "main/battle_stats.h"
#include "main/heap_test.h"
#include "ov02/unit_tbl.h"

#include "zohar/zdbg_content.h"
#include "zohar/zdbg_problems.h"
#include "zohar/zdbg_stand_in.h"
#include "zohar/zrt.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef printf

#ifndef SOURCE_DIR
#define SOURCE_DIR "."
#endif

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
        }                                                                                                              \
    } while (0)

static int count_of(const char *id) {
    ZdbgProblemInfo info;
    int i;

    for (i = 0; zdbg_problem_info(i, &info); i++) {
        if (strcmp(info.id, id) == 0)
            return info.count;
    }
    return 0;
}

static void fresh(void) {
    zdbg_problems_clear();
    x3_detectors_reset();
}

static void turn(uint64_t frame) {
    ZdbgDetectorContext context = {0};

    context.frame = frame;
    context.deterministic = true;
    zdbg_detectors_run(&context);
}

static void test_hooks(void) {
    uint64_t now = zrt_clock_frame_count();

    fresh();
    x3_detect_script_guard("a division by zero");
    CHECK(count_of("x3.script.guard") == 1);
    x3_detect_script_fatal("the machine stops");
    CHECK(count_of("x3.script.fatal") == 1);
    x3_detect_script_no_yield(1, 0x20);
    CHECK(count_of("x3.script.no_yield") == 1);
    x3_detect_file_missing("data\\nothing.bin");
    CHECK(count_of("x3.file.missing") == 1);
    x3_detect_heap_assert("(nBufSize & 0xf) == 0", "heap_test.c", 321);
    CHECK(count_of("x3.heap.assert") == 1);
    x3_detect_save_read_failed("BASLUS-21389", 4096);
    CHECK(count_of("x3.save.read") == 1);
    x3_detect_native_missing("owner", "method");
    x3_detect_native_missing("owner", "method");
    x3_detect_native_missing("owner", "other");
    CHECK(count_of("x3.missing_native") == 3);
    {
        int list = zdbg_missing_list("missing_natives");

        CHECK(list >= 0 && zdbg_missing_entry_count(list) == 2);
    }

    /* Switched off: the turn no longer arms the hooks, and once the arming has run out they are silent. */
    turn(now);
    CHECK(zdbg_detector_set_enabled("x3.script.guard", false) == Z_OK);
    CHECK(zdbg_detector_set_enabled("x3.file.missing", false) == Z_OK);
    x3_detectorHookArmedUntil[X3_HOOK_GUARD] = 0;
    x3_detectorHookArmedUntil[X3_HOOK_FILE] = 0;
    x3_detect_script_guard("again");
    x3_detect_file_missing("again");
    CHECK(count_of("x3.script.guard") == 1 && count_of("x3.file.missing") == 1);
    CHECK(zdbg_detector_set_enabled("x3.script.guard", true) == Z_OK);
    turn(now);
    x3_detect_script_guard("again");
    CHECK(count_of("x3.script.guard") == 2);
    zdbg_detector_set_enabled("x3.file.missing", true);
}

static void test_waits(void) {
    X3DetectWait wait;
    uint64_t frame;
    int i;

    fresh();
    memset(&wait, 0, sizeof(wait));
    wait.thread = 3;
    wait.image = 1;
    wait.position = 0x40;
    snprintf(wait.what, sizeof(wait.what), "camera.move");
    /* A minute of game time at 30 frames a second. */
    for (frame = 1; frame < 1800; frame++)
        x3_detect_waits_step(frame, 1, &wait, 1);
    CHECK(count_of("x3.script.wait") == 0);
    for (; frame < 1810; frame++)
        x3_detect_waits_step(frame, 1, &wait, 1);
    CHECK(count_of("x3.script.wait") == 1);

    /* Time that does not count (paused, a battle) does not add up. */
    fresh();
    for (frame = 1; frame < 5000; frame++)
        x3_detect_waits_step(frame, 0, &wait, 1);
    CHECK(count_of("x3.script.wait") == 0);

    /* The thread moves to another instruction: a new wait. */
    fresh();
    for (frame = 1; frame < 1500; frame++)
        x3_detect_waits_step(frame, 1, &wait, 1);
    wait.position = 0x50;
    for (; frame < 3000; frame++)
        x3_detect_waits_step(frame, 1, &wait, 1);
    CHECK(count_of("x3.script.wait") == 0);

    /* Above 30 frames a second the main turn comes several times in one logic frame (four at 120): a minute is still
     * 1800 logic frames. */
    fresh();
    for (frame = 1; frame < 1800; frame++) {
        for (i = 0; i < 4; i++)
            x3_detect_waits_step(frame, 1, &wait, 1);
    }
    CHECK(count_of("x3.script.wait") == 0);
    x3_detect_waits_step(frame, 1, &wait, 1);
    CHECK(count_of("x3.script.wait") == 1);
    /* A detector switched on again resets them all: a wait seen then starts at that turn, not at the start of the
     * session. */
    fresh();
    x3_detect_waits_step(5000, 1, &wait, 1);
    CHECK(count_of("x3.script.wait") == 0);
}

static int view_zero(void) {
    return 0;
}

static int view_map_5010(void) {
    return 5010;
}

static void test_stalls(void) {
    uint64_t frame;
    unsigned long calls = 5;
    int i;

    fresh();
    for (frame = 1; frame < 1900; frame++)
        x3_detect_stall_step(frame, 1, calls, 0, 1040);
    CHECK(count_of("x3.scene.stall") == 1);
    /* A native called now and then, or a window asking the person: no stall. */
    fresh();
    for (frame = 1; frame < 3000; frame++)
        x3_detect_stall_step(frame, 1, frame % 600 == 0 ? ++calls : calls, 0, 1040);
    CHECK(count_of("x3.scene.stall") == 0);
    for (frame = 3000; frame < 6000; frame++)
        x3_detect_stall_step(frame, 1, calls, 1, 1040);
    CHECK(count_of("x3.scene.stall") == 0);
    /* When the game view reports game time does not run (such as during HaKox), scene.stall does not fire. */
    {
        static const X3DetectGameView kMinigameView = {view_zero, view_zero, view_map_5010};

        fresh();
        x3_detectors_set_game_view(&kMinigameView);
        for (frame = 1; frame < 2000; frame++)
            turn(frame);
        CHECK(count_of("x3.scene.stall") == 0);
        x3_detectors_set_game_view(0);
    }

    fresh();
    for (frame = 1; frame < 500; frame++)
        x3_detect_load_step(frame, 1, 1, 1040);
    CHECK(count_of("x3.scene.load") == 0);
    for (; frame < 700; frame++)
        x3_detect_load_step(frame, 1, 1, 1040);
    CHECK(count_of("x3.scene.load") == 1);

    /* An enemy's turn that goes on, and one that does not. */
    fresh();
    x3_detect_battle_step(100, 1, 0, 1, 12);
    for (frame = 1; frame < 1500; frame++)
        x3_detect_battle_step(frame, 1, 1, 0, 12);
    CHECK(count_of("x3.battle.stall") == 0);
    for (frame = 1; frame < 2000; frame++)
        x3_detect_battle_step(frame, 1, 10, 1, 12);
    CHECK(count_of("x3.battle.stall") == 1);
    x3_detect_battle_turn(1, 0);
    CHECK(x3_detect_battle_turn_side() == 1);
    x3_detect_battle_turn(0, 0);
    CHECK(x3_detect_battle_turn_side() == -1);
    x3_detect_battle_turn(1, 1);
    CHECK(x3_detect_battle_turn_side() == 0);

    /* Above 30 frames a second the main turn comes several times in one logic frame (four at 120): a minute without a
     * native is still 1800 logic frames, and 20 s of reading 600. */
    fresh();
    x3_detect_stall_step(0, 1, calls, 0, 1040);
    for (frame = 1; frame < 1800; frame++) {
        for (i = 0; i < 4; i++)
            x3_detect_stall_step(frame, 1, calls, 0, 1040);
    }
    CHECK(count_of("x3.scene.stall") == 0);
    x3_detect_stall_step(frame, 1, calls, 0, 1040);
    CHECK(count_of("x3.scene.stall") == 1);
    for (frame = 1; frame < 600; frame++) {
        for (i = 0; i < 4; i++)
            x3_detect_load_step(frame, 1, 1, 1040);
    }
    CHECK(count_of("x3.scene.load") == 0);
    x3_detect_load_step(frame, 1, 1, 1040);
    CHECK(count_of("x3.scene.load") == 1);
    /* A detector switched on again resets them all: a read seen then starts at that turn. */
    fresh();
    x3_detect_load_step(5000, 1, 1, 1040);
    CHECK(count_of("x3.scene.load") == 0);
}

/* The battle detector's step on what its hooks hold, for the logic frames from *frame to until, four main turns in each
 * (120 frames a second). */
static void battle_turns(uint64_t *frame, uint64_t until, int in_battle) {
    int i;

    for (; *frame < until; ++*frame) {
        for (i = 0; i < 4; i++)
            x3_detect_battle_step(*frame, in_battle, x3_detect_battle_progress_frame(), x3_detect_battle_turn_side(),
                                  12);
    }
}

/* The battle tools feed the battle detector's hooks: a turn begins (advanceNextUnit), a turn is over (its commands
 * have run, contextFinishAdvance), the battle ends. */
static void test_battle_hooks(void) {
    BattleStats party_stats, enemy_stats;
    BattleUnit party, enemy;
    uint64_t frame, start;

    memset(&party_stats, 0, sizeof(party_stats));
    memset(&enemy_stats, 0, sizeof(enemy_stats));
    memset(&party, 0, sizeof(party));
    memset(&enemy, 0, sizeof(enemy));
    party_stats.lookupKey = 1;
    enemy_stats.lookupKey = X3_BATTLE_PARTY_KEY_LIMIT + 2;
    party.stats = &party_stats;
    enemy.stats = &enemy_stats;

    /* An enemy's turn that nothing ends: reported once, after a minute of game time. */
    fresh();
    x3_battle_tools_turn(&enemy, 1);
    CHECK(x3_detect_battle_turn_side() == 1);
    start = frame = x3_detect_battle_progress_frame();
    battle_turns(&frame, start + 1800, 1);
    CHECK(count_of("x3.battle.stall") == 0);
    battle_turns(&frame, start + 3600, 1);
    CHECK(count_of("x3.battle.stall") == 1);

    /* The turn is over: the battle goes on, and a party unit's turn may wait for the person's command as long as it
     * likes. */
    fresh();
    x3_battle_tools_turn(&enemy, 1);
    start = frame = x3_detect_battle_progress_frame();
    battle_turns(&frame, start + 900, 1);
    x3_battle_tools_turn_end(&enemy);
    CHECK(x3_detect_battle_turn_side() == -1);
    battle_turns(&frame, start + 4000, 1);
    x3_battle_tools_turn(&party, 1);
    CHECK(x3_detect_battle_turn_side() == 0);
    battle_turns(&frame, start + 8000, 1);
    CHECK(count_of("x3.battle.stall") == 0);

    /* A battle left inside an enemy's turn (a soft reset) forgets the turn at its end, and the next battle, one from
     * its set-up on, before its first turn, does not take that turn for a stall of its own. */
    x3_battle_tools_turn(&enemy, 2);
    x3_battle_tools_end();
    CHECK(x3_detect_battle_turn_side() == -1);
    start = frame = x3_detect_battle_progress_frame();
    battle_turns(&frame, start + 4000, 0);
    battle_turns(&frame, start + 4100, 1);
    CHECK(count_of("x3.battle.stall") == 0);
    /* An enemy's turn of that battle that nothing ends: reported once, after a minute. */
    x3_battle_tools_turn(&enemy, 1);
    start = frame;
    for (; frame < start + 1800; frame++)
        x3_detect_battle_step(frame, 1, start, x3_detect_battle_turn_side(), 13);
    CHECK(count_of("x3.battle.stall") == 0);
    for (; frame <= start + 3600; frame++)
        x3_detect_battle_step(frame, 1, start, x3_detect_battle_turn_side(), 13);
    CHECK(count_of("x3.battle.stall") == 1);
}

static void test_limits_and_values(void) {
    float position[3] = {1.0f, 2.0f, 3.0f};
    float far[3] = {2.0e6f, 0.0f, 0.0f};
    float bad[3] = {1.0f, NAN, 0.0f};
    uint64_t logic = 0; /* the logic frame of each turn */
    int i;

    fresh();
    x3_detect_limit_step("the original's heap 4", 1040, 100.0, 1000.0, 1);
    CHECK(count_of("x3.heap.close") == 0);
    x3_detect_limit_step("the original's heap 4", 1040, 950.0, 1000.0, 1);
    x3_detect_limit_step("the original's heap 4", 1040, 960.0, 1000.0, 1);
    CHECK(count_of("x3.heap.close") == 1);
    x3_detect_limit_step("the actor pool", 1040, 63.0, 64.0, 0);
    CHECK(count_of("x3.pool.full") == 0);
    x3_detect_limit_step("the actor pool", 1040, 64.0, 64.0, 0);
    x3_detect_limit_step("the actor pool", 1040, 64.0, 64.0, 0);
    CHECK(count_of("x3.pool.full") == 1);
    /* In another place the table reports again. */
    x3_detect_limit_step("the actor pool", 1041, 64.0, 64.0, 0);
    CHECK(count_of("x3.pool.full") == 2);

    fresh();
    CHECK(x3_detect_values(++logic, 0, 3, "position", position, 3, 1040, 1) == 1);
    CHECK(x3_detect_values(logic, 0, 3, "position", bad, 3, 1040, 1) == 0);
    CHECK(x3_detect_values(logic, 0, 3, "position", bad, 3, 1040, 1) == 0);
    CHECK(count_of("x3.nan") == 1);
    for (i = 0; i < 40; i++) {
        x3_detect_values(++logic, 1, 280, "position", far, 3, 1040, 1);
        x3_detect_values_end_turn();
    }
    CHECK(count_of("x3.runaway") == 1);
    /* A far value of a member that is not a position is no runaway. */
    fresh();
    for (i = 0; i < 40; i++) {
        x3_detect_values(++logic, 0, 4, "rotation", far, 3, 1040, 0);
        x3_detect_values_end_turn();
    }
    CHECK(count_of("x3.runaway") == 0);

    /* A fall: the player's height moves away from the floor for 90 frames and far. */
    fresh();
    for (i = 0; i < 400; i++)
        x3_detect_fall_step(++logic, 1, 1040, -(float)i * 10.0f, 0.0f);
    CHECK(count_of("x3.fell") == 1);
    fresh();
    for (i = 0; i < 400; i++)
        x3_detect_fall_step(++logic, 1, 1040, (i % 20 < 10) ? -(float)(i % 10) * 300.0f : 0.0f, 0.0f);
    CHECK(count_of("x3.fell") == 0);
    for (i = 0; i < 400; i++)
        x3_detect_fall_step(++logic, 0, 1040, -(float)i * 10.0f, 0.0f);
    CHECK(count_of("x3.fell") == 0);

    /* Above 30 frames a second the main turn comes several times in one logic frame (four at 120): a runaway is still
     * 30 logic frames far away, and a fall 90 logic frames of moving away, also when the turns between show the player
     * part of the way along a logic frame. */
    fresh();
    for (logic = 1; logic < 30; logic++) {
        for (i = 0; i < 4; i++) {
            x3_detect_values(logic, 1, 280, "position", far, 3, 1040, 1);
            x3_detect_values_end_turn();
        }
    }
    CHECK(count_of("x3.runaway") == 0);
    x3_detect_values(logic, 1, 280, "position", far, 3, 1040, 1);
    CHECK(count_of("x3.runaway") == 1);
    for (logic = 1; logic < 90; logic++) {
        for (i = 0; i < 4; i++)
            x3_detect_fall_step(logic, 1, 1040, -50.0f * ((float)logic + 0.25f * (float)i), 0.0f);
    }
    CHECK(count_of("x3.fell") == 0);
    x3_detect_fall_step(logic, 1, 1040, -50.0f * (float)logic, 0.0f);
    CHECK(count_of("x3.fell") == 1);
    /* A turn that checks no values (out of the game) neither counts a far position nor ends its count, as at 30 frames
     * a second: 20 logic frames far, 100 unchecked, and far again reports on the thirtieth logic frame far. */
    fresh();
    for (logic = 1; logic <= 20; logic++) {
        x3_detect_values(logic, 1, 280, "position", far, 3, 1040, 1);
        x3_detect_values_end_turn();
    }
    for (logic = 121; logic < 130; logic++) {
        x3_detect_values(logic, 1, 280, "position", far, 3, 1040, 1);
        x3_detect_values_end_turn();
    }
    CHECK(count_of("x3.runaway") == 0);
    x3_detect_values(logic, 1, 280, "position", far, 3, 1040, 1);
    CHECK(count_of("x3.runaway") == 1);
}

static void test_softlock_and_voices(void) {
    uint64_t frame;
    int i;

    fresh();
    for (frame = 1; frame < 1200; frame++)
        x3_detect_softlock_step(frame, 1, frame % 100 == 0 ? 1u : 0u, frame % 150 == 0 ? 1u : 0u, 77);
    CHECK(count_of("x3.softlock") == 1);
    /* The signature changes: not stuck. */
    fresh();
    for (frame = 1; frame < 3000; frame++)
        x3_detect_softlock_step(frame, 1, frame % 20 == 0 ? 1u : 0u, frame % 30 == 0 ? 1u : 0u, frame / 400);
    CHECK(count_of("x3.softlock") == 0);
    /* Nothing pressed: not stuck. */
    fresh();
    for (frame = 1; frame < 3000; frame++)
        x3_detect_softlock_step(frame, 1, 0, 0, 77);
    CHECK(count_of("x3.softlock") == 0);

    fresh();
    for (frame = 1; frame < 100; frame++)
        x3_detect_voices_step(frame, 47, 48, 1040);
    CHECK(count_of("x3.sound.voices") == 0);
    for (; frame < 140; frame++)
        x3_detect_voices_step(frame, 48, 48, 1040);
    CHECK(count_of("x3.sound.voices") == 1);
    fresh();
    x3_detect_voices_step(1, 0, 0, 1040);
    CHECK(count_of("x3.sound.voices") == 0);

    /* Above 30 frames a second the main turn comes several times in one logic frame (four at 120): 30 s are still 900
     * logic frames, and a second of every voice sounding is 30. A read of the pad is handed once, on the turn after
     * it, which at 120 frames a second is the last turn before the count of logic frames moves on: its presses count
     * there, and six presses are not ten. */
    fresh();
    x3_detect_softlock_step(0, 1, 0, 0, 77);
    for (frame = 1; frame < 900; frame++) {
        for (i = 0; i < 4; i++)
            x3_detect_softlock_step(frame, 1, i == 3 && frame % 100 == 0 ? 1u : 0u,
                                    i == 3 && frame % 150 == 0 ? 1u : 0u, 77);
    }
    CHECK(count_of("x3.softlock") == 0);
    x3_detect_softlock_step(frame, 1, 0, 0, 77);
    CHECK(count_of("x3.softlock") == 1);
    fresh();
    x3_detect_softlock_step(0, 1, 0, 0, 78);
    for (frame = 1; frame <= 1200; frame++) {
        for (i = 0; i < 4; i++)
            x3_detect_softlock_step(frame, 1, i == 3 && frame % 300 == 0 ? 1u : 0u,
                                    i == 3 && frame % 500 == 0 ? 1u : 0u, 78);
    }
    CHECK(count_of("x3.softlock") == 0);
    fresh();
    for (frame = 1; frame < 30; frame++) {
        for (i = 0; i < 4; i++)
            x3_detect_voices_step(frame, 48, 48, 1040);
    }
    CHECK(count_of("x3.sound.voices") == 0);
    x3_detect_voices_step(frame, 48, 48, 1040);
    CHECK(count_of("x3.sound.voices") == 1);
}

/* Basic allocation and ownership checks on the original's RgHeap allocator. */
static void test_heap_basic(void) {
    static unsigned char arena[0x2000] __attribute__((aligned(16)));
    struct RgHeap *heap = x3_InstanceOfRgHeapById(3);
    void *first, *second;

    CHECK(heap != 0);
    x3_InitRgHeap(heap, arena, sizeof(arena));
    first = x3_RgHeapAllocById(3, 0x100, "test", 1);
    second = x3_RgHeapAllocById(3, 0x200, "test", 2);
    CHECK(first != 0 && second != 0);
    CHECK(x3_RgHeapIsInSelf(heap, first) != 0 && x3_RgHeapIsInSelf(heap, second) != 0);
    CHECK(x3_RgHeapIsInvalidMemory(heap, first) == 0 && x3_RgHeapIsInvalidMemory(heap, second) == 0);
    x3_RgHeapFree(first, "test", 3);
    x3_RgHeapFree(second, "test", 4);
}

static char *read_file(const char *path) {
    FILE *file = fopen(path, "rb");
    char *data;
    long size;

    if (!file)
        return 0;
    fseek(file, 0, SEEK_END);
    size = ftell(file);
    fseek(file, 0, SEEK_SET);
    data = malloc((size_t)size + 1);
    if (data && fread(data, 1, (size_t)size, file) != (size_t)size) {
        free(data);
        data = 0;
    }
    if (data)
        data[size] = 0;
    fclose(file);
    return data;
}

static void test_registration_and_texts(void) {
    static const char *const kProblems[] = {"x3.script.guard", "x3.script.no_yield", "x3.script.fatal", "x3.missing_native",
                                            "x3.file.missing", "x3.heap.assert",     "x3.script.wait",  "x3.scene.stall",
                                            "x3.scene.load",   "x3.battle.stall",    "x3.heap.close",   "x3.pool.full",
                                            "x3.nan",          "x3.runaway",         "x3.fell",         "x3.softlock",
                                            "x3.sound.voices", "x3.save.read"};
    static const char *const kDetectorIds[] = {"script.guard", "script.no_yield", "script.fatal", "missing_native",
                                               "file.missing", "heap.assert",     "script.wait",  "scene.stall",
                                               "scene.load",   "battle.stall",    "limits",       "values",
                                               "fell",         "softlock",        "sound.voices", "save.read"};
    static const char *const kWatches[] = {"script_stack"};
    char *english = read_file(SOURCE_DIR "/app/lang/en.toml");
    char *spanish = read_file(SOURCE_DIR "/app/lang/es.toml");
    char key[96], error[128];
    size_t i;

    zdbg_content_clear();
    x3_detectors_register();
    CHECK(zdbg_detector_set_enabled("x3.scene.stall", false) == Z_OK);
    CHECK(zdbg_detector_set_enabled("x3.nothing", false) == Z_ERROR_NOT_FOUND);
    CHECK(zdbg_watch_find("x3.script_stack") >= 0);
    CHECK(zdbg_watch_find("x3.pool") >= 0);
    CHECK(zdbg_watch_find("x3.voices") >= 0);
    CHECK(zdbg_action_submit("x3.detectors name=all on=0", ZDBG_FROM_COMMAND_LINE, error, sizeof(error)) == Z_OK);
    CHECK(zdbg_action_submit("x3.detectors name=x3.limits on=1", ZDBG_FROM_COMMAND_LINE, error, sizeof(error)) == Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    {
        ZdbgActionRecord record;
        int n = zdbg_action_record_count();

        CHECK(n >= 2 && zdbg_action_record(n - 2, &record) && record.status == Z_OK &&
              strstr(record.result, "14 of the game's detectors switched off") != 0);
        CHECK(zdbg_action_record(n - 1, &record) && record.status == Z_OK &&
              strstr(record.result, "1 of the game's detectors switched on") != 0);
    }
    zdbg_content_clear();

    CHECK(english != 0 && spanish != 0);
    if (!english || !spanish) {
        free(english);
        free(spanish);
        return;
    }
    for (i = 0; i < sizeof(kProblems) / sizeof(kProblems[0]); i++) {
        snprintf(key, sizeof(key), "\"x3.problem.%s\"", kProblems[i]);
        CHECK(strstr(english, key) != 0 && strstr(spanish, key) != 0);
        snprintf(key, sizeof(key), "\"x3.problem.%s.advice\"", kProblems[i]);
        CHECK(strstr(english, key) != 0 && strstr(spanish, key) != 0);
    }
    for (i = 0; i < sizeof(kDetectorIds) / sizeof(kDetectorIds[0]); i++) {
        snprintf(key, sizeof(key), "\"x3.detector.%s\"", kDetectorIds[i]);
        CHECK(strstr(english, key) != 0 && strstr(spanish, key) != 0);
    }
    for (i = 0; i < sizeof(kWatches) / sizeof(kWatches[0]); i++) {
        snprintf(key, sizeof(key), "\"x3.watch.%s\"", kWatches[i]);
        CHECK(strstr(english, key) != 0 && strstr(spanish, key) != 0);
    }
    free(english);
    free(spanish);
}

int main(void) {
    zdbg_content_clear();
    x3_detectors_register();
    test_hooks();
    test_waits();
    test_stalls();
    test_battle_hooks();
    test_limits_and_values();
    test_softlock_and_voices();
    test_heap_basic();
    test_registration_and_texts();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
