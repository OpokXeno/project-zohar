/* The game's detectors (x2_detectors.h), without a window and without the game's data. Each is fed the case
 * that must report and the case that must not, through its step function (what the detector saw in one turn)
 * or its hook, and the problems hub is read back:
 *   - the hooks (a guard, a missing native, a missing file, a heap assertion) report while their detector is
 *     on, and stop once the detector is switched off and its arming runs out
 *   - script waits, a stalled place, a load that does not end, a battle that does not go on after an enemy
 *     turn, the heaps and tables of the original, invalid and runaway positions, a fall, a soft lock, voices
 *   - the switch action turns every detector off and on
 * Every problem title and advice and every detector label has its English and its Spanish text. */
#include "x2_detectors.h"
#include "main/test_128.h"
#include "main/xgl_render.h"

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
    x2_detectors_reset();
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
    x2_detect_script_guard("a division by zero");
    CHECK(count_of("x2.script.guard") == 1);
    x2_detect_script_fatal("the machine stops");
    CHECK(count_of("x2.script.fatal") == 1);
    x2_detect_script_no_yield(1, 0x20);
    CHECK(count_of("x2.script.no_yield") == 1);
    x2_detect_file_missing("data\\nothing.bin");
    CHECK(count_of("x2.file.missing") == 1);
    x2_detect_heap_assert("(nBufSize & 0xf) == 0", "test_128.c", 321);
    CHECK(count_of("x2.heap.assert") == 1);
    x2_detect_save_read_failed("BASLUS-20892", 4096);
    CHECK(count_of("x2.save.read") == 1);
    x2_detect_native_missing("owner", "method");
    x2_detect_native_missing("owner", "method");
    x2_detect_native_missing("owner", "other");
    CHECK(count_of("x2.missing_native") == 3);
    {
        int list = zdbg_missing_list("missing_natives");

        CHECK(list >= 0 && zdbg_missing_entry_count(list) == 2);
    }

    /* Switched off: the turn no longer arms the hooks, and once the arming has run out they are silent. */
    turn(now);
    CHECK(zdbg_detector_set_enabled("x2.script.guard", false) == Z_OK);
    CHECK(zdbg_detector_set_enabled("x2.file.missing", false) == Z_OK);
    x2_detectorHookArmedUntil[X2_HOOK_GUARD] = 0;
    x2_detectorHookArmedUntil[X2_HOOK_FILE] = 0;
    x2_detect_script_guard("again");
    x2_detect_file_missing("again");
    CHECK(count_of("x2.script.guard") == 1 && count_of("x2.file.missing") == 1);
    CHECK(zdbg_detector_set_enabled("x2.script.guard", true) == Z_OK);
    turn(now);
    x2_detect_script_guard("again");
    CHECK(count_of("x2.script.guard") == 2);
    zdbg_detector_set_enabled("x2.file.missing", true);
}

static void test_waits(void) {
    X2DetectWait wait;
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
        x2_detect_waits_step(frame, 1, &wait, 1);
    CHECK(count_of("x2.script.wait") == 0);
    for (; frame < 1810; frame++)
        x2_detect_waits_step(frame, 1, &wait, 1);
    CHECK(count_of("x2.script.wait") == 1);

    /* Time that does not count (paused, a battle) does not add up. */
    fresh();
    for (frame = 1; frame < 5000; frame++)
        x2_detect_waits_step(frame, 0, &wait, 1);
    CHECK(count_of("x2.script.wait") == 0);

    /* The thread moves to another instruction: a new wait. */
    fresh();
    for (frame = 1; frame < 1500; frame++)
        x2_detect_waits_step(frame, 1, &wait, 1);
    wait.position = 0x50;
    for (; frame < 3000; frame++)
        x2_detect_waits_step(frame, 1, &wait, 1);
    CHECK(count_of("x2.script.wait") == 0);

    /* Above 30 frames a second the main turn comes several times in one logic frame (four at 120): a minute is still
     * 1800 logic frames. */
    fresh();
    for (frame = 1; frame < 1800; frame++) {
        for (i = 0; i < 4; i++)
            x2_detect_waits_step(frame, 1, &wait, 1);
    }
    CHECK(count_of("x2.script.wait") == 0);
    x2_detect_waits_step(frame, 1, &wait, 1);
    CHECK(count_of("x2.script.wait") == 1);
    /* A detector switched on again resets them all: a wait seen then starts at that turn, not at the start of the
     * session. */
    fresh();
    x2_detect_waits_step(5000, 1, &wait, 1);
    CHECK(count_of("x2.script.wait") == 0);
}

