/* The U.M.N. terminal (overlay 2) against the user's converted data, on the game's own threads
 * with the real render step and file service thread, opened by the program's terminal entry
 * (--game-arg terminal=1): a New Game, the main menu as the field opens it, its U.M.N. level,
 * UmnInterface and UmnMain.
 *
 * Before the terminal opens, the script gives the save block the Database plugin and the
 * first Gnosis as met and analysed, as the mail attachment and a battle would. Input is
 * scripted through the input module from the main thread's turn. The script waits for the
 * top window, opens the mail folder, reads the newest mail, goes back to the top window,
 * opens the Database and its Gnosis list, goes back, opens the plugin screen, goes back and
 * leaves the terminal. It checks the screen states, the subject of a mail against the bytes
 * of data\umn\header.lst, the Gnosis record of the Database and the plugin text, that the main
 * program marks the terminal's run (x1_overlay.h), and that the log reported no error.
 *
 * Pictures of the game target are written to PICTURE_FOLDER for looking at. Exit code 77
 * means that the packs or a graphics device are not there and the test was skipped. */
#include "shared.h"
#include "main/control_entry.h"
#include "main/menu_model.h"
#include "main/save_block.h"
#include "main/xgl_mc.h"
#include "main/xgl_pad.h"
#include "main/xgl_thread.h"
#include "ov02/title_hdd_install.h"
#include "ov02/umn_event_text_symbol_check.h"
#include "window_tex_load.h"
#include "x1_boot.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_overlay.h"
#include "x1_saves.h"
#include "x1_sound_hw.h"
#include "x1_text.h"
#include "zohar/zfs.h"
#include "zohar/zi.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <sys/stat.h>
#include "x1_test_data.h"

#undef printf

#define MAIN_PACK X1_TEST_MAIN_PACK
#define RENDER_PACK X1_TEST_RENDER_PACK
#define PICTURE_FOLDER X1_TEST_OUTPUT("terminal-check")

/* The buttons of a gamepad by position, as the platform layer numbers them. */
enum { BUTTON_SOUTH = 0, BUTTON_EAST = 1, BUTTON_UP = 11, BUTTON_DOWN = 12 };
#define BUTTON_CIRCLE BUTTON_EAST
#define BUTTON_CROSS BUTTON_SOUTH
#define GAMEPAD_ID 9

#define ROUND_LIMIT 9000
/* Rounds a screen is left alone before it is looked at. */
#define SETTLE 40

/* UmnWork.tab_state steps of the mail screen (tsk_umn_mail_pas.c). */
#define MAIL_STEP_FOLDER 0x21
#define MAIL_STEP_MENU 0x31
#define MAIL_STEP_READ 0x41
/* The active step of the top window (task_umn_top_win.c) and the Gnosis list of the Database
 * (umn_guno_data_base_get.c). */
#define TOP_STEP_ACTIVE 0x21
#define DB_STEP_LIST 0x21
#define DB_STEP_KEYWORD 0x51

/* The mails of a New Game (PartyDataInit) and the newest of them, which the folder shows first. */
#define NEWEST_MAIL 80
/* The first Gnosis of the Database. */
#define FIRST_GNOSIS 0x22

/* ---- Stand-ins of the test ----
 * The test replaces the menu models (main/menu_model.c) and parts of the main menu. Without
 * the models a stand-in would hand back no memory, which would stop the main menu, and no model, for
 * which the mail screen waits before it shows a mail (the procurator must be on screen). The
 * test gives the work cursors back unchanged and gives every created model a unit that is
 * open at once. */
static MenuModelUnit test_units[8];
static int test_unit_count;
void *x1_MenuModelInit(void *pool) {
    return pool;
}
unsigned char *x1_MenuMapExTextLoad(unsigned char *buffer, int number) {
    (void)number;
    return buffer;
}
unsigned char *x1_MenuBackModelSet(unsigned char *buffer) {
    return buffer;
}
void x1_MenuModelCreate(MenuModelUnit **result, int modelId) {
    MenuModelUnit *unit = &test_units[test_unit_count++ % 8];

    (void)modelId;
    memset(unit, 0, sizeof(*unit));
    unit->active = 1;
    if (result)
        *result = unit;
}

