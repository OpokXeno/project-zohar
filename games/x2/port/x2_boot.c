/* Start-up glue of the port, see x2_boot.h: the game arguments, the map a session starts in, the
 * table of the developers' test programs and the count of play sessions. */
#include "x2_boot.h"

#include "x2_debug_tools.h"
#include "x2_files.h"
#include "x2_run_report.h"
#include "main/game_data.h"
#include "main/xgl_cd.h"
#include "ov02/title_game_init.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The tools' argument readers are weak references: a program that links only part of the game (the
 * tests) does not pull the tools in. Their files are in the port library of the game. */
__attribute__((weak)) int x2_battle_tools_read_argument(const char *argument);
__attribute__((weak)) int x2_battle_tools_read_list(const char *text);
__attribute__((weak)) int x2_effect_probe_read(const char *spec);
__attribute__((weak)) int x2_sound_probe_read(const char *spec);

/* The overlay of the play session (control_entry.c). OVERLAY_TITLE is main/xgl_cd.h's. */
#define OVERLAY_SESSION 1
/* The first place of a new game: the title writes it to gameWork.nextMap, and the synopsis
 * screen skips for it (game_disk_change.c). */
#define PLACE_NEW_GAME 7001
/* Place numbers have four decimal digits (mapSceneScriptLoad writes them into the script name). */
#define PLACE_LIMIT 9999
#define ENTRY_KEY_LIMIT 0x7FFF

static int log_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("x2.boot");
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

/* ---- The developers' test programs ----
 *
 * The launcher table of the original, decoded: the top byte of each word is the overlay and the
 * low 24 bits are the entry. Overlay 99 was a development overlay that the disc does not hold:
 * YajimaTest is in the main executable, so it runs with the overlay that is loaded. The
 * entries are weak references: a program that links only some of the game's libraries (the
 * tests) does not pull the test programs in, and an entry that is not linked is null and
 * reports that it is not present. */
#define TEST_ENTRY __attribute__((weak))
TEST_ENTRY void x2_YajimaTest(void);
TEST_ENTRY void x2_YamamotoTest(void);
TEST_ENTRY void x2_YtachiTest(void);
TEST_ENTRY void x2_YosikawaTest(void);
TEST_ENTRY void x2_ItaiTest(void);
TEST_ENTRY void x2_resetWaitForPad(void);
TEST_ENTRY void x2_ov01Dummy(void);

typedef struct TestProgram {
    unsigned int original_value; /* the word of the launcher table */
    int overlay;                 /* the overlay to load before the call */
    void (*entry)(void);         /* null for a slot without a program in this build */
    const char *name;
    const char *absent_reason; /* for the log when entry is null */
} TestProgram;

#define EMPTY "the slot is empty"
#define OVERLAY_99 "its code is in overlay 99, which is not on the disc"
static const TestProgram test_programs[X2_TEST_COUNT] = {
    {0x00000000, OVERLAY_TITLE, 0, "test slot 0", EMPTY},
    {0x631EDA80, OVERLAY_TITLE, x2_YajimaTest, "YajimaTest", 0},
    {0x01AAAB80, OVERLAY_SESSION, x2_YamamotoTest, "YamamotoTest", 0},
    {0x011EECD8, OVERLAY_SESSION, x2_YtachiTest, "YtachiTest", 0},
    {0x0123C600, OVERLAY_SESSION, x2_YosikawaTest, "YosikawaTest", 0},
    {0x0123CF78, OVERLAY_SESSION, x2_ItaiTest, "ItaiTest", 0},
    {0x01251E30, OVERLAY_SESSION, x2_resetWaitForPad, "resetWaitForPad", 0},
    {0x01AAAD50, OVERLAY_SESSION, x2_ov01Dummy, "ov01Dummy", 0},
    /* testMenuRun first loads overlay 98, which is not on the disc: the original waited for it
     * forever, and its first entry (CFEventTool) has no code in the executable. */
    {0x0123E978, OVERLAY_SESSION, 0, "testMenuRun", "it loads overlay 98, which is not on the disc"},
    {0x00000000, OVERLAY_TITLE, 0, "test slot 9", EMPTY},
    {0x63A81EF0, OVERLAY_TITLE, 0, "test slot 10", OVERLAY_99},
    {0x63A82600, OVERLAY_TITLE, 0, "test slot 11", OVERLAY_99},
    {0x63A828E4, OVERLAY_TITLE, 0, "test slot 12", OVERLAY_99},
    {0x00000000, OVERLAY_TITLE, 0, "test slot 13", EMPTY},
};

/* The slot test= asked for, -1 for none. */
static int test_asked = -1;

int x2_boot_test_index(const char *text) {
    long value;
    int i;

    if (!text || !*text)
        return -1;
    if (read_number(text, 0, X2_TEST_COUNT - 1, &value))
        return (int)value;
    for (i = 0; i < X2_TEST_COUNT; i++) {
        if (strcmp(text, test_programs[i].name) == 0)
            return i;
    }
    return -1;
}

