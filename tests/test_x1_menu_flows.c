/* The top menu of the main menu (main/menu_top_command_check.c), the line drawing of the
 * print commands (main/end_print.c) and the display position setting
 * (main/tya_display_setting.c) on the user's data and a graphics device.
 *
 * A new game's party is made as the game makes it, with Shion (3) and KOS-MOS (2) in the
 * attack line. Checked:
 *   - the top menu carves its four window records one after the other at their real sizes,
 *     and after the windows slide in all four run: the status windows, the help bar, the
 *     command window and the play time and money ribbons. The command window's area is
 *     drawn (the records overlapped on this host before, and the command window and the
 *     ribbons were not drawn).
 *   - a print line on a pixel boundary covers the two rows beside it at half intensity, as
 *     the original's antialiased lines (AA1) do, instead of one row at full intensity.
 *   - the display position: the reset mode puts both saved offsets back to 0 and the apply
 *     mode puts the display window at the default position moved by the saved offsets.
 * Pictures go to PICTURE_FOLDER for a look.
 *
 * Exit code 77: the packs or a graphics device are missing. */
#include "shared.h"
#include "main/act_1.h"
#include "main/end_print.h"
#include "main/menu_model.h"
#include "main/nml_model_set.h"
#include "main/party.h"
#include "main/save_block.h"
#include "main/tya_display_setting.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_pad.h"
#include "main/xgl_thread.h"
#include "menu_top_command_check.h"
#include "ov01/data_unit_org_get.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_text.h"
#include "xgl_render.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
#define RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#define PICTURE_FOLDER "/tmp/claude-1000/menu-flows-check"

void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
void x1_overlay_init(void);
void x1_overlay_load(int overlay);
int x1_WindowTexLoad(unsigned char *buffer, unsigned int request);
void x1_PartyDataInit(void);
void x1_nmlModelSendMenuStart(void);
void x1_xglCullingIgnore(void);
int x1_PartyAttackerSet(int slot_index, int party_id, int attack_position);
unsigned char *x1_MenuMapExTextLoad(unsigned char *work, int mode);
void x1_MenuFontLoad(int mode, int flag);
int x1_MenuLoadSync(void);
int x1_MenuScenarioNoGet(void);
void *x1_xglTaskInitial(void *manager, int capacity, int flags);
void x1_xglTaskExecute(XglTaskScheduler *scheduler);
void x1_TopMenu(void);
void x1_dataBatDatLoad(void);
void x1_dataPlUnitInit(void);
void x1_PartyFriendOn(int id);

extern unsigned char *x1_MenuModelWorkTop;
extern XglTaskScheduler *x1_MenuTask;
extern XglTaskScheduler *x1_MenuTask_XMX;

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, #condition);                                                      \
        }                                                                                                              \
    } while (0)

