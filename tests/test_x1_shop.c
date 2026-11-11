/* The shop (main/menu_shop.c) on a graphics device, with the user's data.
 *
 * The shop is opened the way the field and the script native Runtime.enterShop open it,
 * with MenuShopMain(shop number), and played frame by frame with the buttons a player would
 * press.
 *
 * Shop 6 of shopdata.bin is used: items, character weapons, accessories and ammo. Checked:
 *   - the stock: the buy list of each category holds the ids of the shop record, read from
 *     the disc file here, with the item kind in the high halfword
 *   - a purchase of three Med Kits: the item box and the money change by the original's
 *     rules (MenuBoxMoneyGet mode 0, the price of the item record at the full rate with
 *     the discount levels at zero)
 *   - the stack limit: holding 97 of an item, a page step asks for 10 but only 2 can be
 *     bought, the box ends at 99, and a further purchase is refused with the buzzer
 *   - a sale of two Med Kits: the box falls by two and the money rises by half the price
 *     of each (MenuBoxMoneyGet mode 1)
 *   - the comparison panel of the first character weapon: the rows MenuShopParaSet2
 *     computes, against the accessory record of the same id (the original puts the item in
 *     the first accessory slot of unit 3 for modes 0 and 1)
 * Pictures of each screen are written to PICTURE_FOLDER for a look.
 *
 * The list, box and price helpers are the game's own (src/main/menu_1.c).
 *
 * Exit code 77: the packs or a graphics device are missing. */
#include "shared.h"
#include "main/data.h"
#include "main/e_number_main.h"
#include "main/end_print.h"
#include "main/menu_1.h"
#include "main/party.h"
#include "main/sdv.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_pad.h"
#include "main/xgl_sound.h"
#include "main/xgl_thread.h"
#include "ov01/calc.h"
#include "ov01/data_eth_name_get.h"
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
#include "x1_test_data.h"

/* main/menu_1.c, which the game's public header main/menu_1.h does not declare. */
int x1_MenuSortGet(int listIndex, int entryIndex);

#undef printf

#define MAIN_PACK X1_TEST_MAIN_PACK
#define RENDER_PACK X1_TEST_RENDER_PACK
#define PICTURE_FOLDER X1_TEST_OUTPUT("shop-check")
#define SHOP_NUMBER 6
#define SHOP_RECORD_SIZE 0x170
#define MAX_FRAMES 900

void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
void x1_overlay_init(void);
void x1_overlay_load(int overlay);
void x1_MenuShopMain(int shopType);
void x1_MenuShopParaSet2(int item, int mode);
extern XglPadRecord x1_PadData[2];
extern struct {
    short value[7];
} x1_MenuShopPara;
/* The getters with their definitions' types: the test reads the records through the price views. */
struct ItmRecord *x1_dataItmGet(int item);
struct AccRecord *x1_dataAccGet(int accessory);
struct AttRecord *x1_dataAttGet(int bullet);
struct FrmRecord *x1_dataFrmGet(int frame);
struct EngRecord *x1_dataEngGet(int engine);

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

/* ---- The field around the shop: there is none in this test, so the shop's save and
 * reload of the field state do nothing ---- */
void x1_MenuGameDataPush(void) {}
void x1_MenuGameDataPop(void) {}
void x1_GameResourceWorkReload(void) {}
void x1_GameCfPlayerLoadResource(int mode) {
    (void)mode;
}

/* ---- What the shop plays and prints ---- */
static int buzzers;

void __real_x1_xglSoundEffectNormalID(int sound_id, int variant);
void __wrap_x1_xglSoundEffectNormalID(int sound_id, int variant) {
    if (sound_id == SE_BUZZER)
        buzzers++;
    __real_x1_xglSoundEffectNormalID(sound_id, variant);
}

#define MAX_NUMBERS 256
static int printed[MAX_NUMBERS];
static int printed_count;
static int frame_printed[MAX_NUMBERS];
static int frame_printed_count;

void __real_x1_endPrintExtFunc(int order, int command, void *param);
void __wrap_x1_endPrintExtFunc(int order, int command, void *param) {
    if (command == END_PRINT_CMD_NUMBER && param != 0 && printed_count < MAX_NUMBERS) {
        const ENumberRenderDescriptor *number = param;
        printed[printed_count++] = number->payload.number.value;
    }
    if (command == END_PRINT_CMD_EXT_BASE + END_PRINT_EXT_FLUSH) {
        memcpy(frame_printed, printed, sizeof(printed));
        frame_printed_count = printed_count;
        printed_count = 0;
    }
    __real_x1_endPrintExtFunc(order, command, param);
}

static int was_printed(int value) {
    int i;

    for (i = 0; i < frame_printed_count; i++)
        if (frame_printed[i] == value)
            return 1;
    return 0;
}

/* ---- The device and the pictures ---- */
static ZrContext *context;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

