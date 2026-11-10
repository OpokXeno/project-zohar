/* The boot path of the game against the user's converted data: the system initialisation,
 * the control thread, the memory card check, the logo movies and the title screen run on
 * the game's own threads with the real render step and file service thread. Input is
 * scripted through the input module from the main thread's turn, as a session does it.
 *
 * The script lets the first logo play to its end, skips the second with START, waits for
 * the title, moves the cursor down and up and chooses "Continue" (the load screen is a
 * stand-in that loads nothing, so the title starts over). It then leaves the second title
 * alone until its timeout replays the logos, skips them, and chooses "New Game" on the
 * third title, which must reach the play session with overlay 1 loaded.
 *
 * Pictures of the game target are written to PICTURE_FOLDER for looking at. Exit code 77
 * means that the packs, the movie library or a graphics device are not there and the test
 * was skipped. */
#include "shared.h"
#include "main/control_entry.h"
#include "main/xgl_mc.h"
#include "main/xgl_pad.h"
#include "main/xgl_thread.h"
#include "ov02/title_game_init.h"
#include "x1_boot.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_movie.h"
#include "x1_overlay.h"
#include "x1_saves.h"
#include "x1_sound_hw.h"
#include "zohar/zfs.h"
#include "zohar/zi.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"
#include "zohar/zv.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <sys/stat.h>

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
#define RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#define PICTURE_FOLDER "/tmp/claude-1000/boot-check"

/* The buttons of a gamepad by position, as the platform layer numbers them. */
enum { BUTTON_EAST = 1, BUTTON_START = 6, BUTTON_UP = 11, BUTTON_DOWN = 12 };
#define GAMEPAD_ID 9

/* Rounds of the threads after which the test gives up. */
#define ROUND_LIMIT 3000
/* Rounds from the start of a title screen until its picture is looked at: the load takes a
 * few frames and the fade 32. */
#define TITLE_SETTLE_ROUNDS 100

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
static unsigned char kept[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

/* ---- Stand-ins for the screens behind the title ---- */

/* The load screen: nothing is loaded, which sends the title screen back to its start. */
static int load_screen_calls;
int x1_MenuFileMain(int mode) {
    load_screen_calls += mode == 1;
    return 0;
}

/* The play session: the end of the test. */
static int game_reached;
void x1_Game(void) {
    game_reached = 1;
    /* The control thread loaded the session's overlay, and the title prepared a new game:
     * the first event and no resume. */
    CHECK(x1_overlay_current() == 1);
    CHECK(x1_GameLoopState.current_event_id == 0x100003E8);
    CHECK(x1_GameLoopState.kindDetail == 0);
    zrt_coop_request_exit(0);
}

/* ---- Looking at the frame ---- */
static void read_target(void) {
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
}

/* Writes the frame as a picture without its alpha, which is the frame's mask and not coverage. */
static void write_picture(const char *name) {
    static unsigned char rgb[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3];
    char path[256];
    int i;

    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++)
        memcpy(&rgb[i * 3], &pixels[i * 4], 3);
    mkdir(PICTURE_FOLDER, 0755);
    snprintf(path, sizeof(path), PICTURE_FOLDER "/%s.png", name);
    if (stbi_write_png(path, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 3, rgb, ZR_GAME_WIDTH * 3))
        printf("picture: %s\n", path);
}

/* The mean of the color channels over the frame, and the spread between the darkest and the brightest. */
static double frame_mean(int *spread) {
    long long sum = 0;
    int low = 255, high = 0, i, c;

    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++) {
        for (c = 0; c < 3; c++) {
            int value = pixels[i * 4 + c];
            sum += value;
            if (value < low)
                low = value;
            if (value > high)
                high = value;
        }
    }
    if (spread)
        *spread = high - low;
    return (double)sum / (ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3);
}

