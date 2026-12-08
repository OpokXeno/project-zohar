/* Start-up glue of the port, see x3_boot.h: the game arguments, the place a session starts in,
 * the table of the developers' test programs and the count of play sessions. */
#include "x3_boot.h"
#include "x3_scene_report.h"

#include "main/messageRuntime.h"
#include "main/xglCdReadQueue.h"
#include "main/xgl_cd.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The readers and switches of other port files are weak references: a program that links only
 * part of the game (the tests) does not pull them in. */
__attribute__((weak)) ZfsSystem *x3_files_system(void);
__attribute__((weak)) int x3_sound_probe_read(const char *spec);
__attribute__((weak)) void x3_debug_tools_set_enabled(int enabled);
__attribute__((weak)) int x3_battle_tools_read_battle(const char *text);
__attribute__((weak)) int x3_battle_tools_read_argument(const char *argument);
__attribute__((weak)) int x3_effect_probe_read(const char *spec);
/* The request of the files that stay in memory, which the logos make (ov01/logo.c). */
__attribute__((weak)) void x3_logoRequestResidentFiles(void);

void x3_Game(void);

/* Place numbers have four decimal digits. */
#define PLACE_LIMIT 9999
#define ENTRY_KEY_LIMIT 0x7FFF

static int log_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("x3.boot");
    return channel;
}

static int read_number(const char *text, long low, long high, long *value) {
    char *end = 0;
    long number;

    if (!text || !*text)
        return 0;
    number = strtol(text, &end, 0);
    if (end == text || *end != 0 || number < low || number > high)
        return 0;
    *value = number;
    return 1;
}

static void debug_text_set(int enabled) {
    if (x3_debug_tools_set_enabled)
        x3_debug_tools_set_enabled(enabled);
    else
        zlog_write(log_channel(), ZLOG_WARN, "the debug text cannot be switched in this build");
}

/* ---- The developers' test programs ----
 *
 * The launcher of the original and its sixteen rows, all in the main executable. The entries are
 * weak references: a program that links only some of the game's libraries (the tests) does not
 * pull the test programs in, and an entry that is not linked is null and reports that it is not
 * present. Two rows of the original run empty functions (BRAVE STORY, MODEL VIEWER). */
#define TEST_ENTRY __attribute__((weak))
TEST_ENTRY void x3_debugTestMenuMain(void);
TEST_ENTRY void x3_eventViewerFileMenu(void);
TEST_ENTRY void x3_movieListScreen(void);
TEST_ENTRY void x3_motionViewerMenuRun(void);
TEST_ENTRY void x3_glowRunScene(void);
TEST_ENTRY void x3_tiWaterSceneLoop(void);
TEST_ENTRY void x3_blendTestMain(void);
TEST_ENTRY void x3_cullingTestMain(void);
TEST_ENTRY void x3_blendNoopStop(void);
TEST_ENTRY void x3_XstAnimTestMain(void);
TEST_ENTRY void x3_scisTestRun(void);
TEST_ENTRY void x3_narrEvCatPictureTest(void);
TEST_ENTRY void x3_gtestAmuroScene(void);
TEST_ENTRY void x3_gtestAmuroTwoScene(void);
TEST_ENTRY void x3_gtestGundamScene(void);
TEST_ENTRY void x3_motionViewerNoOp(void);
TEST_ENTRY void x3_cflLightTestMainLoop(void);

typedef struct TestProgram {
    void (*entry)(void); /* null for a program not in this build */
    const char *name;
} TestProgram;

static const TestProgram test_programs[X3_TEST_COUNT] = {
    {x3_debugTestMenuMain, "launcher"},       {x3_eventViewerFileMenu, "EVENT VIEWER"},
    {x3_movieListScreen, "MOVIE VIEWER"},     {x3_motionViewerMenuRun, "MOTION VIEWER"},
    {x3_glowRunScene, "GLOW"},                {x3_tiWaterSceneLoop, "WATER"},
    {x3_blendTestMain, "BLEND"},              {x3_cullingTestMain, "CULLING"},
    {x3_blendNoopStop, "BRAVE STORY"},        {x3_XstAnimTestMain, "XST ANIM"},
    {x3_scisTestRun, "SCIS"},                 {x3_narrEvCatPictureTest, "NARR"},
    {x3_gtestAmuroScene, "AMURO"},            {x3_gtestAmuroTwoScene, "AMURO 2"},
    {x3_gtestGundamScene, "GUNDAM"},          {x3_motionViewerNoOp, "MODEL VIEWER"},
    {x3_cflLightTestMainLoop, "CF LIGHT"},
};

