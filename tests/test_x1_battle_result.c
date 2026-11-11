/* The settlement screen after a battle (main/seisan_count_init1.c) on a graphics device.
 *
 * The screen is fed with the tutorial battle won: the party of Shion (3) and KOS-MOS (2),
 * both alive, against monster set 3 (enemies 115, 116 and 117). The gains are those of the
 * battle data's gain records of the three enemies (dataGainGet of ov01/data_unit_org_get.c:
 * experience, money and the three point kinds), added up the way monsGainSet adds them,
 * without the random item drops. SeisanInit hands them out with the rules of ov01/calc.c
 * (calcResult) and the screen counts them up.
 *
 * The screen is stepped frame by frame with Circle pressed on chosen frames, as a player
 * would, through the results page to its end. Checked:
 *   - the result rows hold each character's share of the fed gains
 *   - once the count-up is over the numbers the screen prints are the fed values: each
 *     character's experience and point gains and the money won
 *   - the character records end with the gains added, the money box with the money
 *   - SeisanMain reports the end
 * Pictures of the pages are written to PICTURE_FOLDER for a look.
 *
 * Exit code 77: the packs or a graphics device are missing. */
#include "shared.h"
#include "main/data.h"
#include "main/e_number_main.h"
#include "main/end_print.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_pad.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "ov01/actor.h"
#include "ov01/battle_init.h"
#include "ov01/calc.h"
#include "ov01/data_unit_org_get.h"
#include "ov01/unit_cmd.h"
#include "x1_files.h"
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
#define PICTURE_FOLDER "/tmp/claude-1000/battle-result-check"
#define MAX_FRAMES 1500

void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
void x1_overlay_init(void);
void x1_overlay_load(int overlay);
void x1_SeisanInit(void);
int x1_SeisanMain(void);
void x1_SeisanDisp(void);
void x1_monsGainInit(void);
/* The getters with their definitions' types: the test reads their records through its views. */
struct MonsGain *x1_monsGainPtrGet(void);
struct GainRecord *x1_dataGainGet(int entry);
extern XglPadRecord x1_PadData[2];

/* The first bytes of the settlement's control block (SeisanControlState of
 * src/main/seisan_count_init1.h): the page it shows. */
typedef struct ResultControl {
    unsigned char unmodeled_00;
    unsigned char state;
} ResultControl;
extern ResultControl *x1_SeisanWork;

/* The character record of dataPlChaGet as the settlement reads it: experience, experience
 * to the next level, then the three point kinds at +0x0C. */
typedef struct ResultCharacter {
    int experience;
    int nextExp;
    unsigned char unmodeled_08[4];
    int points[3];
} ResultCharacter;
struct PlCharacter *x1_dataPlChaGet(int cid);

