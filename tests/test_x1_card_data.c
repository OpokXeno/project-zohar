/* The card game's files, rules and one screen (ov10: card_fread.c, card_play_sound1.c,
 * ccu_038_exec_sub.c, card_disp.c) on the user's pack and a graphics device.
 *
 * CardMainInit reads the card game's files from the pack through CardFread, as the card game
 * does when it starts. Checked against the known facts of the data (documentation/formats/
 * minigame-data.md and game/minigames/xeno-card.md):
 *   - card.dat: the tag "CardData1.10", 148 cards, the kinds (82 battle, 38 event, 28
 *     situation cards) and the rarity letters (61 C, 32 U, 36 R, 19 P)
 *   - the fields of named cards: Lv 1 Shion (the first record), Swim Suit Shion, and the
 *     names of cards 0x6E and 0x80 with their font escapes
 *   - the card pictures CARDGRAP.BIN: one texture set of 0xBAB0 bytes per card
 *   - the 62 small layouts, the help pages and the computer decks are loaded, and every file
 *     the drawing code names is found
 *   - the initial collection that the first run writes into the save block
 * The battle music of the card game is loaded through the ported driver (CardPlaySound1).
 * Then the rules run on a prepared board: the opening draw, the cost and condition checks,
 * a command queued by a card (Realian Male queues a draw for the adjust phase) and run by
 * CardPlayCommandExecute, and the command that destroys the own board.
 * Last the View Cards screen runs frame by frame through CardMainProc and its pictures are
 * written to PICTURE_FOLDER.
 *
 * Exit code 77: the packs or a graphics device are missing. */
#include "shared.h"
#include "main/save_block.h"
#include "main/ssd_init.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_mc.h"
#include "main/xgl_pad.h"
#include "main/xgl_sound.h"
#include "main/xgl_thread.h"
#include "ov10/card_disp.h"
#include "ov10/card_enemy.h"
#include "ov10/card_fread.h"
#include "ov10/card_id.h"
#include "ov10/card_play_sound1.h"
#include "ov10/ccu_038_exec_sub.h"
#include "ov10/cgp.h"
#include "card_fread.h"       /* src/ov10/card_fread.h: CARD_TEXTURE */
#include "card_play_sound1.h" /* src/ov10/card_play_sound1.h: CardPlaySound1 */
#include "ssd/ssd_init.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_sound_hw.h"
#include "zohar/za.h"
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
#define PICTURE_FOLDER "/tmp/claude-1000/card-check"
#define VIEW_FRAMES 90
#define MENU_FRAMES 60

void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
void x1_xglRenderGlobalFadeInit(void);
void x1_overlay_init(void);
void x1_overlay_load(int overlay);
void x1_yNewRenderInit(void);
void x1_xglSoundInitial(void);
extern const char *x1_cardxtx_tbl[64];
extern void *x1_cardlex_tbl[64];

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

/* ---- The card data ---- */
static CardGameWork work;

static const char *card_name(int cardId) {
    return CARD_DATA_BUFFER + work.definitions[cardId].nameOffset;
}

