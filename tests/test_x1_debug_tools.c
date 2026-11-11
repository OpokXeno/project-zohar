/* The original's debug tools against the user's converted data, on the game's own threads with
 * the real render step, opened the way the port opens them (x1_debug_tools.h): a session in
 * the field cf0210 with the debug option (--game-arg scene=cf0210 --game-arg debug=1).
 *
 * Input is scripted through the input module from the main thread's turn. The script waits
 * for the field, opens the debug menu with SELECT (game mode 8), moves its cursor, changes
 * its page with R1, toggles the snap credit flag on the flag page and leaves with SELECT. It
 * then opens the script debug menu with R3, chooses Tool (game mode 7, the event tools of
 * main/db_light_write.c), changes the cursor mode with Circle and Up and leaves with START.
 * It opens the script debug menu again, chooses Light, edits the colour of the first light
 * with Right and leaves the editor with Cross. It opens ScriptExec (the file dialog of the
 * developers' script folder, empty on the disc) and closes it with Cross, MemoryInfo and Wind
 * and closes them with Cross (Wind on the second pad, which it reads), then asks the debug
 * menu's Change leader row for a leader number without data, which the row refuses. It checks the game mode, the pages and the cursors, the
 * light record of the studio, the leader, and the battle switches of overlay 1, which stay off.
 *
 * Pictures of the game target are written to PICTURE_FOLDER for looking at. Exit code 77
 * means that the packs or a graphics device are not there and the test was skipped. */
#include "shared.h"
#include "main/control_entry.h"
#include "main/db_light_write.h"
#include "main/game.h"
#include "main/game_debug_menu.h"
#include "main/game_loop_state.h"
#include "main/karakama_test.h"
#include "main/party.h"
#include "main/twsys_init.h"
#include "main/xgl_light.h"
#include "main/xgl_mc.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "x1_boot.h"
#include "x1_debug_tools.h"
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
#define PICTURE_FOLDER X1_TEST_OUTPUT("debug-tools-check")

/* The buttons of a gamepad by position, as the platform layer numbers them. */
enum {
    BUTTON_CROSS = 0,
    BUTTON_CIRCLE = 1,
    BUTTON_SELECT = 4,
    BUTTON_START = 6,
    BUTTON_R3 = 8,
    BUTTON_L1 = 9,
    BUTTON_R1 = 10,
    BUTTON_UP = 11,
    BUTTON_DOWN = 12,
    BUTTON_RIGHT = 14
};
#define GAMEPAD_ID 9
/* The second controller: the wind editor reads its Cross from the second pad. */
#define GAMEPAD_ID_2 10

#define ROUND_LIMIT 8000

/* The game modes of the debug tools (GameLoopState.kind). */
#define MODE_FIELD GAME_MODE_CF_MAIN
#define MODE_EVENT_TOOLS GAME_MODE_EVT_TOOLS
#define MODE_DEBUG_MENU GAME_MODE_DEBUG_MENU

/* The battle switches of overlay 1 (ov01/debug_entry.c). */
int x1_plMutekiGet(void);
int x1_enMutekiGet(void);
int x1_plIchigekiGet(void);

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

static int log_errors;
static void count_log(void *user, int channel, int level, const char *text) {
    (void)user;
    (void)channel;
    (void)text;
    if (level >= ZLOG_ERROR)
        log_errors++;
}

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

/* ---- The script, on the main thread's turn ---- */
static void button_of(int device, int which, int down) {
    ZpEvent e;
    memset(&e, 0, sizeof(e));
    e.type = ZP_EVENT_GAMEPAD_BUTTON;
    e.a = device;
    e.b = which;
    e.c = down;
    zi_handle_event(&e);
}

static void button(int which, int down) {
    button_of(GAMEPAD_ID, which, down);
}

#define BUTTON_KINDS 16
static int release_round[BUTTON_KINDS];
static int rounds;

/* Holds a button for `length` rounds. */
static void hold(int which, int length) {
    button(which, 1);
    release_round[which] = rounds + length;
}

