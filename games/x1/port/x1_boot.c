/* Start-up glue of the port, see x1_boot.h: the destinations of the title screen, the game
 * arguments of a session, the table of the developers' test programs, and the pictures of
 * standalone texture sets. */
#include "x1_boot.h"
#include "x1_debug_tools.h"

#include "x1_files.h"
#include "x1_frame.h"
#include "x1_run_report.h"
#include "zohar/zlog.h"

#include <stdlib.h>
#include <string.h>

static int log_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("x1.boot");
    return channel;
}

/* ---- Where the title screen leads ---- */

/* The play session of main/game.c and the logo movies of ov02/logo.c. */
void x1_Game(void);
void x1_Logo(void);

static const X1TitleDestination destinations[X1_TITLE_SELECT_COUNT] = {
    [X1_TITLE_SELECT_NONE] = {2, 0, "title"},
    [X1_TITLE_SELECT_GAME] = {1, x1_Game, "game"},
    [X1_TITLE_SELECT_LOGO] = {2, x1_Logo, "logo"},
};

/* ---- The developers' test programs ----
 *
 * title_dummy_table of the original, decoded: the top byte of each value is the overlay and
 * the low 24 bits are the entry. Overlays 80 and 99 were development overlays that the disc
 * does not hold. The two programs of overlay 99 whose code is in the main executable
 * (YajimaTest, YtachiTest) run with the overlay that is loaded, because there is no overlay
 * 99 to load. Slots without code keep their place and report when chosen. */
/* The entries are weak references: a program that links only some of the game's libraries
 * (the tests) does not pull the test programs in, and an entry that is not linked is null
 * and reports that it is not present. The program links every library whole. */
#define TEST_ENTRY __attribute__((weak))
TEST_ENTRY void x1_YajimaTest(void);
TEST_ENTRY void x1_YmineTest(void);
TEST_ENTRY void x1_YtachiTest(void);
TEST_ENTRY void x1_TanakaTest(void);
TEST_ENTRY void x1_YamamotoTest(void);
TEST_ENTRY void x1_EndouTest(void);
TEST_ENTRY void x1_KarakamaTest(void);
TEST_ENTRY void x1_MatumotoTest(void);
TEST_ENTRY void x1_YosikawaTest(void);
TEST_ENTRY void x1_ItaiTest(void);
TEST_ENTRY void x1_SimajiriTest(void);
TEST_ENTRY void x1_MatuzawaTest(void);
TEST_ENTRY void x1_NisimoriTest(void);
void x1_xglFontDebugPrintEnable(int enable);

static void test_absent(void);

/* The overlay that the title leaves loaded, for the entries of overlay 99. */
#define TEST_OVERLAY_RESIDENT 2

typedef struct TestProgram {
    unsigned int original_value; /* the word of title_dummy_table */
    X1TitleDestination destination;
} TestProgram;

static const TestProgram test_programs[X1_TITLE_TEST_COUNT] = {
    {0x00000000, {2, test_absent, "test slot 0 (empty)"}},
    {0x63257EC0, {TEST_OVERLAY_RESIDENT, x1_YajimaTest, "YajimaTest"}},
    {0x0AA003F8, {10, x1_YmineTest, "YmineTest"}},
    {0x6325A1C0, {TEST_OVERLAY_RESIDENT, x1_YtachiTest, "YtachiTest"}},
    {0x0BA00070, {11, x1_TanakaTest, "TanakaTest"}},
    {0x01A00000, {1, x1_YamamotoTest, "YamamotoTest"}},
    {0x0226F4D8, {2, x1_EndouTest, "EndouTest"}},
    {0x012BCE98, {1, x1_KarakamaTest, "KarakamaTest"}},
    {0x012CB1A8, {1, x1_MatumotoTest, "MatumotoTest"}},
    {0x012D9100, {1, x1_YosikawaTest, "YosikawaTest"}},
    {0x012DC3F0, {1, x1_ItaiTest, "ItaiTest"}},
    {0x012DD8F8, {1, x1_SimajiriTest, "SimajiriTest"}},
    {0x01A31340, {1, x1_MatuzawaTest, "MatuzawaTest"}},
    {0x0CA00000, {12, x1_NisimoriTest, "NisimoriTest"}},
    {0x50A00000, {2, test_absent, "test slot 14 (overlay 80, not on the disc)"}},
    {0x00000000, {2, test_absent, "test slot 15 (empty)"}},
    {0x63A02090, {2, test_absent, "test slot 16 (overlay 99, not on the disc)"}},
    {0x63A0E228, {2, test_absent, "test slot 17 (overlay 99, not on the disc)"}},
    {0x63A0ABE8, {2, test_absent, "test slot 18 (overlay 99, not on the disc)"}},
    {0x63A039A8, {2, test_absent, "test slot 19 (overlay 99, not on the disc)"}},
    {0x00000000, {2, test_absent, "test slot 20 (empty)"}},
};