/* Functions of the overlay that the script reads. */
UmnMailHeader *x1_UmnMailHeaderGet(int mail_id);
char *x1_UmnPluginTextGet(unsigned int plugin_id);

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

static ZrContext *context;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

/* The log's errors and warnings while the terminal runs. */
static int log_errors, log_warnings;
static void count_log(void *user, int channel, int level, const char *text) {
    (void)user;
    (void)channel;
    (void)text;
    if (level >= ZLOG_ERROR)
        log_errors++;
    else if (level == ZLOG_WARN)
        log_warnings++;
}

/* ---- Looking at the frame ---- */
static void write_picture(const char *name) {
    static unsigned char rgb[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3];
    char path[256];
    int i;

    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++)
        memcpy(&rgb[i * 3], &pixels[i * 4], 3);
    x1_test_make_output(PICTURE_FOLDER);
    snprintf(path, sizeof(path), PICTURE_FOLDER "/%s.png", name);
    if (stbi_write_png(path, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 3, rgb, ZR_GAME_WIDTH * 3))
        printf("picture: %s\n", path);
}

/* The spread of the color channels over the frame: a picture, not a flat frame. */
static int frame_spread(void) {
    int low = 255, high = 0, i, c;

    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++) {
        for (c = 0; c < 3; c++) {
            int value = pixels[i * 4 + c];
            if (value < low)
                low = value;
            if (value > high)
                high = value;
        }
    }
    return high - low;
}

/* ---- The mail list file, read directly ----
 * Each record: a size word (the bytes after it), the mail id, a 96-byte page header, then the
 * "Subject: " line and the "Sender: " line. A size of 0 ends the file. */
static unsigned char header_list[0x100000];
static int header_list_size;

static int read_header_list(ZfsSystem *files) {
    ZfsFile *file = zfs_open(files, "data\\umn\\header.lst");
    int64_t size;

    if (!file)
        return -1;
    size = zfs_size(file);
    if (size <= 0 || size > (int64_t)sizeof(header_list) || zfs_read(file, 0, header_list, size) != Z_OK) {
        zfs_close(file);
        return -1;
    }
    zfs_close(file);
    header_list_size = (int)size;
    return 0;
}

static unsigned int le32(const unsigned char *p) {
    return (unsigned int)p[0] | (unsigned int)p[1] << 8 | (unsigned int)p[2] << 16 | (unsigned int)p[3] << 24;
}

/* The subject line of a mail in the file, after "Subject: ", or null. */
static const char *file_subject(int mail_id) {
    int offset = 0;

    while (offset + 8 <= header_list_size) {
        unsigned int size = le32(header_list + offset);

        if (size == 0)
            break;
        if ((int)le32(header_list + offset + 4) == mail_id) {
            const char *line = (const char *)header_list + offset + 8 + 96;
            if (strncmp(line, "Subject: ", 9) == 0)
                return line + 9;
            return 0;
        }
        offset += 4 + (int)size;
    }
    return 0;
}

/* The printable characters of a text, without font control codes. */
static void plain_text(const char *text, char *out, int limit) {
    int n = 0;

    while (*text && n < limit - 1) {
        unsigned char c = (unsigned char)*text++;
        if (c >= 0x20 && c < 0x7F)
            out[n++] = (char)c;
    }
    out[n] = 0;
}

/* ---- The script, on the main thread's turn ---- */
static void button(int which, int down) {
    ZpEvent e;
    memset(&e, 0, sizeof(e));
    e.type = ZP_EVENT_GAMEPAD_BUTTON;
    e.a = GAMEPAD_ID;
    e.b = which;
    e.c = down;
    zi_handle_event(&e);
}

#define BUTTON_KINDS 16
static int release_round[BUTTON_KINDS];
static int rounds;

static void press(int which) {
    button(which, 1);
    release_round[which] = rounds + 2;
}

static void release_due(void) {
    int which;

    for (which = 0; which < BUTTON_KINDS; which++) {
        if (release_round[which] != 0 && rounds >= release_round[which]) {
            button(which, 0);
            release_round[which] = 0;
        }
    }
}