int x2_boot_run_test(void) {
    const TestProgram *test;

    if (test_asked < 0)
        return 0;
    test = &test_programs[test_asked];
    test_asked = -1;
    if (!test->entry) {
        zlog_write(log_channel(), ZLOG_WARN, "%s: not present in this build (%s; launcher word 0x%08x)", test->name,
                   test->absent_reason, test->original_value);
        return 1;
    }
    zlog_write(log_channel(), ZLOG_INFO, "test program %s starts", test->name);
    x2_xglCdLoadOverlay(test->overlay);
    test->entry();
    zlog_write(log_channel(), ZLOG_INFO, "test program %s returned", test->name);
    return 1;
}

/* ---- A session that starts in a chosen map ---- */

static int start_asked;
static int start_pending;
static int start_place;
static int start_entry = -1;

int x2_boot_scene_id(const char *text) {
    long value;
    char *end = 0;

    if (!text || !*text)
        return -1;
    if ((text[0] == 'c' && text[1] == 'f') || (text[0] == 's' && text[1] == 'c')) {
        /* The resource script (cfNNNN.txt) or the place script (scNNNN.sb) of the place. */
        value = strtol(text + 2, &end, 10);
        if (end == text + 2 || value < 0 || value > PLACE_LIMIT)
            return -1;
        if (*end != 0 && strcmp(end, text[0] == 'c' ? ".txt" : ".sb") != 0)
            return -1;
        return (int)value;
    }
    return read_number(text, 0, PLACE_LIMIT, &value) ? (int)value : -1;
}

/* A place is there when the data holds its place script, cf\scNNNN.sb: the file mapSceneScriptLoad reads. A
 * place number that has none leaves the script machine without an image to start, which the original never
 * meets (its places come from its own scripts and tables). */
int x2_boot_place_exists(int place) {
    char path[32];
    ZfsFile *file;

    if (place < 0 || place > PLACE_LIMIT)
        return 0;
    /* Without a file system there is nothing to tell by (a program that links part of the game): the place stands. */
    if (x2_files_system() == 0)
        return 1;
    snprintf(path, sizeof(path), "cf\\sc%04d.sb", place);
    file = zfs_open(x2_files_system(), path);
    if (file == 0)
        return 0;
    zfs_close(file);
    return 1;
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
    place = x2_boot_scene_id(id);
    if (place < 0)
        return 0;
    if (comma && !read_number(comma + 1, -2, ENTRY_KEY_LIMIT, &entry))
        return 0;
    start_asked = start_pending = 1;
    start_place = place;
    start_entry = (int)entry;
    zlog_write(log_channel(), ZLOG_INFO, "the session starts in the place %d, entry key %d", place, (int)entry);
    return 1;
}

int x2_boot_run_start_scene(void) {
    if (!start_asked)
        return 0;
    start_asked = 0;
    if (!x2_boot_place_exists(start_place)) {
        zlog_write(log_channel(), ZLOG_WARN, "the place %d has no place script (cf\\sc%04d.sb): scene= is ignored",
                   start_place, start_place);
        start_pending = 0;
        return 0;
    }
    /* What the title's New Game leaves: the game work cleared, the first place as the next one
     * (it keeps the synopsis screen away) and no save to load. The configuration screen of the
     * New Game is not shown. */
    x2_TitleGameInit();
    x2_gameWork.nextMap = PLACE_NEW_GAME;
    x2_gameWork.loadStage = 0;
    x2_xglCdLoadOverlay(OVERLAY_SESSION);
    x2_boot_run_game();
    return 1;
}

int x2_boot_apply_start_scene(void) {
    if (!start_pending)
        return 0;
    start_pending = 0;
    x2_gameWork.nextMap = start_place;
    x2_gameWork.entryKey = start_entry;
    return 1;
}

/* ---- The play session ---- */

static int in_game;
static unsigned int session_ends;

void x2_boot_run_game(void) {
    in_game = 1;
    x2_Game();
    in_game = 0;
    session_ends++;
}

int x2_boot_in_game(void) {
    return in_game;
}

unsigned int x2_boot_session_ends(void) {
    return session_ends;
}

/* ---- A battle asked by battle= ---- */

static int battle_asked = -1;
static int battle_quit;
static int battle_started;

int x2_boot_battle_pending(void) {
    return battle_asked >= 0 && !battle_started;
}

/* Starts the battle as the game's encounter without a map enemy does (the first branch of the
 * encounter routine of set_motion.c), with the enemy group number set as the original's debug
 * row for it does (choice_menu.c). The field loop sees encounterReaction and enters the battle. */