static void test_stalls(void) {
    uint64_t frame, start;
    unsigned long calls = 5;
    int i;

    fresh();
    for (frame = 1; frame < 1900; frame++)
        x2_detect_stall_step(frame, 1, calls, 0, 7001);
    CHECK(count_of("x2.scene.stall") == 1);
    /* A native called now and then, or a window asking the person: no stall. */
    fresh();
    for (frame = 1; frame < 3000; frame++)
        x2_detect_stall_step(frame, 1, frame % 600 == 0 ? ++calls : calls, 0, 7001);
    CHECK(count_of("x2.scene.stall") == 0);
    for (frame = 3000; frame < 6000; frame++)
        x2_detect_stall_step(frame, 1, calls, 1, 7001);
    CHECK(count_of("x2.scene.stall") == 0);

    fresh();
    for (frame = 1; frame < 500; frame++)
        x2_detect_load_step(frame, 1, 1, 7001);
    CHECK(count_of("x2.scene.load") == 0);
    for (; frame < 700; frame++)
        x2_detect_load_step(frame, 1, 1, 7001);
    CHECK(count_of("x2.scene.load") == 1);

    /* An enemy's turn that goes on, and one that does not. */
    fresh();
    x2_detect_battle_step(100, 1, 0, 1, 12);
    for (frame = 1; frame < 1500; frame++)
        x2_detect_battle_step(frame, 1, 1, 0, 12);
    CHECK(count_of("x2.battle.stall") == 0);
    for (frame = 1; frame < 2000; frame++)
        x2_detect_battle_step(frame, 1, 10, 1, 12);
    CHECK(count_of("x2.battle.stall") == 1);
    x2_detect_battle_turn(1, 0);
    CHECK(x2_detect_battle_turn_side() == 1);
    x2_detect_battle_turn(0, 0);
    CHECK(x2_detect_battle_turn_side() == -1);
    x2_detect_battle_turn(1, 1);
    CHECK(x2_detect_battle_turn_side() == 0);
    /* A battle left inside an enemy's turn (a timed battle whose time runs out while an enemy picks its command, or a
     * soft reset) forgets the turn at its end, and the next battle, one from its encounter on, before its first turn,
     * does not take that turn for a stall of its own. */
    fresh();
    x2_detect_battle_turn(1, 0);
    x2_detect_battle_end();
    CHECK(x2_detect_battle_turn_side() == -1);
    start = x2_detect_battle_progress_frame();
    for (frame = start; frame <= start + 4000; frame++)
        x2_detect_battle_step(frame, 0, x2_detect_battle_progress_frame(), x2_detect_battle_turn_side(), 12);
    for (; frame <= start + 4100; frame++)
        x2_detect_battle_step(frame, 1, x2_detect_battle_progress_frame(), x2_detect_battle_turn_side(), 13);
    CHECK(count_of("x2.battle.stall") == 0);
    /* An enemy's turn of that battle that nothing follows: reported once, after a minute. */
    x2_detect_battle_turn(1, 0);
    start = frame;
    for (; frame < start + 1800; frame++)
        x2_detect_battle_step(frame, 1, start, x2_detect_battle_turn_side(), 13);
    CHECK(count_of("x2.battle.stall") == 0);
    for (; frame <= start + 3600; frame++)
        x2_detect_battle_step(frame, 1, start, x2_detect_battle_turn_side(), 13);
    CHECK(count_of("x2.battle.stall") == 1);

    /* Above 30 frames a second the main turn comes several times in one logic frame (four at 120): a minute without a
     * native is still 1800 logic frames, and 20 s of reading 600. */
    fresh();
    x2_detect_stall_step(0, 1, calls, 0, 7001);
    for (frame = 1; frame < 1800; frame++) {
        for (i = 0; i < 4; i++)
            x2_detect_stall_step(frame, 1, calls, 0, 7001);
    }
    CHECK(count_of("x2.scene.stall") == 0);
    x2_detect_stall_step(frame, 1, calls, 0, 7001);
    CHECK(count_of("x2.scene.stall") == 1);
    for (frame = 1; frame < 600; frame++) {
        for (i = 0; i < 4; i++)
            x2_detect_load_step(frame, 1, 1, 7001);
    }
    CHECK(count_of("x2.scene.load") == 0);
    x2_detect_load_step(frame, 1, 1, 7001);
    CHECK(count_of("x2.scene.load") == 1);
    /* A detector switched on again resets them all: a read seen then starts at that turn. */
    fresh();
    x2_detect_load_step(5000, 1, 1, 7001);
    CHECK(count_of("x2.scene.load") == 0);

    /* The 60 Hz screens (the configuration, the save and load screen, the battle's result) count no logic frame and
     * have a turn per field, or per half a field at 120 frames a second: their game time is half their fields. 20 s of
     * reading there are 600 logic frames, the first counted at once and one more every two fields. */
    {
        unsigned long long *fields = &x2_xglRenderPaces[X2_RENDER_PACE_FIELD].fieldMillionths;
        unsigned long long field_turn;

        for (field_turn = 1000000u; field_turn >= 500000u; field_turn /= 2u) {
            unsigned long long turns = 1u + 1198ull * 1000000u / field_turn;

            fresh();
            *fields = 0;
            for (frame = 1; frame < turns; frame++) {
                x2_detect_load_step(x2_detect_game_frame(5000), 1, 1, 7001);
                *fields += field_turn;
            }
            CHECK(count_of("x2.scene.load") == 0);
            x2_detect_load_step(x2_detect_game_frame(5000), 1, 1, 7001);
            CHECK(count_of("x2.scene.load") == 1);
            CHECK(x2_detect_game_frame(5000) == 5599);
        }
        *fields = 0;
        CHECK(x2_detect_game_frame(5000) == 5000);
    }
}