enum {
    STEP_START,      /* until the terminal entry runs: then the save block gets its plugins */
    STEP_TOP,        /* the top window, cursor on Mail */
    STEP_MAIL,       /* the folder: open the menu of the newest mail */
    STEP_MAIL_MENU,  /* the mail menu: Read */
    STEP_MAIL_READ,  /* the mail: look, then back to the folder */
    STEP_MAIL_BACK,  /* the folder again: leave the mail screen */
    STEP_TOP_2,      /* the top window: down to the Database */
    STEP_DATABASE,   /* the Database menu: Gnosis */
    STEP_GNOSIS,     /* the Gnosis list: look, then back */
    STEP_KEYWORDS,   /* the keyword browser: look, then back to the top window */
    STEP_TOP_3,      /* the top window: down to the plugin screen */
    STEP_PLUGIN,     /* the plugin list: look, then back */
    STEP_TOP_4,      /* the top window: leave the terminal */
    STEP_DONE
};
static int step, since, seen_top, seen_mail, seen_read, seen_database, seen_keywords, seen_plugin;
/* Rounds the current screen has kept its step, counted by settled. */
static int settled_count;
static int errors_at_open;

static void enter(int next) {
    step = next;
    since = 0;
    settled_count = 0;
}

/* True once the screen of mode has been in its step for SETTLE rounds. */
static int settled(int mode, int tab_state) {
    if (x1_UmnWork.mode == mode && x1_UmnWork.tab_state == tab_state)
        settled_count++;
    else
        settled_count = 0;
    return settled_count == SETTLE;
}

/* On the top window: once it is idle, Down until the cursor is on slot, then Circle. True when
 * the screen of the slot has started. */
static int top_choose(int slot) {
    if (x1_UmnWork.mode != UMN_MODE_TOP_MENU)
        return 1;
    if (x1_UmnWork.tab_state == TOP_STEP_ACTIVE && x1_UmnWork.wait == 0 && x1_UmnWork.direction == 0 &&
        since > SETTLE && since % 20 == 0)
        press(x1_UmnWork.menu_cursor == slot ? BUTTON_CIRCLE : BUTTON_DOWN);
    return 0;
}

