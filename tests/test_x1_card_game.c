/* The match of the card game (overlay 10, cgp.c) on the user's data: the deck check of
 * card_deck_chk.c, card.dat and the board files of the match read through the card file module,
 * the start of a match (CardGameInit, CardPlayInitWork) and its first turns driven by
 * CardGameProc frame by frame, with scripted pad input for the player and the computer
 * playing the other side.
 *
 * The checks follow the original code of ov10/cgp.c and ov10/card_fread.c:
 *   - a stored deck has 40 cards, no card more than three times, no empty entry after the first
 *   - a match deals six cards to each hand from a 40-card deck
 *   - the phases of a turn run 0..6 for the player and 7..13 for the other side, and after
 *     phase 13 the turn counter advances (CGPNextTurnSub)
 *   - the board files CardGameInit reads are found again by their names, and the bytes of
 *     effect\atac_a.bin from 0x13000 on are those of effect\atac_b.bin (the original overlap)
 * Exit code 77 means that the pack is not there, or that the card table stayed empty. */
#include "main/nml_model_set.h"
#include "main/step_loop.h"
#include "main/xgl_cd.h"
#include "ov10/card_deck_chk.h"
#include "ov10/card_fread.h"
#include "ov10/card_play_sound1.h"
#define X1_CARD_SHOW_NATIVE
#include "ov10/card_show.h"
#include "ov10/cgp.h"
#include "x1_card_files.h"
#include "x1_files.h"
#include "x1_nml.h"
#include "x1_overlay.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"
#include "zohar/zstep.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

#define MAIN_PACK X1_TEST_MAIN_PACK
#define MATCH_FRAMES 6000
#define FIRST_TURNS 2 /* turns the scripted match must complete */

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

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (actual);                                                                             \
        long long expected_value = (expected);                                                                         \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value, expected_value);    \
        }                                                                                                              \
    } while (0)

/* The studio set-up CardGameRoot makes before CardMainInit (ov10/calc_vert_out_vec_edge.c). */
void x1_yNewRenderInit(void);
/* The picture tutorial (ov10/card_tutorial.c). */
void x1_CardTutorialInit(void);
int x1_CardTutorialProc(CardGameWork *work);
/* Model entry inspection helpers (main/nml_model_set.c). */
int x1_nmlModelEntryCount(void);
const LayoutStore *x1_nmlModelEntryLayout(int modelIndex);

/* ---- The test ---- */
static CardGameWork work;
static CardListWindow window;

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");

    if (probe)
        fclose(probe);
    return probe != 0;
}

static int cards_in(const s16 *cards, int count) {
    int n = 0;
    int i;

    for (i = 0; i < count; i++)
        if (cards[i] >= 0)
            n++;
    return n;
}

/* Cards on a side's board: battle and disposal slots. */
static int board_cards(const CardPlaySide *side) {
    int n = 0;
    int i;

    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
        n += side->battle[i].battle.layers[0].cardId >= 0;
        n += side->disposal[i].battle.layers[0].cardId >= 0;
    }
    return n;
}

static void check_deck_rules(void) {
    s16 deck[CARD_DECK_SIZE];
    int i;

    /* Sample decks of the test menu: T4 and T5 follow the rules, T1 has 26 copies of one card,
     * T3 four copies of card 0x18. */
    for (i = 0; i < CARD_DECK_SIZE; i++)
        deck[i] = x1_SampleDeck3[i];
    CHECK_INT(x1_CardDeckChk(deck), 1);
    for (i = 0; i < CARD_DECK_SIZE; i++)
        deck[i] = x1_SampleDeck4[i];
    CHECK_INT(x1_CardDeckChk(deck), 1);
    for (i = 0; i < CARD_DECK_SIZE; i++)
        deck[i] = x1_SampleDeck0[i];
    CHECK_INT(x1_CardDeckChk(deck), 0);
    for (i = 0; i < CARD_DECK_SIZE; i++)
        deck[i] = x1_SampleDeck2[i];
    CHECK_INT(x1_CardDeckChk(deck), 0);
    /* An empty entry after the first one makes the deck incomplete. */
    for (i = 0; i < CARD_DECK_SIZE; i++)
        deck[i] = x1_SampleDeck3[i];
    deck[20] = -1;
    CHECK_INT(x1_CardDeckChk(deck), 0);
}