static void check_card_data(void) {
    int kinds[5] = {0};
    int rarity[256] = {0};
    const CardDefinition *shion;
    const unsigned char *pictures;
    int i;

    CHECK(work.definitions != 0);
    if (!work.definitions)
        return;
    CHECK_INT(work.cardCount, 148);
    CHECK(memcmp(CARD_DATA_BUFFER + 4, "CardData1.10", 12) == 0);
    CHECK((char *)work.definitions == CARD_DATA_BUFFER + 0x10);
    CHECK_INT(x1_card_file_size("card.dat"), 22198);
    for (i = 0; i < work.cardCount; i++) {
        if (work.definitions[i].kind < 5)
            kinds[work.definitions[i].kind]++;
        rarity[work.definitions[i].rarity]++;
    }
    printf("kinds: %d battle, %d event, %d situation; rarity: %d C, %d U, %d R, %d P\n", kinds[1], kinds[2], kinds[4],
           rarity['C'], rarity['U'], rarity['R'], rarity['P']);
    CHECK_INT(kinds[1], 82);
    CHECK_INT(kinds[2], 38);
    CHECK_INT(kinds[4], 28);
    CHECK_INT(rarity['C'], 61);
    CHECK_INT(rarity['U'], 32);
    CHECK_INT(rarity['R'], 36);
    CHECK_INT(rarity['P'], 19);

    /* The first record, Lv 1 Shion (documentation/formats/minigame-data.md). */
    shion = &work.definitions[CARD_ID_LV_1_SHION];
    CHECK_INT(shion->kind, 1);
    CHECK_INT(shion->flags, 1);
    CHECK_INT(shion->reserveCost, 1);
    CHECK_INT(shion->playCost, 1);
    CHECK_INT(shion->operationDuration, 4);
    CHECK_INT(shion->attackType, 2);
    CHECK_INT(shion->attackPower, 1);
    CHECK_INT(shion->basePower, 1);
    CHECK_INT(shion->rarity, 'R');
    CHECK_INT(shion->identity, 0);
    CHECK_INT(shion->nameOffset, 0x14E0);
    CHECK_INT(shion->captionOffset, 0x14EB);
    CHECK(strcmp(card_name(CARD_ID_LV_1_SHION), "Lv 1 Shion") == 0);
    printf("card 0x%02x: %s; card 0x%02x: %s; card 0x6e: %s; card 0x80: %s\n", CARD_ID_LV_1_SHION,
           card_name(CARD_ID_LV_1_SHION), CARD_ID_SWIM_SUIT_SHION, card_name(CARD_ID_SWIM_SUIT_SHION), card_name(0x6E),
           card_name(0x80));
    CHECK(strstr(card_name(CARD_ID_SWIM_SUIT_SHION), "Shion") != 0);
    CHECK(strstr(card_name(0x6E), "BUSTER") != 0);
    CHECK(strstr(card_name(0x80), "mmerung") != 0);
    /* Every card has a caption and no description. */
    for (i = 0; i < work.cardCount; i++) {
        CHECK(work.definitions[i].captionOffset != 0);
        CHECK_INT(work.definitions[i].descriptionOffset, 0);
    }

    /* The card pictures: one texture set per card. */
    pictures = CARD_FILE("CARDGRAP.BIN");
    CHECK(pictures != 0);
    CHECK_INT(x1_card_file_size("CARDGRAP.BIN"), 148 * 0xBAB0);
    if (pictures) {
        for (i = 0; i < 148; i++) {
            const unsigned char *set = (const unsigned char *)CARD_TEXTURE(i);
            unsigned int size;

            memcpy(&size, set + 4, 4);
            CHECK(memcmp(set, "XTX", 4) == 0);
            CHECK_INT(size, 0xBAB0);
        }
    }

    /* The small layouts, the files the drawing code names, the help pages, the decks. */
    for (i = 0; i < CARD_SMALL_LEX_COUNT; i++)
        CHECK(x1_CardSmallLex(i) != 0);
    CHECK(x1_CardSmallLex(CARD_SMALL_LEX_COUNT) == 0);
    {
        static const char *const named[] = {"cardgrap.lex",
                                            "name.lex",
                                            "NewCard_B.lex",
                                            "NewCard_E.lex",
                                            "NewCard_S.lex",
                                            "card_kage.lex",
                                            "NewCardBase.bin",
                                            "line1.lex",
                                            "line4.lex",
                                            "line.xtx",
                                            "CardInfo0.bin",
                                            "CardInfo1.bin",
                                            "CardInfo2.bin",
                                            "card_Rare.xtx",
                                            "card_m_c.lex",
                                            "title\\window1.lex",
                                            "title\\window5.lex",
                                            "title\\window.bin",
                                            "title\\menu.bin",
                                            "game\\mat_fg.xtx",
                                            "game\\1p2p.xtx",
                                            "game\\Cur_Waku.xtx",
                                            "game\\cur2D_16.lex",
                                            "game\\cur2D_06.lex",
                                            "help\\Hmenu2.lex",
                                            "help\\help2.xtx",
                                            "title\\NewTitle.lex",
                                            "deckmake\\deck_gra.bin",
                                            "deckmake\\xg_ura_up.xtx",
                                            "game\\mat_hpatk.lex"};
        for (i = 0; i < (int)(sizeof(named) / sizeof(named[0])); i++) {
            if (!x1_card_file(named[i]))
                printf("FAILED: %s is not loaded\n", named[i]);
            CHECK(x1_card_file(named[i]) != 0);
        }
    }
    for (i = 0; i < 34; i++) {
        CHECK(x1_cardlex_tbl[i] != 0);
        CHECK(x1_cardxtx_tbl[i] != 0);
    }
    CHECK(x1_TitleMdlLst[0] == x1_card_file("title\\m_game.lex"));
    CHECK(x1_TitleMdlLst[5] == x1_card_file("title\\m_help.xtx"));
    CHECK(memcmp(x1_cpudeck[0].name, "1", 1) == 0);

    /* The first run wrote the initial collection and decks into the save block. */
    CHECK(work.save == (CardSaveData *)(x1_SaveData + X1_SAVE_MINIGAME_0));
    CHECK(work.save->flags & 1);
    printf("stored deck 0 checksum check: %d\n", x1_CardChkDeckRam(&work, 0, 0));
    {
        int owned = 0;
        for (i = 0; i < CARD_ID_COUNT; i++)
            owned += work.ownedCount[i];
        printf("owned cards after the first run: %d\n", owned);
        CHECK(owned > 0);
    }
}

