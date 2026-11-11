/* The shop (main/menu_shop.c) on a graphics device, with the user's data.
 *
 * The shop is opened the way the field and the script native Runtime.enterShop open it,
 * with MenuShopMain(shop number), and played frame by frame with the buttons a player would
 * press. The field cannot reach a shop yet: shop terminals are shooting-system units, which
 * are not created in this port.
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
 * The list, box and price helpers of menu_1.c are not ported yet. This test carries weak
 * copies of the ones the shop calls, written after the original (src/main/menu_1.c); the
 * real ones replace them when menu_1.c joins the build.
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

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
#define RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#define PICTURE_FOLDER "/tmp/claude-1000/shop-check"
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

/* ---- The helpers of menu_1.c the shop calls, after the original ---- */
#define MENU1 __attribute__((weak))
#define SORT_LISTS 4
#define SORT_LENGTH 256

static int sort[SORT_LISTS][SORT_LENGTH];
static MenuListEntry lists[SORT_LISTS][SORT_LENGTH + 2];
static const char no_data_text[] = "No data.";

MENU1 void *x1_MenuSortAddrGet(int list) {
    return sort[list];
}
MENU1 int x1_MenuSortGet(int list, int index) {
    return sort[list][index];
}
MENU1 int x1_MenuSortCheck(int list) {
    int count = 0;

    while (sort[list][count] != 0)
        count++;
    return count;
}
/* The sell lists: the held entries of the item kinds in categoryMask, by id. Only the item
 * and event item kinds are kept by this copy; the equipment filters of the original are
 * not needed by the sale this test makes. */
MENU1 void x1_MenuSortSet(int list, int categoryMask, int filter) {
    int *entry = sort[list];
    int id;

    (void)filter;
    if (categoryMask & MENU_SORT_ITEM)
        for (id = 1; id < 255; id++)
            if (x1_dataItmBoxChk(id) > 0)
                *entry++ = (MENU_CATEGORY_ITEM << MENU_ENTRY_CATEGORY_SHIFT) + id;
    if (categoryMask & MENU_SORT_EVENT_ITEM)
        for (id = 1; id < 255; id++)
            if (x1_dataEvtBoxChk(id) > 0)
                *entry++ = (MENU_CATEGORY_EVENT_ITEM << MENU_ENTRY_CATEGORY_SHIFT) + id;
    *entry = 0;
}
MENU1 MenuTextEntry *x1_MenuTextGet(int index) {
    static MenuTextEntry entry;
    static const char *const empty[2] = {"", ""};
    const char **names = (const char **)empty;
    int id = index & MENU_ENTRY_ID_MASK;

    if (id != 0) {
        switch ((unsigned int)index >> MENU_ENTRY_CATEGORY_SHIFT) {
        case MENU_CATEGORY_ITEM: names = x1_dataItmNameGet(id); break;
        case MENU_CATEGORY_WEAPON: names = x1_dataWepNameGet(id); break;
        case MENU_CATEGORY_BULLET: names = x1_dataBltNameGet(id); break;
        case MENU_CATEGORY_ACCESSORY: names = x1_dataAccNameGet(id); break;
        case MENU_CATEGORY_FRAME: names = x1_dataFrmNameGet(id); break;
        case MENU_CATEGORY_ENGINE: names = x1_dataEngNameGet(id); break;
        }
    }
    entry.name = names[0];
    entry.auxiliary = names[1];
    entry.sortName = (const unsigned char *)names[0];
    return &entry;
}
MENU1 int x1_MenuBoxChk(int index) {
    int id = index & MENU_ENTRY_ID_MASK;

    switch ((unsigned int)index >> MENU_ENTRY_CATEGORY_SHIFT) {
    case MENU_CATEGORY_ITEM: return x1_dataItmBoxChk(id);
    case MENU_CATEGORY_EVENT_ITEM: return x1_dataEvtBoxChk(id);
    case MENU_CATEGORY_WEAPON: return x1_dataWpnBoxChk(id);
    case MENU_CATEGORY_BULLET: return x1_dataBltBoxChk(id);
    case MENU_CATEGORY_ACCESSORY: return x1_dataAccBoxChk(id);
    }
    return 0;
}
MENU1 int x1_MenuBoxInc(unsigned int index) {
    int id = index & MENU_ENTRY_ID_MASK;

    switch (index >> MENU_ENTRY_CATEGORY_SHIFT) {
    case MENU_CATEGORY_ITEM: x1_dataItmBoxInc(id); break;
    case MENU_CATEGORY_EVENT_ITEM: x1_dataEvtBoxInc(id); break;
    case MENU_CATEGORY_WEAPON: x1_dataWpnBoxInc(id); break;
    case MENU_CATEGORY_BULLET: x1_dataBltBoxInc(id); break;
    case MENU_CATEGORY_ACCESSORY: x1_dataAccBoxInc(id); break;
    case MENU_CATEGORY_AGWS: x1_PartyTakeAgwsOn(id); break;
    }
    return 0;
}
MENU1 int x1_MenuBoxDec(unsigned int index) {
    int id = index & MENU_ENTRY_ID_MASK;

    switch (index >> MENU_ENTRY_CATEGORY_SHIFT) {
    case MENU_CATEGORY_ITEM: x1_dataItmBoxDec(id); break;
    case MENU_CATEGORY_EVENT_ITEM: x1_dataEvtBoxDec(id); break;
    case MENU_CATEGORY_WEAPON: x1_dataWpnBoxDec(id); break;
    case MENU_CATEGORY_BULLET: x1_dataBltBoxDec(id); break;
    case MENU_CATEGORY_ACCESSORY: x1_dataAccBoxDec(id); break;
    }
    return 0;
}
/* The base price of the record of the entry; mode 1 (selling) halves it. The discount
 * levels of the save block are zero in this test, so every buying rate is 1. */