static void press(int which) {
    hold(which, 2);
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
    STEP_FIELD,       /* until SELECT opens the debug menu */
    STEP_MENU,        /* the debug menu: cursor, pages, a flag, SELECT */
    STEP_TOOL_MENU,   /* R3, the script debug menu: Tool */
    STEP_TOOLS,       /* the event tools: the cursor mode, START */
    STEP_LIGHT_MENU,  /* R3, the script debug menu: Light */
    STEP_LIGHT,       /* the light editor: Right, Cross */
    STEP_EXEC_MENU,   /* R3, the script debug menu: ScriptExec */
    STEP_EXEC,        /* the file dialog: Down, Circle on the empty list, Cross */
    STEP_MEMORY_MENU, /* R3: MemoryInfo, then Cross */
    STEP_WIND_MENU,   /* R3: Wind, then Cross */
    STEP_LEADER,      /* SELECT, the Change leader row: a number without data, Circle */
    STEP_DONE
};
static int step, since;
static int seen_menu, seen_pages, seen_flag, seen_tools, seen_cursor_mode, seen_light;
static int seen_exec, seen_memory, seen_wind, seen_leader;
static unsigned short leader_before;
static int tasks_before;

/* The tasks of the field loop's scheduler: the dialogs of the script debug menu are tasks there. */
static int field_tasks(void) {
    int count = 0;

    if (x1_GameLoopState.scheduler == 0)
        return 0;
    for (XglTaskPrefix *task = x1_GameLoopState.scheduler->active_head; task != 0; task = task->next)
        count++;
    return count;
}
static unsigned char credit_before;
static float light_before;

static void enter(int next) {
    step = next;
    since = 0;
}

static float first_light_red(void) {
    StudioLight *light;

    x1_xglStudioGetLight(&light);
    return light->lights[0].color.x;
}

/* Down `count` times from round `first` on, 10 rounds apart, then Circle: an item of the
 * script debug menu. True on the round of the Circle. */
static int choose_item(int first, int count) {
    if (since >= first && since < first + count * 10 && (since - first) % 10 == 0)
        press(BUTTON_DOWN);
    if (since == first + count * 10 + 10) {
        press(BUTTON_CIRCLE);
        return 1;
    }
    return 0;
}

