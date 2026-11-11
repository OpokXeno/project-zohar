/* The Network Casino of overlay 11 (ov11/mini_g.c) on the user's pack and a graphics device.
 *
 * The casino's file is compiled into the test, so that the test reaches its work union and
 * its rules. Checked against the known facts of the data (documentation/formats/
 * minigame-data.md and game/minigames/network-casino.md):
 *   - CASINO.res: the bonus time 600, the reel step 32, the coin offers (100, 950, 4500 and
 *     8000 G), the Golden Dice for 10,000 coins, the sound ids of the slot payout (0x10004)
 *     and of sound 47 (0x20009), the debug word 0
 *   - the poker ranks of prepared hands, with the royal flush recognised only in spades
 *   - the scoring of slot pay lines (wild card, halved prizes, kinds), the stake check of
 *     linepay_check and the coin limit of AddCoin
 * Then the casino runs frame by frame with scripted pad input, the way TanakaTest runs it:
 * the menu, a slot spin with its payout, a poker round, a coin purchase, a prize purchase, the
 * data viewer's list and a sketch, and the exit. The coin and money balances are checked
 * after each game and pictures of every screen are written to PICTURE_FOLDER.
 *
 * Exit code 77: the packs or a graphics device are missing, or the render pack has no
 * casino twins (games/x1/convert/x1_texture_twin.cpp, rebuild with zconv twins). */
#include "mini_g.c"

#include "main/ssd_init.h"
#include "main/xgl_thread.h"
#include "ssd/ssd_init.h"
#include "x1_files.h"
#include "x1_sound_hw.h"
#include "x1_text.h"
#include "zohar/za.h"
#include "zohar/zfs.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <stdlib.h>
#include <sys/stat.h>

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
#define RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#define PICTURE_FOLDER "/tmp/claude-1000/minig-check"

void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
void x1_xglSoundInitial(void);
void x1_overlay_init(void);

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
#define CHECK_INT(value, expected)                                                                                     \
    do {                                                                                                               \
        long long checked_value = (long long)(value);                                                                  \
        checks++;                                                                                                      \
        if (checked_value != (long long)(expected)) {                                                                  \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #value, checked_value,                     \
                   (long long)(expected));                                                                             \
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

/* ---- The device and the pictures ---- */
static ZrContext *context;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

static int lit_pixels(void) {
    int lit = 0;
    int i;

    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++)
        if (pixels[i * 4] > 0x30 || pixels[i * 4 + 1] > 0x30 || pixels[i * 4 + 2] > 0x30)
            lit++;
    return lit;
}

/* Reads the last frame, writes it as name and checks that it shows something. */
static void picture(const char *name) {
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
        printf("  wrote %s (%d lit pixels)\n", path, lit_pixels());
    CHECK(lit_pixels() > 20000);
}

/* ---- Running the casino ---- */
static int last_result;

/* One frame of TanakaTest's loop with the given buttons newly pressed. */
static void frame_with(unsigned short pressed) {
    x1_PadData[0].pressed = pressed;
    x1_PadData[0].repeated = pressed;
    x1_PadData[0].buttons = pressed;
    memset(x1_PadData[0].axis, 0, sizeof(x1_PadData[0].axis));
    last_result = x1_MiniG_Main();
    x1_xglSleep();
}

static void frames(int count) {
    while (count-- > 0)
        frame_with(0);
}

/* ---- The rules ---- */

/* The rank a hand has by the rules of the game: ace low, and the royal flush only in spades
 * (the others score as a flush, documentation/game/minigames/network-casino.md). */
static int expected_rank(const short *hand) {
    int rank_count[13] = {0};
    int ranks[5];
    int pairs = 0;
    int flush = 1;
    int straight;
    int i;
    int j;

    for (i = 0; i < 5; i++) {
        ranks[i] = hand[i] % 13;
        rank_count[ranks[i]]++;
        flush &= hand[i] / 13 == hand[0] / 13;
    }
    for (i = 0; i < 13; i++)
        pairs += rank_count[i] * (rank_count[i] - 1) / 2;
    for (i = 0; i < 5; i++)
        for (j = i + 1; j < 5; j++)
            if (ranks[j] < ranks[i]) {
                int t = ranks[i];
                ranks[i] = ranks[j];
                ranks[j] = t;
            }
    straight = pairs == 0 && ranks[4] - ranks[0] == 4;
    if (flush && hand[0] / 13 == 0 && ranks[0] == 0 && ranks[1] == 9 && ranks[4] == 12)
        return POKER_HAND_ROYAL_STRAIGHT_FLUSH;
    if (flush && straight)
        return POKER_HAND_STRAIGHT_FLUSH;
    if (pairs == 6)
        return POKER_HAND_FOUR_OF_A_KIND;
    if (pairs == 4)
        return POKER_HAND_FULL_HOUSE;
    if (flush)
        return POKER_HAND_FLUSH;
    if (straight)
        return POKER_HAND_STRAIGHT;
    if (pairs == 3)
        return POKER_HAND_THREE_OF_A_KIND;
    return pairs == 2 ? POKER_HAND_TWO_PAIR : pairs == 1 ? POKER_HAND_ONE_PAIR : POKER_HAND_NONE;
}