static void script(void) {
    UmnMailSaveData *save = x1_UmnMailSaveData();

    since++;
    switch (step) {
    case STEP_START:
        /* The field's opening text holds the player: Circle turns its pages until the field
         * accepts the menu, which the terminal entry then opens. */
        if (!x1_boot_terminal_running() && rounds % 60 == 0 && rounds > 200)
            press(BUTTON_CIRCLE);
        if (x1_boot_terminal_running()) {
            /* The New Game state is set: the Database plugin and one Gnosis met and analysed. */
            save->plugin_unlock_flags |= 0x02;
            save->monster_discovered[0] |= 1;
            save->monster_analysed[0] |= 1;
            errors_at_open = log_errors;
            enter(STEP_TOP);
        }
        break;
    case STEP_TOP:
        if (settled(UMN_MODE_TOP_MENU, TOP_STEP_ACTIVE)) {
            seen_top = 1;
            CHECK(x1_overlay_current() == 2);
            CHECK(x1_overlay_umn_running());
            CHECK(x1_UmnWork.menu_count == 4);
            CHECK(x1_UmnWork.option_ids[0] == 0);              /* EVS: plugin bit 3 not set */
            CHECK(x1_UmnWork.option_ids[1] == UMN_MODE_MAIL);
            CHECK(x1_UmnWork.option_ids[2] == UMN_MODE_DATA_BASE); /* plugin bit 1 */
            CHECK(x1_UmnWork.option_ids[3] == UMN_MODE_PLUGIN);
            CHECK(x1_UmnWork.menu_cursor == 1);
            write_picture("top");
            CHECK(frame_spread() > 64);
            press(BUTTON_CIRCLE);
            enter(STEP_MAIL);
        }
        break;
    case STEP_MAIL:
        if (settled(UMN_MODE_MAIL, MAIL_STEP_FOLDER)) {
            const UmnMailHeader *header = x1_UmnMailHeaderGet(NEWEST_MAIL);
            const char *subject = file_subject(NEWEST_MAIL);
            char shown[0x40], expected[0x40];

            seen_mail = 1;
            write_picture("mail_list");
            CHECK(save->mail_ids[0] == 78 && save->mail_ids[1] == 79 && save->mail_ids[2] == 80 &&
                  save->mail_ids[3] == -1);
            CHECK(subject != 0);
            if (subject) {
                plain_text(header->subject, shown, sizeof(shown));
                plain_text(subject, expected, sizeof(expected));
                printf("mail %d: subject \"%s\"\n", NEWEST_MAIL, shown);
                CHECK(shown[0] != 0 && strcmp(shown, expected) == 0);
            }
            press(BUTTON_CIRCLE);
            enter(STEP_MAIL_MENU);
        }
        break;
    case STEP_MAIL_MENU:
        if (settled(UMN_MODE_MAIL, MAIL_STEP_MENU)) {
            write_picture("mail_menu");
            press(BUTTON_CIRCLE); /* Read */
            enter(STEP_MAIL_READ);
        }
        break;
    case STEP_MAIL_READ:
        if (settled(UMN_MODE_MAIL, MAIL_STEP_READ)) {
            seen_read = 1;
            write_picture("mail_read");
            CHECK(x1_UmnWork.entry == NEWEST_MAIL);
            CHECK(x1_UmnMailDataGet(NEWEST_MAIL)[0] & 0x02); /* read */
            press(BUTTON_CROSS);
            enter(STEP_MAIL_BACK);
        }
        break;
    case STEP_MAIL_BACK:
        /* Cross on the folder leaves the mail screen once its windows have settled. */
        if (since > SETTLE && since % 30 == 0 && x1_UmnWork.mode == UMN_MODE_MAIL &&
            x1_UmnWork.tab_state == MAIL_STEP_FOLDER)
            press(BUTTON_CROSS);
        if (x1_UmnWork.mode == UMN_MODE_TOP_MENU)
            enter(STEP_TOP_2);
        break;
    case STEP_TOP_2:
        if (top_choose(2))
            enter(STEP_DATABASE);
        break;
    case STEP_DATABASE:
        if (settled(UMN_MODE_DATA_BASE, UMN_STEP_ACTIVE)) {
            const UmnGunoRecord *record = &x1_UmnGunoDataBaseTop[0];

            seen_database = 1;
            write_picture("database");
            printf("database: first Gnosis \"%s\", max HP %d\n", record->unit_name, record->max_hp);
            CHECK(record->unit_name[0] != 0 && record->max_hp > 0);
            press(BUTTON_CIRCLE); /* Gnosis */
            enter(STEP_GNOSIS);
        }
        break;
    case STEP_GNOSIS:
        if (settled(UMN_MODE_DATA_BASE, DB_STEP_LIST)) {
            write_picture("gnosis");
            CHECK(x1_UmnWork.count == 1); /* one Gnosis met */
            press(BUTTON_CROSS);
        }
        /* Back on the Database menu: down to Keywords. */
        if (since > SETTLE && x1_UmnWork.mode == UMN_MODE_DATA_BASE && x1_UmnWork.tab_state == UMN_STEP_ACTIVE)
            enter(STEP_KEYWORDS);
        break;
    case STEP_KEYWORDS:
        /* On the Database menu: Down to Keywords (entry 1), then Circle. A Gnosis list that a
         * press opened instead is left with Cross. */
        if (!seen_keywords && since % 20 == 0 && x1_UmnWork.tab_state == UMN_STEP_ACTIVE)
            press(x1_UmnWork.x1_cursor == 1 ? BUTTON_CIRCLE : BUTTON_DOWN);
        if (!seen_keywords && since % 30 == 0 && x1_UmnWork.tab_state == DB_STEP_LIST)
            press(BUTTON_CROSS);
        if (settled(UMN_MODE_DATA_BASE, DB_STEP_KEYWORD)) {
            seen_keywords = 1;
            write_picture("keywords");
            press(BUTTON_CROSS);
        }
        if (seen_keywords && since % 30 == 0 && x1_UmnWork.mode == UMN_MODE_DATA_BASE &&
            x1_UmnWork.tab_state == UMN_STEP_ACTIVE)
            press(BUTTON_CROSS);
        if (x1_UmnWork.mode == UMN_MODE_TOP_MENU)
            enter(STEP_TOP_3);
        break;
    case STEP_TOP_3:
        if (top_choose(3))
            enter(STEP_PLUGIN);
        break;
    case STEP_PLUGIN:
        if (x1_UmnWork.mode == UMN_MODE_PLUGIN && since == 2 * SETTLE) {
            char text[0x80];

            seen_plugin = 1;
            write_picture("plugin");
            plain_text(x1_UmnPluginTextGet(0), text, sizeof(text));
            printf("plugin 0: \"%s\"\n", text);
            CHECK(text[0] != 0);
            press(BUTTON_CROSS);
        }
        if (since > 2 * SETTLE && x1_UmnWork.mode == UMN_MODE_TOP_MENU)
            enter(STEP_TOP_4);
        break;
    case STEP_TOP_4:
        if (settled(UMN_MODE_TOP_MENU, TOP_STEP_ACTIVE))
            press(BUTTON_CROSS);
        if (!x1_boot_terminal_running()) {
            printf("the terminal closed and the main menu returned after %d rounds\n", rounds);
            CHECK(!x1_overlay_umn_running());
            enter(STEP_DONE);
            zrt_coop_request_exit(0);
        }
        break;
    default: break;
    }
}