int x2_boot_battle_script_present(void) {
    uint32_t magic;

    if (x2_gameLinks.resBuffer == 0)
        return 0;
    memcpy(&magic, x2_gameLinks.resBuffer, sizeof(magic));
    return magic == 0x20204253u;
}

void x2_boot_start_battle(void) {
    if (!x2_boot_battle_pending())
        return;
    battle_started = 1;
    if (!x2_boot_encounter(battle_asked))
        zlog_write(log_channel(), ZLOG_WARN, "the place %d has no battle script: battle= is not started",
                   (int)x2_gameWork.mapId);
}

int x2_boot_encounter(int set) {
    /* The battle links the script image the place came with; the original waits for ever on a
     * place without one. */
    if (!x2_boot_battle_script_present())
        return 0;
    x2_gameWork.encounterRecord = -1;
    x2_gameWork.sceneFlags |= 1;
    x2_gameWork.encounterFlags = 0;
    x2_gameWork.encounterTarget = set;
    x2_gameWork.encounterReaction = 0;
    zlog_write(log_channel(), ZLOG_INFO, "the battle with the enemy group %d starts", set);
    return 1;
}

int x2_boot_battle_quit(void) {
    return battle_asked >= 0 && battle_quit;
}

/* Reads SET[,KEY=VALUE...] of battle=: quit=1 ends the program when the battle is over, the other keys
 * are the battle tools' (x2_battle_tools.h). Returns 0 for a text that is not that. */
static int read_battle(const char *text) {
    char copy[256];
    char *comma;
    char *field, *next;
    long value;

    if (strlen(text) >= sizeof(copy))
        return 0;
    strcpy(copy, text);
    comma = strchr(copy, ',');
    if (comma)
        *comma++ = 0;
    if (!read_number(copy, 0, 32767, &value))
        return 0;
    for (field = comma; field; field = next) {
        next = strchr(field, ',');
        if (next)
            *next++ = 0;
        if (strcmp(field, "quit=1") == 0)
            battle_quit = 1;
        else if (strcmp(field, "quit=0") == 0)
            battle_quit = 0;
        else if (!x2_battle_tools_read_argument || !x2_battle_tools_read_argument(field))
            return 0;
    }
    battle_asked = (int)value;
    return 1;
}

/* ---- The arguments ---- */

/* Reads 1[,stall=N,settle=N] of end= (x2_run_report.h). Returns 0 for a text that is not that. */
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
    x2_run_report_end_setup((int)stall, (int)settle);
    zlog_write(log_channel(), ZLOG_INFO, "the program ends when the map's event ends");
    return 1;
}

void x2_boot_read_arguments(int argc, const char *const *argv) {
    int i;

    for (i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (strncmp(arg, "scene=", 6) == 0) {
            if (!read_scene(arg + 6)) {
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is not scene=ID[,ENTRY], ignored", arg);
            }
        } else if (strncmp(arg, "debug=", 6) == 0) {
            if (strcmp(arg + 6, "1") == 0 || strcmp(arg + 6, "0") == 0) {
                x2_debug_tools_set_enabled(arg[6] == '1');
                zlog_write(log_channel(), ZLOG_INFO, "the debug option is %s", arg[6] == '1' ? "on" : "off");
            } else {
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is not debug=1 or debug=0, ignored", arg);
            }
        } else if (strncmp(arg, "test=", 5) == 0) {
            int index = x2_boot_test_index(arg + 5);

            if (index < 0) {
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' names no test program, ignored", arg);
                continue;
            }
            test_asked = index;
            x2_debug_tools_set_enabled(1);
            zlog_write(log_channel(), ZLOG_INFO, "the first title leads to the test program %s (slot %d), debug text on",
                       test_programs[index].name, index);
        } else if (strncmp(arg, "battle=", 7) == 0) {
            if (!read_battle(arg + 7)) {
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is not battle=SET[,KEY=VALUE...], ignored", arg);
            } else {
                zlog_write(log_channel(), ZLOG_INFO, "a battle with the enemy group %d starts when the field gives control",
                           battle_asked);
            }
        } else if (strncmp(arg, "sound=", 6) == 0) {
            if (x2_sound_probe_read)
                x2_sound_probe_read(arg + 6);
        } else if (strncmp(arg, "effect=", 7) == 0) {
            if (x2_effect_probe_read)
                x2_effect_probe_read(arg + 7);
        } else if (x2_battle_tools_read_argument && x2_battle_tools_read_argument(arg)) {
            /* pilot=, turns=, party=, level=, invincible=, ichigeki=, stock=, learn=, quit= */
        } else if (strncmp(arg, "end=", 4) == 0) {
            if (!read_end(arg + 4)) {
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is not end=1[,stall=N,settle=N], ignored",
                           arg);
            }
        } else {
            zlog_write(log_channel(), ZLOG_WARN, "unknown game argument '%s' is ignored", arg);
        }
    }
}