/* The slot test= asked for, -1 for none. */
static int test_asked = -1;

int x3_boot_test_index(const char *text) {
    long value;
    int i;

    if (!text || !*text)
        return -1;
    if (read_number(text, 0, X3_TEST_COUNT - 1, &value))
        return (int)value;
    for (i = 0; i < X3_TEST_COUNT; i++) {
        if (strcmp(text, test_programs[i].name) == 0)
            return i;
    }
    return -1;
}

int x3_boot_run_test(void) {
    const TestProgram *test;

    if (test_asked < 0)
        return 0;
    test = &test_programs[test_asked];
    test_asked = -1;
    if (!test->entry) {
        zlog_write(log_channel(), ZLOG_WARN, "%s: not present in this build", test->name);
        return 1;
    }
    zlog_write(log_channel(), ZLOG_INFO, "test program %s starts", test->name);
    test->entry();
    zlog_write(log_channel(), ZLOG_INFO, "test program %s returned", test->name);
    return 1;
}

/* ---- A session that starts in a chosen place ---- */

static int start_asked;
static int start_pending;
static int start_place;
static int start_entry = -1;

int x3_boot_scene_id(const char *text) {
    long value;

    return read_number(text, 0, PLACE_LIMIT, &value) ? (int)value : -1;
}

/* Reads ID[,ENTRY] of scene=. Returns 0 for a text that is not that. */
static int read_scene(const char *text) {
    char id[64];
    const char *comma = strchr(text, ',');
    size_t length = comma ? (size_t)(comma - text) : strlen(text);
    int place;
    long entry = -1;

    if (length >= sizeof(id))
        return 0;
    memcpy(id, text, length);
    id[length] = 0;
    place = x3_boot_scene_id(id);
    if (place < 0)
        return 0;
    if (comma && !read_number(comma + 1, -2, ENTRY_KEY_LIMIT, &entry))
        return 0;
    start_asked = 1;
    start_place = place;
    start_entry = (int)entry;
    return 1;
}

int x3_boot_place_exists(int place) {
    ZfsSystem *files;
    ZfsFile *file;
    char path[32];

    if (place < 0 || place > PLACE_LIMIT)
        return 0;
    if (!x3_files_system)
        return 1;
    files = x3_files_system();
    if (!files)
        return 1;
    snprintf(path, sizeof(path), "cf\\%04d.t", place);
    file = zfs_open(files, path);
    if (!file)
        return 0;
    zfs_close(file);
    return 1;
}

int x3_boot_run_start_scene(void) {
    if (!start_asked)
        return 0;
    start_asked = 0;
    if (!x3_boot_place_exists(start_place)) {
        zlog_write(log_channel(), ZLOG_ERROR, "scene=%d has no resource list cf\\%04d.t in the game files", start_place,
                   start_place);
        return 0;
    }
    start_pending = 1;
    /* What the title's New Game leaves: the boot mode of a new game, which starts the session in
     * x3_gameStartDefaultMap. The screen that looks for a save of Episode II is not shown. */
    x3_gGameBootMode = 0;
    /* The logos read the files that stay in memory behind their pictures: without them the read is made here. */
    if (x3_logoRequestResidentFiles) {
        x3_logoRequestResidentFiles();
        x3_xglCdWaitQueueDrain(3, 1, 0);
    }
    x3_xglCdLoadOverlay(OVERLAY_BATTLE);
    zlog_write(log_channel(), ZLOG_INFO, "the session starts in the place %d, entry key %d", start_place, start_entry);
    x3_boot_run_game();
    return 1;
}

int x3_boot_apply_start_scene(int *place, int *entry) {
    if (!start_pending)
        return 0;
    start_pending = 0;
    *place = start_place;
    *entry = start_entry;
    return 1;
}

/* ---- The play session ---- */

static int in_game;
static unsigned int session_ends;