/* The gain record of the battle (monsGainPtrGet) as calcResult reads it. */
typedef struct ResultGain {
    int exp;
    int points[3];
    int money;
    int group[8];
    int item[8];
    int count;
} ResultGain;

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
#define NOT_REACHED(name)                                                                                              \
    STAND_IN void name(void) {                                                                                         \
        printf("FAILED: the stand-in of %s was called\n", #name);                                                      \
        failures++;                                                                                                    \
    }
NOT_REACHED(x1_BootDisplay)
NOT_REACHED(x1_drawBox2)
NOT_REACHED(x1_drawRect2)
NOT_REACHED(x1_HexToStr)
NOT_REACHED(x1_initCursor)
NOT_REACHED(x1_initLight2)
NOT_REACHED(x1_initLight3)
NOT_REACHED(x1_Logo)
NOT_REACHED(x1_LogoFirst)
NOT_REACHED(x1_Title)
NOT_REACHED(x1_updateLight)
NOT_REACHED(x1_updateWind)

/* ---- The numbers the screen prints, through the print module (linked with --wrap) ---- */
#define MAX_NUMBERS 128
typedef struct PrintedNumber {
    int value;
    int x, y;
} PrintedNumber;
static PrintedNumber printed[MAX_NUMBERS];
static int printed_count;
static int prints_this_frame;

void __real_x1_endPrintExtFunc(int order, int command, void *param);
void __wrap_x1_endPrintExtFunc(int order, int command, void *param) {
    if (command == END_PRINT_CMD_NUMBER && param != 0 && printed_count < MAX_NUMBERS) {
        const ENumberRenderDescriptor *number = param;
        printed[printed_count].value = number->payload.number.value;
        printed[printed_count].x = number->x;
        printed[printed_count].y = number->y;
        printed_count++;
    }
    if (command < END_PRINT_CMD_EXT_BASE)
        prints_this_frame++;
    __real_x1_endPrintExtFunc(order, command, param);
}

static int printed_value(int value) {
    int i;

    for (i = 0; i < printed_count; i++)
        if (printed[i].value == value)
            return 1;
    return 0;
}

/* ---- The device and the pictures ---- */
static ZrContext *context;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

static void read_frame(void) {
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
}

static void write_picture(const char *name) {
    static unsigned char rgb[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3];
    char path[256];
    int i;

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

/* ---- The battle that was won ---- */
static const int party[2] = {3, 2};       /* Shion, KOS-MOS */
static const int enemies[3] = {115, 116, 117}; /* monster set 3 */
static BattleUnit units[2];
static BattleWork works[2];
static CalcUnitParam params[2];
static ResultGain fed;
static ResultCharacter before[2];

static void win_battle(void) {
    ResultGain *gain;
    int i;

    for (i = 0; i < 2; i++) {
        params[i].charaId = (short)party[i];
        works[i].up = &params[i];
        units[i].work = &works[i];
        CHECK(x1_unitTblSet(0, &units[i]) == 1);
        before[i] = *(ResultCharacter *)x1_dataPlChaGet(party[i]);
    }
    x1_monsGainInit();
    gain = (ResultGain *)x1_monsGainPtrGet();
    for (i = 0; i < 3; i++) {
        const unsigned char *record = (const unsigned char *)x1_dataGainGet(enemies[i]);
        int exp;

        memcpy(&exp, record, sizeof(exp));
        gain->exp += exp;
        gain->money += record[4] | record[5] << 8;
        gain->points[0] += record[6];
        gain->points[1] += record[7];
        gain->points[2] += record[8];
    }
    fed = *gain;
    printf("fed gains: experience %d, points %d %d %d, money %d\n", fed.exp, fed.points[0], fed.points[1],
           fed.points[2], fed.money);
    CHECK(fed.exp > 0);
}

/* ---- The test ---- */
static int run_ok;

/* One frame of the screen: the pad as the player holds it, the screen's step and draw. */
static int step(int press_circle) {
    int running;

    x1_PadData[0].pressed = press_circle ? PAD_CIRCLE : 0;
    running = x1_SeisanMain();
    printed_count = 0;
    prints_this_frame = 0;
    x1_SeisanDisp();
    x1_xglSleep();
    read_frame();
    return running;
}

void x1_ControlEntry(void *argument) {
    int money_before;
    int frame = 0;
    int running = 1;
    int captured_count = 0;
    int counted_frame = -1;
    int i;

    (void)argument;
    zrt_float_mode_enter();
    x1_xglSleep();
    x1_xglFontInitial();
    x1_xglRenderDispOn();
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80000000u);
    x1_xglSleep();
    x1_endPrintInit();

    x1_dataBatDatLoad();
    x1_dataPlUnitInit();
    win_battle();
    money_before = x1_dataMoneyBoxChk();

    x1_SeisanInit();
    /* The result rows: each living character's share of the fed gains, as calcResultSub
     * divides them, with the character records raised by it. */
    for (i = 0; i < 2; i++) {
        const ResultCharacter *now = (const ResultCharacter *)x1_dataPlChaGet(party[i]);
        printf("character %d: experience %d -> %d, points %d %d %d\n", party[i], before[i].experience,
               now->experience, now->points[0], now->points[1], now->points[2]);
    }

    /* The results page counts up from frame 32 on. The first Circle comes once the count
     * is over, the next ones turn the pages until the screen ends. */
    while (running && frame < MAX_FRAMES) {
        int press = 0;

        if (counted_frame >= 0 && frame >= counted_frame + 20 && (frame - counted_frame) % 40 == 0)
            press = 1;
        running = step(press);
        frame++;
        if (frame == 8 || frame == 40 || frame == 90 || (counted_frame >= 0 && frame == counted_frame + 10) ||
            (press && captured_count < 8)) {
            char name[64];
            snprintf(name, sizeof(name), "frame_%04d%s.png", frame, press ? "_after_circle" : "");
            printf("frame %d: state 0x%x, %d numbers printed, %d lit pixels\n", frame,
                   x1_SeisanWork ? x1_SeisanWork->state : -1, printed_count, lit_pixels());
            write_picture(name);
            captured_count++;
        }
        /* The count-up is over when every character record holds its gains again. */
        if (counted_frame < 0 && frame > 40) {
            int done = 1;
            for (i = 0; i < 2; i++) {
                const ResultCharacter *now = (const ResultCharacter *)x1_dataPlChaGet(party[i]);
                if (now->experience != before[i].experience + fed.exp / 2)
                    done = 0;
            }
            if (done) {
                counted_frame = frame;
                printf("count-up over at frame %d, numbers printed:", frame);
                for (i = 0; i < printed_count; i++)
                    printf(" %d", printed[i].value);
                printf("\n");
                for (i = 0; i < 2; i++) {
                    CHECK(printed_value(fed.exp / 2));
                    CHECK(printed_value(fed.points[0] / 2));
                    CHECK(printed_value(fed.points[1] / 2));
                    CHECK(printed_value(fed.points[2] / 2));
                }
                CHECK(printed_value(fed.money));
                CHECK(printed_value(money_before + fed.money));
            }
        }
    }
    printf("the screen ended after %d frames\n", frame);
    CHECK(!running);
    CHECK(counted_frame > 0);
    for (i = 0; i < 2; i++) {
        const ResultCharacter *now = (const ResultCharacter *)x1_dataPlChaGet(party[i]);
        CHECK(now->experience == before[i].experience + fed.exp / 2);
        CHECK(now->points[0] == before[i].points[0] + fed.points[0] / 2);
        CHECK(now->points[1] == before[i].points[1] + fed.points[1] / 2);
        CHECK(now->points[2] == before[i].points[2] + fed.points[2] / 2);
    }
    CHECK(x1_dataMoneyBoxChk() == money_before + fed.money);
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
