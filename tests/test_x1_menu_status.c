/* The status side of the main menu (main/menu_1.c, main/menu_para_pt_rate_get.c,
 * main/menu_system.c, main/menu_model.c) on the user's data and a graphics device.
 *
 * A new game's party is made the way the game makes it: the battle data, the unit and
 * player records of dataPlUnitInit and the party state of PartyDataInit, with Shion (3)
 * and KOS-MOS (2) recruited and in the attack line as in the opening field. Checked:
 *   - the name and both face ids of every character id against the original's tables
 *     (char_name_6 and the four face tables of menu_1.c's data), and the character
 *     entries of MenuTextGet
 *   - the parameter getters against the unit records, and the point rates and bases of
 *     data\endou\para\paraup.bin against the values documented for the shipped file
 *     (every character: rates 200, 140, 200, 180, 200, 180, 200, 200 and bases 10, 8,
 *     10, 9, 10, 8, 20, 20 in the file's column order Str, Vit, Eatk, Edef, Dex, Eva, HP,
 *     EP), and the cost of the next step from them
 *   - the number texts and the sort lists of the party
 *   - the character menu run for some frames with the pad as a player would hold it: it
 *     opens, shows the status page of Shion and of KOS-MOS and closes back to the top
 *     level. Pictures of the pages go to PICTURE_FOLDER for a look.
 *
 * Exit code 77: the packs or a graphics device are missing. */
#include "shared.h"
#include "main/act_1.h"
#include "main/end_print.h"
#include "main/menu_1.h"
#include "main/menu_model.h"
#include "main/nml_model_set.h"
#include "main/party.h"
#include "main/window_tex_load.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_pad.h"
#include "main/xgl_thread.h"
#include "ov01/calc.h"
#include "ov01/data_unit_org_get.h"
#include "x1_files.h"
#include "x1_text.h"
#include "x1_frame.h"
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
#define PICTURE_FOLDER "/tmp/claude-1000/menu-status-check"

void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
void x1_overlay_init(void);
void x1_overlay_load(int overlay);
int x1_WindowTexLoad(unsigned char *buffer, unsigned int request);
void x1_MenuCharactor(int partyMode);
void x1_PartyDataInit(void);
void x1_nmlModelSendMenuStart(void);
void x1_xglCullingIgnore(void);
int x1_PartyAttackerSet(int slot_index, int party_id, int attack_position);
unsigned char *x1_MenuMapExTextLoad(unsigned char *work, int mode);
void *x1_MenuModelInit(void *pool);
void x1_MenuModelMemoryInit(void *base, int size);
void x1_MenuModelMemorySet(int state);
void x1_MenuModelMain(void);
void x1_MenuModelAllBreak(void);
unsigned short x1_MenuParaPtRateGet(int chrNo, int statIndex);
unsigned short x1_MenuParaPtBaseGet(int chrNo, int statIndex);
unsigned short x1_MenuParaPtNowGet(int chrNo, int statIndex);
int x1_MenuParaNextPointGet(int chrNo, int statIndex, int count);
/* The definitions' own types: the test reads both records through its MenuUnitOrg view. */
void *x1_dataUnitOrgGet(int chrNo);
struct CalcCharParaData *x1_calcTotalParaMenu(int chrNo, int *attack, int *defense);
void *x1_xglTaskInitial(void *manager, int capacity, int flags);
void x1_xglTaskExecute(XglTaskScheduler *scheduler);
const char *x1_MenuCharNameGet(unsigned int charId);
char *x1_MenuNumberTextGet(long long number, int digitsBeforeUnits, int leadingZeroes);
int x1_MenuSortCheck(int listIndex);
int x1_MenuSortGet(int listIndex, int entryIndex);

extern XglPadRecord x1_PadData[2];
extern unsigned short *x1_ParaDataBuf;
extern unsigned char *x1_MainMenuWorkEnd;
extern unsigned char *x1_MenuModelWorkTop;
extern XglTaskScheduler *x1_MenuTask;
extern XglTaskScheduler *x1_MenuTask_XMX;
extern int x1_MenuScenarioNo;
extern MenuWorkState x1_MenuWork;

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