void x3_boot_run_game(void) {
    in_game = 1;
    x3_Game();
    in_game = 0;
    session_ends++;
}

int x3_boot_in_game(void) {
    return in_game;
}

unsigned int x3_boot_session_ends(void) {
    return session_ends;
}

/* ---- The arguments ---- */

/* Reads 1[,stall=N,settle=N] of end= (x3_run_report.h). Returns 0 for a text that is not that. */
static int read_end(const char *text) {
    char copy[96];
    char *field, *next;
    long value, stall = 0, settle = -1;

    if (strlen(text) >= sizeof(copy))
        return 0;
    strcpy(copy, text);
    next = strchr(copy, ',');
    if (next)
        *next++ = 0;
    if (strcmp(copy, "1") != 0)
        return strcmp(copy, "0") == 0 && next == 0;
    for (field = next; field; field = next) {
        char *equals;

        next = strchr(field, ',');
        if (next)
            *next++ = 0;
        equals = strchr(field, '=');
        if (!equals)
            return 0;
        *equals++ = 0;
        if (strcmp(field, "stall") == 0 && read_number(equals, 1, 10000000, &value))
            stall = value;
        else if (strcmp(field, "settle") == 0 && read_number(equals, 0, 100000, &value))
            settle = value;
        else
            return 0;
    }
    x3_run_report_end_setup((int)stall, (int)settle);
    zlog_write(log_channel(), ZLOG_INFO, "the program ends when the map's event ends");
    return 1;
}

void x3_boot_read_arguments(int argc, const char *const *argv) {
    int i;

    for (i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (strncmp(arg, "scene=", 6) == 0) {
            if (!read_scene(arg + 6))
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is not scene=ID[,ENTRY], ignored", arg);
        } else if (strncmp(arg, "minigame=", 9) == 0) {
            if (strcmp(arg + 9, "1") == 0 || strcmp(arg + 9, "hakox") == 0) {
                read_scene("5010");
            } else {
                zlog_write(log_channel(), ZLOG_WARN,
                           "the game argument '%s' is not minigame=1 or minigame=hakox, ignored", arg);
            }
        } else if (strncmp(arg, "debug=", 6) == 0) {
            if (strcmp(arg + 6, "1") == 0 || strcmp(arg + 6, "0") == 0) {
                debug_text_set(arg[6] == '1');
                zlog_write(log_channel(), ZLOG_INFO, "the debug option is %s", arg[6] == '1' ? "on" : "off");
            } else {
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is not debug=1 or debug=0, ignored", arg);
            }
        } else if (strncmp(arg, "test=", 5) == 0) {
            int index = x3_boot_test_index(arg + 5);

            if (index < 0) {
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' names no test program, ignored", arg);
                continue;
            }
            test_asked = index;
            debug_text_set(1);
            zlog_write(log_channel(), ZLOG_INFO, "the first title leads to the test program %s (slot %d), debug text on",
                       test_programs[index].name, index);
        } else if (strncmp(arg, "sound=", 6) == 0) {
            if (x3_sound_probe_read)
                x3_sound_probe_read(arg + 6);
            else
                zlog_write(log_channel(), ZLOG_WARN, "the sound probe is not in this build: '%s' is ignored", arg);
        } else if (strncmp(arg, "end=", 4) == 0) {
            if (!read_end(arg + 4)) {
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is not end=1[,stall=N,settle=N], ignored",
                           arg);
            }
        } else if (strncmp(arg, "battle=", 7) == 0) {
            if (!x3_battle_tools_read_battle || !x3_battle_tools_read_battle(arg + 7))
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is not battle=N[,KEY=VALUE...], ignored",
                           arg);
        } else if (strncmp(arg, "effect=", 7) == 0) {
            if (!x3_effect_probe_read || !x3_effect_probe_read(arg + 7))
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is not effect=LIST[,KEY=VALUE...], ignored",
                           arg);
        } else if (x3_battle_tools_read_argument && x3_battle_tools_read_argument(arg)) {
            /* pilot=, turns=, invincible=, ichigeki=, defeat=, stock=, quit= (x3_battle_tools.h) */
        } else {
            zlog_write(log_channel(), ZLOG_WARN, "unknown game argument '%s' is ignored", arg);
        }
    }
}