static void test_limits_and_values(void) {
    float position[3] = {1.0f, 2.0f, 3.0f};
    float far[3] = {2.0e6f, 0.0f, 0.0f};
    float bad[3] = {1.0f, NAN, 0.0f};
    uint64_t logic = 0; /* the logic frame of each turn */
    int i;

    fresh();
    x2_detect_limit_step("the original's heap 4", 7001, 100.0, 1000.0, 1);
    CHECK(count_of("x2.heap.close") == 0);
    x2_detect_limit_step("the original's heap 4", 7001, 950.0, 1000.0, 1);
    x2_detect_limit_step("the original's heap 4", 7001, 960.0, 1000.0, 1);
    CHECK(count_of("x2.heap.close") == 1);
    x2_detect_limit_step("the actor pool", 7001, 63.0, 64.0, 0);
    CHECK(count_of("x2.pool.full") == 0);
    x2_detect_limit_step("the actor pool", 7001, 64.0, 64.0, 0);
    x2_detect_limit_step("the actor pool", 7001, 64.0, 64.0, 0);
    CHECK(count_of("x2.pool.full") == 1);
    /* In another place the table reports again. */
    x2_detect_limit_step("the actor pool", 7002, 64.0, 64.0, 0);
    CHECK(count_of("x2.pool.full") == 2);

    fresh();
    CHECK(x2_detect_values(++logic, 0, 3, "position", position, 3, 7001, 1) == 1);
    CHECK(x2_detect_values(logic, 0, 3, "position", bad, 3, 7001, 1) == 0);
    CHECK(x2_detect_values(logic, 0, 3, "position", bad, 3, 7001, 1) == 0);
    CHECK(count_of("x2.nan") == 1);
    for (i = 0; i < 40; i++) {
        x2_detect_values(++logic, 1, 280, "position", far, 3, 7001, 1);
        x2_detect_values_end_turn();
    }
    CHECK(count_of("x2.runaway") == 1);
    /* A far value of a member that is not a position is no runaway. */
    fresh();
    for (i = 0; i < 40; i++) {
        x2_detect_values(++logic, 0, 4, "rotation", far, 3, 7001, 0);
        x2_detect_values_end_turn();
    }
    CHECK(count_of("x2.runaway") == 0);

    /* A fall: the player's height moves away from the floor for 90 frames and far. */
    fresh();
    for (i = 0; i < 400; i++)
        x2_detect_fall_step(++logic, 1, 7001, -(float)i * 10.0f, 0.0f);
    CHECK(count_of("x2.fell") == 1);
    fresh();
    for (i = 0; i < 400; i++)
        x2_detect_fall_step(++logic, 1, 7001, (i % 20 < 10) ? -(float)(i % 10) * 300.0f : 0.0f, 0.0f);
    CHECK(count_of("x2.fell") == 0);
    for (i = 0; i < 400; i++)
        x2_detect_fall_step(++logic, 0, 7001, -(float)i * 10.0f, 0.0f);
    CHECK(count_of("x2.fell") == 0);

    /* Above 30 frames a second the main turn comes several times in one logic frame (four at 120): a runaway is still
     * 30 logic frames far away, and a fall 90 logic frames of moving away, also when the turns between show the player
     * part of the way along a logic frame. */
    fresh();
    for (logic = 1; logic < 30; logic++) {
        for (i = 0; i < 4; i++) {
            x2_detect_values(logic, 1, 280, "position", far, 3, 7001, 1);
            x2_detect_values_end_turn();
        }
    }
    CHECK(count_of("x2.runaway") == 0);
    x2_detect_values(logic, 1, 280, "position", far, 3, 7001, 1);
    CHECK(count_of("x2.runaway") == 1);
    for (logic = 1; logic < 90; logic++) {
        for (i = 0; i < 4; i++)
            x2_detect_fall_step(logic, 1, 7001, -50.0f * ((float)logic + 0.25f * (float)i), 0.0f);
    }
    CHECK(count_of("x2.fell") == 0);
    x2_detect_fall_step(logic, 1, 7001, -50.0f * (float)logic, 0.0f);
    CHECK(count_of("x2.fell") == 1);
    /* A turn that checks no values (out of the game) neither counts a far position nor ends its count, as at 30 frames
     * a second: 20 logic frames far, 100 unchecked, and far again reports on the thirtieth logic frame far. */
    fresh();
    for (logic = 1; logic <= 20; logic++) {
        x2_detect_values(logic, 1, 280, "position", far, 3, 7001, 1);
        x2_detect_values_end_turn();
    }
    for (logic = 121; logic < 130; logic++) {
        x2_detect_values(logic, 1, 280, "position", far, 3, 7001, 1);
        x2_detect_values_end_turn();
    }
    CHECK(count_of("x2.runaway") == 0);
    x2_detect_values(logic, 1, 280, "position", far, 3, 7001, 1);
    CHECK(count_of("x2.runaway") == 1);
}