static void write_picture(const char *name) {
    static unsigned char rgb[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3];
    char path[256];
    int i;

    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++) {
        rgb[i * 3 + 0] = pixels[i * 4 + 0];
        rgb[i * 3 + 1] = pixels[i * 4 + 1];
        rgb[i * 3 + 2] = pixels[i * 4 + 2];
    }
    mkdir(ZOHAR_TEST_OUTPUT_DIR, 0755);
    mkdir(PICTURE_FOLDER, 0755);
    snprintf(path, sizeof(path), "%s/%s", PICTURE_FOLDER, name);
    if (stbi_write_png(path, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 3, rgb, ZR_GAME_WIDTH * 3))
        printf("  wrote %s\n", path);
}

/* ---- The shop record, read from the disc file ---- */
static unsigned short record[SHOP_RECORD_SIZE / 2];
static const unsigned int column_kind[7] = {1, 3, 5, 4, 3, 5, 4};

static void read_shop_record(void) {
    static unsigned char file[0x2000];

    CHECK(x1_xglCdReadFile("data\\endou\\shop\\shopdata.bin", file, 0, 1) > 0);
    memcpy(record, file + (SHOP_NUMBER - 1) * SHOP_RECORD_SIZE, SHOP_RECORD_SIZE);
}

/* The buy list of category `category` is the column of the record, up to its first 0. */
static void check_stock(int category) {
    int i;
    int count = 0;

    for (i = 0; i < 20 && record[category * 20 + i] != 0; i++) {
        CHECK(x1_MenuSortGet(0, i) == (int)((column_kind[category] << 16) + record[category * 20 + i]));
        count++;
    }
    CHECK(x1_MenuSortGet(0, count) == 0);
    printf("stock of category %d: %d entries, first 0x%x\n", category, count, x1_MenuSortGet(0, 0));
}

/* ---- The play ---- */
enum { PRESS_NONE = 0 };

typedef struct Step {
    int frame;
    unsigned short press;
    const char *picture;
    int check;
} Step;

enum {
    CHECK_NONE,
    CHECK_ITEM_STOCK,
    CHECK_BOUGHT_THREE,
    CHECK_BOUGHT_TO_LIMIT,
    CHECK_REFUSED,
    CHECK_WEAPON_STOCK,
    CHECK_WEAPON_COMPARE,
    CHECK_SOLD_TWO
};

static const Step steps[] = {
    {30, PAD_CIRCLE, "01_mode_select.png", CHECK_NONE},    /* Buy */
    {60, PAD_CIRCLE, "02_buy_list.png", CHECK_ITEM_STOCK}, /* the first item */
    {80, PAD_UP, 0, CHECK_NONE},
    {90, PAD_UP, "03_quantity.png", CHECK_NONE},
    {100, PAD_CIRCLE, 0, CHECK_NONE},
    {125, PAD_CIRCLE, "04_confirm.png", CHECK_NONE}, /* Yes */
    {150, PAD_CIRCLE, "05_result.png", CHECK_BOUGHT_THREE},
    {170, PAD_DOWN, 0, CHECK_NONE}, /* the second item, 97 held */
    {190, PAD_CIRCLE, 0, CHECK_NONE},
    {210, PAD_RIGHT, "06_quantity_limit.png", CHECK_NONE}, /* a page of 10 asked */
    {225, PAD_CIRCLE, 0, CHECK_NONE},
    {245, PAD_CIRCLE, 0, CHECK_NONE},
    {270, PAD_CIRCLE, 0, CHECK_BOUGHT_TO_LIMIT},
    {290, PAD_CIRCLE, 0, CHECK_NONE}, /* refused: 99 held */
    {300, PRESS_NONE, 0, CHECK_REFUSED},
    {310, PAD_RIGHT, 0, CHECK_NONE}, /* character weapons */
    {340, PRESS_NONE, "07_weapon_compare.png", CHECK_WEAPON_STOCK},
    {345, PRESS_NONE, 0, CHECK_WEAPON_COMPARE},
    {360, PAD_CROSS, 0, CHECK_NONE},
    {385, PAD_DOWN, 0, CHECK_NONE}, /* Sell */
    {400, PAD_CIRCLE, 0, CHECK_NONE},
    {430, PAD_CIRCLE, "08_sell_list.png", CHECK_NONE}, /* the Med Kits */
    {450, PAD_UP, 0, CHECK_NONE},
    {465, PAD_CIRCLE, "09_sell_quantity.png", CHECK_NONE},
    {490, PAD_CIRCLE, "10_sell_confirm.png", CHECK_NONE}, /* Yes */
    {515, PRESS_NONE, "11_sold.png", CHECK_SOLD_TWO},
    {520, PAD_CIRCLE, 0, CHECK_NONE},
    {545, PAD_CROSS, 0, CHECK_NONE},
    {570, PAD_CROSS, 0, CHECK_NONE}, /* leave the shop */
};

static int frame;
static int next_step;
static int money_start;
static int med_kit_price;
static int med_kit_s_price;
static int session_ok;