/* Mean absolute difference per channel between the frame and the kept one inside a rectangle. */
static double kept_difference(int x0, int y0, int x1, int y1) {
    long long sum = 0;
    int x, y, c;

    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
            for (c = 0; c < 3; c++)
                sum += abs(pixels[(y * ZR_GAME_WIDTH + x) * 4 + c] - kept[(y * ZR_GAME_WIDTH + x) * 4 + c]);
    return (double)sum / ((x1 - x0) * (y1 - y0) * 3);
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

/* A press: the button goes down now and up two rounds later, whatever the script does then. */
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
    STEP_BOOT,       /* the card check, until the first logo opens */
    STEP_LOGO_1,     /* the first logo plays to its end */
    STEP_BETWEEN,    /* until the second logo opens */
    STEP_LOGO_2,     /* the second logo, skipped with START */
    STEP_TITLE_1,    /* the title: look, move down, move up, move down, choose "Continue" */
    STEP_TITLE_2,    /* the title again, left alone until its timeout */
    STEP_LOGO_AGAIN, /* the logos that the timeout replays, skipped with START */
    STEP_TITLE_3,    /* the title once more: choose "New Game" */
    STEP_WAIT_GAME
};
static int step, since;
/* The menu of the title screen: the rows of its two entries. */
#define MENU_X0 160
#define MENU_X1 352
#define MENU_Y0 284
#define MENU_Y1 328

static void enter(int next) {
    step = next;
    since = 0;
}

static void script(void) {
    int spread = 0;
    double mean;
    char name[64];

    since++;
    switch (step) {
    case STEP_BOOT:
        /* The save store is empty and has room: the card check shows no warning and takes
         * its 8 + 8 frames and the frames of its four requests. */
        if (x1_movie_open_count() == 1) {
            printf("the first logo opened after %d rounds\n", rounds);
            CHECK(rounds < 120);
            enter(STEP_LOGO_1);
        }
        break;
    case STEP_LOGO_1:
        if (since == 60) {
            read_target();
            write_picture("logo_namco_60");
            frame_mean(&spread);
            CHECK(spread > 64);
        }
        if (x1_movie_open_count() == 0) {
            printf("the first logo closed after %d rounds\n", since);
            CHECK(since >= 119 && since <= 123); /* 121 pictures, the last one is not shown */
            enter(STEP_BETWEEN);
        }
        break;
    case STEP_BETWEEN:
        if (x1_movie_open_count() == 1)
            enter(STEP_LOGO_2);
        CHECK(since < 4);
        break;
    case STEP_LOGO_2:
        if (since == 40) {
            read_target();
            write_picture("logo_msi_40");
            frame_mean(&spread);
            CHECK(spread > 64);
            press(BUTTON_START);
        }
        if (since > 40 && x1_movie_open_count() == 0) {
            printf("the second logo closed %d rounds after START\n", since - 40);
            CHECK(since - 40 <= 3);
            enter(STEP_TITLE_1);
        }
        break;
    case STEP_TITLE_1:
        /* The title appears out of the last logo picture. */
        if (since == 8 || since == 16 || since == 24 || since == 32) {
            read_target();
            snprintf(name, sizeof(name), "title_fade_%02d", since);
            write_picture(name);
        }
        if (since == TITLE_SETTLE_ROUNDS) {
            read_target();
            write_picture("title_new_game");
            mean = frame_mean(&spread);
            printf("title: mean %.1f, spread %d\n", mean, spread);
            CHECK(mean > 16.0 && spread > 128); /* a picture, not a black frame */
            memcpy(kept, pixels, sizeof(kept));
            press(BUTTON_DOWN);
        }
        if (since == TITLE_SETTLE_ROUNDS + 10) {
            double menu;
            read_target();
            write_picture("title_continue");
            menu = kept_difference(MENU_X0, MENU_Y0, MENU_X1, MENU_Y1);
            printf("cursor down: the menu differs by %.2f\n", menu);
            CHECK(menu > 2.0);
            press(BUTTON_UP);
        }
        if (since == TITLE_SETTLE_ROUNDS + 20) {
            double menu;
            read_target();
            write_picture("title_new_game_again");
            menu = kept_difference(MENU_X0, MENU_Y0, MENU_X1, MENU_Y1);
            printf("cursor up: the menu differs by %.2f from the first picture\n", menu);
            CHECK(menu < 1.0);
            press(BUTTON_DOWN);
        }
        if (since == TITLE_SETTLE_ROUNDS + 30) {
            CHECK(load_screen_calls == 0 && !game_reached);
            press(BUTTON_EAST);
        }
        if (since > TITLE_SETTLE_ROUNDS + 30 && load_screen_calls == 1) {
            printf("\"Continue\" reached the load screen, the title starts over\n");
            CHECK(x1_overlay_current() == 2);
            enter(STEP_TITLE_2);
        }
        CHECK(since < TITLE_SETTLE_ROUNDS + 40);
        break;
    case STEP_TITLE_2:
        if (since == TITLE_SETTLE_ROUNDS) {
            double menu;
            read_target();
            write_picture("title_second_time");
            menu = kept_difference(MENU_X0, MENU_Y0, MENU_X1, MENU_Y1);
            CHECK(menu < 1.0); /* the cursor is on "New Game" again */
        }
        /* 600 frames without input, counted from the title's first frame. */
        if (x1_movie_open_count() == 1) {
            printf("the title timed out after %d rounds and the logos play again\n", since);
            CHECK(since >= 600 && since < 620);
            CHECK(x1_overlay_current() == 2);
            enter(STEP_LOGO_AGAIN);
        }
        CHECK(since < 620);
        break;
    case STEP_LOGO_AGAIN:
        if (since == 20)
            press(BUTTON_START);
        /* A skipped first logo skips the second one too. */
        if (since > 20 && x1_movie_open_count() == 0)
            enter(STEP_TITLE_3);
        CHECK(since < 24);
        break;
    case STEP_TITLE_3:
        CHECK(x1_movie_open_count() == 0);
        if (since == TITLE_SETTLE_ROUNDS) {
            read_target();
            CHECK(kept_difference(MENU_X0, MENU_Y0, MENU_X1, MENU_Y1) < 1.0);
            press(BUTTON_START);
        }
        if (since == TITLE_SETTLE_ROUNDS + 1)
            enter(STEP_WAIT_GAME);
        break;
    default: CHECK(since < 10); break;
    }
}