static void script(void) {
    since++;
    switch (step) {
    case STEP_FIELD:
        /* The opening text of the field holds the player: Circle turns its pages, and SELECT
         * is tapped until the field accepts it. */
        if (rounds > 200 && rounds % 60 == 0)
            press(BUTTON_CIRCLE);
        if (rounds > 200 && rounds % 60 == 30)
            press(BUTTON_SELECT);
        if (x1_GameLoopState.kind == MODE_DEBUG_MENU) {
            printf("the debug menu opened after %d rounds\n", rounds);
            enter(STEP_MENU);
        }
        break;
    case STEP_MENU:
        if (since == 30) {
            seen_menu = 1;
            CHECK(x1_GameLoopState.saved_kind == MODE_FIELD);
            CHECK(x1_GameLoopState.debug_menu.fields.page == 0);
            CHECK(x1_GameLoopState.debug_work.menu.cursor == 0);
            write_picture("debug_menu");
        }
        if (since == 40 || since == 50)
            press(BUTTON_DOWN);
        if (since == 70) {
            CHECK(x1_GameLoopState.debug_work.menu.cursor == 2);
            press(BUTTON_R1);
        }
        if (since == 90) {
            CHECK(x1_GameLoopState.debug_menu.fields.page == 1);
            write_picture("debug_resources");
            press(BUTTON_R1);
        }
        if (since == 110) {
            /* The flag page: the cursor is shared by the pages, row 2 is the snap credit. */
            seen_pages = x1_GameLoopState.debug_menu.fields.page == 2;
            CHECK(seen_pages);
            CHECK(x1_GameLoopState.debug_menu.fields.page_initialized == 1);
            credit_before = x1_SnapDrawCreditFlag;
            write_picture("debug_flags");
            press(BUTTON_CIRCLE);
        }
        if (since == 130) {
            seen_flag = x1_SnapDrawCreditFlag == (credit_before ^ 1);
            CHECK(seen_flag);
            press(BUTTON_SELECT);
        }
        if (since == 150) {
            CHECK(x1_GameLoopState.kind == MODE_FIELD);
            enter(STEP_TOOL_MENU);
        }
        break;
    case STEP_TOOL_MENU:
        if (since == 40)
            press(BUTTON_R3);
        if (since == 80) {
            CHECK(x1_WIN_checkActiveWindow() != 0);
            write_picture("script_debug_menu");
        }
        if (choose_item(90, 3))
            enter(STEP_TOOLS);
        break;
    case STEP_TOOLS:
        if (since == 30) {
            seen_tools = x1_GameLoopState.kind == MODE_EVENT_TOOLS;
            CHECK(seen_tools);
            CHECK(x1_cursor.mode == CURSOR_MODE_0);
            write_picture("event_tools");
            hold(BUTTON_CIRCLE, 30);
        }
        /* Mode 1 without a cursor callback falls back to mode 0 (changeCameraMode), so the
         * script goes on to mode 2, the plane mode. */
        if (since == 40 || since == 50)
            press(BUTTON_UP);
        if (since == 80) {
            seen_cursor_mode = x1_cursor.mode == CURSOR_MODE_2;
            CHECK(seen_cursor_mode);
            write_picture("event_tools_mode2");
            press(BUTTON_START);
        }
        if (since == 110) {
            CHECK(x1_GameLoopState.kind == MODE_FIELD);
            enter(STEP_LIGHT_MENU);
        }
        break;
    case STEP_LIGHT_MENU:
        if (since == 40)
            press(BUTTON_R3);
        if (choose_item(90, 4))
            enter(STEP_LIGHT);
        break;
    case STEP_LIGHT:
        if (since == 30) {
            light_before = first_light_red();
            hold(BUTTON_RIGHT, 20);
        }
        if (since == 60) {
            float after = first_light_red();

            printf("light 0 red %.3f -> %.3f\n", light_before, after);
            seen_light = after > light_before + 0.1f || after == 1.0f;
            CHECK(seen_light);
            write_picture("light_editor");
            press(BUTTON_CROSS);
        }
        if (since == 90) {
            CHECK(x1_GameLoopState.kind == MODE_FIELD);
            write_picture("field_after");
            enter(STEP_EXEC_MENU);
        }
        break;
    case STEP_EXEC_MENU:
        if (since == 30)
            tasks_before = field_tasks();
        if (since == 40)
            press(BUTTON_R3);
        if (choose_item(90, 0))
            enter(STEP_EXEC);
        break;
    case STEP_EXEC:
        /* The dialog is a task of the field loop while it is open. */
        if (since == 30) {
            seen_exec = field_tasks() == tasks_before + 1;
            CHECK(seen_exec);
            write_picture("script_exec");
            press(BUTTON_DOWN);
        }
        if (since == 50)
            press(BUTTON_CROSS);
        if (since == 80) {
            CHECK(field_tasks() == tasks_before);
            CHECK(x1_GameLoopState.kind == MODE_FIELD);
            enter(STEP_MEMORY_MENU);
        }
        break;
    case STEP_MEMORY_MENU:
        if (since == 40)
            press(BUTTON_R3);
        choose_item(90, 5);
        if (since == 190) {
            seen_memory = field_tasks() == tasks_before + 1;
            CHECK(seen_memory);
            press(BUTTON_CROSS);
        }
        if (since == 220) {
            CHECK(field_tasks() == tasks_before);
            enter(STEP_WIND_MENU);
        }
        break;
    case STEP_WIND_MENU:
        if (since == 40)
            press(BUTTON_R3);
        choose_item(90, 6);
        if (since == 190)
            CHECK(field_tasks() == tasks_before + 1);
        if (since == 200)
            button_of(GAMEPAD_ID_2, BUTTON_CROSS, 1);
        if (since == 202)
            button_of(GAMEPAD_ID_2, BUTTON_CROSS, 0);
        if (since == 230) {
            seen_wind = x1_GameLoopState.kind == MODE_FIELD && field_tasks() == tasks_before;
            CHECK(seen_wind);
            enter(STEP_LEADER);
        }
        break;
    case STEP_LEADER:
        /* SELECT is tapped until the debug menu is open, then its first page is chosen. */
        if (x1_GameLoopState.kind != MODE_DEBUG_MENU && since < 400 && since % 40 == 20)
            press(BUTTON_SELECT);
        if (x1_GameLoopState.kind == MODE_DEBUG_MENU && since < 1000) {
            if (since % 12 == 0 && x1_GameLoopState.debug_menu.fields.page != 0)
                press(BUTTON_R1);
            else if (since % 12 == 0 && x1_GameLoopState.debug_work.menu.cursor != 1)
                press(BUTTON_UP);
            else if (since % 12 == 0 && x1_GameLoopState.debug_work.menu.leader_battle_id < 7)
                press(BUTTON_RIGHT);
            else if (since % 12 == 0 && since < 1000) {
                leader_before = x1_PartyDataGet()->leader_battle_id;
                press(BUTTON_CIRCLE);
                since = 1000;
            }
        }
        if (since == 1030) {
            seen_leader = x1_PartyDataGet()->leader_battle_id == leader_before && leader_before < 7;
            CHECK(seen_leader);
            write_picture("debug_menu_leader");
            press(BUTTON_SELECT);
        }
        if (since == 1060) {
            CHECK(x1_GameLoopState.kind == MODE_FIELD);
            enter(STEP_DONE);
            zrt_coop_request_exit(0);
        }
        if (since == 999) {
            fprintf(stderr, "the leader row was not reached (kind %d)\n", x1_GameLoopState.kind);
            failures++;
            since = 1029;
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
        fprintf(stderr, "the script did not finish in %d rounds (step %d, kind %d)\n", ROUND_LIMIT, step,
                x1_GameLoopState.kind);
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
    static const char *game_arguments[] = {"x1", "scene=cf0210", "debug=1", 0};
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
    snprintf(folder, sizeof(folder), "%s/test_x1_debug_tools_saves", argc > 1 ? argv[1] : ".");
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
    added.a = GAMEPAD_ID_2;
    zi_handle_event(&added);

    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    x1_overlay_init();
    zrt_clock_set_mode(ZRT_CLOCK_STEP);
    zlog_add_sink(count_log, 0);

    /* The retail state: without the debug option the field opens nothing, and the battle
     * switches and the field object test's switches are off. */
    CHECK(!x1_debug_tools_enabled());
    CHECK(x1_GameDebugEntry() == 0);
    CHECK(x1_plMutekiGet() == 0 && x1_enMutekiGet() == 0 && x1_plIchigekiGet() == 0);
    CHECK(x1_printflg == 0 && x1_collflg == 0 && x1_dispflg == 0 && x1_lineflg == 0);

    x1_boot_read_arguments(3, game_arguments);
    CHECK(x1_debug_tools_enabled());
    x1_main(3, (char **)game_arguments);

    CHECK(step == STEP_DONE);
    CHECK(seen_menu && seen_pages && seen_flag && seen_tools && seen_cursor_mode && seen_light);
    CHECK(seen_exec && seen_memory && seen_wind && seen_leader);
    CHECK(x1_plMutekiGet() == 0 && x1_enMutekiGet() == 0 && x1_plIchigekiGet() == 0);
    printf("%d rounds, %u frames, %d errors in the log\n", rounds, x1_frame_flips(), log_errors);
    printf("%d failures\n", failures);
    x1_saves_set_store(0);
    zsv_store_close(store);
    return failures ? 1 : 0;
}