/* ---- The original's tables (menu_1.c data of the original program) ---- */
static const char *const original_names[30] = {
    "None",    "chaos",   "KOS-MOS", "Shion",  "\241\274\241\274\241\274\241\274\241\274", "Ziggy", "MOMO",
    "Jr.",     "\245\255\245\343\245\267\245\352\245\242", "\245\253\245\277\245\352\245\312", "Virgil",
    "Mary",    "Soldier", "BIC-13",  "BIC-14", "BIC-15", "BIC-16", "VX-10000", "VX-7000", "VX-9000",
    "VX-20000", "VX-05",  "VX-4000", "AG-01",  "AG-02",  "AG-03",  "AG-04",  "AG-05",  "AG-06",
    "Bunnie"};
static const unsigned short large_faces[12] = {3328, 3073, 3072, 3840, 3585, 3329, 3584, 3328, 3328, 3841, 4096, 3840};
static const unsigned short large_agws_faces[12] = {2306, 2305, 2310, 2311, 2306, 2304,
                                                    2307, 2307, 2307, 2308, 2309, 2307};
static const unsigned short small_faces[16] = {1026, 1025, 1024, 1030, 1029, 1027, 1028, 1026,
                                               1026, 1031, 1032, 1030, 1033, 1033, 1033, 1033};
static const unsigned short small_agws_faces[12] = {2314, 2313, 2310, 2311, 2314, 2312,
                                                    2315, 2315, 2315, 2316, 2317, 2315};

/* The documented rates and bases of paraup.bin, by parameter index (HP, EP, Str, Vit, Eatk,
 * Edef, Dex, Eva). */
static const int expected_rate[8] = {200, 200, 200, 140, 200, 180, 200, 180};
static const int expected_base[8] = {20, 20, 10, 8, 10, 9, 10, 8};

/* ---- The device and the pictures ---- */
static ZrContext *context;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

static void write_picture(const char *name) {
    static unsigned char rgb[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3];
    char path[256];
    int i;

    if (zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) != 0)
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

static int lit_pixels(void) {
    int lit = 0;
    int i;

    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++)
        if (pixels[i * 4] > 0x30 || pixels[i * 4 + 1] > 0x30 || pixels[i * 4 + 2] > 0x30)
            lit++;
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

static void check_names_and_faces(void) {
    unsigned int id;

    for (id = 0; id < 30; id++) {
        const char *expected = id == MENU_CHAR_ZIGGY ? "Ziggurat 8" : original_names[id];
        const char *name = x1_MenuCharNameGet(id);

        CHECK(name != 0 && strcmp(name, expected) == 0);
        if (id != 0)
            CHECK(x1_MenuTextGet((MENU_CATEGORY_CHARACTER << MENU_ENTRY_CATEGORY_SHIFT) | id)->name == name);
    }
    for (id = 1; id <= 12; id++) {
        unsigned short large = id == MENU_CHAR_KOSMOS ? 0xC01 : large_faces[id - 1];
        unsigned short small = id == MENU_CHAR_KOSMOS ? 0x401 : small_faces[id - 1];

        CHECK(x1_MenuFaceEpidGet(id, 0) == large);
        CHECK(x1_MenuFaceEpidGet(id, 1) == small);
    }
    for (id = 13; id <= 16; id++) {
        CHECK(x1_MenuFaceEpidGet(id, 0) == 0);
        CHECK(x1_MenuFaceEpidGet(id, 1) == small_faces[id - 1]);
    }
    for (id = MENU_CHAR_AGWS_FIRST; id < MENU_CHAR_AGWS_FIRST + 12; id++) {
        CHECK(x1_MenuFaceEpidGet(id, 0) == large_agws_faces[id - MENU_CHAR_AGWS_FIRST]);
        CHECK(x1_MenuFaceEpidGet(id, 1) == small_agws_faces[id - MENU_CHAR_AGWS_FIRST]);
    }
    printf("Shion: \"%s\" faces 0x%x 0x%x, KOS-MOS: \"%s\" faces 0x%x 0x%x\n", x1_MenuCharNameGet(3),
           x1_MenuFaceEpidGet(3, 0), x1_MenuFaceEpidGet(3, 1), x1_MenuCharNameGet(2), x1_MenuFaceEpidGet(2, 0),
           x1_MenuFaceEpidGet(2, 1));
}