/* ---- The rules on a prepared board ---- */
static void check_rules(void) {
    s16 deck[CARD_DECK_SIZE];
    CardPlaySide *side = &work.player;
    int hand;
    int yama;
    int i;

    /* A deck of 40: the stored deck 0 the first run wrote. */
    x1_CardCopyRam2Deck(deck, &work, 0);
    for (i = 0; i < CARD_DECK_SIZE; i++)
        CHECK(deck[i] >= 0 && deck[i] < 148);
    x1_CardPlayInitWork(side, deck);
    hand = x1_CardPlayHandCnt(&side->hand);
    yama = x1_CardPlayYamaCnt(side);
    printf("after the opening draw: %d in the hand, %d in the deck\n", hand, yama);
    CHECK_INT(hand, 6);
    CHECK_INT(yama, 34);
    CHECK_INT(x1_CardPlayBattleCnt(side), 0);
    CHECK_INT(x1_CardPlayJunkCnt(side), 0);

    /* The command queue: Realian Male queues a draw for the adjust phase. */
    memset(work.commandQueue, 0xFF, sizeof(work.commandQueue));
    work.command.step = 0;
    CHECK_INT(x1_CardPlayCommandPlay(0, CARD_COMMAND_REALIAN_MALE, &work, -1, -1), 1);
    CHECK_INT(x1_CardPlayCommandCheck(CARD_PHASE_ADJUST, work.commandQueue[0][0]), 1);
    CHECK_INT(work.commandQueue[0][0][CARD_QUEUE_COMMAND], CARD_COMMAND_DRAW_CARD);
    CHECK_INT(work.commandQueue[0][0][CARD_QUEUE_OPERAND], CARD_ID_REALIAN_MALE);
    /* The adjust phase runs it: the first frame shows the card, the second draws. */
    work.command.step = 0;
    x1_CardPlayCommandExecute(CARD_PHASE_ADJUST, &work);
    CHECK_INT(x1_CardPlayHandCnt(&side->hand), hand);
    x1_CardPlayCommandExecute(CARD_PHASE_ADJUST, &work);
    CHECK_INT(x1_CardPlayHandCnt(&side->hand), hand + 1);
    CHECK_INT(x1_CardPlayYamaCnt(side), yama - 1);
    CHECK_INT(work.commandQueue[0][0][CARD_QUEUE_PHASE], -1);
    CHECK_INT(x1_CardPlayCommandCheck(CARD_PHASE_ADJUST, work.commandQueue[0][0]), 0);

    /* A board with two battle cards and one disposal card, destroyed by the own command. */
    side->battle[0].battle.layers[0].cardId = CARD_ID_LV_1_SHION;
    side->battle[0].battle.layers[0].life = 4;
    side->battle[2].battle.layers[0].cardId = CARD_ID_SWIM_SUIT_SHION;
    side->battle[2].battle.layers[0].life = 3;
    side->disposal[1].battle.layers[0].cardId = CARD_ID_LV_1_SHION;
    side->disposal[1].battle.layers[0].life = 2;
    CHECK_INT(x1_CardPlayBattleCnt(side), 2);
    CHECK_INT(x1_CardPlayCntBtl(side, CARD_ID_LV_1_SHION), 1);
    CHECK_INT(x1_CardPlayCommandPlay(0, CARD_COMMAND_DESTROY_OWN_BOARD, &work, -1, -1), 1);
    CHECK_INT(side->battle[0].battle.layers[0].life, 0);
    CHECK_INT(side->battle[2].battle.layers[0].life, 0);
    CHECK_INT(side->disposal[1].battle.layers[0].life, 0);
    CHECK_INT(work.enemy.battle[0].battle.layers[0].life, 0);

    /* The attack type rule reads the card table: Lv 1 Shion attacks ballistic (2). */
    side->battle[0].battle.layers[0].life = 4;
    CHECK_INT(x1_CardChkAttackType(work.definitions, &side->battle[0].battle), 2);
}