/* The session's turn, once per round of the game's threads: events first, then the input
 * module's step, as the program's session does it. */
void x1_session_main_turn(void *user) {
    (void)user;
    rounds++;
    release_due();
    script();
    zi_frame_advance();
    if (rounds >= ROUND_LIMIT) {
        fprintf(stderr, "the script did not finish in %d rounds (step %d)\n", ROUND_LIMIT, step);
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
    static char *game_arguments[] = {"x1", 0};
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZfsSystem *files;
    ZsvStore *store;
    ZaBank *bank;
    ZpEvent added;
    char folder[1024];
    int slot;

    zlog_add_console_sink();
    if (!zv_available() || !file_exists(MAIN_PACK) || !file_exists(RENDER_PACK)) {
        printf("skipped: no decoding library, or %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
        return 77;
    }
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        return 77;
    }
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != Z_OK) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, RENDER_PACK, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    /* An empty save store: the card check passes and the title starts on "New Game". */
    snprintf(folder, sizeof(folder), "%s/test_x1_boot_saves", argc > 1 ? argv[1] : ".");
    store = zsv_store_open(folder, "x1", "SLUS-20469", MC_SAVE_SLOT_COUNT);
    if (!store) {
        printf("cannot open a save store in %s\n", folder);
        return 1;
    }
    for (slot = 0; slot < zsv_slot_count(store); slot++)
        zsv_slot_delete(store, slot);
    x1_saves_set_store(store);

    /* A voice bank that nothing plays: the sound driver runs on it without an audio device. */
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

    /* The program's entry: the system initialisation and the threads, until the script ends. */
    x1_main(1, game_arguments);

    CHECK(x1_WorkEnd != 0 && zmem_block_size(x1_WorkEnd) >= WORK_AREA_SIZE);
    CHECK(game_reached);
    CHECK(load_screen_calls == 1);
    CHECK(x1_movie_open_count() == 0);
    printf("%d rounds, %u frames, %d failures\n", rounds, x1_frame_flips(), failures);
    x1_saves_set_store(0);
    zsv_store_close(store);
    return failures ? 1 : 0;
}
