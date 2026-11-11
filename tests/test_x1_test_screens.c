/* The developers' test programs EndouTest and YajimaTest (main/endou_test.c,
 * main/yajima_test.c) on the game's own threads with the user's data.
 *
 * They are entered the way the original's control thread entered them: the title screen
 * returns the value of the test program's slot in the original's table (x1_boot.h), and
 * the control thread loads its overlay and calls it. This test stands in for the title
 * screen: each call of Title returns the next scene's selection, or runs a test page of
 * endou_test.c that has no menu entry (the party pages of the debug menu, the mail page
 * test, the UML test and the reload test) and returns "stay on the title". The logos are
 * passed over. The debug text is on, as the program's test= argument switches it on.
 *
 * Input is scripted through the input module from the main thread's turn: each scene enters
 * one test from the EndouTest menu (Triangle, Cross, Circle, L1, R1, R2, Up, Right, Left,
 * Square), steps it with the pad and leaves it with SELECT held and START, which
 * returns to the EndouTest menu, and leaves the menu the same way. YajimaTest runs through its seven menu items.
 * The test checks that every scene came back, that the screens drew something other than
 * the menu, and writes pictures to PICTURE_FOLDER for looking at.
 *
 * The load and save screens (L2, Down: MenuFileMain of main/file.c) run last, after every
 * other test program. The test programs move WorkEnd on and never move it back, so by then
 * their loads lie past the end of the console's work area. They land in the span the port
 * keeps behind the work area for that (main/control_entry.h), as they landed in the
 * console's packet buffers, and no longer overwrite the sound driver's effect and wave
 * lists, which made the effect lookup of audio/ssd/ssd_sec.c and the bank lookup of
 * audio/ssd/ssd_wave.c fault.
 *
 * FileLoadTest is not run: data\endou\menu00.xtx is not on the retail disc and the test
 * then shows "NotFound" for good, as the original did.
 *
 * Exit code 77: the packs or a graphics device are missing. */
#include "shared.h"
#include "main/control_entry.h"
#include "main/xgl_font.h"
#include "main/xgl_mc.h"
#include "main/xgl_pad.h"
#include "main/xgl_thread.h"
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

#include <stdlib.h>
#include <sys/stat.h>

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
#define RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#define PICTURE_FOLDER "/tmp/claude-1000/wave12/debugb/pictures"

/* The buttons of a gamepad by position, as the platform layer numbers them, and the axes
 * of the triggers (L2, R2). */
enum {
    B_CROSS = 0,
    B_CIRCLE = 1,
    B_SQUARE = 2,
    B_TRIANGLE = 3,
    B_SELECT = 4,
    B_START = 6,
    B_L1 = 9,
    B_R1 = 10,
    B_UP = 11,
    B_DOWN = 12,
    B_LEFT = 13,
    B_RIGHT = 14,
    B_L2 = 100,
    B_R2 = 101
};
#define AXIS_LEFT_TRIGGER 4
#define AXIS_RIGHT_TRIGGER 5
#define GAMEPAD_ID 9
#define ROUND_LIMIT 9000

void x1_PauseMenuPagePartyDebug(void);
void x1_UmnMailDispTest(void);
void x1_UmlTest(void);
void x1_ReLoadTest(void);
void x1_xglCdLoadOverlay(int overlay);
void x1_xglRenderClearFrame(void);
extern XglPadRecord x1_PadData[2];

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
static unsigned char menu_pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];
static int menu_kept;

/* ---- The scenes ---- */

enum { RUN_SELECTION, RUN_PARTY_PAGES, RUN_MAIL_PAGES, RUN_UML, RUN_RELOAD };

typedef struct Scene {
    const char *name;
    int run;       /* RUN_ */
    int selection; /* for RUN_SELECTION: the title's value */
} Scene;

#define ENDOU (X1_TITLE_SELECT_TEST + 6)
#define YAJIMA (X1_TITLE_SELECT_TEST + 1)