static void check_parameters(void) {
    static unsigned short paraup[0x800 / 2] __attribute__((aligned(16)));
    static const int party[2] = {3, 2};
    int p;
    int i;

    for (p = 0; p < 2; p++) {
        int chr = party[p];
        int attack[4];
        int defense[4];
        MenuUnitOrg *org = x1_dataUnitOrgGet(chr);
        MenuUnitOrg *total = (MenuUnitOrg *)x1_calcTotalParaMenu(chr, attack, defense);
        short now[8] = {org->maxHp, org->maxEp, org->attack, org->phyDefense,
                        org->magAttack, org->magDefense, org->hitStat, org->evadeStat};

        printf("%s: level %d HP %d/%d EP %d/%d Str %d Vit %d Eatk %d Edef %d Dex %d Eva %d\n", x1_MenuCharNameGet(chr),
               org->level, total->hp, total->maxHp, total->ep, total->maxEp, org->attack, org->phyDefense,
               org->magAttack, org->magDefense, org->hitStat, org->evadeStat);
        CHECK(org->level == 1);
        CHECK(org->maxHp > 0 && org->maxEp > 0);
        CHECK(total->hp == total->maxHp && total->ep == total->maxEp);
        for (i = 0; i < 8; i++)
            CHECK(x1_MenuParaPtNowGet(chr, i) == (unsigned short)now[i]);
        CHECK(x1_MenuParaPtNowGet(chr, 8) == 0);
    }
    CHECK(((MenuUnitOrg *)x1_dataUnitOrgGet(3))->maxHp == 80 && ((MenuUnitOrg *)x1_dataUnitOrgGet(3))->maxEp == 14);
    CHECK(((MenuUnitOrg *)x1_dataUnitOrgGet(2))->maxHp == 120 && ((MenuUnitOrg *)x1_dataUnitOrgGet(2))->maxEp == 20);

    x1_ParaDataBuf = paraup;
    CHECK(x1_xglCdReadFile("data\\endou\\para\\paraup.bin", paraup, 0, 1) >= 0);
    for (p = 1; p <= 8; p++) {
        for (i = 0; i < 8; i++) {
            int now = x1_MenuParaPtNowGet(p, i);
            int value = i == 0 ? now / 10 : now;

            CHECK(x1_MenuParaPtRateGet(p, i) == expected_rate[i]);
            CHECK(x1_MenuParaPtBaseGet(p, i) == expected_base[i]);
            CHECK(x1_MenuParaNextPointGet(p, i, 0) == expected_base[i] + expected_rate[i] * value / 99);
        }
    }
    /* Shion's next HP step: 80 HP is 8 tens, 20 + 200 * 8 / 99 = 36; one step more: 9 tens, 38. */
    CHECK(x1_MenuParaNextPointGet(3, 0, 0) == 36);
    CHECK(x1_MenuParaNextPointGet(3, 0, 1) == 38);
}

static void check_texts_and_lists(void) {
    CHECK(strcmp(x1_MenuNumberTextGet(1234, -1, 0), "1234") == 0);
    /* The digit count is of the places before the units: three of them and the units. */
    CHECK(strcmp(x1_MenuNumberTextGet(7, 3, 1), "0007") == 0);
    CHECK(strcmp(x1_MenuNumberTextGet(0, -1, 0), "0") == 0);
    CHECK(strcmp(x1_MenuNumberTextGet(5, 3, 0), "5") == 0);
    /* The character list of the party leaves out KOS-MOS and Ziggy. */
    x1_MenuSortSet(0, MENU_SORT_CHARACTER, 1);
    CHECK(x1_MenuSortCheck(0) == 1);
    CHECK(x1_MenuSortGet(0, 0) == ((MENU_CATEGORY_CHARACTER << MENU_ENTRY_CATEGORY_SHIFT) | 3));
    CHECK(x1_MenuScenarioNoGet() < 10);
}

