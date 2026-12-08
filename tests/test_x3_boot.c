/* The start-up arguments of Episode III (x3_boot.h) and the end of the scene's event for
 * automated runs (end=1, x3_scene_report.h): the forms of the place number, the table of test
 * programs, the order in which a session that starts in a place sets the place and the entry
 * marker, and the report's end member. The game's own functions are stand-ins that record how
 * they were called. No game data is needed. */
#include "x3_boot.h"
#include "x3_debug_tools.h"
#include "x3_scene_report.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef printf

static int failures;

static void check(int condition, const char *what) {
    if (!condition) {
        printf("FAIL: %s\n", what);
        failures++;
    }
}

/* ---- Stand-ins for the game ---- */

int x3_gGameBootMode;

static int game_calls, overlay_loaded, test_calls, font_debug, resident_calls;
static int in_game_at_start, applied_in_game, applied_place, applied_entry;

void x3_logoRequestResidentFiles(void) {
    resident_calls++;
}

int x3_xglCdWaitQueueDrain(int queueId, int waitMode, int reserved) {
    (void)queueId;
    (void)waitMode;
    (void)reserved;
    return 0;
}

void x3_Game(void) {
    game_calls++;
    in_game_at_start = x3_boot_in_game();
    applied_in_game = x3_boot_apply_start_scene(&applied_place, &applied_entry);
}

void x3_xglCdLoadOverlay(int overlay) {
    overlay_loaded = overlay;
}

void x3_xglFontDebugPrintEnable(int enable) {
    font_debug = enable;
}

/* A test program the table links weakly. */
void x3_glowRunScene(void) {
    test_calls++;
}

/* The report's end member, as text. */
static void end_text(char *text, size_t size, unsigned long frames) {
    FILE *file = tmpfile();
    ZreportWriter *writer;
    size_t length;

    if (!file) {
        text[0] = 0;
        return;
    }
    writer = zreport_writer_create(file);
    x3_scene_report_write_end(writer, frames);
    zreport_writer_finish(writer);
    rewind(file);
    length = fread(text, 1, size - 1, file);
    text[length] = 0;
    fclose(file);
}

int main(void) {
    char text[1024];
    const char *const arguments[] = {"x3", "scene=1040,5", "test=GLOW", "end=1,stall=100,settle=5",
                                     "bogus=1", "scene=zz", "debug=1"};

    /* The forms of a place number. */
    check(x3_boot_scene_id("7000") == 7000, "a decimal number");
    check(x3_boot_scene_id("0x1B58") == 7000, "a hexadecimal number");
    check(x3_boot_scene_id("0") == 0, "place zero");
    check(x3_boot_scene_id("9999") == 9999, "four digits");
    check(x3_boot_scene_id("10000") == -1, "five digits");
    check(x3_boot_scene_id("-1") == -1, "a negative number");
    check(x3_boot_scene_id("") == -1, "an empty text");

    /* Without mounted files x3_boot_place_exists checks only the range. */
    check(x3_boot_place_exists(1040) == 1, "valid place number");
    check(x3_boot_place_exists(-1) == 0 && x3_boot_place_exists(10000) == 0, "out-of-range place numbers");

    /* The table of test programs. */
    check(x3_boot_test_index("launcher") == 0, "launcher by name");
    check(x3_boot_test_index("GLOW") == 4, "a test by name");
    check(x3_boot_test_index("16") == 16, "the last slot by number");
    check(x3_boot_test_index("17") == -1, "a slot past the table");
    check(x3_boot_test_index("YajimaTest") == -1, "a name of the other game");

    /* The arguments. */
    check(!x3_run_report_end_asked(), "nothing is asked without the report");
    x3_boot_read_arguments((int)(sizeof(arguments) / sizeof(arguments[0])), arguments);
    check(x3_debug_tools_enabled() && font_debug == 1, "debug=1 switches the debug text on");
    x3_scene_report_enable();
    check(x3_run_report_end_asked(), "end=1 with the report asks for the end");
    check(x3_scene_report_stall_frames() == 100 && x3_scene_report_settle_frames() == 5, "stall and settle are read");

    /* The test program runs once, before the title. */
    check(x3_boot_run_test() == 1 && test_calls == 1, "the test program ran");
    check(x3_boot_run_test() == 0 && test_calls == 1, "the test program runs once");

    /* The session starts in the place with the entry marker. */
    check(x3_boot_run_start_scene() == 1, "the session starts in a place");
    check(resident_calls == 1 && game_calls == 1 && overlay_loaded == 2,
          "resident files, overlay 2 and the play session ran once");
    check(in_game_at_start == 1, "Game runs in the play session");
    check(applied_in_game == 1 && applied_place == 1040 && applied_entry == 5, "the place and the entry marker apply");
    check(!x3_boot_in_game() && x3_boot_session_ends() == 1, "the session's end is counted");
    check(x3_boot_run_start_scene() == 0 && x3_boot_apply_start_scene(&applied_place, &applied_entry) == 0,
          "the place is used once");

    /* minigame=1 / minigame=hakox alias scene=5010; other values are ignored. */
    {
        const char *const mg_bad[] = {"x3", "minigame=nope"};
        const char *const mg_good[] = {"x3", "minigame=hakox"};

        x3_boot_read_arguments(2, mg_bad);
        check(x3_boot_run_start_scene() == 0, "invalid minigame= is ignored");
        x3_boot_read_arguments(2, mg_good);
        check(x3_boot_run_start_scene() == 1, "minigame=hakox starts a session");
        check(applied_place == 5010 && applied_entry == -1, "minigame=hakox targets place 5010");
    }

    /* The end of the event: the first end counts. */
    x3_scene_report_frame(1);
    x3_scene_report_frame(1);
    x3_scene_report_end(X3_SCENE_END_JUMP, 7002, 3);
    x3_scene_report_end(X3_SCENE_END_CONTROL, 0, 0);
    check(!x3_run_report_end_asked(), "an ended run asks for nothing more");
    end_text(text, sizeof(text), 9);
    printf("%s\n", text);
    check(strstr(text, "\"reason\": \"jump\", \"frame\": 2") != 0, "the end is the jump at frame 2");
    check(strstr(text, "\"target\": 7002") != 0 && strstr(text, "\"target_name\": \"7002\"") != 0,
          "the target place is written");
    check(strstr(text, "\"entry_marker\": 3") != 0, "the entry marker is written");
    check(strstr(text, "\"stall_frames\": 100, \"settle_frames\": 5") != 0, "the keys are written");
    printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