static const Scene scenes[] = {
    {"endou_seisan", RUN_SELECTION, ENDOU},   {"endou_message", RUN_SELECTION, ENDOU},
    {"endou_number", RUN_SELECTION, ENDOU},   {"endou_menu_model", RUN_SELECTION, ENDOU},
    {"endou_texture", RUN_SELECTION, ENDOU},  {"endou_jpeg", RUN_SELECTION, ENDOU},
    {"endou_battle_window", RUN_SELECTION, ENDOU}, {"endou_model", RUN_SELECTION, ENDOU},
    {"endou_shop", RUN_SELECTION, ENDOU},     {"endou_text", RUN_SELECTION, ENDOU},
    {"yajima", RUN_SELECTION, YAJIMA},        {"absent_slot_0", RUN_SELECTION, X1_TITLE_SELECT_TEST + 0},
    {"party_pages", RUN_PARTY_PAGES, 0},      {"mail_pages", RUN_MAIL_PAGES, 0},
    {"uml", RUN_UML, 0},                      {"reload", RUN_RELOAD, 0},
    {"endou_load", RUN_SELECTION, ENDOU},     {"endou_save", RUN_SELECTION, ENDOU},
};
#define SCENE_COUNT ((int)(sizeof(scenes) / sizeof(scenes[0])))

/* Steps of the script: at round `at` of scene `scene`, an action. */
enum { ACT_PRESS, ACT_HOLD, ACT_RELEASE, ACT_EXIT, ACT_PICTURE, ACT_MENU_PICTURE };
typedef struct Step {
    int scene;
    int at;
    int action;
    int button;
    const char *picture;
} Step;

/* The EndouTest menu shows from its first frame. A test entered at round 20 is looked at
 * from round 60 and left at round 120 (SELECT held from 116, START at 118). */
#define ENTER 20
#define LOOK 80
#define LEAVE 200
#define ENDOU_SCENE(n, b) {n, 12, ACT_MENU_PICTURE, 0, 0}, {n, ENTER, ACT_PRESS, b, 0}, {n, LOOK, ACT_PICTURE, 0, 0}, \
                          {n, LEAVE, ACT_EXIT, 0, 0}, {n, LEAVE + 40, ACT_EXIT, 0, 0}