static int rank_of(short a, short b, short c, short d, short e) {
    short hand[5] = {a, b, c, d, e};
    int i;

    for (i = 0; i < 5; i++)
        Gwork.poker_deal.cards.hand[i] = hand[i];
    CHECK_INT(PoCardCheck(), expected_rank(hand));
    return PoCardCheck();
}

static void check_rules(void) {
    struct SlotLine *line = &Gwork.slot.line[0];
    int balance;
    int money;

    /* CASINO.res. */
    CHECK_INT(ResData->bonus_duration, 600);
    CHECK_INT(ResData->reel_step, 32);
    CHECK_INT(RES_Coin_Rate(0), 100);
    CHECK_INT(RES_Coin_Rate(1), 950);
    CHECK_INT(RES_Coin_Rate(2), 4500);
    CHECK_INT(RES_Coin_Rate(3), 8000);
    CHECK_INT(RES_ShopDataCoin(2), 10000);
    CHECK(strcmp(RES_ShopDataName(2), "Golden Dice") == 0);
    CHECK_INT(ResData->sound_effect_id[CASINO_SE_SLOT_PAYOUT], 0x10004);
    CHECK_INT(ResData->sound_effect_id[47], 0x20009);
    CHECK_INT(RES_IsDebugMode(), 0);
    printf("CASINO.res: prize 2 '%s' for %d coins, coin offer 0 '%s' for %d G\n", RES_ShopDataName(2),
           RES_ShopDataCoin(2), RES_Coin_Info(0), RES_Coin_Rate(0));

    /* Poker: one hand of each rank, and the royal flush outside spades. */
    CHECK_INT(rank_of(0, 13, 2, 3, 4 + 26), POKER_HAND_ONE_PAIR);
    CHECK_INT(rank_of(0, 13, 2, 15, 4), POKER_HAND_TWO_PAIR);
    CHECK_INT(rank_of(5, 18, 31, 1, 2), POKER_HAND_THREE_OF_A_KIND);
    CHECK_INT(rank_of(3, 17, 31, 45, 7), POKER_HAND_STRAIGHT);
    CHECK_INT(rank_of(13, 15, 17, 20, 24), POKER_HAND_FLUSH);
    CHECK_INT(rank_of(5, 18, 31, 1, 14), POKER_HAND_FULL_HOUSE);
    CHECK_INT(rank_of(5, 18, 31, 44, 1), POKER_HAND_FOUR_OF_A_KIND);
    CHECK_INT(rank_of(27, 28, 29, 30, 31), POKER_HAND_STRAIGHT_FLUSH);
    CHECK_INT(rank_of(0, 9, 10, 11, 12), POKER_HAND_ROYAL_STRAIGHT_FLUSH);
    CHECK_INT(rank_of(26, 35, 36, 37, 38), POKER_HAND_FLUSH);
    CHECK_INT(rank_of(9, 10, 11, 12, 13), POKER_HAND_NONE);

    /* Slot lines: three 7s, two 7s and a joker (halved, rounded up), three jokers, the
     * Bunnie line (kind 2) and the Super 7 line (kind 3) with double pay. */
    Gwork.slot.double_pay = 0;
    line->pic[0] = line->pic[1] = line->pic[2] = 5;
    SlPrizeCheck(0);
    CHECK_INT(line->prize, 30);
    line->pic[1] = SLOT_PIC_WILD;
    SlPrizeCheck(0);
    CHECK_INT(line->prize, 15);
    line->prize = 99;
    line->pic[0] = line->pic[1] = line->pic[2] = SLOT_PIC_WILD;
    SlPrizeCheck(0);
    CHECK_INT(line->prize, 0);
    line->pic[0] = line->pic[1] = line->pic[2] = 4;
    SlPrizeCheck(0);
    CHECK_INT(line->prize, 1);
    CHECK_INT(line->kind, 2);
    Gwork.slot.double_pay = 1;
    line->pic[0] = line->pic[1] = line->pic[2] = 7;
    SlPrizeCheck(0);
    CHECK_INT(line->prize, 60);
    CHECK_INT(line->kind, 3);
    Gwork.slot.double_pay = 0;

    /* linepay_check: lines in the order 2, 1, 3, 0, 4 against a balance of 25. */
    balance = SaveWork->coin_balance;
    SaveWork->coin_balance = 25;
    {
        int i;
        for (i = 0; i < 5; i++) {
            Gwork.slot.line_pay[i] = 10;
            Gwork.slot.line_bet[i] = 1;
        }
    }
    linepay_check();
    CHECK_INT(Gwork.slot.line_pay[2], 10);
    CHECK_INT(Gwork.slot.line_pay[1], 10);
    CHECK_INT(Gwork.slot.line_pay[3], 0);
    CHECK_INT(Gwork.slot.line_bet[0], 0);
    CHECK_INT(Gwork.slot.line_bet[4], 0);

    /* AddCoin: the coins above 9,999,999 become 8 G each. */
    money = x1_dataMoneyBoxChk();
    SaveWork->coin_balance = CASINO_COIN_MAX - 10;
    AddCoin(25);
    CHECK_INT(SaveWork->coin_balance, CASINO_COIN_MAX);
    CHECK_INT(x1_dataMoneyBoxChk(), money + 15 * 8);
    SaveWork->coin_balance = balance;
}