static void test_softlock_and_voices(void) {
    uint64_t frame;
    int i;

    fresh();
    for (frame = 1; frame < 1200; frame++)
        x2_detect_softlock_step(frame, 1, frame % 100 == 0 ? 1u : 0u, frame % 150 == 0 ? 1u : 0u, 77);
    CHECK(count_of("x2.softlock") == 1);
    /* The signature changes: not stuck. */
    fresh();
    for (frame = 1; frame < 3000; frame++)
        x2_detect_softlock_step(frame, 1, frame % 20 == 0 ? 1u : 0u, frame % 30 == 0 ? 1u : 0u, frame / 400);
    CHECK(count_of("x2.softlock") == 0);
    /* Nothing pressed: not stuck. */
    fresh();
    for (frame = 1; frame < 3000; frame++)
        x2_detect_softlock_step(frame, 1, 0, 0, 77);
    CHECK(count_of("x2.softlock") == 0);

    fresh();
    for (frame = 1; frame < 100; frame++)
        x2_detect_voices_step(frame, 47, 48, 7001);
    CHECK(count_of("x2.sound.voices") == 0);
    for (; frame < 140; frame++)
        x2_detect_voices_step(frame, 48, 48, 7001);
    CHECK(count_of("x2.sound.voices") == 1);
    fresh();
    x2_detect_voices_step(1, 0, 0, 7001);
    CHECK(count_of("x2.sound.voices") == 0);

    /* Above 30 frames a second the main turn comes several times in one logic frame (four at 120): 30 s are still 900
     * logic frames, and a second of every voice sounding is 30. The check hands a read of the pad once, on the turn
     * after it, which at 120 frames a second is the last turn before the count of logic frames moves on: its presses
     * count there, and six presses are not ten. */
    fresh();
    x2_detect_softlock_step(0, 1, 0, 0, 77);
    for (frame = 1; frame < 900; frame++) {
        for (i = 0; i < 4; i++)
            x2_detect_softlock_step(frame, 1, i == 3 && frame % 100 == 0 ? 1u : 0u,
                                    i == 3 && frame % 150 == 0 ? 1u : 0u, 77);
    }
    CHECK(count_of("x2.softlock") == 0);
    x2_detect_softlock_step(frame, 1, 0, 0, 77);
    CHECK(count_of("x2.softlock") == 1);
    fresh();
    x2_detect_softlock_step(0, 1, 0, 0, 78);
    for (frame = 1; frame <= 1200; frame++) {
        for (i = 0; i < 4; i++)
            x2_detect_softlock_step(frame, 1, i == 3 && frame % 300 == 0 ? 1u : 0u,
                                    i == 3 && frame % 500 == 0 ? 1u : 0u, 78);
    }
    CHECK(count_of("x2.softlock") == 0);
    fresh();
    for (frame = 1; frame < 30; frame++) {
        for (i = 0; i < 4; i++)
            x2_detect_voices_step(frame, 48, 48, 7001);
    }
    CHECK(count_of("x2.sound.voices") == 0);
    x2_detect_voices_step(frame, 48, 48, 7001);
    CHECK(count_of("x2.sound.voices") == 1);
}