static const Step steps[] = {
    ENDOU_SCENE(0, B_TRIANGLE),
    ENDOU_SCENE(1, B_CROSS),
    {1, 60, ACT_PRESS, B_R1, 0},
    ENDOU_SCENE(2, B_CIRCLE),
    {2, 50, ACT_PRESS, B_CIRCLE, 0},
    {2, 55, ACT_PRESS, B_START, 0},
    ENDOU_SCENE(3, B_L1),
    /* TexturTest returns at once (newd\endou\menu01.xtx is not on the disc): the menu stays. */
    ENDOU_SCENE(4, B_R1),
    ENDOU_SCENE(5, B_R2),
    ENDOU_SCENE(6, B_UP),
    {6, 40, ACT_PRESS, B_R1, 0},
    {6, 50, ACT_PRESS, B_TRIANGLE, 0},
    {6, 60, ACT_PRESS, B_L1, 0},
    ENDOU_SCENE(7, B_RIGHT),
    {7, 40, ACT_HOLD, B_LEFT, 0},
    {7, 60, ACT_RELEASE, B_LEFT, 0},
    /* ShopTest: Down moves to shop 2, Circle opens its shop menu, Down three times and Circle
     * choose Quit, and Cross leaves the test. The shop saves the field's state
     * (MenuGameDataPush) with no controlled actor: the original read the actor's fields from
     * low memory (main/game.c GameStateSave), and the port saves those values and reports the
     * original's defect once. */
    {8, 12, ACT_MENU_PICTURE, 0, 0},
    {8, ENTER, ACT_PRESS, B_LEFT, 0},
    {8, 40, ACT_PRESS, B_DOWN, 0},
    {8, 60, ACT_PICTURE, 0, "endou_shop_records"},
    {8, 70, ACT_PRESS, B_CIRCLE, 0},
    {8, 330, ACT_PICTURE, 0, "endou_shop_menu"},
    {8, 340, ACT_PRESS, B_DOWN, 0},
    {8, 350, ACT_PRESS, B_DOWN, 0},
    {8, 360, ACT_PRESS, B_DOWN, 0},
    {8, 370, ACT_PRESS, B_CIRCLE, 0},
    {8, 520, ACT_PICTURE, 0, "endou_shop_after_quit"},
    {8, 530, ACT_PRESS, B_CROSS, 0},
    {8, 570, ACT_EXIT, 0, 0},
    /* TextTest runs while Square is held. */
    {9, 12, ACT_MENU_PICTURE, 0, 0},
    {9, ENTER, ACT_HOLD, B_SQUARE, 0},
    {9, ENTER + 4, ACT_RELEASE, B_SQUARE, 0},
    {9, 70, ACT_PRESS, B_R1, 0},
    {9, LOOK, ACT_PICTURE, 0, 0},
    {9, LEAVE, ACT_EXIT, 0, 0},
    {9, LEAVE + 40, ACT_EXIT, 0, 0},
    /* YajimaTest: FONT (three pages), UMLDISP (the list, a page), HDD (no disk), MEMCARD,
     * DATABASE, MOVIE, XTX DECODE, then Cross on the menu leaves it. */
    {10, 30, ACT_PICTURE, 0, "yajima_menu"},
    {10, 40, ACT_PRESS, B_CIRCLE, 0},
    {10, 80, ACT_PICTURE, 0, "yajima_font_0"},
    {10, 90, ACT_PRESS, B_RIGHT, 0},
    {10, 110, ACT_PICTURE, 0, "yajima_font_1"},
    {10, 120, ACT_PRESS, B_RIGHT, 0},
    {10, 140, ACT_PICTURE, 0, "yajima_font_2"},
    {10, 150, ACT_EXIT, 0, 0},
    {10, 190, ACT_PRESS, B_DOWN, 0},
    {10, 200, ACT_PRESS, B_CIRCLE, 0},
    {10, 240, ACT_PICTURE, 0, "yajima_umldisp_list"},
    {10, 250, ACT_PRESS, B_CIRCLE, 0},
    {10, 330, ACT_PICTURE, 0, "yajima_umldisp_page"},
    {10, 340, ACT_PRESS, B_CROSS, 0},
    {10, 350, ACT_EXIT, 0, 0},
    {10, 390, ACT_PRESS, B_DOWN, 0},
    {10, 400, ACT_PRESS, B_CIRCLE, 0},
    {10, 430, ACT_PICTURE, 0, "yajima_after_hdd"},
    {10, 440, ACT_PRESS, B_DOWN, 0},
    {10, 450, ACT_PRESS, B_CIRCLE, 0},
    {10, 520, ACT_PICTURE, 0, "yajima_memcard"},
    {10, 530, ACT_EXIT, 0, 0},
    /* DATABASE loads its sound bank (Umnmode). The test programs before it left WorkEnd past
     * the end of the console's work area, and their loads land behind it, where the console
     * had its packet buffers (main/control_entry.h WORK_AREA_OVERRUN_SIZE), not in the sound
     * driver's lists. */
    {10, 570, ACT_PRESS, B_DOWN, 0},
    {10, 580, ACT_PRESS, B_CIRCLE, 0},
    {10, 680, ACT_PICTURE, 0, "yajima_database"},
    {10, 690, ACT_EXIT, 0, 0},
    {10, 750, ACT_PRESS, B_DOWN, 0},
    {10, 760, ACT_PRESS, B_CIRCLE, 0},
    {10, 800, ACT_PRESS, B_DOWN, 0},
    {10, 820, ACT_PICTURE, 0, "yajima_movie"},
    {10, 830, ACT_EXIT, 0, 0},
    {10, 870, ACT_PRESS, B_DOWN, 0},
    {10, 880, ACT_PRESS, B_CIRCLE, 0},
    {10, 920, ACT_PICTURE, 0, "yajima_xtx"},
    {10, 930, ACT_PRESS, B_CIRCLE, 0},
    {10, 1000, ACT_PRESS, B_CROSS, 0},
    /* The pages without a menu entry. */
    {12, 20, ACT_PICTURE, 0, "party_page_friend"},
    {12, 25, ACT_PRESS, B_CIRCLE, 0},
    {12, 30, ACT_PRESS, B_SQUARE, 0},
    {12, 40, ACT_PICTURE, 0, "party_page_attacker"},
    {12, 45, ACT_PRESS, B_SQUARE, 0},
    {12, 50, ACT_PRESS, B_SQUARE, 0},
    {12, 55, ACT_PRESS, B_SQUARE, 0},
    {12, 65, ACT_PICTURE, 0, "party_page_agws"},
    {13, 60, ACT_PICTURE, 0, 0},
    {13, 80, ACT_EXIT, 0, 0},
    {14, 40, ACT_PICTURE, 0, 0},
    {14, 60, ACT_EXIT, 0, 0},
    {15, 40, ACT_PICTURE, 0, 0},
    {15, 60, ACT_EXIT, 0, 0},
    /* The load and save screens (MenuFileMain) after all the test programs above: their
     * sound effects play from the driver's lists, which the loads past the work area no
     * longer reach. Cross backs out of the screen, then the exit chord leaves EndouTest. */
    {16, 12, ACT_MENU_PICTURE, 0, 0},
    {16, ENTER, ACT_PRESS, B_L2, 0},
    {16, 150, ACT_PICTURE, 0, 0},
    {16, 160, ACT_PRESS, B_CROSS, 0},
    {16, 200, ACT_PRESS, B_CROSS, 0},
    {16, 260, ACT_EXIT, 0, 0},
    {16, 300, ACT_EXIT, 0, 0},
    {17, 12, ACT_MENU_PICTURE, 0, 0},
    {17, ENTER, ACT_PRESS, B_DOWN, 0},
    {17, 150, ACT_PICTURE, 0, 0},
    {17, 160, ACT_PRESS, B_CROSS, 0},
    {17, 200, ACT_PRESS, B_CROSS, 0},
    {17, 260, ACT_EXIT, 0, 0},
    {17, 300, ACT_EXIT, 0, 0},
};
#define STEP_COUNT ((int)(sizeof(steps) / sizeof(steps[0])))