/* ---- The test ---- */
static int run_ok;

void x1_ControlEntry(void *argument) {
    int frame;
    int ok;

    (void)argument;
    zrt_float_mode_enter();
    x1_xglSleep();
    x1_xglFontInitial();
    x1_xglRenderDispOn();
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80000000u);
    x1_xglSleep();

    /* What CardGameRoot does before its loop. */
    x1_yNewRenderInit();
    x1_xglRenderGlobalFadeInit();
    memset(&work, 0, sizeof(work));
    ok = x1_CardMainInit(&work);
    printf("CardMainInit: %d, %d card files loaded\n", ok, work.cardCount);
    CHECK_INT(ok, 1);
    check_card_data();

    /* The battle music through the ported driver. */
    x1_CardPlaySound1();
    printf("battle music: sequence handle %d, wave handle %d\n", x1_SoundWork.channels[0].sequence,
           x1_SoundWork.channels[0]._unmodeled_00);
    CHECK(x1_SoundWork.channels[0].sequence != 0xFFFF);

    if (work.definitions)
        check_rules();

    /* The title and its START menu, as CardGameRoot starts them. */
    for (frame = 1; frame <= MENU_FRAMES; frame++) {
        memset(&x1_PadData[0], 0, sizeof(x1_PadData[0]));
        CHECK(x1_CardMainProc(&work) != 0);
        x1_xglSleep();
    }
    read_frame();
    printf("menu frame %d: fase %d, %d lit pixels\n", MENU_FRAMES, work.fase, lit_pixels());
    CHECK_INT(work.fase, CARD_FASE_MENU);
    CHECK(lit_pixels() > 1000);
    write_picture("menu.png");

    /* The View Cards screen: the card list and the selected card, as the menu enters it. */
    x1_CardTitleInit(&work);
    work.fase = CARD_FASE_VIEW_CARDS;
    work.faseStep = 0;
    work.fadeOutTimer = 16;
    work.fadeOutStep = 8;
    work.command.step = 0;
    for (frame = 1; frame <= VIEW_FRAMES; frame++) {
        memset(&x1_PadData[0], 0, sizeof(x1_PadData[0]));
        if (frame == 60)
            x1_PadData[0].directions = PAD_DOWN; /* the list fills on the first scroll, as the menu sets it to */
        CHECK(x1_CardMainProc(&work) != 0);
        x1_xglSleep();
        if (frame == 50 || frame == 64 || frame == VIEW_FRAMES) {
            char name[64];

            read_frame();
            snprintf(name, sizeof(name), "view_cards_%03d.png", frame);
            printf("frame %d: fase %d step %d, %d lit pixels\n", frame, work.fase, work.faseStep, lit_pixels());
            CHECK(lit_pixels() > 1000);
            write_picture(name);
        }
    }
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
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);

    x1_overlay_init();
    x1_overlay_load(10);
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

    printf("%d checks, %d failures\n", checks, failures);
    if (!run_ok)
        return 1;
    return failures ? 1 : 0;
}