static int base_price(int index) {
    int id = index & MENU_ENTRY_ID_MASK;

    switch ((unsigned int)index >> MENU_ENTRY_CATEGORY_SHIFT) {
    case MENU_CATEGORY_ITEM: return ((BattleItemPriceRecord *)x1_dataItmGet(id))->price.value;
    case MENU_CATEGORY_WEAPON: return x1_batDatBuf.weapons[id - 1].price.value;
    case MENU_CATEGORY_BULLET: return ((BattleBulletPriceRecord *)x1_dataAttGet(id))->price.value;
    case MENU_CATEGORY_ACCESSORY: return ((BattleAccessoryPriceRecord *)x1_dataAccGet(id))->price.value;
    case MENU_CATEGORY_FRAME: return ((BattleFramePriceRecord *)x1_dataFrmGet(id))->price.value;
    case MENU_CATEGORY_ENGINE: return ((BattleEnginePriceRecord *)x1_dataEngGet(id))->price.value;
    }
    return 0;
}
MENU1 int x1_MenuBoxMoneyGet(int index, int priceMode) {
    int price;

    if ((index & MENU_ENTRY_ID_MASK) == 0)
        return 0;
    price = (int)(base_price(index) * 1.0f);
    if (priceMode == 1)
        price = (int)(price * 0.5f);
    return price;
}
static void list_fill(MenuListEntry *entry, int index, int mode) {
    entry->name = x1_MenuTextGet(index)->name;
    entry->amount = mode == MENU_SORT_FILTER_SHOP ? x1_MenuBoxMoneyGet(index, 0) : x1_MenuBoxChk(index);
    entry->flag = 0;
}
MENU1 MenuListEntry *x1_MenuListMake(int list, int mode) {
    MenuListEntry *entry = lists[list];
    int i;

    for (i = 0; sort[list][i] != 0; i++)
        list_fill(entry++, sort[list][i], mode);
    entry->amount = -1;
    entry->name = no_data_text;
    entry->flag = 0;
    entry[1].name = 0;
    return lists[list];
}
MENU1 MenuListEntry *x1_MenuListGet(int list) {
    return lists[list];
}
MENU1 unsigned short x1_MenuFaceEpidGet(int charId, int smallPortrait) {
    static const unsigned short large[12] = {3328, 3073, 3072, 3840, 3585, 3329, 3584, 3328, 3328, 3841, 4096, 3840};
    static const unsigned short small[16] = {1026, 1025, 1024, 1030, 1029, 1027, 1028, 1026,
                                             1026, 1031, 1032, 1030, 1033, 1033, 1033, 1033};

    if (charId == MENU_CHAR_KOSMOS)
        return smallPortrait ? 0x401 : 0xC01;
    if ((unsigned int)(charId - 1) < 12)
        return smallPortrait ? small[charId - 1] : large[charId - 1];
    return 0;
}
MENU1 int x1_MenuWeaponEquipCheck(int charId, int weaponId) {
    const BattleWeaponPriceRecord *weapon;

    if (charId == 0 || weaponId == 0)
        return 0;
    weapon = &x1_batDatBuf.weapons[weaponId - 1];
    if ((weapon->categoryMask & MENU_EQUIP_CLASS_CHARACTER) == 0)
        return 0;
    return (weapon->characterEquipMask & (0x8000 >> (charId - 1))) != 0;
}
MENU1 char *x1_MenuNumberTextGet(long long number, int digits, int leadingZeroes) {
    static char text[32];

    (void)digits;
    (void)leadingZeroes;
    snprintf(text, sizeof(text), "%lld", number);
    return text;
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
    mkdir("/tmp/claude-1000", 0755);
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