/* The picture tutorial (card_tutorial.c): its frame and first page, then a page forward and the close button. */
static void check_tutorial(void) {
    x1_CardTutorialInit();
    CHECK(x1_card_file("tuto\\Tu_000.lex") != 0);
    CHECK(x1_card_file("tuto\\Tutorial.lex") != 0);
    CHECK(x1_card_file("tuto\\Tutorial.xtx") != 0);
    CHECK(x1_card_file("tuto\\Tu_000.xtx") != 0);
    work.command.input[0].pressed = 0;
    CHECK_INT(x1_CardTutorialProc(&work), 1);
    /* Next (0x0008): page 1 replaces page 0. */
    work.command.input[0].pressed = 0x0008;
    CHECK_INT(x1_CardTutorialProc(&work), 1);
    CHECK(x1_card_file("tuto\\Tu_001.xtx") != 0);
    CHECK(x1_card_file("tuto\\Tu_000.xtx") == 0);
    /* Close (0x0800) ends the viewer. */
    work.command.input[0].pressed = 0x0800;
    CHECK_INT(x1_CardTutorialProc(&work), 0);
    work.command.input[0].pressed = 0;
    x1_nml_frame_flip();
}

static void check_board_files(void) {
    static const char *const names[] = {"game\\dlow.lex", "game\\phase7.lex", "game\\tern.lex",
                                        "effect\\effect0.lex", "effect\\zan.bin", "effect\\atac_d.bin"};
    const unsigned char *first;
    const unsigned char *second;
    unsigned int i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        CHECK(x1_card_file(names[i]) != 0);
        CHECK(x1_card_file_size(names[i]) > 0);
    }
    /* effect\atac_a.bin: 15 frames of 0x1480 bytes. */
    CHECK_INT(x1_card_file_size("effect\\atac_a.bin"), 0x13380);
    first = x1_card_file("effect\\atac_a.bin");
    second = x1_card_file("effect\\atac_b.bin");
    CHECK(first != 0 && second != 0);
    if (first && second) {
        CHECK(memcmp(first + 0x13000, second, 0x380) == 0);
        CHECK(memcmp(first, "XTX", 3) == 0);
    }
}

static void check_menu_step_interpolation(void) {
    static const float menu_y[4] = {0.6787f, 0.33f, -0.0202f, -0.3692f};
    static const int selections[3] = {0, 1, 0};
    void *menu_model = x1_card_file("title\\menu1.lex");
    const char *menu_texture = (const char *)x1_card_file("title\\menu.bin");
    Matrix4 color;
    Matrix4 dir;
    int step;

    CHECK(menu_model != 0 && menu_texture != 0);
    if (menu_model == 0 || menu_texture == 0)
        return;

    memset(color, 0, sizeof(color));
    color[0][3] = color[1][3] = color[2][3] = color[3][3] = 1.0f;
    color[3][0] = color[3][1] = color[3][2] = 1.25f;
    memset(dir, 0, sizeof(dir));

    zstep_set_rates(30000, 120000);
    x1_cardShowDiscard();

    for (step = 0; step < 3; step++) {
        int i;

        x1_nmlModelFlushClear();
        x1_StepDrawReached = 0.25f;
        x1_cardShowPassBegin();
        for (i = 0; i < 4; i++) {
            Matrix4 place;

            memset(place, 0, sizeof(place));
            place[0][0] = place[1][1] = place[2][2] = place[3][3] = 1.0f;
            place[3][1] = menu_y[i];
            if (i == selections[step])
                x1_cardShowLight(&color, &dir);
            x1_cardShowPlace(&place);
            x1_cardShowTexture(menu_texture);
            x1_cardShowEntry(menu_model);
        }
        x1_cardShowPassEnd();

        CHECK_INT(x1_nmlModelEntryCount(), 4);
        for (i = 0; i < 4; i++) {
            const LayoutStore *layout = x1_nmlModelEntryLayout(i);

            CHECK(layout != 0);
            if (layout != 0) {
                CHECK(fabsf(layout->fields.place[3][1] - menu_y[i]) < 1.0e-5f);
                CHECK_INT((layout->fields.render_status & NML_RENDER_LIGHT) != 0, i == selections[step]);
            }
        }

        if (step > 0) {
            x1_nmlModelFlushClear();
            x1_StepDrawReached = 0.5f;
            x1_cardShowReplay();
            CHECK_INT(x1_nmlModelEntryCount(), 4);
            for (i = 0; i < 4; i++) {
                const LayoutStore *layout = x1_nmlModelEntryLayout(i);

                CHECK(layout != 0);
                if (layout != 0) {
                    CHECK(fabsf(layout->fields.place[3][1] - menu_y[i]) < 1.0e-5f);
                    CHECK_INT((layout->fields.render_status & NML_RENDER_LIGHT) != 0, i == selections[step]);
                }
            }
        }
    }

    x1_nmlModelFlushClear();
    x1_cardShowDiscard();
    x1_StepDrawReached = 1.0f;
    zstep_set_rates(30000, 30000);
}