/* ---- The test ---- */
static int run_ok;

static int casino_twins_present(void) {
    X1TextureSet *set = x1_texture_set_open("data\\tanaka\\BG.xtx");
    int ok = set != 0 && x1_texture_set_image_palette(set, 0, 8, X1_TEXTURE_FORMAT_INDEX_8, 1020, 0, 0) != 0;

    x1_texture_set_close(set);
    return ok;
}

static int skipped;

void x1_ControlEntry(void *argument) {
    int balance;
    int money;
    int payout;
    int i;

    (void)argument;
    zrt_float_mode_enter();
    x1_xglSleep();
    x1_xglFontInitial();
    x1_xglRenderDispOn();
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80000000u);
    x1_xglSleep();
    if (!casino_twins_present()) {
        printf("skipped: the render pack has no casino twins (rebuild it with zconv twins)\n");
        skipped = 1;
        zrt_coop_request_exit(0);
        return;
    }

    /* A save with 1,000 coins, 100,000 G and two bought sketches (01: tall, 03: wide). */
    memset(SaveWork, 0, sizeof(*SaveWork));
    SaveWork->coin_balance = 1000;
    SaveWork->prize_bought[6] = 1;
    SaveWork->prize_bought[8] = 1;
    x1_dataMoneyBoxInc(100000);

    x1_MiniG_Init();
    printf("music: sequence handle %d, wave handle %d\n", x1_SoundWork.channels[0].sequence,
           x1_SoundWork.channels[0]._unmodeled_00);
    CHECK(x1_SoundWork.channels[0].sequence != SOUND_HANDLE_NONE);
    check_rules();

    /* The menu. */
    frames(20);
    CHECK_INT(Gwork.modes.game, CASINO_MENU);
    picture("menu.png");

    /* Slot Machines, level 1. */
    frame_with(PAD_LEFT);
    frame_with(PAD_CIRCLE);
    frames(4);
    picture("menu_level.png");
    frame_with(PAD_CIRCLE);
    CHECK_INT(Gwork.modes.game, CASINO_SLOT);
    frames(20);
    CHECK_INT(Gwork.slot.help, 1);
    picture("slot_help.png");
    frame_with(PAD_RIGHT);
    CHECK_INT(Gwork.slot.help, 0);
    CHECK_INT(Gwork.slot.total_bet, 1);
    frames(2);
    balance = SaveWork->coin_balance;
    frame_with(PAD_CIRCLE);
    CHECK_INT(Gwork.slot.state, SLOT_STATE_SPINNING);
    CHECK_INT(SaveWork->coin_balance, balance - 1);
    frames(10);
    picture("slot_spin.png");
    for (i = 0; i < 3; i++) {
        frame_with(PAD_CIRCLE);
        frames(5);
    }
    for (i = 0; i < 60 && Gwork.slot.state == SLOT_STATE_SPINNING; i++)
        frames(1);
    CHECK(Gwork.slot.state != SLOT_STATE_SPINNING);
    payout = Gwork.slot.state == SLOT_STATE_PAYOUT ? Gwork.slot.payout : 0;
    printf("slot: lines [%d %d %d] [%d %d %d] [%d %d %d] [%d %d %d] [%d %d %d], payout %d, event %d\n",
           Gwork.slot.line[0].pic[0], Gwork.slot.line[0].pic[1], Gwork.slot.line[0].pic[2], Gwork.slot.line[1].pic[0],
           Gwork.slot.line[1].pic[1], Gwork.slot.line[1].pic[2], Gwork.slot.line[2].pic[0], Gwork.slot.line[2].pic[1],
           Gwork.slot.line[2].pic[2], Gwork.slot.line[3].pic[0], Gwork.slot.line[3].pic[1], Gwork.slot.line[3].pic[2],
           Gwork.slot.line[4].pic[0], Gwork.slot.line[4].pic[1], Gwork.slot.line[4].pic[2], payout, Gwork.slot.event);
    picture("slot_result.png");
    for (i = 0; i < 1200 && (Gwork.slot.state != SLOT_STATE_IDLE || Gwork.slot.event != 0); i++)
        frame_with(i % 20 == 0 ? PAD_CIRCLE : 0);
    CHECK_INT(Gwork.slot.state, SLOT_STATE_IDLE);
    CHECK_INT(SaveWork->coin_balance, balance - 1 + payout);
    frames(2);
    frame_with(PAD_CROSS);
    CHECK_INT(Gwork.modes.game, CASINO_MENU);
    frames(2);

    /* Poker, level 1: one round, no card kept. */
    frame_with(PAD_RIGHT);
    frame_with(PAD_CIRCLE);
    frames(2);
    frame_with(PAD_CIRCLE);
    CHECK_INT(Gwork.modes.game, CASINO_POKER);
    frames(10);
    picture("poker_ready.png");
    balance = SaveWork->coin_balance;
    frame_with(PAD_CIRCLE);
    for (i = 0; i < 300 && Gwork.poker_deal.seq != POKER_SEQ_SELECT; i++)
        frames(1);
    CHECK_INT(Gwork.poker_deal.seq, POKER_SEQ_SELECT);
    CHECK_INT(SaveWork->coin_balance, balance - 5);
    frames(5);
    picture("poker_select.png");
    frame_with(PAD_DOWN);
    frame_with(PAD_CIRCLE);
    for (i = 0; i < 300 && (Gwork.poker_deal.seq == POKER_SEQ_REPLACE || Gwork.poker_deal.seq == POKER_SEQ_SCORE); i++)
        frames(1);
    for (i = 0; i < 5; i++)
        CHECK(Gwork.poker_deal.cards.hand[i] >= 0 && Gwork.poker_deal.cards.hand[i] < 52);
    CHECK_INT(Gwork.poker_deal.hand_rank, expected_rank(Gwork.poker_deal.cards.hand));
    printf("poker: hand %d %d %d %d %d, rank %d, pot %d\n", Gwork.poker_deal.cards.hand[0],
           Gwork.poker_deal.cards.hand[1], Gwork.poker_deal.cards.hand[2], Gwork.poker_deal.cards.hand[3],
           Gwork.poker_deal.cards.hand[4], Gwork.poker_deal.hand_rank, Gwork.poker_deal.pot);
    frames(5);
    picture("poker_result.png");
    if (Gwork.poker_deal.seq == POKER_SEQ_DOUBLE_UP) {
        payout = Gwork.poker_deal.pot;
        CHECK_INT(payout, 5 * PokerRate[Gwork.poker_deal.hand_rank]);
        frame_with(PAD_DOWN);
        frame_with(PAD_CIRCLE);
        for (i = 0; i < 300 && Gwork.poker_deal.seq != POKER_SEQ_READY; i++)
            frames(1);
        CHECK_INT(SaveWork->coin_balance, balance - 5 + payout);
    } else {
        CHECK_INT(Gwork.poker_deal.seq, POKER_SEQ_READY);
        CHECK_INT(SaveWork->coin_balance, balance - 5);
    }
    frames(2);
    frame_with(PAD_CROSS);
    CHECK_INT(Gwork.modes.game, CASINO_MENU);
    frames(2);

    /* Coin exchange: 10 coins for 100 G. */
    frame_with(PAD_UP);
    frame_with(PAD_CIRCLE);
    frames(2);
    frame_with(PAD_CIRCLE);
    CHECK_INT(Gwork.modes.game, CASINO_COIN_EXCHANGE);
    frames(10);
    picture("coin.png");
    balance = SaveWork->coin_balance;
    money = x1_dataMoneyBoxChk();
    frame_with(PAD_CIRCLE);
    CHECK_INT(SaveWork->coin_balance, balance + 10);
    CHECK_INT(x1_dataMoneyBoxChk(), money - 100);
    frames(2);
    frame_with(PAD_CROSS);
    CHECK_INT(Gwork.modes.game, CASINO_MENU);
    frames(2);

    /* Prize exchange: the list and the Recovery Set (items 1, 5, 10 and 12) for 100 coins. */
    frame_with(PAD_DOWN);
    frame_with(PAD_CIRCLE);
    CHECK_INT(Gwork.modes.game, CASINO_SHOP);
    frames(10);
    CHECK_INT(MenuNum, 34);
    picture("shop.png");
    balance = SaveWork->coin_balance;
    {
        int item1 = x1_dataItmBoxChk(1);
        frame_with(PAD_CIRCLE);
        CHECK_INT(SaveWork->coin_balance, balance - 100);
        CHECK_INT(x1_dataItmBoxChk(1), item1 + 1);
    }
    frames(2);
    frame_with(PAD_CROSS);
    CHECK_INT(Gwork.modes.game, CASINO_MENU);
    frames(2);

    /* The data viewer: the list of the two sketches, then sketch 03 (wide). */
    frame_with(PAD_DOWN);
    frame_with(PAD_CIRCLE);
    CHECK_INT(Gwork.modes.game, CASINO_VIEWER);
    frames(10);
    CHECK_INT(cnt_122, 2);
    printf("viewer: \"%s\", \"%.40s...\"\n", x1_Cajino_GetTitle(0), x1_Cajino_GetInfo(0));
    CHECK(x1_Cajino_GetTitle(0)[0] != 0);
    picture("viewer.png");
    frame_with(PAD_DOWN);
    frames(2);
    frame_with(PAD_TRIANGLE);
    frames(10);
    CHECK_INT(mode_123, 1);
    CHECK_INT(pic_124, 2);
    picture("viewer_sketch.png");
    frame_with(PAD_CROSS);
    frames(2);
    CHECK_INT(mode_123, 0);
    frame_with(PAD_CROSS);
    CHECK_INT(Gwork.modes.game, CASINO_MENU);
    frames(2);

    /* Exit: the submenu closes with cross, then Down and circle leave. */
    frame_with(PAD_CROSS);
    frame_with(PAD_DOWN);
    frame_with(PAD_CIRCLE);
    frame_with(0);
    CHECK_INT(last_result, 1);
    for (i = 0; i < CASINO_TEX_BUFFER_COUNT; i++)
        CHECK(CasinoTextures[i] == 0);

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
    ZaBank *bank;
    /* A render pack built elsewhere (zconv twins) can be tried with X1_RENDER_PACK. */
    const char *render_pack = getenv("X1_RENDER_PACK") ? getenv("X1_RENDER_PACK") : RENDER_PACK;

    zrt_float_mode_enter();
    zlog_add_console_sink();
    if (!file_exists(MAIN_PACK) || !file_exists(render_pack)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, render_pack);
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
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, render_pack, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    /* The captions of the data viewer (ov11/cajino_get.c) are game text: the project pack holds them. */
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
    x1_xglCdInitial();
    /* The sound start of the game on a voice bank of the test. */
    bank = za_bank_create(ZA_SOUND_MEMORY_SIZE, X1_SOUND_HW_VOICES);
    if (!bank || x1_sound_hw_start_with_bank(bank) != 0) {
        printf("cannot start the sound driver\n");
        return 1;
    }
    memset(&x1_SsdWork, 0, sizeof(x1_SsdWork));
    x1_xglSoundInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    if (skipped)
        return 77;
    printf("%d checks, %d failures\n", checks, failures);
    if (!run_ok)
        return 1;
    return failures ? 1 : 0;
}