/* The slot test= asked for, -1 for none. The slot last given out, for test_absent. */
static int test_asked = -1;
static int test_chosen = -1;

static void test_absent(void) {
    const char *name = test_chosen >= 0 ? test_programs[test_chosen].destination.name : "test slot";

    zlog_write(log_channel(), ZLOG_WARN, "%s: not present in this build (title value 0x%08x)", name,
               test_chosen >= 0 ? test_programs[test_chosen].original_value : 0u);
}

int x1_boot_test_index(const char *text) {
    char *end = 0;
    long value;
    int i;

    if (!text || !*text)
        return -1;
    value = strtol(text, &end, 0);
    if (end != text && *end == 0)
        return value >= 0 && value < X1_TITLE_TEST_COUNT ? (int)value : -1;
    for (i = 0; i < X1_TITLE_TEST_COUNT; i++) {
        if (strcmp(text, test_programs[i].destination.name) == 0)
            return i;
    }
    return -1;
}

int x1_boot_take_test_selection(int *selection) {
    if (test_asked < 0)
        return 0;
    *selection = X1_TITLE_SELECT_TEST + test_asked;
    test_asked = -1;
    return 1;
}

const X1TitleDestination *x1_title_destination(int selection) {
    if (selection >= X1_TITLE_SELECT_TEST && selection < X1_TITLE_SELECT_TEST + X1_TITLE_TEST_COUNT) {
        static X1TitleDestination absent;

        test_chosen = selection - X1_TITLE_SELECT_TEST;
        if (test_programs[test_chosen].destination.entry == 0) {
            absent = test_programs[test_chosen].destination;
            absent.overlay = TEST_OVERLAY_RESIDENT;
            absent.entry = test_absent;
            return &absent;
        }
        return &test_programs[test_chosen].destination;
    }
    if (selection < 0 || selection >= X1_TITLE_SELECT_COUNT)
        return 0;
    return &destinations[selection];
}

/* Reads test=NAME|INDEX. Returns 1 when the argument is test=. */
static int read_test_argument(const char *arg) {
    if (strncmp(arg, "test=", 5) == 0) {
        int index = x1_boot_test_index(arg + 5);

        if (index < 0) {
            zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' names no test program, ignored", arg);
            return 1;
        }
        test_asked = index;
        x1_xglFontDebugPrintEnable(1);
        zlog_write(log_channel(), ZLOG_INFO, "the title leads to the test program %s (slot %d), debug text on",
                   test_programs[index].destination.name, index);
        return 1;
    }
    return 0;
}

/* ---- A session that starts in a chosen scene ---- */

static int start_scene_asked;
static int start_scene_event_id;
static int start_scene_entrance;
static unsigned int session_ends;

/* ---- A session that opens the U.M.N. terminal ---- */

static int terminal_asked;
static int terminal_running;
static int scene_given;

/* ---- A session that starts a minigame (Runtime.minigameExec) ---- */

static int minigame_asked;

/* The field place the terminal entry starts in when no scene is given: ST0210, the first
 * field of the game. */
#define TERMINAL_FIELD "cf0210"

/* ---- A session that starts a battle ---- */

static int battle_asked;
static X1BootBattle battle_wanted;

/* The field place a battle starts from when no scene is given: ST2130, a town of the Kukai
 * Foundation (map MC_KUK13) where the player has control from the first frame of a New Game
 * state. The first field ST0210 opens with a dialogue that holds the field until it is read. */
#define BATTLE_FIELD "cf2130"

/* The battle configuration screen's ranges: think number and monster set 0 to 99 (configThink,
 * configMonsSet), stage 0 to 99 (configMap). cfEncount and cfEvent are bytes of the encounter
 * record. */
#define BATTLE_NUMBER_MAX 99