/* ---- The character menu, run frame by frame ---- */
static unsigned char *menu_work;

static void menu_open(void) {
    static unsigned char area[0x500000] __attribute__((aligned(128)));

    menu_work = area;
    CHECK(menu_work != 0);
    /* What the field does before it calls MainMenu. */
    x1_nmlModelSendMenuStart();
    x1_xglCullingIgnore();
    x1_MenuModelWorkTop = menu_work;
    x1_MainMenuWorkEnd = x1_MenuModelInit(menu_work + 0x480000);
    x1_MenuModelMemoryInit(menu_work, 0x480000);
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
    x1_MenuWork.menu_state[1] = 3; /* MENU_LEVEL_CHARACTER */
}

/* One frame of the menu loop of MainMenu with only the character menu. The pad is set
 * after the frame's pad read, as the player would hold it. */
static void menu_frame(unsigned short pressed, unsigned short direction) {
    x1_MenuCharactor(0);
    x1_endPrintExtFunc(0, END_PRINT_CMD_EXT_BASE + END_PRINT_EXT_FLUSH, 0);
    x1_nmlModelFlush();
    x1_xglTaskExecute(x1_MenuTask_XMX);
    x1_xglTaskExecute(x1_MenuTask);
    x1_MenuModelMain();
    x1_xglSleep();
    x1_PadData[0].pressed = pressed;
    x1_PadData[0].direction_pressed = direction;
    x1_PadData[0].direction_repeated = direction;
}

/* The status page shows the character with a menu model: the unit is running with its actor
 * and its files. */
static void check_model(void) {
    MenuModelUnit *unit = x1_MenuModelOut[0];

    CHECK(unit != 0);
    if (unit != 0) {
        printf("  model of character %d: resource 0x%x, phase %d, actor %s\n", unit->modelId, unit->resourceId,
               unit->taskPhase, unit->x1_actor ? "open" : "none");
        CHECK(unit->taskPhase == 10 && unit->active == 1 && unit->x1_actor != 0 && unit->resource != 0);
    }
}

static void run_menu(void) {
    /* frame, button pressed on it, direction pressed on it, picture to write after it */
    static const struct {
        int frame;
        unsigned short pressed;
        unsigned short direction;
        const char *picture;
    } script[] = {
        {40, 0, 0, "characters.png"},     {60, PAD_CIRCLE, 0, 0},  {120, 0, 0, "status_shion.png"},
        {140, PAD_CROSS, 0, 0},           {180, 0, PAD_RIGHT, 0},  {200, PAD_CIRCLE, 0, 0},
        {260, 0, 0, "status_kosmos.png"}, {280, PAD_CROSS, 0, 0},  {320, PAD_CROSS, 0, 0},
    };
    int step = 0;
    int frame;
    int left = 0;

    menu_open();
    for (frame = 0; frame < 420 && !left; frame++) {
        unsigned short pressed = 0;
        unsigned short direction = 0;

        if (step < (int)(sizeof(script) / sizeof(script[0])) && script[step].frame == frame) {
            pressed = script[step].pressed;
            direction = script[step].direction;
            if (script[step].picture) {
                write_picture(script[step].picture);
                printf("frame %d: %s, %d lit pixels\n", frame, script[step].picture, lit_pixels());
                CHECK(lit_pixels() > 10000);
                if (frame > 60)
                    check_model();
            }
            step++;
        }
        menu_frame(pressed, direction);
        if (x1_MenuWork.menu_state[1] == 0)
            left = 1;
    }
    printf("the character menu went back to the top level after %d frames\n", frame);
    CHECK(left);
    x1_MenuModelAllBreak();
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
    check_names_and_faces();
    check_parameters();
    check_texts_and_lists();
    run_menu();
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
    files = zfs_create(3);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, RENDER_PACK, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    /* The menu texts are game text: the project data pack the build writes holds them. */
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