static int scene = -1; /* the scene the title stand-in started last */
static int since;      /* rounds since it started */
static int rounds;
static int scenes_returned;
static int pictures_differing;
static int pictures_taken;

/* ---- Pad ---- */
static void button(int which, int down) {
    ZpEvent e;
    memset(&e, 0, sizeof(e));
    if (which == B_L2 || which == B_R2) {
        e.type = ZP_EVENT_GAMEPAD_AXIS;
        e.a = GAMEPAD_ID;
        e.b = which == B_L2 ? AXIS_LEFT_TRIGGER : AXIS_RIGHT_TRIGGER;
        e.c = down ? 32767 : 0;
    } else {
        e.type = ZP_EVENT_GAMEPAD_BUTTON;
        e.a = GAMEPAD_ID;
        e.b = which;
        e.c = down;
    }
    zi_handle_event(&e);
}

#define BUTTON_KINDS 128
static int release_round[BUTTON_KINDS];

static void press(int which, int length) {
    button(which, 1);
    release_round[which] = rounds + length;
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

/* ---- Pictures ---- */
static void read_target(void) {
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
}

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

/* Mean absolute difference per channel from the picture of the EndouTest menu. */
static double menu_difference(void) {
    long long sum = 0;
    int i;

    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4; i++)
        if ((i & 3) != 3)
            sum += abs(pixels[i] - menu_pixels[i]);
    return (double)sum / (ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3);
}

/* Share of pixels that are the menu's dark green clear color (0, 0x40, 0 on the original's
 * scale of 0x80, so about (0, 128, 0)). */
static double green_share(void) {
    int i, count = 0;

    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++) {
        const unsigned char *p = &pixels[i * 4];
        if (p[0] < 16 && p[1] > 48 && p[2] < 16)
            count++;
    }
    return (double)count / (ZR_GAME_WIDTH * ZR_GAME_HEIGHT);
}