static int read_number(const char *text, long low, long high, long *value) {
    char *end = 0;

    *value = strtol(text, &end, 0);
    return end != text && *end == 0 && *value >= low && *value <= high;
}

int x1_boot_battle_id(const char *text, int *think, int *set) {
    char *end = 0;
    long a, b;

    if (!text || *text < '0' || *text > '9')
        return 0;
    a = strtol(text, &end, 10);
    if (*end != '.' || end[1] < '0' || end[1] > '9')
        return 0;
    b = strtol(end + 1, &end, 10);
    if (*end != 0 || a > BATTLE_NUMBER_MAX || b > BATTLE_NUMBER_MAX)
        return 0;
    *think = (int)a;
    *set = (int)b;
    return 1;
}

/* Reads THINK.SET[,KEY=VALUE...]. Returns 0 for a text that is not that. */
static int read_battle(const char *text, X1BootBattle *battle) {
    char copy[256];
    char *field, *next;
    long value;

    if (strlen(text) >= sizeof(copy))
        return 0;
    strcpy(copy, text);
    memset(battle, 0, sizeof(*battle));
    battle->map = 1;
    battle->party[0] = battle->party[1] = battle->party[2] = -1;
    next = strchr(copy, ',');
    if (next)
        *next++ = 0;
    if (!x1_boot_battle_id(copy, &battle->think, &battle->set))
        return 0;
    for (field = next; field; field = next) {
        char *equals;

        next = strchr(field, ',');
        if (next)
            *next++ = 0;
        equals = strchr(field, '=');
        if (!equals)
            return 0;
        *equals++ = 0;
        if (strcmp(field, "map") == 0 && read_number(equals, 0, BATTLE_NUMBER_MAX, &value))
            battle->map = (int)value;
        else if (strcmp(field, "encount") == 0 && read_number(equals, 0, 0xFF, &value))
            battle->encount = (int)value;
        else if (strcmp(field, "event") == 0 && read_number(equals, 0, 0xFF, &value))
            battle->event = (int)value;
        else if (strcmp(field, "turns") == 0 && read_number(equals, 0, 100000, &value))
            battle->turns = (int)value;
        else if (strcmp(field, "quit") == 0 && read_number(equals, 0, 1, &value))
            battle->quit = (int)value;
        else if (strcmp(field, "kit") == 0 && read_number(equals, 0, 1, &value))
            battle->kit = (int)value;
        else if (strcmp(field, "pilot") == 0 && read_number(equals, 0, 1, &value))
            battle->pilot = (int)value;
        else if (strcmp(field, "level") == 0 && read_number(equals, 1, 99, &value))
            battle->level = (int)value;
        else if (strcmp(field, "switches") == 0) {
            /* P.E.I: invincible party, invincible enemies, one-hit kills (0 or 1 each). */
            char *part = equals;
            int slot;

            for (slot = 0; slot < 3; slot++) {
                if ((part[0] != '0' && part[0] != '1') || (slot < 2 ? part[1] != '.' : part[1] != 0))
                    return 0;
                battle->switches[slot] = part[0] - '0';
                part += 2;
            }
        } else if (strcmp(field, "party") == 0) {
            /* The configuration screen's player rows take the party ids 0 to 31 (configPlayer). */
            char *part = equals;
            int slot;

            for (slot = 0; slot < 3; slot++) {
                char *end = 0;

                value = strtol(part, &end, 10);
                if (end == part || value < 0 || value > 31 || (*end != 0 && *end != '.'))
                    return 0;
                battle->party[slot] = (int)value;
                if (*end == 0)
                    break;
                part = end + 1;
            }
            if (slot == 3)
                return 0;
        } else
            return 0;
    }
    return 1;
}

/* The effect probe's specification (effect=), empty when none was given. */
static char effect_probe_spec[32768];

const char *x1_boot_effect_probe_spec(void) {
    return effect_probe_spec[0] != 0 ? effect_probe_spec : 0;
}

int x1_boot_battle_pending(void) {
    return battle_asked;
}

int x1_boot_take_battle(X1BootBattle *battle) {
    if (!battle_asked)
        return 0;
    battle_asked = 0;
    *battle = battle_wanted;
    return 1;
}

