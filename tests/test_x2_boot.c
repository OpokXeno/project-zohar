/* The start-up arguments of Episode II (x2_boot.h) and the end of the scene's event for
 * automated runs (end=1, x2_run_report.h): the forms of the place number, the table of test
 * programs, the order in which a session that starts in a place sets the place and the entry
 * key, and the report's end member. The game's own functions are stand-ins that record how they
 * were called. No game data is needed. */
#include "x2_boot.h"
#include "x2_debug_tools.h"
#include "x2_run_report.h"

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

/* The game work block (x2_gameWork, 0x1B30 bytes): loadStage at +0x06, nextMap at +0x14, entryKey
 * at +0x1C. The test reads and writes them by offset. */
unsigned char x2_gameWork[0x2000];

/* The game's link table (x2_gameLinks, game_data.h). x2_boot.c reads resBuffer of it in the functions
 * this test never calls; the Windows linker reports a symbol that only unused functions use, where the
 * GNU linker drops those functions first, so the table needs a definition. All zero: no image loaded. */
unsigned char x2_gameLinks[0x400];

static int work_get(int offset) {
    int value;

    memcpy(&value, x2_gameWork + offset, sizeof(value));
    return value;
}

static void work_set(int offset, int value) {
    memcpy(x2_gameWork + offset, &value, sizeof(value));
}

static int init_calls, game_calls, overlay_loaded, test_calls, font_debug;
static int next_map_at_start, in_game_at_start, applied_in_game;

void x2_TitleGameInit(void) {
    init_calls++;
    memset(x2_gameWork, 0, sizeof(x2_gameWork));
    work_set(0x14, 0);
}

void x2_Game(void) {
    game_calls++;
    in_game_at_start = x2_boot_in_game();
    next_map_at_start = work_get(0x14);
    /* Game calls this right before its place loop. */
    applied_in_game = x2_boot_apply_start_scene();
}

void x2_xglCdLoadOverlay(int overlay) {
    overlay_loaded = overlay;
}

void x2_xglFontDebugPrintEnable(int enable) {
    font_debug = enable;
}

/* A test program the table links weakly. */
void x2_YtachiTest(void) {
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
    x2_scene_report_write_end(writer, frames);
    zreport_writer_finish(writer);
    rewind(file);
    length = fread(text, 1, size - 1, file);
    text[length] = 0;
    fclose(file);
}

int main(void) {
    char text[1024];
    const char *const arguments[] = {"x2",           "scene=cf0210,5", "test=YtachiTest",
                                     "end=1,stall=100,settle=5", "bogus=1", "scene=zz", "debug=1"};

    /* The forms of a place number. */
    check(x2_boot_scene_id("7001") == 7001, "a decimal number");
    check(x2_boot_scene_id("0x1B59") == 7001, "a hexadecimal number");
    check(x2_boot_scene_id("cf7001") == 7001, "a resource script name");
    check(x2_boot_scene_id("cf0210.txt") == 210, "a resource script file name");
    check(x2_boot_scene_id("sc7001.sb") == 7001, "a place script file name");
    check(x2_boot_scene_id("sc7001") == 7001, "a place script name");
    check(x2_boot_scene_id("sc7001.txt") == -1, "a place script with the other extension");
    check(x2_boot_scene_id("10000") == -1, "five digits");
    check(x2_boot_scene_id("-1") == -1, "a negative number");
    check(x2_boot_scene_id("cf") == -1, "a name without digits");
    check(x2_boot_scene_id("") == -1, "an empty text");

    /* The table of test programs. */
    check(x2_boot_test_index("YajimaTest") == 1, "a test by name");
    check(x2_boot_test_index("13") == 13, "the last slot by number");
    check(x2_boot_test_index("14") == -1, "a slot past the table");
    check(x2_boot_test_index("testMenuRun") == 8, "a slot without a program has its name");
    check(x2_boot_test_index("EndouTest") == -1, "a name of the other game");

    /* The arguments. */
    check(!x2_run_report_end_asked(), "nothing is asked without the report");
    x2_boot_read_arguments((int)(sizeof(arguments) / sizeof(arguments[0])), arguments);
    check(x2_debug_tools_enabled() && font_debug == 1, "debug=1 switches the debug text on");
    x2_scene_report_enable();
    check(x2_run_report_end_asked(), "end=1 with the report asks for the end");
    check(x2_scene_report_stall_frames() == 100 && x2_scene_report_settle_frames() == 5, "stall and settle are read");

    /* The test program runs once, before the title. */
    check(x2_boot_run_test() == 1 && test_calls == 1 && overlay_loaded == 1, "the test program ran in its overlay");
    check(x2_boot_run_test() == 0 && test_calls == 1, "the test program runs once");

    /* The session starts in the place with the entry key. */
    check(x2_boot_run_start_scene() == 1, "the session starts in a place");
    check(init_calls == 1 && game_calls == 1, "the new game state and the play session ran once");
    check(in_game_at_start == 1, "Game runs in the play session");
    check(next_map_at_start == 7001, "Game starts with the first place of a new game");
    check(applied_in_game == 1 && work_get(0x14) == 210 && work_get(0x1C) == 5, "the place and the entry key replace it");
    check(!x2_boot_in_game() && x2_boot_session_ends() == 1, "the session's end is counted");
    check(x2_boot_run_start_scene() == 0 && x2_boot_apply_start_scene() == 0, "the place is used once");

    /* The end of the event: the first end counts. */
    x2_scene_report_frame(1);
    x2_scene_report_frame(1);
    x2_scene_report_end(X2_SCENE_END_JUMP, 7002, 3);
    x2_scene_report_end(X2_SCENE_END_CONTROL, 0, 0);
    check(!x2_run_report_end_asked(), "an ended run asks for nothing more");
    end_text(text, sizeof(text), 9);
    printf("%s\n", text);
    check(strstr(text, "\"reason\": \"jump\", \"frame\": 2") != 0, "the end is the jump at frame 2");
    check(strstr(text, "\"target\": 7002") != 0 && strstr(text, "\"target_name\": \"cf7002\"") != 0,
          "the target place is written");
    check(strstr(text, "\"entry_key\": 3") != 0, "the entry key is written");
    check(strstr(text, "\"stall_frames\": 100, \"settle_frames\": 5") != 0, "the keys are written");
    printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