void x1_session_main_turn(void *user) {
    (void)user;
    rounds++;
    release_due();
    script();
    zi_frame_advance();
    if (rounds >= ROUND_LIMIT) {
        fprintf(stderr, "the script did not finish in %d rounds (step %d, mode %d, tab_state 0x%x)\n", ROUND_LIMIT,
                step, x1_UmnWork.mode, x1_UmnWork.tab_state);
        failures++;
        zrt_coop_request_exit(1);
    }
}

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");
    if (probe)
        fclose(probe);
    return probe != 0;
}

int main(int argc, char **argv) {
    static const char *game_arguments[] = {"x1", "terminal=1", 0};
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZfsSystem *files;
    ZsvStore *store;
    ZaBank *bank;
    ZpEvent added;
    char folder[1024];
    int slot;

    zlog_add_console_sink();
    if (!file_exists(MAIN_PACK) || !file_exists(RENDER_PACK)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
        return 77;
    }
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        return 77;
    }
    zrt_float_mode_enter();
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != Z_OK) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, RENDER_PACK, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    if (zfs_mount_pack(files, X1_PROJECT_PACK, -1, 0) != 0 || x1_text_mount(files, X1_TEXT_LANGUAGE) != 0) {
        printf("cannot read the game text of %s\n", X1_PROJECT_PACK);
        return 1;
    }
    if (read_header_list(files) != 0) {
        printf("cannot read data\\umn\\header.lst\n");
        return 1;
    }
    snprintf(folder, sizeof(folder), "%s/test_x1_terminal_saves", argc > 1 ? argv[1] : ".");
    store = zsv_store_open(folder, "x1", "SLUS-20469", MC_SAVE_SLOT_COUNT);
    if (!store) {
        printf("cannot open a save store in %s\n", folder);
        return 1;
    }
    for (slot = 0; slot < zsv_slot_count(store); slot++)
        zsv_slot_delete(store, slot);
    x1_saves_set_store(store);

    bank = za_bank_create(ZA_SOUND_MEMORY_SIZE, X1_SOUND_HW_VOICES);
    if (!bank || x1_sound_hw_start_with_bank(bank) != 0) {
        printf("cannot start the sound hardware layer\n");
        return 1;
    }

    zi_init();
    memset(&added, 0, sizeof(added));
    added.type = ZP_EVENT_GAMEPAD_ADDED;
    added.a = GAMEPAD_ID;
    zi_handle_event(&added);

    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    x1_overlay_init();
    zrt_clock_set_mode(ZRT_CLOCK_STEP);
    zlog_add_sink(count_log, 0);

    x1_boot_read_arguments(2, game_arguments);
    x1_main(2, (char **)game_arguments);

    CHECK(step == STEP_DONE);
    CHECK(seen_top && seen_mail && seen_read && seen_database && seen_keywords && seen_plugin);
    printf("%d rounds, %u frames, %d errors and %d warnings in the log (%d before the terminal)\n", rounds,
           x1_frame_flips(), log_errors, log_warnings, errors_at_open);
    CHECK(log_errors == errors_at_open);
    printf("%d failures\n", failures);
    x1_saves_set_store(0);
    zsv_store_close(store);
    return failures ? 1 : 0;
}