int x1_boot_scene_event_id(const char *text) {
    char *end = 0;
    long value;
    int base = 0;

    if (!text || !*text)
        return -1;
    if ((text[0] == 'c' || text[0] == 'C') && (text[1] == 'f' || text[1] == 'F'))
        base = 0;
    else if ((text[0] == 'e' || text[0] == 'E') && (text[1] == 'v' || text[1] == 'V'))
        base = 0x10000000;
    else {
        value = strtol(text, &end, 0);
        return (end != text && *end == 0 && value >= 0 && value <= 0x7FFFFFFFL) ? (int)value : -1;
    }
    /* The resource script's name holds the last four decimal digits of the id (RES_getScenePath). */
    value = strtol(text + 2, &end, 10);
    if (end == text + 2 || (*end != 0 && strcmp(end, ".txt") != 0) || value < 0 || value > 9999)
        return -1;
    return base + (int)value;
}

/* Reads 1[,stall=N,settle=N] of end= (x1_run_report.h). Returns 0 for a text that is not that. */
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
    x1_run_report_end_setup((int)stall, (int)settle);
    zlog_write(log_channel(), ZLOG_INFO, "the program ends when the scene's event ends");
    return 1;
}

void x1_boot_read_arguments(int argc, const char *const *argv) {
    int i;

    for (i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (strncmp(arg, "scene=", 6) == 0) {
            char id[64];
            const char *comma = strchr(arg + 6, ',');
            size_t length = comma ? (size_t)(comma - (arg + 6)) : strlen(arg + 6);
            int event_id;
            long entrance = 0;
            int entrance_valid = 1;

            if (length >= sizeof(id))
                length = sizeof(id) - 1;
            memcpy(id, arg + 6, length);
            id[length] = 0;
            event_id = x1_boot_scene_event_id(id);
            if (comma) {
                char *end = 0;
                entrance = strtol(comma + 1, &end, 0);
                /* -1 is the entrance the original's debug menu passes with "Run CF". */
                if (end == comma + 1 || *end != 0 || entrance < -1 || entrance > 0x7FFF)
                    entrance_valid = 0;
            }
            if (event_id < 0 || !entrance_valid) {
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is not scene=ID[,ENTRANCE], ignored", arg);
                continue;
            }
            start_scene_asked = 1;
            scene_given = 1;
            start_scene_event_id = event_id;
            start_scene_entrance = (int)entrance;
            zlog_write(log_channel(), ZLOG_INFO, "the session starts in the scene 0x%08x, entrance %d", event_id,
                       (int)entrance);
        } else if (strncmp(arg, "minigame=", 9) == 0) {
            if (strcmp(arg + 9, "12") == 0 || strcmp(arg + 9, "13") == 0 || strcmp(arg + 9, "14") == 0) {
                minigame_asked = atoi(arg + 9);
                zlog_write(log_channel(), ZLOG_INFO, "the session starts the minigame %d", minigame_asked);
            } else {
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is not minigame=12, 13 or 14, ignored", arg);
            }
        } else if (strncmp(arg, "battle=", 7) == 0) {
            if (!read_battle(arg + 7, &battle_wanted)) {
                zlog_write(log_channel(), ZLOG_WARN,
                           "the game argument '%s' is not battle=THINK.SET[,map=N,encount=N,event=N,party=A.B.C,"
                           "turns=N,quit=1,switches=P.E.I,kit=1,level=N,pilot=1], ignored",
                           arg);
                continue;
            }
            battle_asked = 1;
        } else if (strncmp(arg, "terminal=", 9) == 0) {
            if (strcmp(arg + 9, "1") == 0) {
                terminal_asked = 1;
            } else if (strcmp(arg + 9, "0") != 0) {
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is not terminal=1, ignored", arg);
            }
        } else if (strncmp(arg, "debug=", 6) == 0) {
            if (strcmp(arg + 6, "1") == 0 || strcmp(arg + 6, "0") == 0) {
                x1_debug_tools_set_enabled(arg[6] == '1');
                zlog_write(log_channel(), ZLOG_INFO, "the debug option is %s", arg[6] == '1' ? "on" : "off");
            } else {
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is not debug=1, ignored", arg);
            }
        } else if (strncmp(arg, "sound=", 6) == 0) {
            x1_boot_read_sound_probe(arg + 6);
        } else if (strncmp(arg, "effect=", 7) == 0) {
            if (arg[7] == 0 || strlen(arg + 7) >= sizeof(effect_probe_spec)) {
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is empty or too long, ignored", arg);
                continue;
            }
            strcpy(effect_probe_spec, arg + 7);
        } else if (strncmp(arg, "end=", 4) == 0) {
            if (!read_end(arg + 4)) {
                zlog_write(log_channel(), ZLOG_WARN, "the game argument '%s' is not end=1[,stall=N,settle=N], ignored",
                           arg);
                continue;
            }
        } else if (read_test_argument(arg)) {
        } else {
            zlog_write(log_channel(), ZLOG_WARN, "unknown game argument '%s' is ignored", arg);
        }
    }
    if ((terminal_asked || battle_asked) && !scene_given) {
        start_scene_asked = 1;
        start_scene_event_id = x1_boot_scene_event_id(battle_asked ? BATTLE_FIELD : TERMINAL_FIELD);
        start_scene_entrance = 0;
    }
    if (battle_asked)
        zlog_write(log_channel(), ZLOG_INFO, "the session starts the battle %d.%d from the scene 0x%08x",
                   battle_wanted.think, battle_wanted.set, start_scene_event_id);
    if (terminal_asked) {
        zlog_write(log_channel(), ZLOG_INFO, "the session opens the U.M.N. terminal in the scene 0x%08x",
                   start_scene_event_id);
    }
}