int main(void) {
    ZfsSystem *files;
    int frame;
    int i;
    int seen[CARD_PHASES_PER_SIDE * 2];
    int phase_changes;
    int last_phase;
    int last_turn;
    int ended;
    int turns = FIRST_TURNS;
    int frames = MATCH_FRAMES;

    zrt_float_mode_enter();
    if (getenv("CARD_LOG"))
        zlog_add_console_sink();
    if (!file_exists(MAIN_PACK)) {
        printf("skipped: %s does not exist\n", MAIN_PACK);
        return 77;
    }
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(1);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0) {
        printf("cannot mount the pack\n");
        return 1;
    }
    x1_files_set_system(files);
    x1_overlay_init();
    x1_overlay_load(10);
    x1_xglCdInitial();

    check_deck_rules();

    /* CardMainInit sets up the card game as CardGameRoot starts it: the card table, the command
     * table, the save area and the files every screen draws with. */
    x1_yNewRenderInit();
    x1_CardMainInit(&work);
    if (work.definitions == 0) {
        printf("skipped: the card table is empty (%d checks, %d failures)\n", checks, failures);
        return failures ? 1 : 77;
    }
    CHECK(work.cardCount >= 148);
    CHECK(x1_card_file("card.dat") != 0);
    check_menu_step_interpolation();
    check_tutorial();

    /* A match as CardMainProc's exhibition starts it, the computer playing side 1. */
    for (i = 0; i < CARD_DECK_SIZE; i++) {
        work.playerDeck[i] = x1_SampleDeck3[i];
        work.enemyDeck[i] = x1_SampleDeck4[i];
    }
    x1_CardGameInit(&work);
    x1_CardPlayInitWork(&work.player, work.playerDeck);
    x1_CardPlayInitWork(&work.enemy, work.enemyDeck);
    work.flags |= CGP_FLAG_SIDE1_AUTO;
    /* CARD_TURNS=n plays n turns instead (CARD_AUTO=1 lets the computer play both sides): a longer
     * hand-run of the rules. */
    if (getenv("CARD_TURNS")) {
        turns = atoi(getenv("CARD_TURNS"));
        frames = turns * 3000;
    }
    if (getenv("CARD_AUTO"))
        work.flags |= CGP_FLAG_SIDE0_AUTO;
    check_board_files();

    CHECK_INT(work.command.phase, CARD_PHASE_DRAW);
    CHECK_INT(work.command.turn, 0);
    CHECK_INT(cards_in(work.player.hand.cards, 40), 6);
    CHECK_INT(cards_in(work.enemy.hand.cards, 40), 6);
    CHECK_INT(cards_in(work.player.deck, 40), 34);
    CHECK_INT(cards_in(work.enemy.deck, 40), 34);
    printf("dealt: player hand %d deck %d, enemy hand %d deck %d\n", cards_in(work.player.hand.cards, 40),
           cards_in(work.player.deck, 40), cards_in(work.enemy.hand.cards, 40), cards_in(work.enemy.deck, 40));

    memset(seen, 0, sizeof(seen));
    phase_changes = 0;
    last_phase = work.command.phase;
    last_turn = work.command.turn;
    seen[last_phase] = 1;
    ended = 0;
    for (frame = 0; frame < frames && !ended; frame++) {
        u16 pressed = 0;

        /* The player: Circle every eighth frame accepts the offers and places cards. Every 64
         * frames Cross closes a message the last Circle may have opened, Square asks to end the
         * phase and the next Circle confirms it. */
        if (frame % 8 == 4 && frame % 64 != 60)
            pressed |= PAD_CIRCLE;
        if (frame % 64 == 56)
            pressed |= PAD_CROSS;
        if (frame % 64 == 60)
            pressed |= 0x0080;
        work.command.input[0].pressed = pressed;
        work.command.input[0].held = pressed;
        work.command.input[0].repeat = pressed;
        work.command.input[1].pressed = 0;
        work.command.input[1].held = 0;
        work.command.input[1].repeat = 0;
        x1_CardGameProc(0, &window, &work, 0);
        /* What the render step does after each frame: the model library's flush ends the
         * frame's entries and flips its frame memory. Flipping the memory alone would leave
         * the entries (the parent records among them) on records the flip later reuses. */
        x1_nmlModelFlushClear();

        if (work.command.phase != last_phase || work.command.turn != last_turn) {
            phase_changes++;
            if (getenv("CARD_LOG"))
                printf("frame %5d: turn %d phase %d\n", frame, work.command.turn, work.command.phase);
            if ((u16)work.command.phase < CARD_PHASES_PER_SIDE * 2)
                seen[work.command.phase] = 1;
            /* A phase only ever moves on to the next one, and the turn after phase 13. */
            if (work.command.turn == last_turn)
                CHECK_INT(work.command.phase, last_phase + 1);
            else
                CHECK(work.command.turn == last_turn + 1 && work.command.phase == 0 && last_phase == 13);
            last_phase = work.command.phase;
            last_turn = work.command.turn;
        }
        if (getenv("CARD_LOG") && frame % 2000 == 1999)
            printf("frame %5d: turn %d phase %d step %d timer %d flow %d error %d/%d cursor %d/%d\n", frame,
                   work.command.turn, work.command.phase, work.command.step, (s16)work.command.phaseTimer,
                   work.command.flowRequest, work.errorMessKind, work.errorMessReason, work.cursorZone,
                   work.cursorIndex);
        if (work.command.turn >= turns)
            ended = 1;
        if (work.command.flowRequest >= CARD_FLOW_ENEMY_DECK_OUT && work.command.flowRequest <= CARD_FLOW_FINAL_ROUND)
            ended = 1;
    }
    printf("after %d frames: turn %d, phase %d, %d phase changes; player hand %d deck %d, enemy hand %d deck %d\n",
           frame, work.command.turn, work.command.phase, phase_changes, cards_in(work.player.hand.cards, 40),
           cards_in(work.player.deck, 40), cards_in(work.enemy.hand.cards, 40), cards_in(work.enemy.deck, 40));
    printf("board: player %d cards, junk %d, sute %d; enemy %d cards, junk %d, sute %d\n", board_cards(&work.player),
           cards_in(work.player.junk, 40), cards_in(work.player.sute, 40), board_cards(&work.enemy),
           cards_in(work.enemy.junk, 40), cards_in(work.enemy.sute, 40));
    CHECK(work.command.turn >= FIRST_TURNS);
    /* The player played cards from the hand (onto the board, or event cards to the junk pile) and
     * the computer put battle cards on the board. */
    CHECK(board_cards(&work.player) + cards_in(work.player.junk, 40) > 0);
    CHECK(board_cards(&work.enemy) > 0);
    for (i = 0; i < CARD_PHASES_PER_SIDE * 2; i++) {
        if (!seen[i])
            printf("phase %d was not seen\n", i);
        CHECK(seen[i]);
    }
    /* Cards came out of the decks: the draw phases drew from them. */
    CHECK(cards_in(work.player.deck, 40) < 34);
    CHECK(cards_in(work.enemy.deck, 40) < 34);
    CHECK_INT(zdbg_assert_count(ZDBG_KIND_INVARIANT), 0);

    x1_card_files_release();
    CHECK(x1_card_file("game\\dlow.lex") == 0);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