/* The usage of the original's heaps, which the limits detector and the heap watches read. */
static void test_heap_usage(void) {
    static unsigned char arena[0x2000] __attribute__((aligned(16)));
    int size = 0, blocks = 0, both, one;
    void *first, *second;

    CHECK(x2_RgHeapUsage(99, &size, &blocks) == -1);
    x2_InitRgHeap(x2_InstanceOfRgHeapById(3), arena, sizeof(arena));
    CHECK(x2_RgHeapUsage(3, &size, &blocks) == 0 && size == (int)sizeof(arena) && blocks == 0);
    first = x2_RgHeapAllocById(3, 0x100, "test", 1);
    second = x2_RgHeapAllocById(3, 0x200, "test", 2);
    CHECK(first != 0 && second != 0);
    /* A block takes its payload rounded to 16 bytes and a header of the size of the port's block header. */
    both = x2_RgHeapUsage(3, &size, &blocks);
    CHECK(both >= 0x300 && both < 0x300 + 2 * 0x80 && blocks == 2);
    x2_RgHeapFree(first, "test", 3);
    one = x2_RgHeapUsage(3, &size, &blocks);
    CHECK(one >= 0x200 && one < both - 0x100 + 1 && blocks == 1);
    x2_RgHeapFree(second, "test", 4);
    CHECK(x2_RgHeapUsage(3, &size, &blocks) == 0 && blocks == 0);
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
    static const char *const kProblems[] = {"x2.script.guard", "x2.script.no_yield", "x2.script.fatal", "x2.missing_native",
                                            "x2.file.missing", "x2.heap.assert",     "x2.script.wait",  "x2.scene.stall",
                                            "x2.scene.load",   "x2.battle.stall",    "x2.heap.close",   "x2.pool.full",
                                            "x2.nan",          "x2.runaway",         "x2.fell",         "x2.softlock",
                                            "x2.sound.voices", "x2.save.read"};
    static const char *const kDetectorIds[] = {"script.guard", "script.no_yield", "script.fatal", "missing_native",
                                               "file.missing", "heap.assert",     "script.wait",  "scene.stall",
                                               "scene.load",   "battle.stall",    "limits",       "values",
                                               "fell",         "softlock",        "sound.voices", "save.read"};
    static const char *const kWatches[] = {"heap4", "heap5", "effect_records", "voices", "script_stack"};
    char *english = read_file(SOURCE_DIR "/app/lang/en.toml");
    char *spanish = read_file(SOURCE_DIR "/app/lang/es.toml");
    char key[96], error[128];
    size_t i;

    zdbg_content_clear();
    x2_detectors_register();
    CHECK(zdbg_detector_set_enabled("x2.softlock", false) == Z_OK);
    CHECK(zdbg_detector_set_enabled("x2.nothing", false) == Z_ERROR_NOT_FOUND);
    CHECK(zdbg_watch_find("x2.voices") >= 0 && zdbg_watch_find("x2.script_stack") >= 0);
    CHECK(zdbg_action_submit("x2.detectors name=all on=0", ZDBG_FROM_COMMAND_LINE, error, sizeof(error)) == Z_OK);
    CHECK(zdbg_action_submit("x2.detectors name=x2.fell on=1", ZDBG_FROM_COMMAND_LINE, error, sizeof(error)) == Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    {
        ZdbgActionRecord record;
        int n = zdbg_action_record_count();

        CHECK(n >= 2 && zdbg_action_record(n - 2, &record) && record.status == Z_OK &&
              strstr(record.result, "16 of the game's detectors switched off") != 0);
        CHECK(zdbg_action_record(n - 1, &record) && record.status == Z_OK &&
              strstr(record.result, "1 of the game's detectors switched on") != 0);
    }
    zdbg_content_clear();

    CHECK(english != 0 && spanish != 0);
    if (!english || !spanish)
        return;
    for (i = 0; i < sizeof(kProblems) / sizeof(kProblems[0]); i++) {
        snprintf(key, sizeof(key), "\"x2.problem.%s\"", kProblems[i]);
        CHECK(strstr(english, key) != 0 && strstr(spanish, key) != 0);
        snprintf(key, sizeof(key), "\"x2.problem.%s.advice\"", kProblems[i]);
        CHECK(strstr(english, key) != 0 && strstr(spanish, key) != 0);
    }
    for (i = 0; i < sizeof(kDetectorIds) / sizeof(kDetectorIds[0]); i++) {
        snprintf(key, sizeof(key), "\"x2.detector.%s\"", kDetectorIds[i]);
        CHECK(strstr(english, key) != 0 && strstr(spanish, key) != 0);
    }
    for (i = 0; i < sizeof(kWatches) / sizeof(kWatches[0]); i++) {
        snprintf(key, sizeof(key), "\"x2.watch.%s\"", kWatches[i]);
        CHECK(strstr(english, key) != 0 && strstr(spanish, key) != 0);
    }
    free(english);
    free(spanish);
}

int main(void) {
    zdbg_content_clear();
    x2_detectors_register();
    test_hooks();
    test_waits();
    test_stalls();
    test_limits_and_values();
    test_softlock_and_voices();
    test_heap_usage();
    test_registration_and_texts();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