/* ---- Stand-ins for files the linked libraries name and this test never reaches ---- */
#define STAND_IN __attribute__((weak))
STAND_IN unsigned char x1_EvtItemTbl[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_ItemBoxTbl[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_PauseMenuFieldObjectLabel[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_collflg[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_dispflg[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_lineflg[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_printflg[0x10000] __attribute__((aligned(16)));

/* ---- The device and the pictures ---- */
static ZrContext *context;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

static int read_picture(void) {
    return zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0;
}

static void write_picture(const char *name) {
    static unsigned char rgb[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3];
    char path[256];
    int i;

    if (!read_picture())
        return;
    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++) {
        rgb[i * 3 + 0] = pixels[i * 4 + 0];
        rgb[i * 3 + 1] = pixels[i * 4 + 1];
        rgb[i * 3 + 2] = pixels[i * 4 + 2];
    }
    mkdir("/tmp/claude-1000", 0755);
    mkdir(PICTURE_FOLDER, 0755);
    snprintf(path, sizeof(path), "%s/%s", PICTURE_FOLDER, name);
    if (stbi_write_png(path, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 3, rgb, ZR_GAME_WIDTH * 3))
        printf("  wrote %s\n", path);
}

static int lit_in(int x0, int y0, int x1, int y1) {
    int lit = 0;
    int x;
    int y;

    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++) {
            const unsigned char *p = &pixels[(y * ZR_GAME_WIDTH + x) * 4];
            if (p[0] > 0x60 || p[1] > 0x60 || p[2] > 0x60)
                lit++;
        }
    return lit;
}

/* ---- The new game's party ---- */
static void new_game_party(void) {
    x1_dataBatDatLoad();
    x1_dataPlUnitInit();
    x1_PartyDataInit();
    x1_PartyFriendOn(3);
    x1_PartyFriendOn(2);
    CHECK(x1_PartyAttackerSet(0, 3, 1) == 0);
    CHECK(x1_PartyAttackerSet(1, 2, 4) == 0);
}

/* ---- The menu work, as MainMenu sets it up ---- */
static void menu_open(void) {
    static unsigned char area[0x500000] __attribute__((aligned(128)));

    x1_nmlModelSendMenuStart();
    x1_xglCullingIgnore();
    x1_MenuModelWorkTop = area;
    x1_MainMenuWorkEnd = x1_MenuModelInit(area + 0x480000);
    x1_MenuModelMemoryInit(area, 0x480000);
    x1_MenuModelMemorySet(10);
    x1_MenuTask = (XglTaskScheduler *)x1_MainMenuWorkEnd;
    x1_MainMenuWorkEnd = x1_xglTaskInitial(x1_MainMenuWorkEnd, 0x20, 0);
    x1_MenuTask_XMX = (XglTaskScheduler *)x1_MainMenuWorkEnd;
    x1_MainMenuWorkEnd = x1_xglTaskInitial(x1_MainMenuWorkEnd, 0x10, 0);
    memset(&x1_MenuWork, 0, sizeof(x1_MenuWork));
    x1_MainMenuWorkEnd = x1_MenuMapExTextLoad(x1_MainMenuWorkEnd, 1);
    x1_MenuFontLoad(1, 1);
    x1_WindowTexLoad(0, 1);
    x1_WindowTexLoad(0, 2);
    while (x1_MenuLoadSync())
        x1_xglSleep();
    x1_MenuScenarioNo = x1_MenuScenarioNoGet();
}

static void print_flush(void) {
    x1_endPrintExtFunc(0, END_PRINT_CMD_EXT_BASE + END_PRINT_EXT_FLUSH, 0);
    x1_nmlModelFlush();
}

/* ---- The top menu ---- */
static void check_top_menu(void) {
    unsigned char *status;
    unsigned char *info;
    unsigned char *menu;
    unsigned char *face;
    int frame;

    menu_open();
    for (frame = 0; frame < 48; frame++) {
        x1_TopMenu();
        print_flush();
        x1_xglTaskExecute(x1_MenuTask_XMX);
        x1_xglTaskExecute(x1_MenuTask);
        x1_MenuModelMain();
        x1_xglSleep();
    }
    write_picture("top_menu.png");

    /* The four records follow each other at their real sizes, none overlaps the next. */
    status = (unsigned char *)x1_TopStatusWin;
    info = (unsigned char *)x1_TopInfo;
    menu = (unsigned char *)x1_TopMenuWin;
    face = (unsigned char *)x1_TopFaceExWin;
    CHECK(info >= status + sizeof(MenuTopStatusWin) && info < status + sizeof(MenuTopStatusWin) + 16);
    CHECK(menu >= info + sizeof(MenuTopInfo) && menu < info + sizeof(MenuTopInfo) + 16);
    CHECK(face >= menu + sizeof(MenuTopMenuWin) && face < menu + sizeof(MenuTopMenuWin) + 16);

    /* All four windows were built and run. */
    CHECK(x1_MenuWork.state == 0x21);
    CHECK(x1_TopStatusWin->state == 2 && x1_TopStatusWin->count == 2);
    CHECK(x1_TopInfo->state == 2 && x1_TopInfo->enabled == 1);
    CHECK(x1_TopMenuWin->state == 2 && x1_TopMenuWin->enabled == 1);
    CHECK(x1_TopMenuWin->panel.commands != 0 && x1_TopMenuWin->window.close_callback == (void *)x1_MenuSelectWindow);
    CHECK(x1_TopFaceExWin->state == 2 && x1_TopFaceExWin->enabled == 1);
    /* No reserve member: the face ribbon is left out and the time and money ribbons stay. */
    CHECK(x1_TopFaceExWin->count == 0 && x1_TopFaceExWin->first == 1);
    printf("  command window x %d, ribbons x %d\n", x1_TopMenuWin->window.x, x1_TopFaceExWin->ribbon[1].x);
    CHECK(x1_TopMenuWin->window.x == 0x13C);

    /* The command window (x 316 to 510, y 28 to 250) and the ribbons are drawn. */
    if (read_picture()) {
        int commands = lit_in(330, 40, 500, 240);
        int ribbons = lit_in(320, 288, 500, 336);

        printf("  lit pixels: command window %d, time and money %d\n", commands, ribbons);
        CHECK(commands > 1500);
        CHECK(ribbons > 500);
    }
    x1_MenuModelAllBreak();
}

/* ---- An antialiased print line ---- */
static void check_line(void) {
    MenuStatusLine line;
    int frame;
    int row;
    int bright[8] = {0};

    memset(&line, 0, sizeof(line));
    line.vertex[0].x = 100;
    line.vertex[1].x = 300;
    line.vertex[0].y = line.vertex[1].y = 200;
    line.vertex[0].color = line.vertex[1].color = 0xF000F6;
    line.vertex[0].r = line.vertex[1].r = 240;
    line.vertex[0].g = line.vertex[1].g = 240;
    line.vertex[0].b = line.vertex[1].b = 240;
    line.vertex[0].a = line.vertex[1].a = 128;
    for (frame = 0; frame < 2; frame++) {
        x1_endPrintExtFunc(line.vertex[0].color, END_PRINT_CMD_LINE, &line);
        print_flush();
        x1_xglSleep();
    }
    write_picture("line.png");
    if (!read_picture())
        return;
    /* The rows 196 to 203 at column 200: the line lies on the boundary between two rows. */
    for (row = 0; row < 8; row++)
        bright[row] = pixels[((196 + row) * ZR_GAME_WIDTH + 200) * 4];
    printf("  line rows 196..203: %d %d %d %d %d %d %d %d\n", bright[0], bright[1], bright[2], bright[3],
           bright[4], bright[5], bright[6], bright[7]);
    {
        int half = 0;
        int full = 0;

        for (row = 0; row < 8; row++) {
            if (bright[row] >= 100 && bright[row] <= 140)
                half++;
            if (bright[row] > 200)
                full++;
        }
        CHECK(half == 2);
        CHECK(full == 0);
    }
}

/* ---- The display position ---- */
static void check_display_setting(void) {
    short value = 7;

    memcpy(&x1_SaveData[X1_SAVE_DISPLAY_X], &value, sizeof(value));
    memcpy(&x1_SaveData[X1_SAVE_DISPLAY_Y], &value, sizeof(value));
    x1_tyaDisplaySetting(TYA_DISPLAY_APPLY);
    printf("  display at %d, %d with offsets 7, 7\n", x1_DispEnv.display1.field.dx, x1_DispEnv.display1.field.dy);
    CHECK(x1_DispEnv.display1.field.dx == 636 + 7 * 5 && x1_DispEnv.display1.field.dy == 50 + 7);
    x1_tyaDisplaySetting(TYA_DISPLAY_RESET);
    memcpy(&value, &x1_SaveData[X1_SAVE_DISPLAY_X], sizeof(value));
    CHECK(value == 0);
    memcpy(&value, &x1_SaveData[X1_SAVE_DISPLAY_Y], sizeof(value));
    CHECK(value == 0);
    CHECK(x1_DispEnv.display1.field.dx == 636 && x1_DispEnv.display1.field.dy == 50);
}

static int run_ok;

void x1_ControlEntry(void *argument) {
    (void)argument;
    zrt_float_mode_enter();
    x1_xglSleep();
    x1_xglFontInitial();
    x1_xglRenderDispOn();
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80000000u);
    x1_xglSleep();
    x1_endPrintInit();

    x1_ACT_init();
    new_game_party();
    check_display_setting();
    check_line();
    check_top_menu();
    CHECK(zr_gpu_error_count(zr_context_gpu(context)) == 0);
    run_ok = 1;
    zrt_coop_request_exit(0);
}

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");

    if (probe)
        fclose(probe);
    return probe != 0;
}

int main(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZfsSystem *files;

    zrt_float_mode_enter();
    zlog_add_console_sink();
    setvbuf(stdout, 0, _IONBF, 0);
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
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, RENDER_PACK, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    /* The command names are game text: the project data pack the build writes holds them. */
    if (zfs_mount_pack(files, X1_PROJECT_PACK, -1, 0) != 0 || x1_text_mount(files, X1_TEXT_LANGUAGE) != 0) {
        printf("cannot read the game text of %s\n", X1_PROJECT_PACK);
        return 1;
    }
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);

    x1_overlay_init();
    x1_overlay_load(1);
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("%d checks, %d failures\n", checks, failures);
    if (!run_ok)
        return 1;
    return failures ? 1 : 0;
}