static void script(void) {
    int i;
    char name[96];

    for (i = 0; i < STEP_COUNT; i++) {
        const Step *step = &steps[i];

        if (step->scene != scene || step->at != since)
            continue;
        switch (step->action) {
        case ACT_PRESS: press(step->button, 3); break;
        case ACT_HOLD: button(step->button, 1); break;
        case ACT_RELEASE: button(step->button, 0); break;
        case ACT_EXIT:
            /* SELECT held, START pressed while it is held. */
            press(B_SELECT, 8);
            break;
        case ACT_MENU_PICTURE:
            read_target();
            if (!menu_kept) {
                write_picture("endou_menu");
                memcpy(menu_pixels, pixels, sizeof(menu_pixels));
                menu_kept = 1;
                printf("EndouTest menu: %.0f%% of the picture is the dark green clear color\n", green_share() * 100.0);
                CHECK(green_share() > 0.5);
            }
            break;
        case ACT_PICTURE: {
            double difference;

            read_target();
            snprintf(name, sizeof(name), "%s", step->picture ? step->picture : scenes[scene].name);
            write_picture(name);
            difference = menu_kept ? menu_difference() : 0.0;
            printf("%s: differs from the EndouTest menu by %.2f\n", name, difference);
            pictures_taken++;
            if (difference > 2.0)
                pictures_differing++;
            break;
        }
        }
        if (step->action == ACT_EXIT)
            ; /* START follows below */
    }
    /* START two rounds into each exit. */
    for (i = 0; i < STEP_COUNT; i++)
        if (steps[i].scene == scene && steps[i].action == ACT_EXIT && steps[i].at + 3 == since)
            press(B_START, 2);
}

void x1_session_main_turn(void *user) {
    (void)user;
    rounds++;
    since++;
    release_due();
    script();
    if (getenv("SCREENS_TRACE") && since >= 110 && since <= 130)
        printf("trace scene %d round %d pad %016llx\n", scene, since, (unsigned long long)x1_PadData[0].button_state);
    zi_frame_advance();
    if (rounds >= ROUND_LIMIT) {
        fprintf(stderr, "the script did not finish in %d rounds (scene %d, round %d)\n", ROUND_LIMIT, scene, since);
        failures++;
        zrt_coop_request_exit(1);
    }
}

/* ---- The title screen and the logos ---- */

void x1_LogoFirst(void) {}

/* Runs a page of the in-game debug menu for frames frames. */
static void run_party_pages(int frames) {
    while (frames-- > 0) {
        x1_PauseMenuPagePartyDebug();
        x1_xglSleep();
    }
}

int x1_Title(void) {
    const Scene *next;

    if (scene >= 0)
        scenes_returned++;
    scene++;
    since = 0;
    x1_xglSleep();
    if (scene >= SCENE_COUNT) {
        printf("all %d scenes came back after %d rounds\n", SCENE_COUNT, rounds);
        zrt_coop_request_exit(0);
        for (;;)
            x1_xglSleep();
    }
    next = &scenes[scene];
    printf("scene %d: %s\n", scene, next->name);
    switch (next->run) {
    case RUN_SELECTION: return next->selection;
    case RUN_PARTY_PAGES:
        /* YajimaTest left the frame clear on depth only: the pages want a cleared picture. */
        x1_xglRenderClearFrame();
        run_party_pages(80);
        break;
    case RUN_MAIL_PAGES:
        x1_xglCdLoadOverlay(2);
        x1_UmnMailDispTest();
        break;
    case RUN_UML: x1_UmlTest(); break;
    case RUN_RELOAD: x1_ReLoadTest(); break;
    }
    return X1_TITLE_SELECT_NONE;
}

/* ---- The program ---- */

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

    zrt_float_mode_enter();
    setvbuf(stdout, 0, _IOLBF, 0);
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
    snprintf(folder, sizeof(folder), "%s/test_x1_test_screens_saves", argc > 1 ? argv[1] : ".");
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
    /* The font's debug print, as the program's test= argument switches it on. */
    x1_xglFontDebugPrintEnable(1);

    x1_main(1, game_arguments);

    CHECK(scenes_returned == SCENE_COUNT);
    CHECK(menu_kept);
    /* The shop of ShopTest saved the field state without a controlled actor. */
    CHECK(zdbg_assert_count(ZDBG_KIND_ORIGINAL_BUG) >= 1);
    /* Every picture but the one of TexturTest (which returns at once to the menu) shows a
     * screen other than the menu. */
    printf("%d of %d pictures differ from the EndouTest menu\n", pictures_differing, pictures_taken);
    CHECK(pictures_differing >= pictures_taken - 1);
    printf("%d rounds, %u frames, %d failures\n", rounds, x1_frame_flips(), failures);
    x1_saves_set_store(0);
    zsv_store_close(store);
    return failures ? 1 : 0;
}