int x1_boot_take_start_scene(int *event_id, int *entrance) {
    if (!start_scene_asked)
        return 0;
    start_scene_asked = 0;
    *event_id = start_scene_event_id;
    *entrance = start_scene_entrance;
    return 1;
}

int x1_boot_take_minigame(void) {
    int number = minigame_asked;

    minigame_asked = 0;
    return number;
}

int x1_boot_terminal_pending(void) {
    return terminal_asked;
}

int x1_boot_terminal_menu_due(void) {
    if (!terminal_asked)
        return 0;
    terminal_asked = 0;
    terminal_running = 1;
    return 1;
}

void x1_boot_terminal_set_running(int running) {
    terminal_running = running != 0;
}

int x1_boot_terminal_running(void) {
    return terminal_running;
}

void x1_boot_note_session_end(void) {
    session_ends++;
}

unsigned int x1_boot_session_ends(void) {
    return session_ends;
}

/* ---- Texture set twins ---- */

/* The twin's layout, as games/x1/convert/x1_texture_twin.h documents it. */
#define TWIN_MAGIC 0x3158545Au /* "ZTX1" */
#define TWIN_VERSION 1u
#define TWIN_HEADER_SIZE 32u
#define TWIN_RECORD_SIZE 48u
#define TWIN_FORMAT_RGBA 3u
#define TWIN_PATH_PREFIX "twin:"
#define TWIN_KEY_SIZE 16

typedef struct TextureSetImage {
    int width, height;
    unsigned int base_block, buffer_width, pixel_format, palette_block;
    const unsigned char *rgba;
    ZrImage *image;
    ZrContext *context; /* the context the image belongs to */
} TextureSetImage;

struct X1TextureSet {
    const unsigned char *data; /* from zfs_twin_open */
    ZfsSystem *files;          /* where data must be released */
    unsigned int count;
    TextureSetImage images[];
};

static unsigned int get_u16(const unsigned char *p) {
    return p[0] | (unsigned int)p[1] << 8;
}
static unsigned int get_u32(const unsigned char *p) {
    return p[0] | (unsigned int)p[1] << 8 | (unsigned int)p[2] << 16 | (unsigned int)p[3] << 24;
}