static void do_check(int check) {
    int money = x1_dataMoneyBoxChk();
    int i;

    switch (check) {
    case CHECK_ITEM_STOCK: check_stock(0); break;
    case CHECK_BOUGHT_THREE:
        printf("bought 3 Med Kits at %d: box %d, money %d -> %d\n", med_kit_price, x1_dataItmBoxChk(1), money_start,
               money);
        CHECK(x1_dataItmBoxChk(1) == 3);
        CHECK(money == money_start - 3 * med_kit_price);
        money_start = money;
        break;
    case CHECK_BOUGHT_TO_LIMIT:
        printf("bought to the limit at %d: box %d, money %d -> %d\n", med_kit_s_price, x1_dataItmBoxChk(2), money_start,
               money);
        CHECK(x1_dataItmBoxChk(2) == 99);
        CHECK(money == money_start - 2 * med_kit_s_price);
        money_start = money;
        buzzers = 0;
        break;
    case CHECK_REFUSED:
        printf("a purchase at 99 held: %d buzzer, box %d\n", buzzers, x1_dataItmBoxChk(2));
        CHECK(buzzers == 1);
        CHECK(x1_dataItmBoxChk(2) == 99);
        CHECK(x1_dataMoneyBoxChk() == money_start);
        break;
    case CHECK_WEAPON_STOCK: check_stock(1); break;
    case CHECK_WEAPON_COMPARE: {
        int weapon = record[20];
        const BattleAccessoryPriceRecord *accessory = (const BattleAccessoryPriceRecord *)x1_dataAccGet(weapon);
        short shown[7];

        memcpy(shown, x1_MenuShopPara.value, sizeof(shown));
        printf("comparison of weapon %d: STR %d VIT %d EATK %d EDEF %d DEX %d EVA %d AGL %d\n", weapon, shown[0],
               shown[1], shown[2], shown[3], shown[4], shown[5], shown[6]);
        printf("  accessory record %d: P.Def %d, E.Def %d\n", weapon, accessory->phyDefense, accessory->magicDefense);
        CHECK(shown[1] == accessory->phyDefense);
        CHECK(shown[3] == accessory->magicDefense);
        /* The panel prints the rows it was given. */
        for (i = 0; i < 7; i++)
            CHECK(was_printed(shown[i]));
        /* The function gives the same rows when called again. */
        x1_MenuShopParaSet2(weapon, 0);
        CHECK(memcmp(shown, x1_MenuShopPara.value, sizeof(shown)) == 0);
        break;
    }
    case CHECK_SOLD_TWO:
        printf("sold 2 Med Kits at %d each: box %d, money %d -> %d\n", (int)(med_kit_price * 0.5f), x1_dataItmBoxChk(1),
               money_start, money);
        CHECK(x1_dataItmBoxChk(1) == 1);
        CHECK(money == money_start + 2 * (int)(med_kit_price * 0.5f));
        CHECK(was_printed(2 * (int)(med_kit_price * 0.5f)));
        break;
    }
}

/* The shop's loop calls this at the top of every frame: the picture of the frame just shown
 * is read here and the buttons of the next frame are set. */
void x1_GameSnapShotCheck(void) {
    unsigned short press = 0;

    frame++;
    if (next_step < (int)(sizeof(steps) / sizeof(steps[0])) && frame == steps[next_step].frame) {
        const Step *step = &steps[next_step++];

        if (step->picture)
            write_picture(step->picture);
        do_check(step->check);
        press = step->press;
    }
    x1_PadData[0].pressed = press;
    x1_PadData[0].direction_pressed = press;
    x1_PadData[0].direction_repeated = press;
    if (frame > MAX_FRAMES) {
        printf("FAILED: the shop did not end\n");
        failures++;
        zrt_coop_request_exit(1);
    }
}

void x1_ControlEntry(void *argument) {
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
    x1_PartyDataInit();
    x1_PartyFriendOn(1);
    x1_PartyFriendOn(2);
    x1_PartyFriendOn(3);
    read_shop_record();

    x1_dataMoneyBoxInc(10000);
    for (i = 0; i < 97; i++)
        x1_dataItmBoxInc(2);
    money_start = x1_dataMoneyBoxChk();
    med_kit_price = ((BattleItemPriceRecord *)x1_dataItmGet(1))->price.value;
    med_kit_s_price = ((BattleItemPriceRecord *)x1_dataItmGet(2))->price.value;
    printf("shop %d, money %d, Med Kit %d, Med Kit S %d (97 held)\n", SHOP_NUMBER, money_start, med_kit_price,
           med_kit_s_price);
    CHECK(record[0] == 1 && record[1] == 2);

    x1_MenuShopMain(SHOP_NUMBER);
    printf("the shop ended after %d frames, %d of %d steps\n", frame, next_step,
           (int)(sizeof(steps) / sizeof(steps[0])));
    CHECK(next_step == (int)(sizeof(steps) / sizeof(steps[0])));
    CHECK(zr_gpu_error_count(zr_context_gpu(context)) == 0);
    session_ok = 1;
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
    /* The names of the goods and the shop's texts are game text: the project pack holds them. */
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
    if (!session_ok)
        return 1;
    return failures ? 1 : 0;
}