X1TextureSet *x1_texture_set_open(const char *game_path) {
    ZfsSystem *files = x1_files_system();
    ZfsFile *file;
    X1TextureSet *set;
    char name[160];
    unsigned char key[TWIN_KEY_SIZE];
    const void *data = 0;
    const unsigned char *bytes;
    size_t size = 0;
    unsigned int count, i;
    int result;

    if (!files)
        return 0;
    snprintf(name, sizeof(name), TWIN_PATH_PREFIX "%s", game_path);
    file = zfs_open(files, name);
    if (!file) {
        zlog_write(log_channel(), ZLOG_ERROR, "no entry '%s': the render pack is missing or older than the game", name);
        return 0;
    }
    result = zfs_size(file) == TWIN_KEY_SIZE ? zfs_read(file, 0, key, TWIN_KEY_SIZE) : Z_ERROR_FORMAT;
    zfs_close(file);
    if (result == Z_OK)
        result = zfs_twin_open(files, key, &data, &size);
    if (result != Z_OK) {
        zlog_write(log_channel(), ZLOG_ERROR, "the twin of '%s' cannot be read (%d)", game_path, result);
        return 0;
    }
    bytes = data;
    count = size >= TWIN_HEADER_SIZE ? get_u32(bytes + 28) : 0;
    if (size < TWIN_HEADER_SIZE || get_u32(bytes) != TWIN_MAGIC || get_u32(bytes + 4) != TWIN_VERSION ||
        get_u32(bytes + 24) != size || count > (size - TWIN_HEADER_SIZE) / TWIN_RECORD_SIZE) {
        zlog_write(log_channel(), ZLOG_ERROR, "the twin of '%s' is not a texture set twin of version %u", game_path,
                   TWIN_VERSION);
        zfs_twin_release(files, data);
        return 0;
    }
    set = calloc(1, sizeof(*set) + count * sizeof(set->images[0]));
    if (!set) {
        zfs_twin_release(files, data);
        return 0;
    }
    set->data = bytes;
    set->files = files;
    set->count = count;
    for (i = 0; i < count; i++) {
        const unsigned char *record = bytes + TWIN_HEADER_SIZE + (size_t)i * TWIN_RECORD_SIZE;
        TextureSetImage *image = &set->images[i];
        size_t offset = get_u32(record + 16);
        size_t pixel_bytes;

        image->width = (int)get_u16(record);
        image->height = (int)get_u16(record + 2);
        image->base_block = get_u32(record + 32);
        image->buffer_width = get_u16(record + 36);
        image->pixel_format = get_u16(record + 38);
        image->palette_block = get_u32(record + 44);
        pixel_bytes = (size_t)image->width * (size_t)image->height * 4;
        if (get_u32(record + 4) != TWIN_FORMAT_RGBA || get_u32(record + 20) != 0 || pixel_bytes == 0 || offset > size ||
            size - offset < pixel_bytes) {
            zlog_write(log_channel(), ZLOG_ERROR, "the twin of '%s' has an image that does not fit its data",
                       game_path);
            zfs_twin_release(files, data);
            free(set);
            return 0;
        }
        image->rgba = bytes + offset;
    }
    return set;
}

int x1_texture_set_count(const X1TextureSet *set) {
    return set ? (int)set->count : 0;
}

/* The first image with these window values, the palette included when match_palette is set. */
static ZrImage *texture_set_find(X1TextureSet *set, unsigned int base_block, unsigned int buffer_width,
                                 unsigned int pixel_format, int match_palette, unsigned int palette_block, int *width,
                                 int *height) {
    const ZGameRunArgs *session = x1_frame_session();
    unsigned int i;

    if (!set || !session || !session->render)
        return 0;
    for (i = 0; i < set->count; i++) {
        TextureSetImage *image = &set->images[i];
        if (image->base_block != base_block || image->buffer_width != buffer_width ||
            image->pixel_format != pixel_format || (match_palette && image->palette_block != palette_block))
            continue;
        /* An image of a context that was destroyed went with it. */
        if (image->image && image->context != session->render)
            image->image = 0;
        if (!image->image) {
            image->image = zr_image_create(session->render, image->width, image->height);
            if (!image->image)
                return 0;
            image->context = session->render;
            zr_image_update(image->image, image->rgba);
        }
        if (width)
            *width = image->width;
        if (height)
            *height = image->height;
        return image->image;
    }
    return 0;
}

ZrImage *x1_texture_set_image(X1TextureSet *set, unsigned int base_block, unsigned int buffer_width,
                              unsigned int pixel_format, int *width, int *height) {
    return texture_set_find(set, base_block, buffer_width, pixel_format, 0, 0, width, height);
}

ZrImage *x1_texture_set_image_palette(X1TextureSet *set, unsigned int base_block, unsigned int buffer_width,
                                      unsigned int pixel_format, unsigned int palette_block, int *width, int *height) {
    return texture_set_find(set, base_block, buffer_width, pixel_format, 1, palette_block, width, height);
}

void x1_texture_set_close(X1TextureSet *set) {
    const ZGameRunArgs *session = x1_frame_session();
    unsigned int i;

    if (!set)
        return;
    for (i = 0; i < set->count; i++)
        if (set->images[i].image && session && set->images[i].context == session->render)
            zr_image_destroy(set->images[i].image);
    zfs_twin_release(set->files, set->data);
    free(set);
}
