/*
 * OV10 original TU 1: 0x00a00410..0x00a08670 (15 functions)
 */
#include "common.h"
#include "shared.h"
#include "card_play_sound1.h"
#include "ov10/card_id.h"
#include "ov10/card_fread.h"
#include "ov10/card_disp.h"
#include "ov10/card_enemy.h"
#include "main/xgl_mc.h"
#include "main/save_block.h"
#include "main/xgl_sound.h"
#include "main/ssd_1.h"
#include "main/xgl_cd.h"
#include "zohar/zmem.h"
#include "x1_text.h"

/*
 * Card master file (card.dat): CardFread loads it to CARD_DATA_BUFFER.
 * Layout: u16 card count at +0, 12-character version tag at +4, CardDefinition
 * table at +0x10.
 */
#define CARD_DATA_HEADER ((CardDataHeader *)CARD_DATA_BUFFER)
#define CARD_DATA_TAG_OFFSET 4
#define CARD_DATA_TAG ((u8 *)(CARD_DATA_BUFFER + CARD_DATA_TAG_OFFSET))
#define CARD_DATA_TAG_LENGTH 12
#define CARD_DATA_HEADER_SIZE 0x10 /* The definitions start after the header. */
#define CARD_DATA_TABLE ((CardDefinition *)(CARD_DATA_BUFFER + CARD_DATA_HEADER_SIZE))
typedef struct CardDataHeader {
    u16 count; /* +0x00: number of CardDefinition entries */
    u8 unmodeled_02[2];
} CardDataHeader;

/* "CardData1.10": the 13-byte version tag the file must carry. */
static u8 IDdata[13];

#define CARD_RESULT_WAIT_FRAMES 90 /* resultWait after a game ends before input is read */

/* Card list windows of the deck screens: cld0 on the left, cld1 and cldtmp on the right. */
#define CARD_LIST_BASE_COLOR 7
#define CARD_LIST_CURSOR_COLOR 15
#define CARD_LIST_TEXT_LENGTH 16
#define CARD_LIST_ROWS 9
#define CARD_LIST_LEFT_X 12
#define CARD_LIST_RIGHT_X 312

/*
 * The card game's files are found by the name CardFread read them under (x1_card_file). The
 * original read each one to a fixed address of upper memory and drew from there; the address
 * is noted beside each name below.
 */

/* Slots of CardGameWork.models[] and the resource CardMainInit gives each (address of the model store). */
enum CardModelSlot {
    CARD_MODEL_TITLE = 0,      /* title\NewTitle.lex */
    CARD_MODEL_VIEWER = 1,     /* deckmake\viewer.lex */
    CARD_MODEL_DECKLIST = 2,   /* deckmake\decklist.lex */
    CARD_MODEL_DECKMAKE = 3,   /* deckmake\deckmake.lex */
    CARD_MODEL_MAT_FG = 4,     /* game\mat_fg.lex */
    CARD_MODEL_MAT_MOJI = 5,   /* game\mat_moji.lex, or mat_mojiJ.lex without CARD_SAVE_LARGE_CARDS */
    CARD_MODEL_MAT_FG_2 = 6,   /* game\mat_fg.lex again */
    CARD_MODEL_MAT_MOJI_2 = 7, /* the same file as slot 5 */
    CARD_MODEL_BACKGROUND = 15 /* <BGFileNameList entry>.lex */
};

/* The title logo model. */
#define CARD_TITLE_MODEL_SLOT 14
#define CARD_TITLE_MODEL_ADDR CARD_FILE("title\\window1.lex") /* read to 0x01DA0000 */
#define CARD_TITLE_TEXTURE_ADDR CARD_FILE("title\\window.bin") /* read to 0x01DB5800 */
#define CARD_TITLE_MODEL_Y (-1.37f)
#define CARD_TITLE_MODEL_Z 0.1f
struct CardSoundPath {
    char name[34];
};

union CardSoundPathStorage {
    char bytes[40];
    struct CardSoundPath path;
};

static s16 MenuNo_1;
static s16 SubNo_2;
static s16 SubMenu_3;
static s16 ModeExit_4;
static u8 CCtimer_5;
static s16 Message_6;
static s16 MessageCnt_7;
static s16 p0num_17;
static s16 p1num_18;
static s16 vol_19;
static char *CardErrorList[6];

extern const union CardSoundPathStorage x1_cardBattle1SwdPath;
extern const union CardSoundPathStorage x1_cardBattle1SmdPath;
extern const union CardSoundPathStorage x1_cardJingle1SmdPath;
extern const union CardSoundPathStorage x1_cardBattle2SwdPath;
extern const union CardSoundPathStorage x1_cardBattle2SmdPath;
extern const union CardSoundPathStorage x1_cardJingle2SmdPath;
extern char x1_BGFileNameList[6][16];
extern char x1_cardLexExtension[];
extern char x1_cardXtxExtension[];

/*
 * The sound files went through scratch buffers of upper memory (0x01900000 for the banks and
 * sequences, 0x01C60000 for the jingles). The driver copies what it is sent, so here a file is
 * read into a block of its own size that is freed once it was sent.
 */
#define CARD_SOUND_SECTOR_BYTES 2048

/* A block for one sound file, in a scope of its own that CardSoundFree closes. */
typedef struct CardSoundBlock {
    ZmemScope *scope;
    void *data;
} CardSoundBlock;

static void CardSoundAlloc(CardSoundBlock *block, int size) {
    block->scope = 0;
    block->data = 0;
    if (size <= 0)
        return;
    block->scope = zmem_scope_open(ZMEM_SCREEN, "x1 card sound file");
    if (block->scope != 0)
        block->data = zmem_alloc(block->scope,
                                 (size_t)(size + CARD_SOUND_SECTOR_BYTES - 1) / CARD_SOUND_SECTOR_BYTES *
                                     CARD_SOUND_SECTOR_BYTES,
                                 64, "card sound file");
}

static void CardSoundFree(CardSoundBlock *block) {
    if (block->scope != 0)
        zmem_scope_close(block->scope);
    block->scope = 0;
    block->data = 0;
}

/* Reads path into a new block. Returns the read result, negative when there is no file. */
static int CardSoundRead(CardSoundBlock *block, const char *path, int notify) {
    CardSoundAlloc(block, x1_xglCdGetFileSize(path));
    if (block->data == 0)
        return -1;
    return x1_xglCdReadFile(path, block->data, 0, notify);
}

/* Loads the sound bank and the sequence of a battle, then starts the normal sequence. */
static void CardPlayBattleSound(const char *swdPath, const char *smdPath) {
    CardSoundBlock block;

    if (CardSoundRead(&block, swdPath, 0) > 0) {
        x1_xglSoundSendSwd(block.data, -1);
        while (x1_SsdSpuDmaCompleted(0) != 0) {
        }
    }
    CardSoundFree(&block);

    if (CardSoundRead(&block, smdPath, 0) > 0)
        x1_xglSoundSendSmd2(block.data, 0);
    CardSoundFree(&block);

    x1_xglSoundSequenceNormal2(0, 127);
}

/* Loads a jingle sequence, then starts the normal sequence. */
static void CardPlayJingle(const char *smdPath) {
    CardSoundBlock block;

    if (CardSoundRead(&block, smdPath, 1) > 0)
        x1_xglSoundSendSmd2(block.data, 0);
    CardSoundFree(&block);

    x1_xglSoundSequenceNormal2(0, 127);
}

/* Loads the battle 1 sound bank and sequence from the CD, then starts the normal sequence. */
void x1_CardPlaySound1(void) {
    struct CardSoundPath swdFile = x1_cardBattle1SwdPath.path;
    struct CardSoundPath smdFile = x1_cardBattle1SmdPath.path;

    CardPlayBattleSound(swdFile.name, smdFile.name);
}

/* Loads the first jingle sequence from the CD, then starts the normal sequence. */
void x1_CardPlaySound3(void) {
    struct CardSoundPath smdFile = x1_cardJingle1SmdPath.path;

    CardPlayJingle(smdFile.name);
}

/* Loads the battle 2 sound bank and sequence from the CD, then starts the normal sequence. */
void x1_CardPlaySound2(void) {
    struct CardSoundPath swdFile = x1_cardBattle2SwdPath.path;
    struct CardSoundPath smdFile = x1_cardBattle2SmdPath.path;

    CardPlayBattleSound(swdFile.name, smdFile.name);
}

/* Loads the second jingle sequence from the CD, then starts the normal sequence. */
void x1_CardPlaySound4(void) {
    struct CardSoundPath smdFile = x1_cardJingle2SmdPath.path;

    CardPlayJingle(smdFile.name);
}

/*
 * xglSoundLoadRequestSmd of name ("data\\sound\\smd\\<name>.SWD" and ".SMD") through a block that
 * holds the larger of the two files, freed afterwards.
 */
static void CardLoadRequestSmd(const char *name) {
    char path[64];
    int swdSize;
    int smdSize;
    CardSoundBlock block;

    snprintf(path, sizeof(path), "data\\sound\\smd\\%s.SWD", name);
    swdSize = x1_xglCdGetFileSize(path);
    snprintf(path, sizeof(path), "data\\sound\\smd\\%s.SMD", name);
    smdSize = x1_xglCdGetFileSize(path);
    CardSoundAlloc(&block, swdSize > smdSize ? swdSize : smdSize);
    if (block.data == 0)
        return;
    x1_xglSoundLoadRequestSmd(name, block.data);
    CardSoundFree(&block);
}

/*
 * Loads card.dat and checks its version tag against IDdata; the NUL of IDdata is
 * not compared. Returns the definition table, or 0 when the file or tag is bad.
 */
CardDefinition *x1_CardDataLoad(u16 *cardCount) {
    char loadedId[CARD_DATA_TAG_LENGTH + 1];
    u8 *tag;
    int i;
    int j;

    if (x1_CardFread(0, "card.dat") < 0) {
        printf("Card Data File Not Found!!\n");
        return 0;
    }

    *cardCount = CARD_DATA_HEADER->count;

    for (i = 0, tag = CARD_DATA_TAG; i < CARD_DATA_TAG_LENGTH; i++)
        loadedId[i] = *tag++;
    loadedId[i] = '\0';

    tag = CARD_DATA_TAG;
    for (j = 0; j < CARD_DATA_TAG_LENGTH; j++) {
        if (*tag++ != IDdata[j]) {
            printf("ID Not Mutch!!\n");
            return 0;
        }
    }

    return CARD_DATA_TABLE;
}

extern char x1_cardGraphicFileName[];

/* CARDGRAP.BIN (cardGraphicFileName), which the original read right behind the card master file, to 0x0100C000. */

/* Returns 1 when CardFread of the graphic file did not fail (returned a non-negative value). */
u32 x1_CardGraphicLoad(CardDefinition *definitions, u16 cardCount) {
    return (u32)~x1_CardFread(0, x1_cardGraphicFileName) >> 0x1F;
}

/*
 * Hides every card model, resets the title logo model slot and loads the three
 * title layout files and their textures. Called from CardMainProc when the
 * title screen is entered.
 */
void x1_CardTitleInit(CardGameWork *work) {
    int i;

    for (i = CARD_MODEL_COUNT - 1; i >= 0; i--)
        work->models[i].visible = 0;

    work->models[CARD_MODEL_TITLE].visible = 1;
    work->models[CARD_MODEL_BACKGROUND].visible = 1;
    x1_xglMatrixUnit(work->models[CARD_MODEL_MAT_FG].matrix);
    x1_xglMatrixUnit(work->models[CARD_MODEL_MAT_MOJI].matrix);
    x1_xglMatrixUnit(work->models[CARD_MODEL_BACKGROUND].matrix);

    work->rotStageCooldown = 0;
    work->rotStageVector[1] = work->rotStageVector[2] = work->rotStageVector[0] = 0.0f;
    work->models[CARD_TITLE_MODEL_SLOT].model = CARD_TITLE_MODEL_ADDR;
    work->models[CARD_TITLE_MODEL_SLOT].visible = 1;
    work->models[CARD_TITLE_MODEL_SLOT].texture = CARD_TITLE_TEXTURE_ADDR;
    work->rotStageFlag = 0;
    work->rotStageId = 0;
    work->rotStageActive = 0;

    x1_xglMatrixUnit(work->models[CARD_TITLE_MODEL_SLOT].matrix);
    work->models[CARD_TITLE_MODEL_SLOT].matrix[3][1] = CARD_TITLE_MODEL_Y;
    work->models[CARD_TITLE_MODEL_SLOT].matrix[3][2] = CARD_TITLE_MODEL_Z;

    x1_CardFread(0, "title\\m_game.lex");
    x1_CardFread(0, "title\\m_card.lex");
    x1_CardFread(0, "title\\m_help.lex");
    x1_CardFread(0, "title\\m_game.xtx");
    x1_CardFread(0, "title\\m_card.xtx");
    x1_CardFread(0, "title\\m_help.xtx");
    x1_TitleMdlLst[0] = CARD_FILE("title\\m_game.lex");
    x1_TitleMdlLst[1] = CARD_FILE("title\\m_game.xtx");
    x1_TitleMdlLst[2] = CARD_FILE("title\\m_card.lex");
    x1_TitleMdlLst[3] = CARD_FILE("title\\m_card.xtx");
    x1_TitleMdlLst[4] = CARD_FILE("title\\m_help.lex");
    x1_TitleMdlLst[5] = CARD_FILE("title\\m_help.xtx");
}

/* The loaded background file of the save's background index with the extension (.lex or .xtx). */
static void *CardBackgroundFile(CardGameWork *work, const char *extension) {
    char filename[32];

    strcpy(filename, x1_BGFileNameList[work->save->background]);
    strcat(filename, extension);
    return CARD_FILE(filename);
}

/*
 * Loads the background's layout and texture files, chosen by the save's background index.
 * The original read them over the old background at the same addresses, so the model slot
 * kept pointing at it. Here each background is a file of its own and the slot is pointed at
 * the new one.
 */
void x1_CMIBGInit(CardGameWork *work) {
    char filename[32];

    strcpy(filename, x1_BGFileNameList[work->save->background]);
    strcat(filename, x1_cardLexExtension);
    x1_CardFread(0, filename);

    strcpy(filename, x1_BGFileNameList[work->save->background]);
    strcat(filename, x1_cardXtxExtension);
    x1_CardFread(0, filename);

    work->models[CARD_MODEL_BACKGROUND].model = CardBackgroundFile(work, x1_cardLexExtension);
    work->models[CARD_MODEL_BACKGROUND].texture = CardBackgroundFile(work, x1_cardXtxExtension);
}

/* Save data block of the card game inside SaveData (the 0x300 bytes before the thumbnail). */
#define CARD_SAVE_OFFSET X1_SAVE_MINIGAME_0 /* Offset of the card save block in SaveData. */
_Static_assert(sizeof(CardSaveData) <= X1_SAVE_MINIGAME_SIZE, "the card save block fits its part of the save");
#define CARD_SAVE_INITIALIZED 0x01 /* CardSaveData.flags: the initial cards and decks were written. */
#define CARD_DECK_EMPTY 0xFF       /* Value of an empty deck slot, stored into both deck arrays. */
#define CARD_BACKGROUND_COUNT 6    /* BGFileNameList entries. */
#define CARD_CURSOR_KINDS 4        /* cursorLex / cursorXtx entries. */

/* Cursor kinds in cursorLex[] / cursorXtx[], named after the files CardMainInit stores. Entry 3 stays 0. */
enum CardCursorKind {
    CARD_CURSOR_2D_11 = 0,       /* game\cur2D_11.lex frames, game\cur2D.xtx */
    CARD_CURSOR_2D_01 = 1,       /* game\cur2D_01.lex frames, the same texture */
    CARD_CURSOR_FRAME_YELLOW = 2 /* game\Cur_WakuY.lex, game\Cur_Waku.xtx */
};
#define CARD_LIGHT_COUNT 4 /* Ambient light plus three parallel lights. */
#define CARD_FADE_LEVEL_FULL 0x80

/* Fixed load addresses of the resource files CardMainInit reads, in the order of their use.
 * Files at a constant distance from each other are written as base + n * size. */
#define CARD_CURSOR_LEX_FIRST CARD_FILE("game\\cur2D_11.lex") /* game\cur2D_11.lex, read to 0x01D00000 */
#define CARD_CURSOR_LEX_SECOND CARD_FILE("game\\cur2D_01.lex") /* game\cur2D_01.lex, read to 0x01D02000 */
#define CARD_FRAME_LEX_YELLOW CARD_FILE("game\\Cur_WakuY.lex") /* game\Cur_WakuY.lex, read to 0x01D08000 */
#define CARD_BLACK_LEX CARD_FILE("game\\black.lex") /* game\black.lex, drawn last by NewCMPGameModeExit, read to 0x01D06000 */
#define CARD_CURSOR_XTX CARD_FILE("game\\cur2D.xtx") /* game\cur2D.xtx, read to 0x01D20000 */
#define CARD_FRAME_XTX CARD_FILE("game\\Cur_Waku.xtx") /* game\Cur_Waku.xtx, read to 0x01D60000 */
#define CARD_MENU_ITEM_LEX CARD_FILE("title\\menu1.lex") /* title\menu1.lex: the item plates of the START menu, read to 0x0170B600 */
#define CARD_MENU_OPTION_LEX CARD_FILE("title\\menu2.lex") /* title\menu2.lex: the option row plates, read to 0x0170D600 */
#define CARD_MENU_TEXTURE CARD_FILE("title\\menu.bin") /* title\menu.bin: texture of both, read to 0x0170F600 */
/* The battle windows by their slot: the five layouts and the texture deckmake\battlewin.bin (slot 5). */
static const char *CardBattleWindowName(int n);
#define CARD_BATTLE_WINDOW(n) CARD_FILE(CardBattleWindowName(n))
#define CARD_BATTLE_WINDOW_TEXTURE ((const char *)CARD_BATTLE_WINDOW(5)) /* the sixth file */
#define CARD_TITLE_LEX CARD_FILE("title\\NewTitle.lex") /* title\NewTitle.lex, read to 0x01DE0000 */
#define CARD_TITLE_XTX CARD_FILE("title\\NewTitle.xtx") /* title\NewTitle.xtx, read to 0x01EF0000 */
#define CARD_VIEWER_LEX CARD_FILE("deckmake\\viewer.lex") /* deckmake\viewer.lex, read to 0x01DF0400 */
#define CARD_DECKLIST_LEX CARD_FILE("deckmake\\decklist.lex") /* deckmake\decklist.lex, read to 0x01DF6000 */
#define CARD_DECKMAKE_LEX CARD_FILE("deckmake\\deckmake.lex") /* deckmake\deckmake.lex, read to 0x01E00000 */
#define CARD_DECK_GRA_BIN CARD_FILE("deckmake\\deck_gra.bin") /* deckmake\deck_gra.bin: texture of the three deck screens, read to 0x01F30100 */
#define CARD_MAT_FG_LEX CARD_FILE("game\\mat_fg.lex") /* game\mat_fg.lex, read to 0x01E10000 */
#define CARD_MAT_FG_XTX CARD_FILE("game\\mat_fg.xtx") /* game\mat_fg.xtx, read to 0x01F70200 */
#define CARD_MAT_MOJI_LEX CARD_FILE("game\\mat_moji.lex") /* game\mat_moji.lex, read to 0x01E20000 */
#define CARD_MAT_MOJI_J_LEX CARD_FILE("game\\mat_mojiJ.lex") /* game\mat_mojiJ.lex, read to 0x01996000 */
#define CARD_MAT_MOJI_J_XTX CARD_FILE("game\\mat_mojiJ.xtx") /* game\mat_mojiJ.xtx, read to 0x0199A000 */


extern u8 x1_CardInitialDataPack[CARD_DECK_SIZE];
static float s_asIntensity[4][4];
static Vector4 s_asDirection[4];
extern void x1_xglLightIntensityParallel(void *light, int index, void *intensity);

/*
 * One-time setup of the card game, called from CardGameRoot with its function-static
 * work area: initializes the save data, loads the card data and resource files, places
 * the models and sets the camera and lights. Returns 1, or 0 when the card data or
 * card graphics cannot be loaded.
 */
int x1_CardMainInit(CardGameWork *work) {
    char filename[32];
    float modelScale[4];
    float eyePosition[4];
    StudioLight *light;
    u8 checksum;
    int i;
    int lightNo;

    work->save = (CardSaveData *)(x1_SaveData + CARD_SAVE_OFFSET);
    /* The first run writes the initial cards and decks into the save data. */
    if (!(work->save->flags & CARD_SAVE_INITIALIZED)) {
        work->save->flags |= CARD_SAVE_INITIALIZED;
        work->save->flags |= CARD_SAVE_LARGE_CARDS;
        checksum = 0;
        for (i = 0; i < CARD_DECK_SIZE; i++) {
            u8 id = x1_CardInitialDataPack[i];

            /* The five stored decks are written one after the other, not in an inner loop. */
            work->save->decks[0].cards[i] = id;
            checksum += id;
            work->save->decks[1].cards[i] = id;
            work->save->decks[2].cards[i] = id;
            work->save->decks[3].cards[i] = id;
            work->save->decks[4].cards[i] = id;
            x1_CardAddList(work, id);
        }
        checksum = ~checksum;
        work->save->decks[0].checksum = checksum;
        work->save->decks[1].checksum = checksum;
        work->save->decks[2].checksum = checksum;
        work->save->decks[3].checksum = checksum;
        work->save->decks[4].checksum = checksum;
    }
    for (i = 0; i < CARD_ID_COUNT; i++) {
        work->ownedCount[i] =
            (work->save->cardCounts[i / CARD_COUNTS_PER_BYTE] >> (i % CARD_COUNTS_PER_BYTE * CARD_COUNT_BITS)) &
            CARD_COUNT_MAX;
    }
    if (work->save->background >= CARD_BACKGROUND_COUNT)
        work->save->background = 0;
    for (i = 0; i < CARD_DECK_SIZE; i++) {
        work->playerDeck[i] = CARD_DECK_EMPTY;
        work->enemyDeck[i] = CARD_DECK_EMPTY;
    }
    {
        /* Two walking pointers: the original steps the placement matrix separately from the entry. */
        float (*matrix)[4] = work->models[CARD_MODEL_TITLE].matrix;
        CardModelEntry *model = work->models;

        for (i = 0; i < CARD_MODEL_COUNT; i++) {
            model->visible = 0;
            model->model = 0;
            model->texture = 0;
            x1_xglMatrixUnit(matrix);
            model++;
            matrix += sizeof(CardModelEntry) / sizeof(matrix[0]);
        }
    }
    work->commandIds = x1_CardCommandPlay;
    work->x1_cursor.selectionMode = 0;
    work->cursorZone = 0;
    work->cursorIndex = 0;
    work->highlightX = work->highlightY = work->highlightScaleX = work->highlightScaleY = 1.0f;
    work->cursorPos[0] = work->cursorPos[1] = work->cursorPos[2] = 0.0f;
    work->cursorPos[3] = 1.0f;
    for (i = 0; i < CARD_CURSOR_KINDS; i++) {
        work->cursorLex[i] = 0;
        work->cursorXtx[i] = 0;
    }
    work->fadeOutFlag = 0;
    work->rotStageFlag = 0;
    work->rotStageCooldown = 0;
    work->rotStageActive = 0;
    work->rotStageId = 0;
    work->fase = CARD_FASE_TITLE;
    work->definitions = x1_CardDataLoad(&work->cardCount);
    if (work->definitions == 0) {
        printf("Card Data Load ERROR!!!\n");
        return 0;
    }
    if (x1_CardGraphicLoad(work->definitions, work->cardCount) == 0) {
        printf("Card Graphic Load ERROR!!!\n");
        return 0;
    }
    /* Resource files, each read to its fixed address. */
    x1_CardFread(0, "game\\cur2D_11.lex");
    x1_CardFread(0, "game\\cur2D_12.lex");
    x1_CardFread(0, "game\\cur2D_13.lex");
    x1_CardFread(0, "game\\cur2D_14.lex");
    x1_CardFread(0, "game\\cur2D_15.lex");
    x1_CardFread(0, "game\\cur2D_16.lex");
    x1_CardFread(0, "game\\cur2D_01.lex");
    x1_CardFread(0, "game\\cur2D_02.lex");
    x1_CardFread(0, "game\\cur2D_03.lex");
    x1_CardFread(0, "game\\cur2D_04.lex");
    x1_CardFread(0, "game\\cur2D_05.lex");
    x1_CardFread(0, "game\\cur2D_06.lex");
    x1_CardFread(0, "game\\black.lex");
    x1_CardFread(0, "game\\Cur_WakuY.lex");
    x1_CardFread(0, "game\\Cur_WakuG.lex");
    x1_CardFread(0, "game\\Cur_WakuR.lex");
    x1_CardFread(0, "game\\Cur_WakuW.lex");
    x1_CardFread(0, "game\\waku6.lex");
    x1_CardFread(0, "game\\1p.lex");
    x1_CardFread(0, "game\\2p.lex");
    x1_CardFread(0, "game\\cur2D.xtx");
    x1_CardFread(0, "game\\Cur_Waku.xtx");
    x1_CardFread(0, "game\\1p2p.xtx");
    work->cursorLex[CARD_CURSOR_2D_11] = CARD_CURSOR_LEX_FIRST;
    work->cursorLex[CARD_CURSOR_2D_01] = CARD_CURSOR_LEX_SECOND;
    work->cursorLex[CARD_CURSOR_FRAME_YELLOW] = CARD_FRAME_LEX_YELLOW;
    work->cursorXtx[CARD_CURSOR_2D_11] = CARD_CURSOR_XTX;
    work->cursorXtx[CARD_CURSOR_2D_01] = CARD_CURSOR_XTX;
    work->cursorXtx[CARD_CURSOR_FRAME_YELLOW] = CARD_FRAME_XTX;
    x1_CardFread(0, "title\\window1.lex");
    x1_CardFread(0, "title\\window2.lex");
    x1_CardFread(0, "title\\window3.lex");
    x1_CardFread(0, "title\\window4.lex");
    x1_CardFread(0, "title\\window5.lex");
    x1_CardFread(0, "title\\window6.lex");
    x1_CardFread(0, "title\\window7.lex");
    x1_CardFread(0, "title\\window8.lex");
    x1_CardFread(0, "title\\window.bin");
    x1_CardFread(0, "deckmake\\comp.lex");
    x1_CardFread(0, "deckmake\\comp.xtx");
    x1_CardFread(0, "NewCardBase.bin");
    x1_CardFread(0, "name.lex");
    x1_CardFread(0, "cardgrap.lex");
    x1_CardFread(0, "NewCard_B.lex");
    x1_CardFread(0, "NewCard_E.lex");
    x1_CardFread(0, "NewCard_S.lex");
    x1_CardFread(0, "card_kage.lex");
    x1_CardFread(0, "title\\menu1.lex");
    x1_CardFread(0, "title\\menu2.lex");
    x1_CardFread(0, "title\\menu.bin");
    x1_CardFread(0, "line1.lex");
    x1_CardFread(0, "line2.lex");
    x1_CardFread(0, "line3.lex");
    x1_CardFread(0, "line4.lex");
    x1_CardFread(0, "line.xtx");
    x1_CardFread(0, "deckmake\\xg_ura_up.lex");
    x1_CardFread(0, "deckmake\\xg_ura_up.xtx");
    x1_CardFread(0, "o0.lex");
    x1_CardFread(0, "o1.lex");
    x1_CardFread(0, "o2.lex");
    x1_CardFread(0, "o3.lex");
    x1_CardFread(0, "o4.lex");
    x1_CardFread(0, "o5.lex");
    x1_CardFread(0, "o6.lex");
    x1_CardFread(0, "o7.lex");
    x1_CardFread(0, "o8.lex");
    x1_CardFread(0, "o9.lex");
    x1_CardFread(0, "s0.lex");
    x1_CardFread(0, "s1.lex");
    x1_CardFread(0, "s2.lex");
    x1_CardFread(0, "s3.lex");
    x1_CardFread(0, "s4.lex");
    x1_CardFread(0, "s5.lex");
    x1_CardFread(0, "s6.lex");
    x1_CardFread(0, "s7.lex");
    x1_CardFread(0, "s8.lex");
    x1_CardFread(0, "s9.lex");
    x1_CardFread(0, "Ftype_1.lex");
    x1_CardFread(0, "Ftype_2.lex");
    x1_CardFread(0, "Ftype_3.lex");
    x1_CardFread(0, "Ftype_4.lex");
    x1_CardFread(0, "Ftype_5.lex");
    x1_CardFread(0, "Ftype_6.lex");
    x1_CardFread(0, "Ftype_Any1.lex");
    x1_CardFread(0, "Ftype_No1.lex");
    x1_CardFread(0, "Ftype_Which.lex");
    x1_CardFread(0, "Btype_1.lex");
    x1_CardFread(0, "Btype_2.lex");
    x1_CardFread(0, "Btype_3.lex");
    x1_CardFread(0, "Btype_4.lex");
    x1_CardFread(0, "Btype_5.lex");
    x1_CardFread(0, "Btype_6.lex");
    x1_CardFread(0, "Btype_7.lex");
    x1_CardFread(0, "Btype_8.lex");
    x1_CardFread(0, "Atype_1.lex");
    x1_CardFread(0, "Atype_2.lex");
    x1_CardFread(0, "Atype_3.lex");
    x1_CardFread(0, "Atype_4.lex");
    x1_CardFread(0, "L0.lex");
    x1_CardFread(0, "L1.lex");
    x1_CardFread(0, "L2.lex");
    x1_CardFread(0, "L3.lex");
    x1_CardFread(0, "L4.lex");
    x1_CardFread(0, "L5.lex");
    x1_CardFread(0, "L6.lex");
    x1_CardFread(0, "L7.lex");
    x1_CardFread(0, "L8.lex");
    x1_CardFread(0, "L9.lex");
    x1_CardFread(0, "R0.lex");
    x1_CardFread(0, "R1.lex");
    x1_CardFread(0, "R2.lex");
    x1_CardFread(0, "R3.lex");
    x1_CardFread(0, "R4.lex");
    x1_CardFread(0, "R5.lex");
    x1_CardFread(0, "R6.lex");
    x1_CardFread(0, "R7.lex");
    x1_CardFread(0, "R8.lex");
    x1_CardFread(0, "R9.lex");
    x1_CardFread(0, "game\\field.lex");
    x1_CardFread(0, "card_m_c.lex");
    x1_CardFread(0, "card_m_u.lex");
    x1_CardFread(0, "card_m_r.lex");
    x1_CardFread(0, "card_m_p.lex");
    x1_CardFread(0, "CardInfo0.bin");
    x1_CardFread(0, "CardInfo1.bin");
    x1_CardFread(0, "CardInfo2.bin");
    x1_CardFread(0, "card_Rare.xtx");
    x1_CardFread(0, "help\\help1.lex");
    x1_CardFread(0, "help\\help2.lex");
    x1_CardFread(0, "help\\help3.lex");
    x1_CardFread(0, "help\\Hmenu1.lex");
    x1_CardFread(0, "help\\Hmenu2.lex");
    x1_CardFread(0, "help\\help1.xtx");
    x1_CardFread(0, "help\\help2.xtx");
    x1_CardFread(0, x1_cardBattleWin1LexName);
    x1_CardFread(0, x1_cardBattleWin2LexName);
    x1_CardFread(0, x1_cardBattleWin3LexName);
    x1_CardFread(0, x1_cardBattleWin4LexName);
    x1_CardFread(0, x1_cardBattleWin5LexName);
    x1_CardFread(0, x1_cardBattleWinBinName);
    x1_CardFread(0, "title\\NewTitle.lex");
    x1_CardFread(0, "deckmake\\viewer.lex");
    x1_CardFread(0, "deckmake\\decklist.lex");
    x1_CardFread(0, "deckmake\\deckmake.lex");
    x1_CardFread(0, "game\\mat_fg.lex");
    x1_CardFread(0, "game\\mat_moji.lex");
    x1_CardFread(0, "game\\mat_info.lex");
    x1_CardFread(0, "game\\mat_hpatk.lex");
    strcpy(filename, x1_BGFileNameList[work->save->background]);
    strcat(filename, x1_cardLexExtension);
    x1_CardFread(0, filename);
    x1_CardFread(0, "title\\NewTitle.xtx");
    x1_CardFread(0, "deckmake\\deck_gra.bin");
    x1_CardFread(0, "game\\mat_mojiJ.lex");
    x1_CardFread(0, "game\\mat_mojiJ.xtx");
    x1_CardFread(0, "game\\mat_fg.xtx");
    strcpy(filename, x1_BGFileNameList[work->save->background]);
    strcat(filename, x1_cardXtxExtension);
    x1_CardFread(0, filename);
    /* Model and texture addresses for the model slots. */
    work->models[CARD_MODEL_TITLE].model = CARD_TITLE_LEX;
    work->models[CARD_MODEL_TITLE].texture = CARD_TITLE_XTX;
    work->models[CARD_MODEL_VIEWER].model = CARD_VIEWER_LEX;
    work->models[CARD_MODEL_VIEWER].texture = CARD_DECK_GRA_BIN;
    work->models[CARD_MODEL_DECKLIST].model = CARD_DECKLIST_LEX;
    work->models[CARD_MODEL_DECKLIST].texture = CARD_DECK_GRA_BIN;
    work->models[CARD_MODEL_DECKMAKE].model = CARD_DECKMAKE_LEX;
    work->models[CARD_MODEL_DECKMAKE].texture = CARD_DECK_GRA_BIN;
    work->models[CARD_MODEL_MAT_FG].model = CARD_MAT_FG_LEX;
    work->models[CARD_MODEL_MAT_FG].texture = CARD_MAT_FG_XTX;
    if (work->save->flags & CARD_SAVE_LARGE_CARDS) {
        work->models[CARD_MODEL_MAT_MOJI].model = CARD_MAT_MOJI_LEX;
        work->models[CARD_MODEL_MAT_MOJI].texture = CARD_MAT_FG_XTX;
        work->models[CARD_MODEL_MAT_MOJI_2].model = CARD_MAT_MOJI_LEX;
        work->models[CARD_MODEL_MAT_MOJI_2].texture = CARD_MAT_FG_XTX;
    } else {
        work->models[CARD_MODEL_MAT_MOJI].model = CARD_MAT_MOJI_J_LEX;
        work->models[CARD_MODEL_MAT_MOJI].texture = CARD_MAT_MOJI_J_XTX;
        work->models[CARD_MODEL_MAT_MOJI_2].model = CARD_MAT_MOJI_J_LEX;
        work->models[CARD_MODEL_MAT_MOJI_2].texture = CARD_MAT_MOJI_J_XTX;
    }
    work->models[CARD_MODEL_MAT_FG_2].model = CARD_MAT_FG_LEX;
    work->models[CARD_MODEL_MAT_FG_2].texture = CARD_MAT_FG_XTX;
    work->models[CARD_MODEL_BACKGROUND].model = CardBackgroundFile(work, x1_cardLexExtension);
    work->models[CARD_MODEL_BACKGROUND].texture = CardBackgroundFile(work, x1_cardXtxExtension);
    for (i = 0; i < CARD_MODEL_COUNT; i++)
        x1_xglMatrixUnit(work->models[i].matrix);
    work->models[CARD_MODEL_TITLE].matrix[3][1] = 1.4728f;
    modelScale[0] = 1.13f;
    modelScale[1] = modelScale[2] = modelScale[3] = 1.0f;
    x1_xglMatrixScale(work->models[CARD_MODEL_VIEWER].matrix, work->models[CARD_MODEL_VIEWER].matrix, modelScale);
    x1_xglMatrixScale(work->models[CARD_MODEL_DECKLIST].matrix, work->models[CARD_MODEL_DECKLIST].matrix, modelScale);
    x1_xglMatrixScale(work->models[CARD_MODEL_DECKMAKE].matrix, work->models[CARD_MODEL_DECKMAKE].matrix, modelScale);
    x1_CardHelpFileLoad();
    x1_InitCpuDeck();
    x1_CardTitleInit(work);
    eyePosition[0] = 0.0f;
    eyePosition[1] = 0.0f;
    eyePosition[2] = 5.8f;
    eyePosition[3] = 1.0f;
    {
        float *cameraEye = &x1_xglStudioSelectGetActiveCamera(0)->position.vector.x;

        memcpy(cameraEye, eyePosition, sizeof(eyePosition));
    }
    /* Fade levels and light intensities. */
    x1_xglStudioGetLight(&light);
    work->fadeOutTimer = 0;
    work->modelFadeInTimer = 0;
    work->fadeOutColor[0] = work->fadeBaseColor[0] = CARD_FADE_LEVEL_FULL;
    work->fadeOutColor[1] = work->fadeBaseColor[1] = CARD_FADE_LEVEL_FULL;
    work->fadeOutColor[2] = work->fadeBaseColor[2] = CARD_FADE_LEVEL_FULL;
    work->fadeOutColor[3] = work->fadeBaseColor[3] = CARD_FADE_LEVEL_FULL;
    for (lightNo = 0; lightNo < CARD_LIGHT_COUNT; lightNo++) {
        if (lightNo == 0) {
            work->modelColor[0][0] = work->modelColorTarget[0][0] = s_asIntensity[0][0];
            work->modelColor[0][1] = work->modelColorTarget[0][1] = s_asIntensity[0][1];
            work->modelColor[0][2] = work->modelColorTarget[0][2] = s_asIntensity[0][2];
            work->modelColor[0][3] = work->modelColorTarget[0][3] = s_asIntensity[0][3];
            x1_xglLightIntensityAmbient(light, s_asIntensity);
        } else {
            x1_xglLightIntensityParallel(light, lightNo - 1, s_asIntensity[lightNo]);
            x1_xglLightAngle(light, lightNo - 1, &s_asDirection[lightNo]);
        }
    }
    return 1;
}

/* Prizes CardMainItemGetSub stores in item13, and the item box ids they add. */
#define PRIZE_CARD_PACK_821 0
#define PRIZE_CARD_PACK_822 1
#define PRIZE_PROMO_CARD 2
#define PRIZE_TUNED_CIRCUIT 3

/*
 * Clears the prize counts, then draws one card pack per round: pack 822 for an odd
 * xglSRand() result, pack 821 otherwise. The result is forced to 821 when flag 301 is clear.
 */
void x1_CardMainItemGetSub(int *prizes, int round) {
    prizes[PRIZE_CARD_PACK_821] = prizes[PRIZE_CARD_PACK_822] = prizes[PRIZE_PROMO_CARD] = prizes[PRIZE_TUNED_CIRCUIT] =
        0;

    if (round <= 0)
        return;

    {
        int remaining = round;

        do {
            int result = x1_xglSRand();

            if (x1_xglFlagsGet(301, 1) == 0)
                result = 0;
            if (result & 1)
                prizes[PRIZE_CARD_PACK_822]++;
            else
                prizes[PRIZE_CARD_PACK_821]++;
            remaining--;
        } while (remaining != 0);
    }
}

#define EVENT_ITEM_CARD_PACK_821 54
#define EVENT_ITEM_CARD_PACK_822 55
#define ACCESSORY_TUNED_CIRCUIT 142
#define PROMO_SELECT_SHION                                                                                             \
    1 /* prizes[PRIZE_PROMO_CARD] value that awards Swim Suit Shion; others award Swim Suit MOMO. */

/* main/data.c: the event item and accessory boxes. */
extern void x1_dataEvtBoxInc(int event);
extern void x1_dataAccBoxInc(int accessory);

/*
 * Gives the player the prizes of a won game: the card packs, the promotional card
 * (Swim Suit Shion when the prize is 1, otherwise Swim Suit MOMO) and the Tuned
 * Circuit. Then rebuilds the owned-card table from the packed save data.
 */
void x1_CardMainAddItemSub(CardGameWork *work, int *prizes) {
    int i;
    int shift;
    int packed;

    for (i = 0; i < prizes[PRIZE_CARD_PACK_821]; i++)
        x1_dataEvtBoxInc(EVENT_ITEM_CARD_PACK_821);
    for (i = 0; i < prizes[PRIZE_CARD_PACK_822]; i++)
        x1_dataEvtBoxInc(EVENT_ITEM_CARD_PACK_822);

    if (prizes[PRIZE_PROMO_CARD] != 0) {
        if (prizes[PRIZE_PROMO_CARD] == PROMO_SELECT_SHION)
            x1_CardAddList(work, CARD_ID_SWIM_SUIT_SHION);
        else
            x1_CardAddList(work, CARD_ID_SWIM_SUIT_MOMO);
    }

    if (prizes[PRIZE_TUNED_CIRCUIT] != 0)
        x1_dataAccBoxInc(ACCESSORY_TUNED_CIRCUIT);

    for (i = 0; i < CARD_ID_COUNT; i++) {
        packed = work->save->cardCounts[i / CARD_COUNTS_PER_BYTE];
        shift = i % CARD_COUNTS_PER_BYTE * CARD_COUNT_BITS;
        shift = packed >> shift;
        packed = shift & CARD_COUNT_MAX;
        work->ownedCount[i] = packed;
    }
}

extern float x1_atColor[4][4];
extern float x1_auColor[4][4];

#define EXIT_MENU_ITEM_COUNT 4
#define EXIT_MENU_SUB_COUNT 4

/* Pad bits of CardCommandInput.repeat. */
#define EXIT_PAD_START 0x0800
#define EXIT_PAD_UP 0x1000
#define EXIT_PAD_DOWN 0x4000
#define EXIT_PAD_CIRCLE 0x0020
#define EXIT_PAD_CROSS 0x0040

/* Items of the START menu (switch order of the original: 0, 2, 1, 3). */
#define EXIT_ITEM_HELP 0
#define EXIT_ITEM_OPTIONS 1
#define EXIT_ITEM_END_PHASE 2
#define EXIT_ITEM_GAME_OVER 3

/* CardSaveData.flags bits toggled by the option rows. */
#define CARD_SAVE_AUTO_P1 0x08
#define CARD_SAVE_AUTO_P2 0x04
#define CARD_SAVE_AUTO_SPIN 0x10

#define EXIT_MENU_FADE_ALPHA 0x80
#define EXIT_MENU_TEXT_FIRST 70        /* CardPlayTMessList: guide text per item, then per option row at +5 */
#define EXIT_MENU_TEXT_OPTION_OFFSET 5 /* The option row texts follow at +5. */

/* Return values: -1 closes the menu, 1 ends the phase. */
#define EXIT_RESULT_CLOSE (-1)
#define EXIT_RESULT_END_PHASE 1

/* exitMenuSub: -1 while the item list is active, otherwise the option row index. */
#define EXIT_SUB_NONE (-1)
#define EXIT_OPTION_AUTO_P1 0 /* First option row. */
#define EXIT_OPTION_AUTO_P2 1
#define EXIT_OPTION_HIDE_TURN 2
#define EXIT_OPTION_AUTO_SPIN 3

/*
 * START menu of the card game. CardGameProc opens it with flowRequest 6 and passes
 * the controller that pressed START. Up/down move the cursor, Circle confirms, Cross
 * cancels and START closes. Returns -1 when the menu closes, 1 for End Phase, 0 otherwise.
 */
int x1_NewCMPGameModeExit(int player, CardGameWork *work, int round) {
    float matrix[4][4];
    float placement[4][4];
    float position[4];
    float scale[4];
    u16 repeat;
    int result = 0;

    repeat = work->command.input[0].repeat;
    if (player)
        repeat = work->command.input[1].repeat;

    x1_xglFontDebugPrintf(24, 10, "Build:Nov 24 2002 11:02:50");

    position[0] = position[1] = 0.0f;
    position[2] = 1.01f;
    position[3] = 1.0f;
    scale[0] = scale[1] = 0.8f;
    scale[2] = scale[3] = 1.0f;
    x1_xglMatrixUnit(matrix);

    if (repeat & EXIT_PAD_UP) {
        if (work->command.exitMenuSub < 0) {
            if (work->command.exitMenuItem > 0) {
                work->command.exitMenuItem--;
                x1_xglSoundEffectNormalID(SE_CURSOR, 0);
            }
        } else if (work->command.exitMenuSub > 0) {
            work->command.exitMenuSub--;
            x1_xglSoundEffectNormalID(SE_CURSOR, 0);
        }
    } else if (repeat & EXIT_PAD_DOWN) {
        if (work->command.exitMenuSub < 0) {
            if (work->command.exitMenuItem < EXIT_MENU_ITEM_COUNT - 1) {
                work->command.exitMenuItem++;
                x1_xglSoundEffectNormalID(SE_CURSOR, 0);
            }
        } else if (work->command.exitMenuSub < EXIT_MENU_SUB_COUNT - 1) {
            work->command.exitMenuSub++;
            x1_xglSoundEffectNormalID(SE_CURSOR, 0);
        }
    }

    if (repeat & EXIT_PAD_START) {
        x1_xglSoundEffectNormalID(SE_CANCEL, 0);
        result = EXIT_RESULT_CLOSE;
    }

    if (repeat & EXIT_PAD_CROSS) {
        if (work->command.exitMenuSub < 0) {
            work->command.exitMenuItem = 0;
            x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            result = EXIT_RESULT_CLOSE;
        } else {
            work->command.exitMenuSub = EXIT_SUB_NONE;
            x1_xglSoundEffectNormalID(SE_CANCEL, 0);
        }
    } else if (repeat & EXIT_PAD_CIRCLE) {
        if (work->command.exitMenuSub < 0) {
            switch (work->command.exitMenuItem) {
            case EXIT_ITEM_HELP:
                work->fadeOutColor[3] = EXIT_MENU_FADE_ALPHA;
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                work->helpState = CARD_HELP_STATE_OPEN;
                work->menuPlayer = player;
                break;
            case EXIT_ITEM_END_PHASE:
                work->fadeOutColor[3] = EXIT_MENU_FADE_ALPHA;
                result = EXIT_RESULT_END_PHASE;
                break;
            case EXIT_ITEM_OPTIONS:
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                work->command.exitMenuSub = EXIT_OPTION_AUTO_P1;
                break;
            case EXIT_ITEM_GAME_OVER:
                work->fadeOutColor[3] = EXIT_MENU_FADE_ALPHA;
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                work->fadeOutStep = CARD_FADE_STEP;
                work->fadeOutTimer = CARD_FADE_TICKS;
                work->fase = CARD_FASE_TITLE;
                break;
            }
        } else {
            switch (work->command.exitMenuSub) {
            case EXIT_OPTION_AUTO_P1:
                work->save->flags = (work->save->flags & ~CARD_SAVE_AUTO_P1) |
                                    ((work->save->flags + CARD_SAVE_AUTO_P1) & CARD_SAVE_AUTO_P1);
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                break;
            case EXIT_OPTION_AUTO_P2:
                work->save->flags = (work->save->flags & ~CARD_SAVE_AUTO_P2) |
                                    ((work->save->flags + CARD_SAVE_AUTO_P2) & CARD_SAVE_AUTO_P2);
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                break;
            case EXIT_OPTION_HIDE_TURN:
                work->save->flags = (work->save->flags & ~CARD_SAVE_HIDE_TURN) |
                                    ((work->save->flags + CARD_SAVE_HIDE_TURN) & CARD_SAVE_HIDE_TURN);
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                break;
            case EXIT_OPTION_AUTO_SPIN:
                work->save->flags = (work->save->flags & ~CARD_SAVE_AUTO_SPIN) |
                                    ((work->save->flags + CARD_SAVE_AUTO_SPIN) & CARD_SAVE_AUTO_SPIN);
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                break;
            }
        }
    }

    /* Item plates. */
    x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, "\v\r\0\f\x18\x18\x18");
    if (work->command.exitMenuItem == 0) {
        x1_nmlModelSetLight(&x1_atColor, &x1_asDir);
        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardHelpFontCodes.code.text);
    } else {
        x1_nmlModelSetLight(&x1_auColor, &x1_asDir);
    }
    x1_xglFontPrint(0, 0, 0, "\031\003");
    x1_xglFontPrint(226, 138, CARD_TEXT_COLOR, x1_cardHelpLabel);
    position[1] = 0.58869994f;
    x1_xglMatrixTrans(placement, matrix, position);
    x1_xglMatrixScale(placement, placement, scale);
    x1_nmlModelSetPlace(&placement);
    x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
    x1_CardModelEntry(CARD_MENU_ITEM_LEX);

    x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, "\v\r\0\f\x18\x18\x18");
    if (work->command.exitMenuItem == 2) {
        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardHelpFontCodes.code.text);
        x1_nmlModelSetLight(&x1_atColor, &x1_asDir);
    } else {
        x1_nmlModelSetLight(&x1_auColor, &x1_asDir);
    }
    x1_xglFontPrint(0, 0, 0, "\031\003");
    x1_xglFontPrint(216, 175, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_OPTIONS));
    position[1] = 0.0098f;
    x1_xglMatrixTrans(placement, matrix, position);
    x1_xglMatrixScale(placement, placement, scale);
    x1_nmlModelSetPlace(&placement);
    x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
    x1_CardModelEntry(CARD_MENU_ITEM_LEX);

    x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, "\v\r\0\f\x18\x18\x18");
    if (work->command.exitMenuItem == 1) {
        x1_nmlModelSetLight(&x1_atColor, &x1_asDir);
        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardHelpFontCodes.code.text);
    } else {
        x1_nmlModelSetLight(&x1_auColor, &x1_asDir);
    }
    x1_xglFontPrint(0, 0, 0, "\031\003");
    x1_xglFontPrint(196, 213, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_END_PHASE));
    position[1] = 0.3f;
    x1_xglMatrixTrans(placement, matrix, position);
    x1_xglMatrixScale(placement, placement, scale);
    x1_nmlModelSetPlace(&placement);
    x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
    x1_CardModelEntry(CARD_MENU_ITEM_LEX);

    x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, "\v\r\0\f\x18\x18\x18");
    if (work->command.exitMenuItem == 3) {
        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardHelpFontCodes.code.text);
        x1_nmlModelSetLight(&x1_atColor, &x1_asDir);
    } else {
        x1_nmlModelSetLight(&x1_auColor, &x1_asDir);
    }
    x1_xglFontPrint(0, 0, 0, "\031\003");
    x1_xglFontPrint(206, 251, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_GAME_OVER));
    position[1] = -0.2792f;
    x1_xglMatrixTrans(placement, matrix, position);
    x1_xglMatrixScale(placement, placement, scale);
    x1_nmlModelSetPlace(&placement);
    x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
    x1_CardModelEntry(CARD_MENU_ITEM_LEX);

    if (work->command.exitMenuSub >= 0) {
        position[0] = 1.4374f;

        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardPlayerLabelFontCodes.text);
        if (work->command.exitMenuSub == EXIT_OPTION_AUTO_P1) {
            x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardPlayerAutoLabel.code.text);
            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
        }
        x1_xglFontPrint(0, 0, 0, "\031\003");
        if (work->save->flags & CARD_SAVE_AUTO_P1)
            x1_xglFontPrint(360, 155, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_N1P_AUTO));
        else
            x1_xglFontPrint(360, 155, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_N1P_MANUAL));
        position[1] = 0.4415f;
        x1_xglMatrixTrans(placement, matrix, position);
        x1_xglMatrixScale(placement, placement, scale);
        x1_nmlModelSetPlace(&placement);
        x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
        x1_CardModelEntry(CARD_MENU_OPTION_LEX);

        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardPlayerLabelFontCodes.text);
        if (work->command.exitMenuSub == EXIT_OPTION_AUTO_P2) {
            x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardPlayerAutoLabel.code.text);
            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
        }
        x1_xglFontPrint(0, 0, 0, "\031\003");
        if (work->save->flags & CARD_SAVE_AUTO_P2)
            x1_xglFontPrint(360, 193, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_N2P_AUTO));
        else
            x1_xglFontPrint(360, 193, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_N2P_MANUAL));
        position[1] = 0.1509f;
        x1_xglMatrixTrans(placement, matrix, position);
        x1_xglMatrixScale(placement, placement, scale);
        x1_nmlModelSetPlace(&placement);
        x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
        x1_CardModelEntry(CARD_MENU_OPTION_LEX);

        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardPlayerLabelFontCodes.text);
        if (work->command.exitMenuSub == EXIT_OPTION_HIDE_TURN) {
            x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardPlayerAutoLabel.code.text);
            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
        }
        x1_xglFontPrint(0, 0, 0, "\031\003");
        if (!(work->save->flags & CARD_SAVE_HIDE_TURN))
            x1_xglFontPrint(341, 230, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_TURN_INDICATOR_ON));
        else
            x1_xglFontPrint(341, 230, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_TURN_INDICATOR_OFF));
        position[1] = -0.1376f;
        x1_xglMatrixTrans(placement, matrix, position);
        x1_xglMatrixScale(placement, placement, scale);
        x1_nmlModelSetPlace(&placement);
        x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
        x1_CardModelEntry(CARD_MENU_OPTION_LEX);

        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardPlayerLabelFontCodes.text);
        if (work->command.exitMenuSub == EXIT_OPTION_AUTO_SPIN) {
            x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardPlayerAutoLabel.code.text);
            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
        }
        x1_xglFontPrint(0, 0, 0, "\031\003");
        if (!(work->save->flags & CARD_SAVE_AUTO_SPIN))
            x1_xglFontPrint(360, 265, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_AUTO_SPIN_OFF));
        else
            x1_xglFontPrint(360, 265, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_AUTO_SPIN_ON));
        position[1] = -0.40780002f;
        x1_xglMatrixTrans(placement, matrix, position);
        x1_xglMatrixScale(placement, placement, scale);
        x1_nmlModelSetPlace(&placement);
        x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
        x1_CardModelEntry(CARD_MENU_OPTION_LEX);
    }

    /* Title plate behind the menu and the guide text line. */
    x1_xglMatrixUnit(matrix);
    position[0] = 0.0f;
    position[1] = -1.2f;
    position[2] = 1.01f;
    scale[0] = scale[1] = 0.85f;
    x1_xglMatrixUnit(matrix);
    x1_xglMatrixTrans(matrix, matrix, position);
    x1_xglMatrixScale(matrix, matrix, scale);
    x1_nmlModelSetPlace(&matrix);
    x1_nmlModelSetTexture(CARD_TITLE_TEXTURE_ADDR);
    x1_CardModelEntry(CARD_TITLE_MODEL_ADDR);

    x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardMenuFooterFontCode);
    {
        char *guide;

        if (work->command.exitMenuSub < 0)
            guide = x1_CardPlayTMessList[EXIT_MENU_TEXT_FIRST + work->command.exitMenuItem];
        else
            guide = x1_CardPlayTMessList[EXIT_MENU_TEXT_FIRST + EXIT_MENU_TEXT_OPTION_OFFSET + work->command.exitMenuSub];
        x1_CardDispTxtSub(24, 322, guide, 23);
    }
    x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardMenuFooterEndCode);

    position[0] = position[1] = 0.0f;
    position[2] = position[3] = 1.0f;
    x1_xglMatrixUnit(matrix);
    x1_xglMatrixTrans(matrix, matrix, position);
    x1_nmlModelSetPlace(&matrix);
    x1_CardModelEntry(CARD_BLACK_LEX);

    return result;
}

/* flowRequest 3 is raised when CardPlayYamaCnt of the enemy side is 0; flowRequest 4 is raised for the player side. */

#define CARD_WIN_STEP_BEGIN 0
#define CARD_WIN_STEP_SELECT 1
#define CARD_WIN_STEP_OUTCOME_0 2
#define CARD_WIN_STEP_OUTCOME_1 10
#define CARD_WIN_STEP_OUTCOME_2 20
#define CARD_WIN_STEP_OUTCOME_3 30
#define CARD_WIN_STEP_OTHER 40

#define CARD_WIN_BEGIN_DELAY 25 /* Frames of the initial wait. */
#define CARD_WIN_STEP_FRAMES 17 /* Frames each step of a sequence lasts. */
#define CARD_WIN_FINAL_ROUND 5  /* Round in which outcome 0 plays CardPlaySound4 instead of 3. */
#define CARD_WIN_ALPHA 72

/*
 * The banner models and their texture sit in one resource block at 0x01950000,
 * 0x510 bytes apart. The sequences draw the first banner (victory7) and then
 * victory4 (steps 4 and 5), victory2 (11 and 12) or victory3 (21 and 22), victory1,
 * victory5, victory6 (31 to 33) or NewLost2, NewLost1 (40 to 43). The lost banners
 * alternate between two textures, at 0x01960000 and 0x01963680.
 */
enum CardWinResource {
    CARD_WIN_VICTORY1, /* game\victory1.lex, slots 0..6 are victory1..7 */
    CARD_WIN_VICTORY2,
    CARD_WIN_VICTORY3,
    CARD_WIN_VICTORY4,
    CARD_WIN_VICTORY5,
    CARD_WIN_VICTORY6,
    CARD_WIN_VICTORY7,
    CARD_WIN_LOST1,      /* game\NewLost1.lex */
    CARD_WIN_LOST2,      /* game\NewLost2.lex */
    CARD_WIN_VICTORY_BIN /* game\victory.bin: the texture of the victory banners */
};

/* The files of the banner slots, which cgp.c reads 0x510 bytes apart from 0x01950000. */
static const char *const CardWinResourceNames[] = {
    "game\\victory1.lex", "game\\victory2.lex", "game\\victory3.lex", "game\\victory4.lex", "game\\victory5.lex",
    "game\\victory6.lex", "game\\victory7.lex", "game\\NewLost1.lex", "game\\NewLost2.lex", "game\\victory.bin"};
#define CARD_WIN_RESOURCE(slot) CARD_FILE(CardWinResourceNames[slot])
#define CARD_WIN_TEXTURE ((const char *)CARD_WIN_RESOURCE(CARD_WIN_VICTORY_BIN))
/* The two lost textures game\NewLost1.xtx and game\NewLost2.xtx (read to 0x01960000, 0x3680 bytes apart). */
static const char *const CardWinLostTextureNames[2] = {"game\\NewLost1.xtx", "game\\NewLost2.xtx"};
#define CARD_WIN_ALT_TEXTURE(flip) ((const char *)CARD_FILE(CardWinLostTextureNames[(flip) & 1]))

#define CARD_WIN_ZOOM_RATE (4.0f / 9.0f)    /* Scale gained per timer tick. */
#define CARD_WIN_SHRINK_RATE (1.0f / 18.0f) /* Shrink rate of step 42's second banner. */

/*
 * The scale of a pulsing banner is read from the timer before xglMatrixUnit
 * (the multiply sits in that call's delay slot); `grow` and `rest`
 * are block-scoped so that they stay local pseudos and the 1.0 is kept in a
 * callee-saved register across the call.
 */

/* Draw one banner model at the current place matrix. */
#define CARD_WIN_DRAW(model)                                                                                           \
    x1_nmlModelSetPlace(&place);                                                                                          \
    x1_nmlModelSetTexture(CARD_WIN_TEXTURE);                                                                              \
    x1_nmlModelSetToumei(1);                                                                                              \
    x1_nmlModelSetAlpha(CARD_WIN_ALPHA);                                                                                  \
    x1_card_model_entry(model)

#define CARD_WIN_DRAW_ALT(model)                                                                                       \
    x1_nmlModelSetPlace(&place);                                                                                          \
    x1_nmlModelSetTexture(CARD_WIN_ALT_TEXTURE(timer));                                                                   \
    x1_nmlModelSetToumei(1);                                                                                              \
    x1_nmlModelSetAlpha(CARD_WIN_ALPHA);                                                                                  \
    x1_card_model_entry(model)

/*
 * Game-over display of a card game, called once per frame by CardGameProc with the
 * outcome (0 to 3; others pick the default sequence) and the round. Runs the banner
 * state machine on command.step; each step draws its banners and moves on when the
 * shared timer has counted down.
 */
void x1_CaedGameWinMode(int outcome, CardGameWork *work, int round) {
    static u8 timer;
    float place[4][4];
    float scale[4];

    /* Step 0 arms the initial wait; step 1 refreshes the field HP and selects the
     * banner sequence of the outcome. Steps 5, 12, 22 and 33 keep drawing for good;
     * step 43 keeps cycling the timer. */
    switch (work->command.step) {
    case CARD_WIN_STEP_BEGIN:
        work->command.step++;
        timer = CARD_WIN_BEGIN_DELAY;
        break;
    case CARD_WIN_STEP_SELECT:
        if (timer == 0) {
            if (work->command.slideDirection != 0) {
                work->command.slideDirection = 0;
                work->command.slideTimer = CARD_SLIDE_FRAMES;
            }
            work->mess = 0;
            work->interruptMess = 0;
            work->permanentMess = 0;
            work->player.hand.deckCount = x1_CardPlayYamaCnt(&work->player);
            work->enemy.hand.deckCount = x1_CardPlayYamaCnt(&work->enemy);
            x1_CGPRefreshFieldHP(work);
            timer = CARD_WIN_STEP_FRAMES;
            switch (outcome) {
            case CARD_WIN_OUTCOME_ENEMY_DECK_OUT:
                if (round == CARD_WIN_FINAL_ROUND)
                    x1_CardPlaySound4();
                else
                    x1_CardPlaySound3();
                work->command.step = CARD_WIN_STEP_OUTCOME_0;
                break;
            case CARD_WIN_OUTCOME_ENEMY_DECK_OUT_FASE9:
                x1_CardPlaySound3();
                work->command.step = CARD_WIN_STEP_OUTCOME_1;
                break;
            case CARD_WIN_OUTCOME_PLAYER_DECK_OUT_FASE9:
                x1_CardPlaySound3();
                work->command.step = CARD_WIN_STEP_OUTCOME_2;
                break;
            case CARD_WIN_OUTCOME_FINAL_ROUND: work->command.step = CARD_WIN_STEP_OUTCOME_3; break;
            default: /* CARD_WIN_OUTCOME_PLAYER_DECK_OUT and anything else */
                work->command.step = CARD_WIN_STEP_OTHER;
                break;
            }
        } else {
            timer--;
        }
        break;
    case CARD_WIN_STEP_OUTCOME_0:
        if (timer != 0) {
            timer--;
        } else {
            timer = CARD_WIN_STEP_FRAMES;
            work->command.step++;
        }
        break;
    case CARD_WIN_STEP_OUTCOME_0 + 1: {
        float grow = timer * CARD_WIN_ZOOM_RATE;
        float rest = 1.0f;
        x1_xglMatrixUnit(place);
        scale[3] = scale[2] = rest;
        scale[0] = scale[1] = grow + rest;
    }
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY7));
        if (timer != 0) {
            timer--;
        } else {
            timer = CARD_WIN_STEP_FRAMES;
            work->command.step++;
        }
        break;
    case CARD_WIN_STEP_OUTCOME_0 + 2:
        x1_xglMatrixUnit(place);
        scale[0] = scale[1] = 1.0f;
        scale[2] = scale[3] = 1.0f;
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY7));
        {
            float grow = timer * CARD_WIN_ZOOM_RATE;
            float rest = 1.0f;
            x1_xglMatrixUnit(place);
            scale[3] = scale[2] = rest;
            scale[0] = scale[1] = grow + rest;
        }
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY4));
        if (timer == 0) {
            timer = CARD_WIN_STEP_FRAMES;
            work->command.step++;
        } else {
            timer--;
        }
        break;
    case CARD_WIN_STEP_OUTCOME_0 + 3:
        x1_xglMatrixUnit(place);
        scale[0] = scale[1] = 1.0f;
        scale[2] = scale[3] = 1.0f;
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY7));
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY4));
        break;
    case CARD_WIN_STEP_OUTCOME_1: {
        float grow = timer * CARD_WIN_ZOOM_RATE;
        float rest = 1.0f;
        x1_xglMatrixUnit(place);
        scale[3] = scale[2] = rest;
        scale[0] = scale[1] = grow + rest;
    }
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY7));
        if (timer != 0) {
            timer--;
        } else {
            timer = CARD_WIN_STEP_FRAMES;
            work->command.step++;
        }
        break;
    case CARD_WIN_STEP_OUTCOME_1 + 1:
        x1_xglMatrixUnit(place);
        scale[0] = scale[1] = 0.9f;
        scale[2] = scale[3] = 1.0f;
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY7));
        {
            float grow = timer * CARD_WIN_ZOOM_RATE;
            float rest = 1.0f;
            x1_xglMatrixUnit(place);
            scale[3] = scale[2] = rest;
            scale[0] = scale[1] = grow + rest;
        }
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY2));
        if (timer == 0) {
            timer = CARD_WIN_STEP_FRAMES;
            work->command.step++;
        } else {
            timer--;
        }
        break;
    case CARD_WIN_STEP_OUTCOME_1 + 2:
        x1_xglMatrixUnit(place);
        scale[0] = scale[1] = 0.9f;
        scale[2] = scale[3] = 1.0f;
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY7));
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY2));
        break;
    case CARD_WIN_STEP_OUTCOME_2: {
        float grow = timer * CARD_WIN_ZOOM_RATE;
        float rest = 1.0f;
        x1_xglMatrixUnit(place);
        scale[3] = scale[2] = rest;
        scale[0] = scale[1] = grow + rest;
    }
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY7));
        if (timer != 0) {
            timer--;
        } else {
            timer = CARD_WIN_STEP_FRAMES;
            work->command.step++;
        }
        break;
    case CARD_WIN_STEP_OUTCOME_2 + 1:
        x1_xglMatrixUnit(place);
        scale[0] = scale[1] = 0.9f;
        scale[2] = scale[3] = 1.0f;
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY7));
        {
            float grow = timer * CARD_WIN_ZOOM_RATE;
            float rest = 1.0f;
            x1_xglMatrixUnit(place);
            scale[3] = scale[2] = rest;
            scale[0] = scale[1] = grow + rest;
        }
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY3));
        if (timer == 0) {
            timer = CARD_WIN_STEP_FRAMES;
            work->command.step++;
        } else {
            timer--;
        }
        break;
    case CARD_WIN_STEP_OUTCOME_2 + 2:
        x1_xglMatrixUnit(place);
        scale[0] = scale[1] = 0.9f;
        scale[2] = scale[3] = 1.0f;
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY7));
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY3));
        break;
    case CARD_WIN_STEP_OUTCOME_3: {
        float grow = timer * CARD_WIN_ZOOM_RATE;
        float rest = 1.0f;
        x1_xglMatrixUnit(place);
        scale[3] = scale[2] = rest;
        scale[0] = scale[1] = grow + rest;
    }
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY1));
        if (timer != 0) {
            timer--;
        } else {
            timer = CARD_WIN_STEP_FRAMES;
            work->command.step++;
        }
        break;
    case CARD_WIN_STEP_OUTCOME_3 + 1:
        x1_xglMatrixUnit(place);
        scale[0] = scale[1] = 0.9f;
        scale[2] = scale[3] = 1.0f;
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY1));
        {
            float grow = timer * CARD_WIN_ZOOM_RATE;
            float rest = 1.0f;
            x1_xglMatrixUnit(place);
            scale[3] = scale[2] = rest;
            scale[0] = scale[1] = grow + rest;
        }
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY5));
        if (timer == 0) {
            timer = CARD_WIN_STEP_FRAMES;
            work->command.step++;
        } else {
            timer--;
        }
        break;
    case CARD_WIN_STEP_OUTCOME_3 + 2:
        x1_xglMatrixUnit(place);
        scale[0] = scale[1] = 0.9f;
        scale[2] = scale[3] = 1.0f;
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY1));
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY5));
        {
            float grow = timer * CARD_WIN_ZOOM_RATE;
            float rest = 1.0f;
            x1_xglMatrixUnit(place);
            scale[3] = scale[2] = rest;
            scale[0] = scale[1] = grow + rest;
        }
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY6));
        if (timer != 0) {
            timer--;
        } else {
            timer = CARD_WIN_STEP_FRAMES;
            work->command.step++;
        }
        break;
    case CARD_WIN_STEP_OUTCOME_3 + 3:
        x1_xglMatrixUnit(place);
        scale[0] = scale[1] = 0.9f;
        scale[2] = scale[3] = 1.0f;
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY1));
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY5));
        CARD_WIN_DRAW(CARD_WIN_RESOURCE(CARD_WIN_VICTORY6));
        break;
    case CARD_WIN_STEP_OTHER: {
        float grow = timer * CARD_WIN_ZOOM_RATE;
        float rest = 1.0f;
        x1_xglMatrixUnit(place);
        scale[3] = scale[2] = rest;
        scale[0] = scale[1] = grow + rest;
    }
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW_ALT(CARD_WIN_RESOURCE(CARD_WIN_LOST2));
        if (timer != 0) {
            timer--;
        } else {
            timer = CARD_WIN_STEP_FRAMES;
            work->command.step++;
        }
        break;
    case CARD_WIN_STEP_OTHER + 1:
        x1_xglMatrixUnit(place);
        scale[0] = scale[1] = 1.0f;
        scale[2] = scale[3] = 1.0f;
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW_ALT(CARD_WIN_RESOURCE(CARD_WIN_LOST2));
        if (timer != 0) {
            timer--;
        } else {
            timer = CARD_WIN_STEP_FRAMES;
            work->command.step++;
        }
        break;
    case CARD_WIN_STEP_OTHER + 2: {
        float grow = timer * CARD_WIN_ZOOM_RATE;
        float rest = 1.0f;
        x1_xglMatrixUnit(place);
        scale[2] = scale[3] = rest;
        scale[0] = scale[1] = grow + rest;
    }
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW_ALT(CARD_WIN_RESOURCE(CARD_WIN_LOST1));
        x1_xglMatrixUnit(place);
        scale[2] = scale[3] = 1.0f;
        /* The original adds 0.0f after the multiply. */
        scale[0] = scale[1] = timer * CARD_WIN_SHRINK_RATE + 0.0f;
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW_ALT(CARD_WIN_RESOURCE(CARD_WIN_LOST2));
        if (timer != 0) {
            timer--;
        } else {
            timer = CARD_WIN_STEP_FRAMES;
            work->command.step++;
        }
        break;
    case CARD_WIN_STEP_OTHER + 3:
        x1_xglMatrixUnit(place);
        scale[0] = scale[1] = 1.0f;
        scale[2] = scale[3] = 1.0f;
        x1_xglMatrixScale(place, place, scale);
        CARD_WIN_DRAW_ALT(CARD_WIN_RESOURCE(CARD_WIN_LOST1));
        if (timer != 0)
            timer--;
        else
            timer = CARD_WIN_STEP_FRAMES;
        break;
    default: break;
    }
}

void x1_CMTSetFontColor(s32 count, s32 player) {
    if (count == player) {
        x1_xglFontPrint(0, 0, 0, "\031\003");
    } else if (count < player) {
        x1_xglFontPrint(0, 0, 0, "\031\003");
    } else {
        x1_xglFontPrint(0, 0, 0, "\031\003");
    }
}

static inline void CardHideModels(CardGameWork *work) {
    int model;

    for (model = CARD_MODEL_COUNT - 1; model >= 0; model--)
        work->models[model].visible = 0;
}

static inline void CardLoadBattleWindows(void) {
    x1_CardFread(0, x1_cardBattleWin1LexName);
    x1_CardFread(0, x1_cardBattleWin2LexName);
    x1_CardFread(0, x1_cardBattleWin3LexName);
    x1_CardFread(0, x1_cardBattleWin4LexName);
    x1_CardFread(0, x1_cardBattleWin5LexName);
    x1_CardFread(0, x1_cardBattleWinBinName);
}

/* CardGameWork.faseStep of the screens that run steps in sequence (CardMainProc). */
enum CardViewStep {
    CARD_VIEW_STEP_LOAD,
    CARD_VIEW_STEP_FADE_IN /* later steps: CardViewProc */
};

enum CardVsStep {
    CARD_VS_STEP_LOAD, /* fade out, load the type icons, list the stored deck */
    CARD_VS_STEP_PICK_DECK_1P,
    CARD_VS_STEP_PICK_DECK_2P, /* cancel returns to 1P */
    CARD_VS_STEP_FADE_TO_BATTLE,
    CARD_VS_STEP_BATTLE,
    CARD_VS_STEP_RESULT /* wait for a face button */
};

enum CardTournamentStep {
    CARD_TOURNAMENT_STEP_LOAD,
    CARD_TOURNAMENT_STEP_FADE_IN,
    CARD_TOURNAMENT_STEP_PICK_DECK,
    CARD_TOURNAMENT_STEP_DRAW_OPPONENTS, /* shuffle the pool into lst11, falls into the next step */
    CARD_TOURNAMENT_STEP_OPPONENTS,      /* the five opponent plates; the round about to start */
    CARD_TOURNAMENT_STEP_FADE_TO_BATTLE,
    CARD_TOURNAMENT_STEP_BATTLE,
    CARD_TOURNAMENT_STEP_ROUND_WON,
    CARD_TOURNAMENT_STEP_CHAMPION = 10, /* all rounds won: roll the prizes */
    CARD_TOURNAMENT_STEP_PRIZE_WON,
    CARD_TOURNAMENT_STEP_ADD_PRIZES = 15,
    CARD_TOURNAMENT_STEP_LOST = 20, /* a round was lost: roll the consolation packs */
    CARD_TOURNAMENT_STEP_PRIZE_LOST
};

enum CardExhibitionStep {
    CARD_EXHIBITION_STEP_LOAD,
    CARD_EXHIBITION_STEP_FADE_IN,
    CARD_EXHIBITION_STEP_PICK_DECK,
    CARD_EXHIBITION_STEP_DRAW_OPPONENT, /* picks lst14, falls into the next step */
    CARD_EXHIBITION_STEP_CONFIRM,
    CARD_EXHIBITION_STEP_FADE_TO_BATTLE,
    CARD_EXHIBITION_STEP_BATTLE,
    CARD_EXHIBITION_STEP_RESULT,
    CARD_EXHIBITION_STEP_PRIZE
};

enum CardDeckBuildStep {
    CARD_DECK_BUILD_STEP_INIT,
    CARD_DECK_BUILD_STEP_FADE_OUT,
    CARD_DECK_BUILD_STEP_LOAD,
    CARD_DECK_BUILD_STEP_FADE_IN,
    CARD_DECK_BUILD_STEP_LOAD_PROMPT, /* "Load deck?" */
    CARD_DECK_BUILD_STEP_PICK_DECK,
    CARD_DECK_BUILD_STEP_BUILD_INIT = 10,
    CARD_DECK_BUILD_STEP_BUILD,
    CARD_DECK_BUILD_STEP_SAVE_INIT, /* falls into the next step */
    CARD_DECK_BUILD_STEP_SAVE
};

/* Enemy decks the tournament and the exhibition draw from: all of them once flag 0x186 is set, otherwise the first
 * ones, more after flag 0x12D. */
#define CARD_ENEMY_POOL_ALL 40
#define CARD_ENEMY_POOL_ADVANCED 19
#define CARD_ENEMY_POOL_FIRST 10
#define CARD_FLAG_ALL_ENEMY_DECKS 0x186
#define CARD_TOURNAMENT_ROUNDS 5 /* opponent plates (cld1.count), CardBattleWindow 0..4; win12 == 5 wins the cup */

/*
 * Per-frame update of the card game: reads the pads, animates the colors, runs the
 * state machine of work->fase and draws the models. Returns 1.
 */
s32 x1_CardMainProc(CardGameWork *work) {
    static CardListWindow cld0;
    static CardListWindow cld1;
    static CardListWindow cldtmp;
    static int lst11[48];
    static int win12;
    static int item13[4];
    static int lst14[1];
    static int win15;
    static int pack16;
    float matrix[4][4];
    float placement[4][4];
    float position[4];
    StudioLight *studioLight;
    int i;
    int win;
    float pulse;

    work->command.input[0].held = x1_PadData[0].half_28;
    work->command.input[0].pressed = x1_PadData[0].half_2a;
    work->command.input[0].directions = x1_PadData[0].directions;
    work->command.input[0].repeat = x1_PadData[0].half_2a;
    work->command.input[1].held = x1_PadData[0].half_28;
    work->command.input[1].pressed = x1_PadData[0].half_2a;
    work->command.input[1].directions = x1_PadData[0].directions;
    work->command.input[1].repeat = x1_PadData[0].half_2a;
    if (work->fase == CARD_FASE_BATTLE_2P) {
        work->command.input[1].held = x1_PadData[1].half_28;
        work->command.input[1].pressed = x1_PadData[1].half_2a;
        work->command.input[1].directions = x1_PadData[1].directions;
        work->command.input[1].repeat = x1_PadData[1].half_2a;
    }

    x1_xglStudioGetLight(&studioLight);
    x1_xglLightIntensityAmbient(studioLight, work->modelColor);

    CCtimer_5 = (CCtimer_5 + 1) & 0x1F;
    pulse = x1_xglSin(CCtimer_5 * 11.25f / 180.0f * 3.1415927f) * 0.5f + 1.0f;
    x1_CCColor[3][0] = x1_CCColor[3][1] = x1_CCColor[3][2] = pulse;
    if (CCtimer_5 & 1)
        x1_KKColor[3][0] = x1_KKColor[3][1] = x1_KKColor[3][2] = 1.5f;
    else
        x1_KKColor[3][0] = x1_KKColor[3][1] = x1_KKColor[3][2] = 0.75f;

    if (work->helpState) {
        x1_xglFontDebugPrintf(0x54, 0, "Help");
        x1_CardHelpProc(work);
    } else {
        /* The help screen replaces the current one while it is open. */
        switch (work->fase) {
        case CARD_FASE_TITLE:
            x1_CardFadeOut(work);
            if (work->fadeOutTimer == 0) {
                CardLoadRequestSmd("Umnmode");
                work->fase = CARD_FASE_MENU;
                x1_CardTitleInit(work);
                work->fadeOutTimer = CARD_FADE_TICKS;
            }
            break;

        case CARD_FASE_MENU: {
            int previousFase;

            x1_xglFontDebugPrintf(0x54, 0, "Menu");
            previousFase = work->fase;
            x1_CardFadeIn(work);
            if (SubNo_2 < 0) {
                if (x1_PadData[0].half_2a & PAD_UP) {
                    MenuNo_1--;
                    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                } else if (x1_PadData[0].half_2a & PAD_DOWN) {
                    MenuNo_1++;
                    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                }
                if (MenuNo_1 < 0)
                    MenuNo_1 = 3;
                if (MenuNo_1 >= 4)
                    MenuNo_1 = 0;
                if (x1_PadData[0].half_2a & PAD_CIRCLE) {
                    switch (MenuNo_1) {
                    case 0:
                    case 1:
                    case 2:
                        x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                        SubNo_2 = 0;
                        break;
                    case 3: x1_xglSoundEffectNormalID(SE_DECIDE, 0); return 0;
                    case 4: work->fase = CARD_FASE_TEST_MENU; break;
                    }
                }
            } else {
                if (x1_PadData[0].half_2a & PAD_UP) {
                    SubNo_2--;
                    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                } else if (x1_PadData[0].half_2a & PAD_DOWN) {
                    SubNo_2++;
                    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                }
                if (MenuNo_1 == 0) {
                    if (SubNo_2 < 0)
                        SubNo_2 = 3;
                    if (SubNo_2 >= 4)
                        SubNo_2 = 0;
                } else if (MenuNo_1 == 1) {
                    if (SubNo_2 < 0)
                        SubNo_2 = 2;
                    if (SubNo_2 >= 3)
                        SubNo_2 = 0;
                } else {
                    if (SubNo_2 < 0)
                        SubNo_2 = 1;
                    if (SubNo_2 >= 2)
                        SubNo_2 = 0;
                }
                if (x1_PadData[0].half_2a & PAD_CROSS) {
                    x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                    SubNo_2 = -1;
                } else if (x1_PadData[0].half_2a & PAD_CIRCLE) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    if (MenuNo_1 == 0) {
                        switch (SubNo_2) {
                        case 0: work->fase = CARD_FASE_EXHIBITION; break;
                        case 1: work->fase = CARD_FASE_TOURNAMENT; break;
                        case 2: work->fase = CARD_FASE_BATTLE_2P; break;
                        case 3:
                            work->save->background++;
                            if (work->save->background >= 6)
                                work->save->background = 0;
                            x1_CMIBGInit(work);
                            break;
                        default:
                            /* Toggles the bit by adding it, as the original does. */
                            work->save->flags = (work->save->flags & ~CARD_SAVE_LARGE_CARDS) |
                                                ((work->save->flags + CARD_SAVE_LARGE_CARDS) & CARD_SAVE_LARGE_CARDS);
                            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                            if (work->save->flags & CARD_SAVE_LARGE_CARDS) {
                                work->models[CARD_MODEL_MAT_MOJI].model = CARD_MAT_MOJI_LEX;
                                work->models[CARD_MODEL_MAT_MOJI].texture = CARD_MAT_FG_XTX;
                                work->models[CARD_MODEL_MAT_MOJI_2].model = CARD_MAT_MOJI_LEX;
                                work->models[CARD_MODEL_MAT_MOJI_2].texture = CARD_MAT_FG_XTX;
                            } else {
                                work->models[CARD_MODEL_MAT_MOJI].model = CARD_MAT_MOJI_J_LEX;
                                work->models[CARD_MODEL_MAT_MOJI].texture = CARD_MAT_MOJI_J_XTX;
                                work->models[CARD_MODEL_MAT_MOJI_2].model = CARD_MAT_MOJI_J_LEX;
                                work->models[CARD_MODEL_MAT_MOJI_2].texture = CARD_MAT_MOJI_J_XTX;
                            }
                            break;
                        }
                    } else if (MenuNo_1 == 1) {
                        switch (SubNo_2) {
                        case 0: work->fase = CARD_FASE_DECK_BUILD; break;
                        case 1:
                            work->faseStep = 0;
                            work->fase = CARD_FASE_OPEN_PACKS;
                            break;
                        default: work->fase = CARD_FASE_VIEW_CARDS; break;
                        }
                    } else {
                        switch (SubNo_2) {
                        case 0:
                            work->fase = CARD_FASE_TUTORIAL;
                            work->fadeOutTimer = CARD_FADE_TICKS;
                            work->fadeOutStep = CARD_FADE_STEP;
                            work->faseStep = 0;
                            break;
                        case 1:
                            work->helpState = CARD_HELP_STATE_OPEN;
                            work->fadeOutTimer = CARD_FADE_TICKS;
                            work->fadeOutStep = CARD_FADE_STEP;
                            work->faseStep = 0;
                            break;
                        }
                    }
                }
            }

            /* Draws the four menu items, and the option list of the selected item. */
            {
                char menuColor[] = "\v\r\0\f\x10\x10\x10";
                char cursorColor[] = "\f(((";
                CardFontCode5 selectColor = x1_cardHelpFontCodes.code;
                void *model;
                void *texture;

                position[0] = position[1] = position[2] = 0.0f;
                position[3] = 1.0f;
                x1_xglMatrixUnit(matrix);

                x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, menuColor);
                if (SubNo_2 >= 0)
                    x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, cursorColor);
                if (MenuNo_1 == 0) {
                    x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                    x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, selectColor.text);
                }
                x1_xglFontPrint(0, 0, 0, "\031\003");
                x1_xglFontPrint(0xDE, 0x8C, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_GAME));
                position[1] = 0.6787f;
                x1_xglMatrixTrans(placement, matrix, position);
                x1_nmlModelSetPlace(&placement);
                x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
                x1_CardModelEntry(CARD_MENU_ITEM_LEX);

                x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, menuColor);
                if (SubNo_2 >= 0)
                    x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, cursorColor);
                if (MenuNo_1 == 1) {
                    x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                    x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, selectColor.text);
                }
                x1_xglFontPrint(0, 0, 0, "\031\003");
                x1_xglFontPrint(0xDE, 0xB1, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD));
                position[1] = 0.33f;
                x1_xglMatrixTrans(placement, matrix, position);
                x1_nmlModelSetPlace(&placement);
                x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
                x1_CardModelEntry(CARD_MENU_ITEM_LEX);

                x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, menuColor);
                if (SubNo_2 >= 0)
                    x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, cursorColor);
                if (MenuNo_1 == 2) {
                    x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, selectColor.text);
                    x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                }
                x1_xglFontPrint(0, 0, 0, "\031\003");
                x1_xglFontPrint(0xDE, 0xD6, CARD_TEXT_COLOR, x1_cardHelpLabel);
                position[1] = -0.0202f;
                x1_xglMatrixTrans(placement, matrix, position);
                x1_nmlModelSetPlace(&placement);
                x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
                x1_CardModelEntry(CARD_MENU_ITEM_LEX);

                x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, menuColor);
                if (SubNo_2 >= 0)
                    x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, cursorColor);
                if (MenuNo_1 == 3) {
                    x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, selectColor.text);
                    x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                }
                x1_xglFontPrint(0, 0, 0, "\031\003");
                x1_xglFontPrint(0xDE, 0xFB, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_EXIT));
                position[1] = -0.3692f;
                x1_xglMatrixTrans(placement, matrix, position);
                x1_nmlModelSetPlace(&placement);
                x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
                x1_CardModelEntry(CARD_MENU_ITEM_LEX);

                if (SubNo_2 >= 0) {
                    CardFontCode8 itemColor = x1_cardPlayerLabelFontCodes;
                    CardFontCode5 itemSelectColor = x1_cardPlayerAutoLabel.code;

                    position[0] = 1.8374f;
                    if (MenuNo_1 == 0) {
                        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemColor.text);
                        if (SubNo_2 == 0) {
                            x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemSelectColor.text);
                            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                        }
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x168, 0x7A, CARD_TEXT_COLOR,
                                        x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_EXHIBITION));
                        position[1] = 0.8521f;
                        x1_xglMatrixTrans(placement, matrix, position);
                        x1_nmlModelSetPlace(&placement);
                        x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
                        x1_CardModelEntry(CARD_MENU_OPTION_LEX);

                        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemColor.text);
                        if (SubNo_2 == 1) {
                            x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemSelectColor.text);
                            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                        }
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x168, 0x9E, CARD_TEXT_COLOR,
                                        x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_TOURNAMENT));
                        position[1] = 0.5015f;
                        x1_xglMatrixTrans(placement, matrix, position);
                        x1_nmlModelSetPlace(&placement);
                        x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
                        x1_CardModelEntry(CARD_MENU_OPTION_LEX);

                        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemColor.text);
                        if (SubNo_2 == 2) {
                            x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemSelectColor.text);
                            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                        }
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x168, 0xC2, CARD_TEXT_COLOR,
                                        x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_N2P_BATTLE));
                        position[1] = 0.1509f;
                        x1_xglMatrixTrans(placement, matrix, position);
                        x1_nmlModelSetPlace(&placement);
                        x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
                        x1_CardModelEntry(CARD_MENU_OPTION_LEX);

                        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemColor.text);
                        if (SubNo_2 == 3) {
                            x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemSelectColor.text);
                            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                        }
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x168, 0xE8, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_CHANGE_BG));
                        position[1] = -0.1976f;
                        x1_xglMatrixTrans(placement, matrix, position);
                        x1_nmlModelSetPlace(&placement);
                        x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
                        x1_CardModelEntry(CARD_MENU_OPTION_LEX);
                    } else if (MenuNo_1 == 1) {
                        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemColor.text);
                        if (SubNo_2 == 0) {
                            x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemSelectColor.text);
                            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                        }
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x168, 0xC2, CARD_TEXT_COLOR,
                                        x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_CREATE_DECK));
                        position[1] = 0.1509f;
                        x1_xglMatrixTrans(placement, matrix, position);
                        x1_nmlModelSetPlace(&placement);
                        x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
                        x1_CardModelEntry(CARD_MENU_OPTION_LEX);

                        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemColor.text);
                        if (SubNo_2 == 1) {
                            x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemSelectColor.text);
                            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                        }
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x168, 0xE8, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_OPEN_CARD));
                        position[1] = -0.1976f;
                        x1_xglMatrixTrans(placement, matrix, position);
                        x1_nmlModelSetPlace(&placement);
                        x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
                        x1_CardModelEntry(CARD_MENU_OPTION_LEX);

                        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemColor.text);
                        if (SubNo_2 == 2) {
                            x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemSelectColor.text);
                            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                        }
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x168, 0x10D, CARD_TEXT_COLOR,
                                        x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_VIEW_CARDS));
                        position[1] = -0.5478f;
                        x1_xglMatrixTrans(placement, matrix, position);
                        x1_nmlModelSetPlace(&placement);
                        x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
                        x1_CardModelEntry(CARD_MENU_OPTION_LEX);
                    } else {
                        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemColor.text);
                        if (SubNo_2 == 0) {
                            x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemSelectColor.text);
                            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                        }
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x168, 0xE8, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_TUTORIAL));
                        position[1] = -0.1976f;
                        x1_xglMatrixTrans(placement, matrix, position);
                        x1_nmlModelSetPlace(&placement);
                        x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
                        x1_CardModelEntry(CARD_MENU_OPTION_LEX);

                        x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemColor.text);
                        if (SubNo_2 == 1) {
                            x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, itemSelectColor.text);
                            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                        }
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x168, 0x10D, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_HELP));
                        position[1] = -0.5478f;
                        x1_xglMatrixTrans(placement, matrix, position);
                        x1_nmlModelSetPlace(&placement);
                        x1_nmlModelSetTexture(CARD_MENU_TEXTURE);
                        x1_CardModelEntry(CARD_MENU_OPTION_LEX);
                    }
                }

                position[0] = -1.8833f;
                model = x1_TitleMdlLst[MenuNo_1 * 2];
                position[1] = 0.1576f;
                texture = x1_TitleMdlLst[MenuNo_1 * 2 + 1];
                if (model != 0) {
                    x1_xglMatrixTrans(placement, matrix, position);
                    x1_nmlModelSetPlace(&placement);
                    x1_nmlModelSetTexture(texture);
                    x1_CardModelEntry(model);
                }
            }
            x1_xglFontPrint(0, 0, CARD_TEXT_COLOR, x1_cardMenuFooterFontCode);
            x1_xglFontPrint(0, 0, 0, "\031\003");
            {
                char *guide;

                if (SubNo_2 < 0)
                    guide = x1_CardPlayTMessList[50 + MenuNo_1];
                else
                    guide = x1_CardPlayTMessList[55 + MenuNo_1 * 5 + SubNo_2];
                x1_CardDispTxtSub(0x18, 0x138, guide, 0x17);
            }
            x1_xglFontPrint(0xD8, 0x90, CARD_TEXT_COLOR, x1_cardMenuFooterEndCode);
            /* Entering a new screen resets its fade and step counters. */
            if (previousFase != work->fase) {
                cld0.mode = 2;
                ModeExit_4 = 0;
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                switch (work->fase) {
                case CARD_FASE_TITLE: break;
                case CARD_FASE_VIEW_CARDS:
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->fadeOutStep = CARD_FADE_STEP;
                    work->faseStep = 0;
                    work->command.step = 0;
                    break;
                case CARD_FASE_DECK_BUILD:
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->fadeOutStep = CARD_FADE_STEP;
                    work->faseStep = 0;
                    work->command.step = 0;
                    break;
                case CARD_FASE_BATTLE_2P:
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->fadeOutStep = CARD_FADE_STEP;
                    work->faseStep = 0;
                    work->command.step = 0;
                    break;
                case CARD_FASE_TOURNAMENT:
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->fadeOutStep = CARD_FADE_STEP;
                    work->faseStep = 0;
                    work->command.step = 0;
                    break;
                case CARD_FASE_EXHIBITION:
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->fadeOutStep = CARD_FADE_STEP;
                    work->faseStep = 0;
                    work->command.step = 0;
                    break;
                }
            }
            break;
        }

        case CARD_FASE_OPEN_PACKS: x1_CardOpenProc(work, &ModeExit_4); break;

        case CARD_FASE_VIEW_CARDS:
            switch (work->faseStep) {
            case CARD_VIEW_STEP_LOAD:
                x1_CardFadeOut(work);
                if (work->fadeOutTimer == 0) {
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->command.step = 0;
                    work->fadeOutStep = CARD_FADE_STEP;
                    work->faseStep++;
                    CardHideModels(work);
                    work->models[CARD_MODEL_VIEWER].visible = 1;
                    cld0.baseColor = CARD_LIST_BASE_COLOR;
                    cld0.cursorColor = CARD_LIST_CURSOR_COLOR;
                    cld0.x = 316;
                    cld0.y = 60;
                    cld0.textLength = CARD_LIST_TEXT_LENGTH;
                    cld0.rows = CARD_LIST_ROWS;
                    cld0.active = 0;
                    cld0.x1_cursor = 0;
                    cld0.top = 0;
                    cld0.count = 0;
                }
                break;
            case CARD_VIEW_STEP_FADE_IN:
                x1_CardFadeIn(work);
                if (work->fadeOutTimer == 0)
                    work->faseStep++;
                break;
            default: x1_CardViewProc(work, &cld0, &ModeExit_4); break;
            }
            break;

        /* Versus: pick both decks, then play one battle. */
        case CARD_FASE_BATTLE_2P: {
            int previous;
            int result;
            int last;
            char *title;
            char *enemyTitle;
            int exiting;

            exiting = 0;
            switch (work->faseStep) {
            case CARD_VS_STEP_LOAD:
                x1_CardFadeOut(work);
                if (work->fadeOutTimer == 0) {
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->fadeOutStep = CARD_FADE_STEP;
                    work->command.step = 0;
                    work->faseStep++;
                    for (i = 0; i < CARD_MODEL_COUNT; i++)
                        work->models[i].visible = 0;
                    work->models[CARD_MODEL_DECKLIST].visible = 1;
                    x1_CardFread(0, "deckmake\\type1_B.lex");
                    x1_CardFread(0, "deckmake\\type1_E.lex");
                    x1_CardFread(0, "deckmake\\type1_S.lex");
                    x1_CardFread(0, "deckmake\\type2_0.lex");
                    x1_CardFread(0, "deckmake\\type2_1.lex");
                    x1_CardFread(0, "deckmake\\type2_2.lex");
                    x1_CardFread(0, "deckmake\\type2_3.lex");
                    x1_CardFread(0, "deckmake\\type2_4.lex");
                    x1_CardFread(0, "deckmake\\type2_5.lex");
                    x1_CardFread(0, "deckmake\\type2_6.lex");
                    x1_CardFread(0, "deckmake\\type1_B.xtx");
                    x1_CardFread(0, "deckmake\\type1_E.xtx");
                    x1_CardFread(0, "deckmake\\type1_S.xtx");
                    x1_CardFread(0, "deckmake\\type2_0.xtx");
                    cld0.baseColor = CARD_LIST_BASE_COLOR;
                    cld0.cursorColor = CARD_LIST_CURSOR_COLOR;
                    cld0.x1_cursor = 0;
                    cld1.mode = 0;
                    cld1.x1_cursor = 0;
                    cld0.active = 1;
                    cld0.top = 0;
                    cld0.rows = CARD_LIST_ROWS;
                    cld0.textLength = CARD_LIST_TEXT_LENGTH;
                    cld1.textLength = CARD_LIST_TEXT_LENGTH;
                    cld1.top = 0;
                    cld0.x = CARD_LIST_LEFT_X;
                    cld0.y = 64;
                    cld0.count = 0;
                    cld1.x = CARD_LIST_RIGHT_X;
                    cld1.y = 60;
                    cld1.shownCount = 1;
                    cld1.rows = CARD_LIST_ROWS;
                    previous = -1;
                    last = -1;
                    for (i = 0; i < CARD_DECK_SIZE; i++) {
                        if (previous != work->save->decks[0].cards[i]) {
                            last++;
                            cld1.entries[last].cardId = work->save->decks[0].cards[i];
                            cld1.entries[last].count = 1;
                        } else {
                            cld1.entries[last].count++;
                        }
                        previous = work->save->decks[0].cards[i];
                    }
                    cld1.count = last + 1;
                }
                break;
            case CARD_VS_STEP_PICK_DECK_1P:
                x1_CardFadeIn(work);
                title = x1_P1DeckLoadStr;
                if (ModeExit_4) {
                    title = 0;
                    x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR, x1_ModeEndMess0);
                    x1_xglFontPrint(0xE0, 0x168, CARD_TEXT_COLOR, x1_ModeEndMess1);
                    exiting = 1;
                    if (x1_PadData[0].half_2a & PAD_CIRCLE) {
                        work->fadeOutTimer = CARD_FADE_TICKS;
                        work->fadeOutStep = CARD_FADE_STEP;
                        work->fase = CARD_FASE_TITLE;
                        ModeExit_4 = 0;
                    }
                    if (x1_PadData[0].half_2a & (PAD_START | PAD_CROSS)) {
                        x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                        ModeExit_4 = 0;
                    }
                } else if (work->command.input[0].pressed & PAD_START) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    ModeExit_4 = 1;
                }
                result = x1_CardLoadDeckProc(exiting, &cld0, &cld1, work, title);
                if (result != 0) {
                    if (result >= 0) {
                        x1_CardCopyRam2Deck(work->playerDeck, work, result - 1);
                        work->command.step = 0;
                        work->faseStep++;
                    } else {
                        ModeExit_4 = 1;
                    }
                }
                break;
            case CARD_VS_STEP_PICK_DECK_2P:
                enemyTitle = x1_P2DeckLoadStr;
                if (ModeExit_4) {
                    enemyTitle = 0;
                    x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR, x1_ModeEndMess0);
                    x1_xglFontPrint(0xE0, 0x168, CARD_TEXT_COLOR, x1_ModeEndMess1);
                    exiting = 1;
                    if (x1_PadData[0].half_2a & PAD_CIRCLE) {
                        work->fadeOutTimer = CARD_FADE_TICKS;
                        work->fadeOutStep = CARD_FADE_STEP;
                        work->fase = CARD_FASE_TITLE;
                        ModeExit_4 = 0;
                    }
                    if (x1_PadData[0].half_2a & (PAD_START | PAD_CROSS)) {
                        x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                        ModeExit_4 = 0;
                    }
                } else if (work->command.input[0].pressed & PAD_START) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    ModeExit_4 = 1;
                }
                result = x1_CardLoadDeckProc(exiting, &cld0, &cld1, work, enemyTitle);
                if (result != 0) {
                    if (result < 0) {
                        work->command.step = 0;
                        work->faseStep--;
                    } else {
                        x1_CardCopyRam2Deck(work->enemyDeck, work, result - 1);
                        work->command.step = 0;
                        work->fadeOutTimer = CARD_FADE_TICKS;
                        work->fadeOutStep = CARD_FADE_STEP;
                        work->faseStep++;
                    }
                }
                break;
            case CARD_VS_STEP_FADE_TO_BATTLE:
                x1_CardFadeOut(work);
                if (work->fadeOutTimer == 0) {
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->fadeOutStep = CARD_FADE_STEP;
                    work->faseStep++;
                    work->command.step = 0;
                    x1_CardPlaySound1();
                    x1_CardGameInit(work);
                    x1_CardPlayInitWork(&work->player, work->playerDeck);
                    x1_CardPlayInitWork(&work->enemy, work->enemyDeck);
                }
                break;
            case CARD_VS_STEP_BATTLE:
                x1_CardFadeIn(work);
                if (x1_CardGameProc(0, &cldtmp, work, 0) != 0) {
                    work->resultWait = CARD_RESULT_WAIT_FRAMES;
                    work->faseStep++;
                }
                break;
            case CARD_VS_STEP_RESULT:
                x1_CardGameProc(0, &cldtmp, work, 0);
                if (work->resultWait <= 0 && ((work->command.input[0].pressed & CARD_PAD_ANY_FACE_BUTTON) ||
                                              (work->command.input[1].pressed & CARD_PAD_ANY_FACE_BUTTON))) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->fadeOutStep = CARD_FADE_STEP;
                    work->fase = CARD_FASE_TITLE;
                    ModeExit_4 = 0;
                }
                break;
            }
            break;
        }

        /* Tournament: pick a deck, choose one of the drawn opponents, then play the rounds. */
        case CARD_FASE_TOURNAMENT: {
            int line;
            int pack;
            int outcome;
            int pick;
            int previous;
            int result;
            int count;
            int last;
            char *title;
            int exiting;

            exiting = 0;
            switch (work->faseStep) {
            case CARD_TOURNAMENT_STEP_LOAD:
                item13[PRIZE_TUNED_CIRCUIT] = 0;
                item13[PRIZE_PROMO_CARD] = 0;
                item13[PRIZE_CARD_PACK_822] = 0;
                item13[PRIZE_CARD_PACK_821] = 0;
                x1_CardFadeOut(work);
                if (work->fadeOutTimer == 0) {
                    win12 = 0;
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->faseStep++;
                    work->fadeOutStep = CARD_FADE_STEP;
                    for (i = 0; i < CARD_MODEL_COUNT; i++)
                        work->models[i].visible = 0;
                    work->models[CARD_MODEL_DECKLIST].visible = 1;
                    CardLoadBattleWindows();
                    cld0.baseColor = CARD_LIST_BASE_COLOR;
                    cld0.cursorColor = CARD_LIST_CURSOR_COLOR;
                    cld0.x1_cursor = 0;
                    cld1.mode = 0;
                    cld1.x1_cursor = 0;
                    cld0.active = 1;
                    cld0.top = 0;
                    cld0.rows = CARD_LIST_ROWS;
                    cld0.textLength = CARD_LIST_TEXT_LENGTH;
                    cld1.textLength = CARD_LIST_TEXT_LENGTH;
                    cld1.top = 0;
                    cld0.x = CARD_LIST_LEFT_X;
                    cld0.y = 64;
                    cld0.count = 0;
                    cld1.x = CARD_LIST_RIGHT_X;
                    cld1.y = 60;
                    cld1.shownCount = 1;
                    cld1.rows = CARD_LIST_ROWS;
                    previous = -1;
                    last = -1;
                    for (i = 0; i < CARD_DECK_SIZE; i++) {
                        if (previous != work->save->decks[0].cards[i]) {
                            last++;
                            cld1.entries[last].cardId = work->save->decks[0].cards[i];
                            cld1.entries[last].count = 1;
                        } else {
                            cld1.entries[last].count++;
                        }
                        previous = work->save->decks[0].cards[i];
                    }
                    cld1.count = last + 1;
                }
                break;
            case CARD_TOURNAMENT_STEP_FADE_IN:
                x1_CardFadeIn(work);
                if (work->fadeOutTimer == 0)
                    work->faseStep++;
                break;
            case CARD_TOURNAMENT_STEP_PICK_DECK:
                title = x1_P1DeckLoadStr;
                if (ModeExit_4) {
                    title = 0;
                    x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR, x1_ModeEndMess0);
                    x1_xglFontPrint(0xE0, 0x180, CARD_TEXT_COLOR, x1_ModeEndMess1);
                    exiting = 1;
                    if (x1_PadData[0].half_2a & PAD_CIRCLE) {
                        work->fadeOutTimer = CARD_FADE_TICKS;
                        work->fadeOutStep = CARD_FADE_STEP;
                        work->fase = CARD_FASE_TITLE;
                        ModeExit_4 = 0;
                    }
                    if (x1_PadData[0].half_2a & (PAD_START | PAD_CROSS)) {
                        x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                        ModeExit_4 = 0;
                    }
                } else if (work->command.input[0].pressed & PAD_START) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    ModeExit_4 = 1;
                }
                result = x1_CardLoadDeckProc(exiting, &cld0, &cld1, work, title);
                if (result != 0) {
                    if (result >= 0) {
                        x1_CardCopyRam2Deck(work->playerDeck, work, result - 1);
                        work->command.step = 0;
                        work->faseStep++;
                    } else {
                        ModeExit_4 = 1;
                    }
                }
                break;
            case CARD_TOURNAMENT_STEP_DRAW_OPPONENTS:
                /* Fills lst11 with a random permutation of the enemy pool indices. */
                count = CARD_ENEMY_POOL_ALL;
                if (x1_xglFlagsGet(CARD_FLAG_ALL_ENEMY_DECKS, 1) == 0)
                    count = x1_xglFlagsGet(0x12D, 1) != 0 ? CARD_ENEMY_POOL_ADVANCED : CARD_ENEMY_POOL_FIRST;
                for (pick = 0; pick < count; pick++)
                    lst11[pick] = -1;
                for (pick = 0; pick < count;) {
                    int *slot = &lst11[x1_xglSRand() % count];

                    if (*slot < 0) {
                        *slot = pick;
                        pick++;
                    }
                }
                cld1.count = CARD_TOURNAMENT_ROUNDS;
                work->faseStep++;
                /* fall through */
            case CARD_TOURNAMENT_STEP_OPPONENTS:
                if (ModeExit_4) {
                    x1_xglFontPrint(0, 0, 0, "\031\003");
                    x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_EXIT_GAME));
                    exiting = 1;
                    switch (win12) {
                    case 1:
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x18, 0x150, CARD_TEXT_COLOR,
                                        x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_THE_PRIZE_IS_1_CARD));
                        break;
                    case 2:
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x18, 0x150, CARD_TEXT_COLOR,
                                        x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_THE_PRIZE_IS_2_CARD));
                        break;
                    case 3:
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x18, 0x150, CARD_TEXT_COLOR,
                                        x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_THE_PRIZE_IS_3_CARD));
                        break;
                    case 4:
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x18, 0x150, CARD_TEXT_COLOR,
                                        x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_THE_PRIZE_IS_4_CARD));
                        break;
                    }
                    x1_xglFontPrint(0xE0, 0x180, CARD_TEXT_COLOR, x1_ModeEndMess1);
                    if (work->command.input[0].pressed & PAD_CIRCLE) {
                        x1_CardMainItemGetSub(item13, win12);
                        work->faseStep = CARD_TOURNAMENT_STEP_ADD_PRIZES;
                    } else if (work->command.input[0].pressed & (PAD_START | PAD_CROSS)) {
                        x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                        ModeExit_4 = 0;
                    }
                } else {
                    if (work->command.input[0].pressed & PAD_START) {
                        x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                        ModeExit_4 = 1;
                    }
                    if (work->command.input[0].pressed & PAD_CIRCLE) {
                        work->faseStep++;
                        x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    } else if (work->command.input[0].pressed & PAD_CROSS) {
                        if (win12 != 0) {
                            x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                            ModeExit_4 = 1;
                        } else {
                            work->faseStep--;
                            x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                        }
                    }
                    if (win12 == 0) {
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR,
                                        x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_SELECT_AN_OPPONENT));
                        x1_xglFontPrint(0x18, 0x150, CARD_TEXT_COLOR,
                                        x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_IS_THIS_OK));
                        x1_xglFontPrint(0xE0, 0x168, CARD_TEXT_COLOR, x1_ModeContMess1);
                    } else {
                        switch (win12) {
                        case 1:
                            x1_xglFontPrint(0, 0, 0, "\031\003");
                            x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR,
                                            x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_ENTERING_THE_SECOND_ROUND));
                            break;
                        case 2:
                            x1_xglFontPrint(0, 0, 0, "\031\003");
                            x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR,
                                            x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_ENTERING_THE_THIRD_ROUND));
                            break;
                        case 3:
                            x1_xglFontPrint(0, 0, 0, "\031\003");
                            x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR,
                                            x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_ENTERING_THE_FOURTH_ROUND));
                            break;
                        case 4:
                            x1_xglFontPrint(0, 0, 0, "\031\003");
                            x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR,
                                            x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_ENTERING_THE_FINAL_ROUND));
                            break;
                        }
                        x1_xglFontPrint(0xE0, 0x180, CARD_TEXT_COLOR, x1_ModeContMess0);
                    }
                }
                CardHideModels(work);
                work->models[CARD_MODEL_BACKGROUND].visible = 1;
                work->models[CARD_TITLE_MODEL_SLOT].visible = 1;
                position[1] = 1.751f;
                position[3] = 1.0f;
                position[0] = 0.0f;
                position[2] = 0.0f;
                x1_xglMatrixUnit(placement);
                x1_xglMatrixTrans(matrix, placement, position);
                x1_nmlModelSetTexture(CARD_BATTLE_WINDOW_TEXTURE);
                x1_nmlModelSetPlace(&matrix);
                x1_CardModelEntry(CARD_BATTLE_WINDOW(0));
                position[1] -= 0.55f;
                x1_CMTSetFontColor(win12, 0);
                x1_xglFontPrint(0x6E, 0x25, CARD_TEXT_COLOR, x1_EnemyDeckListStr[lst11[0]]);
                x1_xglMatrixTrans(matrix, placement, position);
                x1_nmlModelSetTexture(CARD_BATTLE_WINDOW_TEXTURE);
                x1_nmlModelSetPlace(&matrix);
                x1_CardModelEntry(CARD_BATTLE_WINDOW(1));
                position[1] -= 0.55f;
                x1_CMTSetFontColor(win12, 1);
                x1_xglFontPrint(0x6E, 0x5E, CARD_TEXT_COLOR, x1_EnemyDeckListStr[lst11[1]]);
                x1_xglMatrixTrans(matrix, placement, position);
                x1_nmlModelSetTexture(CARD_BATTLE_WINDOW_TEXTURE);
                x1_nmlModelSetPlace(&matrix);
                x1_CardModelEntry(CARD_BATTLE_WINDOW(2));
                position[1] -= 0.55f;
                x1_CMTSetFontColor(win12, 2);
                x1_xglFontPrint(0x6E, 0x97, CARD_TEXT_COLOR, x1_EnemyDeckListStr[lst11[2]]);
                x1_xglMatrixTrans(matrix, placement, position);
                x1_nmlModelSetTexture(CARD_BATTLE_WINDOW_TEXTURE);
                x1_nmlModelSetPlace(&matrix);
                x1_CardModelEntry(CARD_BATTLE_WINDOW(3));
                position[1] -= 0.55f;
                x1_CMTSetFontColor(win12, 3);
                x1_xglFontPrint(0x6E, 0xD2, CARD_TEXT_COLOR, x1_EnemyDeckListStr[lst11[3]]);
                x1_xglMatrixTrans(matrix, placement, position);
                x1_nmlModelSetTexture(CARD_BATTLE_WINDOW_TEXTURE);
                x1_nmlModelSetPlace(&matrix);
                x1_CardModelEntry(CARD_BATTLE_WINDOW(4));
                position[1] -= 0.55f;
                x1_CMTSetFontColor(win12, 4);
                x1_xglFontPrint(0x6E, 0x10D, CARD_TEXT_COLOR, x1_EnemyDeckListStr[lst11[4]]);
                work->fadeOutTimer = CARD_FADE_TICKS;
                work->fadeOutStep = CARD_FADE_STEP;
                break;
            case CARD_TOURNAMENT_STEP_FADE_TO_BATTLE:
                x1_CardFadeOut(work);
                if (work->fadeOutTimer == 0) {
                    work->fadeOutStep = CARD_FADE_STEP;
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    if (win12 >= 4)
                        x1_CardPlaySound2();
                    else
                        x1_CardPlaySound1();
                    x1_CardGameInit(work);
                    x1_CardPlayInitWork(&work->player, work->playerDeck);
                    x1_CardCopyRom2Deck(work->enemyDeck, lst11[win12]);
                    work->enemyDeckId = lst11[win12];
                    x1_CardPlayInitWorkFake(&work->enemy, work->enemyDeck, work->definitions);
                    work->flags |= CGP_FLAG_SIDE1_AUTO;
                    work->faseStep++;
                }
                break;
            case CARD_TOURNAMENT_STEP_BATTLE:
                x1_CardFadeIn(work);
                outcome = x1_CardGameProc(0, &cldtmp, work, win12);
                if (outcome != 0) {
                    if (outcome == 1) {
                        win12++;
                        work->faseStep++;
                        work->resultWait = CARD_RESULT_WAIT_FRAMES;
                    } else {
                        work->resultWait = CARD_RESULT_WAIT_FRAMES;
                        work->faseStep = CARD_TOURNAMENT_STEP_LOST;
                    }
                }
                break;
            case CARD_TOURNAMENT_STEP_ROUND_WON:
                x1_CardGameProc(0, &cldtmp, work, win12);
                if (work->resultWait <= 0 && (work->command.input[0].pressed & CARD_PAD_ANY_FACE_BUTTON)) {
                    if (win12 == CARD_TOURNAMENT_ROUNDS) {
                        work->faseStep = CARD_TOURNAMENT_STEP_CHAMPION;
                        work->resultWait = CARD_RESULT_WAIT_FRAMES;
                        x1_xglSoundEffectNormalID(6, 0);
                        work->command.step = 0;
                        work->command.flowRequest = 5;
                    } else {
                        CardHideModels(work);
                        work->models[CARD_MODEL_DECKLIST].visible = 1;
                        x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                        work->faseStep = CARD_TOURNAMENT_STEP_OPPONENTS;
                    }
                }
                break;
            case CARD_TOURNAMENT_STEP_CHAMPION:
                x1_CardGameProc(0, &cldtmp, work, win12);
                if (work->resultWait == 0 && (work->command.input[0].pressed & CARD_PAD_ANY_FACE_BUTTON)) {
                    item13[PRIZE_TUNED_CIRCUIT] = 0;
                    item13[PRIZE_PROMO_CARD] = 0;
                    item13[PRIZE_CARD_PACK_822] = 0;
                    item13[PRIZE_CARD_PACK_821] = 0;
                    for (win = 0; win < win12; win++) {
                        int roll = x1_xglSRand();

                        if (x1_xglFlagsGet(0x12D, 1) == 0)
                            roll = 0;
                        if (roll & 1)
                            item13[PRIZE_CARD_PACK_822]++;
                        else
                            item13[PRIZE_CARD_PACK_821]++;
                    }
                    if (!(work->save->flags & CARD_SAVE_TUNED_CIRCUIT_GIVEN)) {
                        item13[PRIZE_TUNED_CIRCUIT] = 1;
                        work->save->flags |= CARD_SAVE_TUNED_CIRCUIT_GIVEN;
                    } else {
                        item13[PRIZE_PROMO_CARD] = (x1_xglSRand() & 1) + 1;
                    }
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    work->faseStep++;
                    work->command.step = -1;
                }
                break;
            case CARD_TOURNAMENT_STEP_PRIZE_WON: {
                char packCount[3];

                x1_CardGameProc(0, &cldtmp, work, win12);
                work->models[CARD_TITLE_MODEL_SLOT].visible = 1;
                line = 0;
                x1_xglFontPrint(0, 0, 0, "\031\003");
                x1_xglFontPrint(0x14, 0x138, CARD_TEXT_COLOR,
                                x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_CONGRATULATIONS_YOUR_PRIZE_IS));
                if (item13[PRIZE_CARD_PACK_821] != 0) {
                    x1_xglFontPrint(0, 0, 0, "\031\003");
                    packCount[0] = x1_ZenkakuListA[item13[PRIZE_CARD_PACK_821] * 2];
                    packCount[1] = x1_ZenkakuListA[item13[PRIZE_CARD_PACK_821] * 2 + 1];
                    packCount[2] = 0;
                    line = 1;
                    x1_xglFontPrint(0x14, 0x150, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PACK_821));
                    x1_xglFontPrint(0xC8, 0x150, CARD_TEXT_COLOR, packCount);
                }
                if (item13[PRIZE_CARD_PACK_822] != 0) {
                    packCount[0] = x1_ZenkakuListA[item13[PRIZE_CARD_PACK_822] * 2];
                    packCount[1] = x1_ZenkakuListA[item13[PRIZE_CARD_PACK_822] * 2 + 1];
                    packCount[2] = 0;
                    x1_xglFontPrint(0, 0, 0, "\031\003");
                    x1_xglFontPrint(0x14, line * 24 + 0x150, CARD_TEXT_COLOR,
                                    x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PACK_822));
                    x1_xglFontPrint(0xC8, line * 24 + 0x150, CARD_TEXT_COLOR, packCount);
                    line++;
                }
                if (item13[PRIZE_PROMO_CARD] != 0) {
                    x1_xglFontPrint(0, 0, 0, "\031\003");
                    x1_xglFontPrint(0x14, line * 24 + 0x150, CARD_TEXT_COLOR,
                                    x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_PROMOTIONAL_CARD));
                    line++;
                }
                if (item13[PRIZE_TUNED_CIRCUIT] != 0) {
                    x1_xglFontPrint(0, 0, 0, "\031\003");
                    x1_xglFontPrint(0x14, line * 24 + 0x150, CARD_TEXT_COLOR,
                                    x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_TUNED_CIRCUIT));
                }
                if (work->command.input[0].pressed & CARD_PAD_ANY_FACE_BUTTON) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    work->faseStep = CARD_TOURNAMENT_STEP_ADD_PRIZES;
                }
                break;
            }
            case CARD_TOURNAMENT_STEP_ADD_PRIZES:
                x1_CardMainAddItemSub(work, item13);
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                work->fadeOutTimer = CARD_FADE_TICKS;
                work->fadeOutStep = CARD_FADE_STEP;
                work->fase = CARD_FASE_TITLE;
                ModeExit_4 = 0;
                break;
            case CARD_TOURNAMENT_STEP_LOST:
                x1_CardGameProc(0, &cldtmp, work, win12);
                if (work->resultWait <= 0) {
                    for (pack = 0; pack < win12; pack++) {
                        int roll = x1_xglSRand();

                        if (x1_xglFlagsGet(0x12D, 1) == 0)
                            roll = 0;
                        if (roll & 1)
                            item13[PRIZE_CARD_PACK_822]++;
                        else
                            item13[PRIZE_CARD_PACK_821]++;
                    }
                    work->faseStep++;
                }
                break;
            case CARD_TOURNAMENT_STEP_PRIZE_LOST: {
                char packCount[3];

                line = 0;
                x1_CardGameProc(0, &cldtmp, work, win12);
                work->models[CARD_TITLE_MODEL_SLOT].visible = 1;
                x1_xglFontPrint(0, 0, 0, "\031\003");
                x1_xglFontPrint(0x14, 0x138, CARD_TEXT_COLOR,
                                x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_SORRY_YOU_LOST_YOUR_PRIZE));
                if (win12 != 0) {
                    if (item13[PRIZE_CARD_PACK_821] != 0) {
                        packCount[0] = x1_ZenkakuListA[item13[PRIZE_CARD_PACK_821] * 2];
                        packCount[1] = x1_ZenkakuListA[item13[PRIZE_CARD_PACK_821] * 2 + 1];
                        line = 1;
                        packCount[2] = 0;
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        x1_xglFontPrint(0x14, 0x150, CARD_TEXT_COLOR,
                                        x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PACK_821));
                        x1_xglFontPrint(0xC8, 0x150, CARD_TEXT_COLOR, packCount);
                    }
                    if (item13[PRIZE_CARD_PACK_822] != 0) {
                        x1_xglFontPrint(0, 0, 0, "\031\003");
                        packCount[0] = x1_ZenkakuListA[item13[PRIZE_CARD_PACK_822] * 2];
                        packCount[1] = x1_ZenkakuListA[item13[PRIZE_CARD_PACK_822] * 2 + 1];
                        packCount[2] = 0;
                        x1_xglFontPrint(0x14, line * 24 + 0x150, CARD_TEXT_COLOR,
                                        x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PACK_822));
                        x1_xglFontPrint(0xC8, line * 24 + 0x150, CARD_TEXT_COLOR, packCount);
                        line++;
                    }
                } else {
                    x1_xglFontPrint(0, 0, 0, "\031\003");
                }
                x1_xglFontPrint(0x14, line * 24 + 0x150, CARD_TEXT_COLOR,
                                x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_NOTHING));
                if (work->command.input[0].pressed & CARD_PAD_ANY_FACE_BUTTON) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    work->faseStep = CARD_TOURNAMENT_STEP_ADD_PRIZES;
                }
                break;
            }
            }
            break;
        }

        case CARD_FASE_EXHIBITION: {
            int previous;
            int model;
            int result;
            int count;
            int last;
            char *title;
            int exiting;

            exiting = 0;
            switch (work->faseStep) {
            case CARD_EXHIBITION_STEP_LOAD:
                x1_CardFadeOut(work);
                if (work->fadeOutTimer == 0) {
                    win15 = 0;
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->faseStep++;
                    work->fadeOutStep = CARD_FADE_STEP;
                    for (i = 0; i < CARD_MODEL_COUNT; i++)
                        work->models[i].visible = 0;
                    work->models[CARD_MODEL_DECKLIST].visible = 1;
                    CardLoadBattleWindows();
                    cld0.baseColor = CARD_LIST_BASE_COLOR;
                    cld0.cursorColor = CARD_LIST_CURSOR_COLOR;
                    cld0.x1_cursor = 0;
                    cld1.mode = 0;
                    cld1.x1_cursor = 0;
                    cld0.active = 1;
                    cld0.top = 0;
                    cld0.rows = CARD_LIST_ROWS;
                    cld0.textLength = CARD_LIST_TEXT_LENGTH;
                    cld1.textLength = CARD_LIST_TEXT_LENGTH;
                    cld1.top = 0;
                    cld0.x = CARD_LIST_LEFT_X;
                    cld0.y = 64;
                    cld0.count = 0;
                    cld1.x = CARD_LIST_RIGHT_X;
                    cld1.y = 60;
                    cld1.shownCount = 1;
                    cld1.rows = CARD_LIST_ROWS;
                    previous = -1;
                    last = -1;
                    for (i = 0; i < CARD_DECK_SIZE; i++) {
                        if (previous != work->save->decks[0].cards[i]) {
                            last++;
                            cld1.entries[last].cardId = work->save->decks[0].cards[i];
                            cld1.entries[last].count = 1;
                        } else {
                            cld1.entries[last].count++;
                        }
                        previous = work->save->decks[0].cards[i];
                    }
                    cld1.count = last + 1;
                }
                break;
            case CARD_EXHIBITION_STEP_FADE_IN:
                x1_CardFadeIn(work);
                if (work->fadeOutTimer == 0)
                    work->faseStep++;
                break;
            case CARD_EXHIBITION_STEP_PICK_DECK:
                title = x1_P1DeckLoadStr;
                if (ModeExit_4) {
                    title = 0;
                    x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR, x1_ModeEndMess0);
                    x1_xglFontPrint(0xE0, 0x168, CARD_TEXT_COLOR, x1_ModeEndMess1);
                    exiting = 1;
                    if (x1_PadData[0].half_2a & PAD_CIRCLE) {
                        work->fadeOutTimer = CARD_FADE_TICKS;
                        work->fadeOutStep = CARD_FADE_STEP;
                        work->fase = CARD_FASE_TITLE;
                        ModeExit_4 = 0;
                    }
                    if (x1_PadData[0].half_2a & (PAD_START | PAD_CROSS)) {
                        x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                        ModeExit_4 = 0;
                    }
                } else if (x1_PadData[0].half_2a & (PAD_START | PAD_CROSS)) {
                    x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                    ModeExit_4 = 1;
                }
                result = x1_CardLoadDeckProc(exiting, &cld0, &cld1, work, title);
                if (result != 0) {
                    if (result < 0) {
                        ModeExit_4 = 1;
                    } else {
                        x1_CardCopyRam2Deck(work->playerDeck, work, result - 1);
                        work->command.step = 0;
                        work->faseStep++;
                        for (model = CARD_MODEL_COUNT - 1; model >= 0; model--)
                            work->models[model].visible = 0;
                        work->models[CARD_MODEL_BACKGROUND].visible = 1;
                        work->models[CARD_TITLE_MODEL_SLOT].visible = 1;
                    }
                }
                break;
            case CARD_EXHIBITION_STEP_DRAW_OPPONENT:
                count = CARD_ENEMY_POOL_ALL;
                if (x1_xglFlagsGet(CARD_FLAG_ALL_ENEMY_DECKS, 1) == 0)
                    count = x1_xglFlagsGet(0x12D, 1) != 0 ? CARD_ENEMY_POOL_ADVANCED : CARD_ENEMY_POOL_FIRST;
                lst14[0] = x1_xglSRand() % count;
                cld1.count = 1;
                work->faseStep++;
                /* fall through */
            case CARD_EXHIBITION_STEP_CONFIRM:
                if (ModeExit_4) {
                    x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR, x1_ModeEndMess0);
                    x1_xglFontPrint(0xE0, 0x168, CARD_TEXT_COLOR, x1_ModeEndMess1);
                    if (x1_PadData[0].half_2a & PAD_CIRCLE) {
                        work->fadeOutTimer = CARD_FADE_TICKS;
                        work->fadeOutStep = CARD_FADE_STEP;
                        work->fase = CARD_FASE_TITLE;
                        ModeExit_4 = 0;
                    }
                    if (x1_PadData[0].half_2a & (PAD_START | PAD_CROSS)) {
                        x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                        ModeExit_4 = 0;
                    }
                } else {
                    x1_xglFontPrint(0, 0, 0, "\031\003");
                    x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR,
                                    x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_SELECT_AN_OPPONENT));
                    x1_xglFontPrint(0x18, 0x150, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_IS_THIS_OK));
                    x1_xglFontPrint(0xE0, 0x168, CARD_TEXT_COLOR, x1_ModeContMess1);
                    if (work->command.input[0].pressed & PAD_CIRCLE) {
                        work->faseStep++;
                        x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    } else if (work->command.input[0].pressed & PAD_START) {
                        ModeExit_4 = 1;
                        x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    } else if (work->command.input[0].pressed & PAD_CROSS) {
                        work->faseStep--;
                        x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                    }
                }
                x1_xglMatrixUnit(placement);
                position[1] = 1.751f;
                position[3] = 1.0f;
                position[0] = 0.0f;
                position[2] = 0.0f;
                x1_xglMatrixTrans(placement, placement, position);
                x1_nmlModelSetTexture(CARD_BATTLE_WINDOW_TEXTURE);
                x1_nmlModelSetPlace(&placement);
                x1_CardModelEntry(CARD_BATTLE_WINDOW(0));
                x1_xglFontPrint(0, 0, 0, "\031\003");
                x1_xglFontPrint(0x78, 0x25, CARD_TEXT_COLOR, x1_EnemyDeckListStr[lst14[0]]);
                work->fadeOutTimer = CARD_FADE_TICKS;
                work->fadeOutStep = CARD_FADE_STEP;
                break;
            case CARD_EXHIBITION_STEP_FADE_TO_BATTLE:
                x1_CardFadeOut(work);
                if (work->fadeOutTimer == 0) {
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->fadeOutStep = CARD_FADE_STEP;
                    work->faseStep++;
                    x1_CardPlaySound1();
                    x1_CardGameInit(work);
                    x1_CardPlayInitWork(&work->player, work->playerDeck);
                    x1_CardCopyRom2Deck(work->enemyDeck, lst14[0]);
                    work->enemyDeckId = lst14[win15];
                    x1_CardPlayInitWorkFake(&work->enemy, work->enemyDeck, work->definitions);
                    work->enemyDeckId = lst14[0];
                    work->flags |= CGP_FLAG_SIDE1_AUTO;
                }
                break;
            case CARD_EXHIBITION_STEP_BATTLE:
                x1_CardFadeIn(work);
                result = x1_CardGameProc(0, &cldtmp, work, 0);
                if (result != 0) {
                    if (result == 1)
                        win15++;
                    work->resultWait = CARD_RESULT_WAIT_FRAMES;
                    work->faseStep++;
                }
                break;
            case CARD_EXHIBITION_STEP_RESULT:
                x1_CardGameProc(0, &cldtmp, work, 0);
                if (work->resultWait <= 0 && (work->command.input[0].pressed & CARD_PAD_ANY_FACE_BUTTON)) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    if (win15 != 0) {
                        int roll = x1_xglSRand();

                        if (x1_xglFlagsGet(0x12D, 1) == 0)
                            roll = 0;
                        if (roll & 1) {
                            pack16 = 2;
                            x1_dataEvtBoxInc(EVENT_ITEM_CARD_PACK_822);
                        } else {
                            pack16 = 1;
                            x1_dataEvtBoxInc(EVENT_ITEM_CARD_PACK_821);
                        }
                        work->faseStep++;
                    } else {
                        work->fadeOutTimer = CARD_FADE_TICKS;
                        work->fadeOutStep = CARD_FADE_STEP;
                        work->fase = CARD_FASE_TITLE;
                        ModeExit_4 = 0;
                    }
                }
                break;
            case CARD_EXHIBITION_STEP_PRIZE:
                x1_CardGameProc(0, &cldtmp, work, 0);
                work->models[CARD_TITLE_MODEL_SLOT].visible = 1;
                x1_xglFontPrint(0, 0, 0, "\031\003");
                x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_CONGRATULATIONS));
                if (pack16 == 1)
                    x1_xglFontPrint(0x18, 0x150, CARD_TEXT_COLOR,
                                    x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_YOUR_PRIZE_IS_1_CARD));
                else
                    x1_xglFontPrint(0x18, 0x150, CARD_TEXT_COLOR,
                                    x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_YOUR_PRIZE_IS_1_CARD_2));
                if (work->command.input[0].pressed & CARD_PAD_ANY_FACE_BUTTON) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->fadeOutStep = CARD_FADE_STEP;
                    work->fase = CARD_FASE_TITLE;
                    ModeExit_4 = 0;
                }
                break;
            }
            break;
        }

        case CARD_FASE_DECK_BUILD: {
            int status;
            int entry;
            int card;
            int previous;
            int last;
            int exiting;

            exiting = 0;
            x1_xglFontPrint(0, 0, 0, "\031\003");
            x1_xglFontDebugPrintf(0x54, 0, "\v\x19\x03\r\0Deck building mode");
            switch (work->faseStep) {
            case CARD_DECK_BUILD_STEP_INIT:
            case CARD_DECK_BUILD_STEP_FADE_OUT:
            case CARD_DECK_BUILD_STEP_LOAD:
            case CARD_DECK_BUILD_STEP_FADE_IN: break;
            default:
                if (work->command.input[0].pressed & PAD_START) {
                    ModeExit_4 = (ModeExit_4 + 1) & 1;
                    if (ModeExit_4)
                        x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    else
                        x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                }
                break;
            }
            if (ModeExit_4) {
                x1_xglFontPrint(0, 0, 0, "\031\003");
                x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR,
                                x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_EXIT_DECK_BUILDING_MODE));
                x1_xglFontPrint(0xE0, 0x168, CARD_TEXT_COLOR, x1_ModeEndMess1);
                exiting = 1;
                if (x1_PadData[0].half_2a & PAD_CIRCLE) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->fadeOutStep = CARD_FADE_STEP;
                    work->fase = CARD_FASE_TITLE;
                    ModeExit_4 = 0;
                }
                if (x1_PadData[0].half_2a & PAD_CROSS) {
                    x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                    ModeExit_4 = 0;
                }
            } else if (Message_6 != 0) {
                exiting = 1;
                x1_xglFontPrint(0x18, 0x138, 0xFFFF, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T4F58B2E3));
                x1_xglFontPrint(0, 0, 0, "\031\003");
                x1_xglFontPrint(0x18, 0x138, 0xFFFF, CardErrorList[Message_6]);
                if (work->command.input[0].pressed & CARD_PAD_ANY_FACE_BUTTON) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    MessageCnt_7 = 0;
                    Message_6 = 0;
                }
                if (MessageCnt_7 > 0) {
                    MessageCnt_7--;
                } else {
                    MessageCnt_7 = 0;
                    Message_6 = 0;
                }
            }
            switch (work->faseStep) {
            case CARD_DECK_BUILD_STEP_INIT:
                work->command.step = 0;
                work->faseStep++;
                for (entry = 0; entry < CARD_DECK_SIZE; entry++) {
                    cld1.entries[entry].cardId = -1;
                    cld1.entries[entry].count = 0;
                }
                work->fadeOutTimer = CARD_FADE_TICKS;
                work->fadeOutStep = CARD_FADE_STEP;
                break;
            case CARD_DECK_BUILD_STEP_FADE_OUT:
                x1_CardFadeOut(work);
                if (work->fadeOutTimer == 0)
                    work->faseStep++;
                break;
            case CARD_DECK_BUILD_STEP_LOAD:
                work->fadeOutTimer = CARD_FADE_TICKS;
                work->fadeOutStep = CARD_FADE_STEP;
                work->faseStep++;
                for (i = 0; i < CARD_MODEL_COUNT; i++)
                    work->models[i].visible = 0;
                work->models[CARD_MODEL_DECKLIST].visible = 1;
                x1_CardFread(0, "deckmake\\type1_B.lex");
                x1_CardFread(0, "deckmake\\type1_E.lex");
                x1_CardFread(0, "deckmake\\type1_S.lex");
                x1_CardFread(0, "deckmake\\type2_0.lex");
                x1_CardFread(0, "deckmake\\type2_1.lex");
                x1_CardFread(0, "deckmake\\type2_2.lex");
                x1_CardFread(0, "deckmake\\type2_3.lex");
                x1_CardFread(0, "deckmake\\type2_4.lex");
                x1_CardFread(0, "deckmake\\type2_5.lex");
                x1_CardFread(0, "deckmake\\type2_6.lex");
                x1_CardFread(0, "deckmake\\type1_B.xtx");
                x1_CardFread(0, "deckmake\\type1_E.xtx");
                x1_CardFread(0, "deckmake\\type1_S.xtx");
                x1_CardFread(0, "deckmake\\type2_0.xtx");
                cld0.baseColor = CARD_LIST_BASE_COLOR;
                cld0.cursorColor = CARD_LIST_CURSOR_COLOR;
                cld0.x1_cursor = 0;
                cld1.mode = 0;
                cld1.x1_cursor = 0;
                cld0.active = 1;
                cld0.y = 60;
                cld0.top = 0;
                cld0.rows = CARD_LIST_ROWS;
                cld0.textLength = CARD_LIST_TEXT_LENGTH;
                cld1.textLength = CARD_LIST_TEXT_LENGTH;
                cld1.top = 0;
                cld0.x = CARD_LIST_LEFT_X;
                cld0.count = 0;
                cld1.x = CARD_LIST_RIGHT_X;
                cld1.y = 60;
                cld1.shownCount = 1;
                cld1.rows = CARD_LIST_ROWS;
                last = -1;
                previous = -1;
                for (i = 0; i < CARD_DECK_SIZE; i++) {
                    if (previous != work->save->decks[0].cards[i]) {
                        last++;
                        cld1.entries[last].cardId = work->save->decks[0].cards[i];
                        cld1.entries[last].count = 1;
                    } else {
                        cld1.entries[last].count++;
                    }
                    previous = work->save->decks[0].cards[i];
                }
                cld1.count = last + 1;
                break;
            case CARD_DECK_BUILD_STEP_FADE_IN:
                x1_CardFadeIn(work);
                if (work->fadeOutTimer == 0)
                    work->faseStep++;
                break;
            case CARD_DECK_BUILD_STEP_LOAD_PROMPT:
                if (!exiting) {
                    x1_xglFontPrint(0, 0, 0, "\031\003");
                    x1_xglFontPrint(0x18, 0x138, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_LOAD_DECK));
                    x1_xglFontPrint(0x18, 0x168, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_YES_NO));
                    x1_xglFontPrint(0x78, 0x120, CARD_TEXT_COLOR, x1_cardMenuFooterEndCode);
                    if (work->command.input[0].pressed & PAD_CIRCLE) {
                        int prevId;
                        int lastEntry;

                        x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                        prevId = -1;
                        lastEntry = -1;
                        for (card = 0; card < CARD_DECK_SIZE; card++) {
                            if (prevId != work->save->decks[0].cards[card]) {
                                lastEntry++;
                                cld1.entries[lastEntry].cardId = work->save->decks[0].cards[card];
                                cld1.entries[lastEntry].count = 1;
                            } else {
                                cld1.entries[lastEntry].count++;
                            }
                            prevId = work->save->decks[0].cards[card];
                        }
                        cld1.count = lastEntry + 1;
                        work->faseStep++;
                    } else if (work->command.input[0].pressed & PAD_CROSS) {
                        x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                        cld1.count = 0;
                        work->faseStep = CARD_DECK_BUILD_STEP_BUILD_INIT;
                    }
                }
                break;
            case CARD_DECK_BUILD_STEP_PICK_DECK:
                status = x1_CardLoadDeckProc(exiting, &cld0, &cld1, work, 0);
                if (status != 0) {
                    if (status < 0) {
                        work->faseStep--;
                    } else {
                        x1_CardCopyRam2CLD(&cld1, work, (status & 0x7F) - 1);
                        work->command.step = 0;
                        work->faseStep = CARD_DECK_BUILD_STEP_BUILD_INIT;
                    }
                }
                break;
            case CARD_DECK_BUILD_STEP_BUILD_INIT:
                CardHideModels(work);
                work->faseStep++;
                work->models[CARD_MODEL_DECKMAKE].visible = 1;
                cld0.baseColor = CARD_LIST_BASE_COLOR;
                cld0.cursorColor = CARD_LIST_CURSOR_COLOR;
                cld0.active = 1;
                cld0.textLength = CARD_LIST_TEXT_LENGTH;
                cld0.x1_cursor = 0;
                cld0.top = 0;
                cld0.rows = CARD_LIST_ROWS;
                cld0.count = 0;
                cld1.x = CARD_LIST_RIGHT_X;
                cld1.y = 60;
                cld1.textLength = CARD_LIST_TEXT_LENGTH;
                cld1.x1_cursor = 0;
                cld1.shownCount = 1;
                cld1.top = 0;
                cldtmp.x1_cursor = 0;
                cldtmp.top = 0;
                cld0.x = CARD_LIST_LEFT_X;
                cld0.y = 64;
                cld0.mode = 2;
                cld1.rows = CARD_LIST_ROWS;
                cldtmp.x = CARD_LIST_RIGHT_X;
                cldtmp.y = 60;
                cldtmp.textLength = CARD_LIST_TEXT_LENGTH;
                cldtmp.shownCount = 1;
                cldtmp.rows = CARD_LIST_ROWS;
                cldtmp.count = 0;
                break;
            case CARD_DECK_BUILD_STEP_BUILD:
                status = x1_CardMakeDeckProc(exiting, &cld0, &cld1, work);
                if (status != 0) {
                    x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                    Message_6 = status;
                    MessageCnt_7 = 45;
                }
                if (work->command.input[0].pressed & PAD_SQUARE) {
                    if (x1_CardGetDeckAllCnt(&cld1) == CARD_DECK_SIZE) {
                        x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                        work->faseStep++;
                    } else {
                        x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                        Message_6 = 2;
                        MessageCnt_7 = 45;
                    }
                }
                break;
            case CARD_DECK_BUILD_STEP_SAVE_INIT:
                work->command.step = 0;
                work->faseStep++;
                cld0.count = 5;
                cld0.top = 0;
                cld0.x1_cursor = 0;
                x1_CardCopyRam2CLD(&cldtmp, work, 0);
                CardHideModels(work);
                work->models[CARD_MODEL_DECKLIST].visible = 1;
                /* fall through */
            case CARD_DECK_BUILD_STEP_SAVE: {
                const char *saveTitle = x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_SAVE_MODE);

                status = x1_CardSaveDeckProc(exiting, &cld0, &cldtmp, work, saveTitle);
                if (status != 0) {
                    if (status < 0) {
                        x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                        work->faseStep = CARD_DECK_BUILD_STEP_BUILD_INIT;
                    } else {
                        x1_CardCopyCLD2Ram(&cld1, work, status - 1);
                        x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                        work->fadeOutTimer = CARD_FADE_TICKS;
                        work->fadeOutStep = CARD_FADE_STEP;
                        work->fase = CARD_FASE_TITLE;
                    }
                }
                break;
            }
            }
            break;
        }

        /* Tutorial: fade in, run the tutorial, then return to the title screen. */
        case CARD_FASE_TUTORIAL: {
            int running = 1;

            switch (work->faseStep) {
            case 0:
                x1_CardFadeOut(work);
                if (work->fadeOutTimer == 0)
                    work->faseStep++;
                break;
            case 1:
                work->faseStep = 2;
                work->fadeOutTimer = CARD_FADE_TICKS;
                work->fadeOutStep = CARD_FADE_STEP;
                CardHideModels(work);
                x1_CardTutorialInit();
                break;
            case 2:
                x1_CardFadeIn(work);
                if (work->fadeOutTimer == 0)
                    work->faseStep++;
                break;
            case 3: running = x1_CardTutorialProc(work); break;
            }
            if (running == 0) {
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                work->faseStep = 0;
                work->fadeOutTimer = CARD_FADE_TICKS;
                work->fadeOutStep = CARD_FADE_STEP;
                work->fase = CARD_FASE_TITLE;
            }
            break;
        }

        /* Sound test menu: L1 and R1 change the volume. */
        case CARD_FASE_TEST_MENU: {
            int soundList[25] = {
                0x20001, 0x20002, 0x20003, 0x20004, 0x20005, 0x20006, 0x20007, 0x20008, 0x20009,
                0x2000A, 0x2000D, 0x2000E, 0x2000F, 0x2000F, 0x2000F, 0x2000F, 0x2000F, 0x2000F,
                0x2000F, 0x2000F, 0x2000F, 0x2000F, 0x2000F, 0x2000F, 0x2000F,
            };
            char volumeText[16];

            if ((x1_PadData[0].half_2a & PAD_R1) && vol_19 < 127) {
                vol_19 += 10;
                if (vol_19 >= 128)
                    vol_19 = 127;
            }
            if ((x1_PadData[0].half_2a & PAD_L1) && vol_19 > 0) {
                vol_19 -= 10;
                if (vol_19 < 0)
                    vol_19 = 0;
            }
            if (ModeExit_4) {
                x1_xglFontPrint(0xC0, 0x90, 0xFFF8, x1_ModeEndMess2);
                x1_xglFontPrint(0xA8, 0xC0, 0xFFF8, x1_ModeEndMess3);
                if (x1_PadData[0].half_2a & PAD_CIRCLE) {
                    work->fadeOutTimer = CARD_FADE_TICKS;
                    work->fadeOutStep = CARD_FADE_STEP;
                    work->fase = CARD_FASE_TITLE;
                    ModeExit_4 = 0;
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                }
                if (x1_PadData[0].half_2a & PAD_CROSS) {
                    ModeExit_4 = 0;
                    x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                }
            }
            x1_xglFontPrint(0x30, 0x60, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_N1P_DECK));
            x1_xglFontPrint(0x48, 0x78, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T1));
            x1_xglFontPrint(0x90, 0x78, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T2));
            x1_xglFontPrint(0xD8, 0x78, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T3));
            x1_xglFontPrint(0x120, 0x78, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T4));
            x1_xglFontPrint(0x168, 0x78, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T5));
            x1_xglFontPrint(0x48, 0x90, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T6));
            x1_xglFontPrint(0x90, 0x90, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T7));
            x1_xglFontPrint(0xD8, 0x90, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T8));
            x1_xglFontPrint(0x120, 0x90, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T9));
            x1_xglFontPrint(0x168, 0x90, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T0));
            x1_xglFontPrint(0x30, 0xC0, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_N2P_DECK));
            x1_xglFontPrint(0x48, 0xD8, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T1));
            x1_xglFontPrint(0x90, 0xD8, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T2));
            x1_xglFontPrint(0xD8, 0xD8, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T3));
            x1_xglFontPrint(0x120, 0xD8, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T4));
            x1_xglFontPrint(0x168, 0xD8, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T5));
            x1_xglFontPrint(0x48, 0xF0, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T6));
            x1_xglFontPrint(0x90, 0xF0, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T7));
            x1_xglFontPrint(0xD8, 0xF0, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T8));
            x1_xglFontPrint(0x120, 0xF0, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T9));
            x1_xglFontPrint(0x168, 0xF0, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T0));
            x1_xglFontPrint(0x30, 0x120, CARD_TEXT_COLOR, x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_GAME_PLAY));
            x1_xglFontPrint(0x18, (s16)(SubMenu_3 * 0x60 + 0x60), CARD_TEXT_COLOR,
                            x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T8601A6E1));
            if (p0num_17 < 5)
                x1_xglFontPrint((s16)(p0num_17 * 0x48 + 0x30), 0x78, CARD_TEXT_COLOR,
                                x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T8601A6E1));
            else
                x1_xglFontPrint((s16)(p0num_17 * 0x48 - 0x138), 0x90, CARD_TEXT_COLOR,
                                x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T8601A6E1));
            if (p1num_18 < 5)
                x1_xglFontPrint((s16)(p1num_18 * 0x48 + 0x30), 0xD8, CARD_TEXT_COLOR,
                                x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T8601A6E1));
            else
                x1_xglFontPrint((s16)(p1num_18 * 0x48 - 0x138), 0xF0, CARD_TEXT_COLOR,
                                x1_text(X1_TEXT_OV10_CARD_PLAY_SOUND1_T8601A6E1));
            if (x1_PadData[0].half_2a & PAD_UP) {
                SubMenu_3--;
                x1_xglSoundEffectNormalID(SE_CURSOR, 0);
            }
            if (x1_PadData[0].half_2a & PAD_DOWN) {
                SubMenu_3++;
                x1_xglSoundEffectNormalID(SE_CURSOR, 0);
            }
            if (SubMenu_3 < 0)
                SubMenu_3 = 0;
            if (SubMenu_3 >= 3)
                SubMenu_3 = 2;
            sprintf(volumeText, "%d", vol_19);
            x1_xglFontDebugPrintf(0x18, 0x24, volumeText);
            switch (SubMenu_3) {
            case 0:
                if (x1_PadData[0].half_2a & PAD_RIGHT) {
                    p0num_17++;
                    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                }
                if (x1_PadData[0].half_2a & PAD_LEFT) {
                    p0num_17--;
                    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                }
                if (x1_PadData[0].half_2a & PAD_CIRCLE)
                    x1_xglSoundEffectParamDirect(soundList[p0num_17], vol_19, 0x40);
                if (p0num_17 < 0)
                    p0num_17 = 0;
                if (p0num_17 >= 10)
                    p0num_17 = 9;
                break;
            case 1:
                if (x1_PadData[0].half_2a & PAD_RIGHT) {
                    p1num_18++;
                    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                }
                if (x1_PadData[0].half_2a & PAD_LEFT) {
                    p1num_18--;
                    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                }
                if (x1_PadData[0].half_2a & PAD_CIRCLE)
                    x1_xglSoundEffectNormalID(soundList[p1num_18 + 7], 0);
                if (p1num_18 < 0)
                    p1num_18 = 0;
                if (p1num_18 >= 10)
                    p1num_18 = 9;
                break;
            case 2:
                if (x1_PadData[0].half_2a & PAD_CIRCLE) {
                    ModeExit_4 = 0;
                    work->fase = CARD_FASE_TEST_BATTLE;
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    x1_CardGameInit(work);
                    switch (p0num_17) {
                    case 0: x1_CardSampleInitDeck0(work->playerDeck); break;
                    case 1: x1_CardSampleInitDeck1(work->playerDeck); break;
                    case 2: x1_CardSampleInitDeck2(work->playerDeck); break;
                    case 3: x1_CardSampleInitDeck3(work->playerDeck); break;
                    case 4: x1_CardSampleInitDeck4(work->playerDeck); break;
                    case 5: x1_CardSampleInitDeck5(work->playerDeck); break;
                    case 6: x1_CardSampleInitDeck6(work->playerDeck); break;
                    case 7: x1_CardSampleInitDeck7(work->playerDeck); break;
                    case 8: x1_CardSampleInitDeck8(work->playerDeck); break;
                    case 9: x1_CardSampleInitDeck9(work->playerDeck); break;
                    }
                    switch (p1num_18) {
                    case 0: x1_CardSampleInitDeck0(work->enemyDeck); break;
                    case 1: x1_CardSampleInitDeck1(work->enemyDeck); break;
                    case 2: x1_CardSampleInitDeck2(work->enemyDeck); break;
                    case 3: x1_CardSampleInitDeck3(work->enemyDeck); break;
                    case 4: x1_CardSampleInitDeck4(work->enemyDeck); break;
                    case 5: x1_CardSampleInitDeck5(work->enemyDeck); break;
                    case 6: x1_CardSampleInitDeck6(work->enemyDeck); break;
                    case 7: x1_CardSampleInitDeck7(work->enemyDeck); break;
                    case 8: x1_CardSampleInitDeck8(work->enemyDeck); break;
                    case 9: x1_CardSampleInitDeck9(work->enemyDeck); break;
                    }
                    x1_CardPlayNoInitWork(&work->player, work->playerDeck);
                    x1_CardPlayNoInitWork(&work->enemy, work->enemyDeck);
                }
                break;
            }
            break;
        }

        case CARD_FASE_TEST_BATTLE:
            if (x1_CardGameProc(ModeExit_4, &cldtmp, work, 0) != 0 &&
                (work->command.input[0].pressed & CARD_PAD_ANY_FACE_BUTTON)) {
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                work->fadeOutTimer = CARD_FADE_TICKS;
                work->fadeOutStep = CARD_FADE_STEP;
                work->fase = CARD_FASE_TITLE;
                ModeExit_4 = 0;
            }
            break;
        }
    }

    /* Help draws the background alone; otherwise every visible model is drawn with its light. */
    if (work->helpState) {
        float helpLight[4][4];

        memset(helpLight, 0, sizeof(helpLight));
        helpLight[0][3] = 1.0f;
        helpLight[1][3] = 1.0f;
        helpLight[2][3] = 1.0f;
        helpLight[3][0] = 0.3f;
        helpLight[3][1] = 0.3f;
        helpLight[3][2] = 0.3f;
        helpLight[3][3] = 1.0f;
        x1_nmlModelSetLight(&helpLight, &x1_asDir);
        x1_nmlModelSetTexture(work->models[CARD_MODEL_BACKGROUND].texture);
        x1_xglMatrixUnit(placement);
        x1_nmlModelSetPlace(&placement);
        x1_CardModelEntry(work->models[CARD_MODEL_BACKGROUND].model);
    } else {
        for (i = 0; i < CARD_MODEL_COUNT; i++) {
            CardModelEntry *model = &work->models[i];

            if (model->visible) {
                if (i == CARD_MODEL_MAT_FG)
                    x1_nmlModelSetLight(&x1_Player1Color, &x1_asDir);
                if (i == CARD_MODEL_MAT_FG_2)
                    x1_nmlModelSetLight(&x1_Player2Color, &x1_asDir);
                if (i == CARD_MODEL_MAT_MOJI || i == CARD_MODEL_MAT_MOJI_2) {
                    float cardLight[4][4];

                    memset(cardLight, 0, sizeof(cardLight));
                    cardLight[0][3] = 1.0f;
                    cardLight[1][3] = 1.0f;
                    cardLight[2][3] = 1.0f;
                    cardLight[3][0] = 0.5f;
                    cardLight[3][1] = 0.5f;
                    cardLight[3][2] = 0.5f;
                    cardLight[3][3] = 1.0f;
                    x1_nmlModelSetLight(&cardLight, &x1_asDir);
                } else if (i == CARD_MODEL_BACKGROUND) {
                    float dimLight[4][4];

                    memset(dimLight, 0, sizeof(dimLight));
                    dimLight[0][3] = 1.0f;
                    dimLight[1][3] = 1.0f;
                    dimLight[2][3] = 1.0f;
                    dimLight[3][0] = 0.3f;
                    dimLight[3][1] = 0.3f;
                    dimLight[3][2] = 0.3f;
                    dimLight[3][3] = 1.0f;
                    x1_nmlModelSetLight(&dimLight, &x1_asDir);
                }
                x1_nmlModelSetTexture(model->texture);
                x1_nmlModelSetPlace(&work->models[i].matrix);
                x1_CardModelEntry(model->model);
            }
        }
    }

    /* Help closes with START or SELECT. SELECT opens it unless an exit prompt or the tutorial is active. */
    if (work->helpState) {
        u16 pressed;

        if (work->menuPlayer == 0)
            pressed = work->command.input[0].pressed;
        else
            pressed = work->command.input[1].pressed;
        if (pressed & (PAD_START | PAD_SELECT)) {
            x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            work->helpState = 0;
        }
    } else if (ModeExit_4 == 0 && work->fase != CARD_FASE_TUTORIAL) {
        if (work->command.input[0].pressed & PAD_SELECT) {
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            work->helpState = 1;
            work->menuPlayer = 0;
            x1_CardHelpPageInit(work);
        } else if (work->command.input[1].pressed & PAD_SELECT) {
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            work->helpState = 1;
            work->menuPlayer = 1;
            x1_CardHelpPageInit(work);
        }
    }

    x1_xglRenderGlobalFadeSet(0.0f, 0.0f, 0.0f, (0x80 - work->fadeOutColor[3]) * 0.0078125f);

    if (work->command.slideTimer != 0) {
        float step = 0.1f;

        work->command.slideTimer--;
        if (work->command.slideDirection)
            step = -0.1f;
        work->command.slideOffset += step;
    } else {
        work->command.slideOffset = 0.0f;
        if (work->command.slideDirection)
            work->command.slideOffset = -1.0f;
    }

    position[2] = 5.8f;
    position[3] = 1.0f;
    position[0] = 0.0f;
    position[1] = 0.0f;
    {
        float *eye = &x1_xglStudioSelectGetActiveCamera(0)->position.vector.x;

        /* The original copied the eye position as one quadword. */
        memcpy(eye, position, sizeof(position));
    }
    return 1;
}

/* Error messages are separate strings in the OV10 card-data image. */
static char CardErrTxt01[32];
static char CardErrTxt02[48];
static char CardErrTxt03[48];
static char CardErrTxt04[80];
static char CardErrTxt05[96];

static char *CardErrorList[6] = {CardErrTxt01, CardErrTxt01, CardErrTxt02, CardErrTxt03, CardErrTxt04, CardErrTxt05};

char x1_P1DeckLoadStr[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_P1_DECK_LOAD_STR);
char x1_P2DeckLoadStr[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_P2_DECK_LOAD_STR);
char x1_ModeEndMess0[16] = X1_TEXT_ARRAY(X1_TEXT_OV10_MODE_END_MESS0);
char x1_ModeEndMess1[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_MODE_END_MESS1);
char x1_ModeEndMess2[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_MODE_END_MESS2);
char x1_ModeEndMess3[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_MODE_END_MESS3);
char x1_ModeContMess0[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_MODE_CONT_MESS0);
char x1_ModeContMess1[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_MODE_CONT_MESS1);

/* CardPlayTMessList follows the menu text objects in the original .data run.
 * Repeated entries intentionally point at the same string label. */
static char CardPlayTMessTxt00[16];
static char CardPlayTMessTxt01[24];
static char CardPlayTMessTxt02[24];
static char CardPlayTMessTxt03[24];
static char CardPlayTMessTxt04[24];
static char CardPlayTMessTxt05[24];
static char CardPlayTMessTxt06[24];
static char CardPlayTMessTxt07[24];
static char CardPlayTMessTxt08[24];
static char CardPlayTMessTxt09[24];
static char CardPlayTMessTxt10[24];
static char CardPlayTMessTxt11[24];
static char CardPlayTMessTxt12[24];
static char CardPlayTMessTxt13[24];
static char CardPlayTMessTxt14[24];
static char CardPlayPMessTxt01[24];
static char CardPlayPMessTxt02[24];
static char CardPlayPMessTxt03[24];
static char CardPlayDMessTxt01[40];
static char CardPlayDMessTxt02[56];
static char CardPlayDMessTxt03[56];
static char CardPlayDMessTxt04[56];
static char CardPlayDMessTxt05[80];
static char CardPlayDMessTxt11[48];
static char CardPlayDMessTxt12[40];
static char CardPlayDMessTxt13[32];
static char CardPlayDMessTxt14[40];
static char CardMenuMessTxt00[184];
static char CardMenuMessTxt01[48];
static char CardMenuMessTxt02[128];
static char CardMenuMessTxt03[16];
static char CardMenuMessTxt10[32];
static char CardMenuMessTxt11[64];
static char CardMenuMessTxt12[40];
static char CardMenuMessTxt20[48];
static char CardMenuMessTxt21[32];
static char CardMenuMessTxt22[24];
static char CardMenuMessTxt23[24];
static char CardMenuMessTxt24[24];
static char CardMenuMessTxt30[32];
static char CardMenuMessTxt31[104];
static char CardExitMessTxt00[104];
static char CardExitMessTxt01[88];
static char CardExitMessTxt02[64];
static char CardExitMessTxt03[16];
static char CardExitMessTxt10[96];
static char CardExitMessTxt11[96];
static char CardExitMessTxt12[136];
static char CardExitMessTxt13[104];

char *x1_CardPlayTMessList[79] = {
    CardPlayTMessTxt00, CardPlayTMessTxt01, CardPlayTMessTxt02, CardPlayTMessTxt04, CardPlayTMessTxt03,
    CardPlayTMessTxt05, CardPlayTMessTxt06, CardPlayTMessTxt07, CardPlayTMessTxt08, CardPlayTMessTxt09,
    CardPlayTMessTxt11, CardPlayTMessTxt10, CardPlayTMessTxt12, CardPlayTMessTxt13, CardPlayTMessTxt14,
    CardPlayTMessTxt00, CardPlayTMessTxt00, CardPlayTMessTxt00, CardPlayTMessTxt00, CardPlayTMessTxt00,
    CardPlayPMessTxt01, CardPlayPMessTxt02, CardPlayPMessTxt03, CardPlayTMessTxt00, CardPlayTMessTxt00,
    CardPlayTMessTxt00, CardPlayTMessTxt00, CardPlayTMessTxt00, CardPlayTMessTxt00, CardPlayTMessTxt00,
    CardPlayDMessTxt01, CardPlayDMessTxt02, CardPlayDMessTxt03, CardPlayDMessTxt04, CardPlayDMessTxt05,
    CardPlayTMessTxt00, CardPlayTMessTxt00, CardPlayTMessTxt00, CardPlayTMessTxt00, CardPlayTMessTxt00,
    CardPlayDMessTxt11, CardPlayDMessTxt12, CardPlayDMessTxt13, CardPlayDMessTxt14, CardPlayTMessTxt00,
    CardPlayDMessTxt11, CardPlayDMessTxt12, CardPlayDMessTxt13, CardPlayTMessTxt00, CardPlayTMessTxt00,
    CardMenuMessTxt00,  CardMenuMessTxt01,  CardMenuMessTxt02,  CardMenuMessTxt03,  CardMenuMessTxt00,
    CardMenuMessTxt10,  CardMenuMessTxt11,  CardMenuMessTxt12,  CardMenuMessTxt23,  CardMenuMessTxt24,
    CardMenuMessTxt20,  CardMenuMessTxt21,  CardMenuMessTxt22,  CardMenuMessTxt00,  CardMenuMessTxt00,
    CardMenuMessTxt30,  CardMenuMessTxt31,  CardPlayTMessTxt00, CardPlayTMessTxt00, CardMenuMessTxt00,
    CardExitMessTxt00,  CardExitMessTxt01,  CardExitMessTxt02,  CardExitMessTxt03,  CardPlayTMessTxt00,
    CardExitMessTxt10,  CardExitMessTxt11,  CardExitMessTxt12,  CardExitMessTxt13};

float x1_asDir[4][4] = {{0.0f, 0.0f, 0.0f, 0.0f},
                     {0.0f, 0.0f, 0.0f, 0.0f},
                     {-0.017453294f, -0.017453294f, -0.017453294f, 0.0f},
                     {0.0f, 0.0f, 0.0f, 0.0f}};
float x1_asColor[4][4] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.5f, 1.5f, 1.5f, 1.0f}};
float x1_atColor[4][4] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {2.0f, 2.0f, 2.0f, 1.0f}};
float x1_auColor[4][4] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.2f, 1.2f, 1.2f, 1.0f}};
float x1_CCColor[4][4] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}};
float x1_KKColor[4][4] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}};

char x1_BGFileNameList[6][16] = {"game\\BG1", "game\\BG2", "game\\BG3", "game\\BG4", "game\\BG5", "game\\BG6"};
/* The models and textures of the three title items, set by CardTitleInit once their files are read. */
void *x1_TitleMdlLst[10] = {0};

static s16 MenuNo_1 = 0;
static s16 SubNo_2 = -1;
static s16 SubMenu_3 = 0;
static s16 ModeExit_4 = 0;
static u8 CCtimer_5 = 0;
static s16 Message_6 = 0;
static s16 MessageCnt_7 = 0;
static s16 p0num_17 = 0;
static s16 p1num_18 = 0;
static s16 vol_19 = 0;

float x1_CLP1Color[4][4] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.5f, 0.5f, 1.5f, 1.0f}};
float x1_CLP2Color[4][4] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.5f, 0.5f, 0.5f, 1.0f}};

float x1_HandPos1P[4][3] = {
    {-2.516f, -1.839f, 0.002f}, {-2.1973f, -1.839f, 0.002f}, {-1.8786f, -1.839f, 0.002f}, {-1.26f, -1.839f, 0.002f}};
float x1_DisposePos1P[4][3] = {
    {-2.514f, -0.2222f, 0.002f}, {-2.514f, -0.611f, 0.002f}, {-2.514f, -1.0f, 0.002f}, {-2.514f, -1.389f, 0.002f}};
float x1_OperationPos1P[4][3] = {
    {2.514f, -0.2222f, 0.002f}, {2.514f, -0.611f, 0.002f}, {2.514f, -1.0f, 0.002f}, {2.514f, -1.389f, 0.002f}};
float x1_HandPos2P[4][3] = {
    {2.516f, 1.839f, 0.002f}, {2.1973f, 1.839f, 0.002f}, {1.8786f, 1.839f, 0.002f}, {1.26f, 1.839f, 0.002f}};

/* The font stores EUC-JP bytes. These controls delimit menu labels, and the
 * fixed-width filename records include the original trailing zero bytes. */
const union CardSoundPathStorage x1_cardBattle1SwdPath = {"data\\yamamoto\\snd\\smd\\BATTLE1.SWD"};
const union CardSoundPathStorage x1_cardBattle1SmdPath = {"data\\yamamoto\\snd\\smd\\BATTLE1.SMD"};
const union CardSoundPathStorage x1_cardJingle1SmdPath = {"data\\yamamoto\\snd\\smd\\JINGLE1.SMD"};
const union CardSoundPathStorage x1_cardBattle2SwdPath = {"data\\yamamoto\\snd\\smd\\BATTLE2.SWD"};
const union CardSoundPathStorage x1_cardBattle2SmdPath = {"data\\yamamoto\\snd\\smd\\BATTLE2.SMD"};
const union CardSoundPathStorage x1_cardJingle2SmdPath = {"data\\yamamoto\\snd\\smd\\JINGLE2.SMD"};
char x1_cardGraphicFileName[16] = "CARDGRAP.BIN";
char x1_cardLexExtension[8] = ".lex";
char x1_cardXtxExtension[8] = ".xtx";
char x1_cardBattleWin1LexName[24] = "deckmake\\battlewin1.lex";
char x1_cardBattleWin2LexName[24] = "deckmake\\battlewin2.lex";
char x1_cardBattleWin3LexName[24] = "deckmake\\battlewin3.lex";
char x1_cardBattleWin4LexName[24] = "deckmake\\battlewin4.lex";
char x1_cardBattleWin5LexName[24] = "deckmake\\battlewin5.lex";
char x1_cardBattleWinBinName[24] = "deckmake\\battlewin.bin";

static const char *CardBattleWindowName(int n) {
    switch (n) {
    case 0: return x1_cardBattleWin1LexName;
    case 1: return x1_cardBattleWin2LexName;
    case 2: return x1_cardBattleWin3LexName;
    case 3: return x1_cardBattleWin4LexName;
    case 4: return x1_cardBattleWin5LexName;
    default: return x1_cardBattleWinBinName;
    }
}

const CardFontCodeRecord x1_cardHelpFontCodes = {{"\x0c\x10\x10\x10"}, {0, 0, 0}};
char x1_cardHelpLabel[8] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_HELP_LABEL);
const CardFontCode8 x1_cardPlayerLabelFontCodes = {"\x0b\x0d\0\x0c```"};
const CardFontCodeRecord x1_cardPlayerAutoLabel = {{"\x0c\x80"}, {0, 0, 0}};
char x1_cardMenuFooterFontCode[8] = "\x0b\x0d";
char x1_cardMenuFooterEndCode[16] = "\x0b";

static char CardPlayTMessTxt00[16] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT00);

static char CardMenuMessTxt00[184] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT00);

static char CardMenuMessTxt01[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT01);

static char CardMenuMessTxt02[128] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT02);

static char CardMenuMessTxt03[16] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT03);

static char CardMenuMessTxt10[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT10);

static char CardMenuMessTxt11[64] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT11);

static char CardMenuMessTxt12[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT12);

static char CardMenuMessTxt20[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT20);

static char CardMenuMessTxt21[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT21);

static char CardMenuMessTxt22[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT22);

static char CardMenuMessTxt23[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT23);

static char CardMenuMessTxt24[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT24);

static char CardMenuMessTxt30[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT30);

static char CardMenuMessTxt31[104] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT31);

static char CardExitMessTxt00[104] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT00);

static char CardExitMessTxt02[64] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT02);

static char CardExitMessTxt03[16] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT03);

static char CardExitMessTxt01[88] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT01);

static char CardExitMessTxt10[96] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT10);

static char CardExitMessTxt11[96] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT11);

static char CardExitMessTxt12[136] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT12);

static char CardExitMessTxt13[104] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT13);

static char CardErrTxt01[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_ERR_TXT01);

static char CardErrTxt02[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_ERR_TXT02);

static char CardErrTxt03[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_ERR_TXT03);

static char CardErrTxt04[80] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_ERR_TXT04);

static char CardErrTxt05[96] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_ERR_TXT05);

static char CardPlayTMessTxt01[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT01);

static char CardPlayTMessTxt02[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT02);

static char CardPlayTMessTxt03[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT03);

static char CardPlayTMessTxt04[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT04);

static char CardPlayTMessTxt05[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT05);

static char CardPlayTMessTxt06[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT06);

static char CardPlayTMessTxt07[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT07);

static char CardPlayTMessTxt08[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT08);

static char CardPlayTMessTxt09[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT09);

static char CardPlayTMessTxt10[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT10);

static char CardPlayTMessTxt11[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT11);

static char CardPlayTMessTxt12[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT12);

static char CardPlayTMessTxt13[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT13);

static char CardPlayTMessTxt14[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT14);

static char CardPlayPMessTxt01[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_P_MESS_TXT01);

static char CardPlayPMessTxt02[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_P_MESS_TXT02);

static char CardPlayPMessTxt03[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_P_MESS_TXT03);

static char CardPlayDMessTxt01[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT01);

static char CardPlayDMessTxt02[56] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT02);

static char CardPlayDMessTxt03[56] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT03);

static char CardPlayDMessTxt04[56] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT04);

static char CardPlayDMessTxt05[80] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT05);

static char CardPlayDMessTxt11[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT11);

static char CardPlayDMessTxt12[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT12);

static char CardPlayDMessTxt13[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT13);

static char CardPlayDMessTxt14[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT14);

/* Data definitions appended last so that no existing .data object offset moves. */
/* Version tag CardDataLoad compares the card file against. */
static u8 IDdata[13] = "CardData1.10";

static char CardPlayPMessTxt01[24];

char *x1_CardPlayPMessList[1] = {CardPlayPMessTxt01};

static float s_asIntensity[4][4] = {{0.80000001192092896f, 0.80000001192092896f, 0.80000001192092896f, 1.0f},
                                    {0.0f, 0.0f, 0.0f, 1.0f},
                                    {0.0f, 0.0f, 0.0f, 1.0f},
                                    {0.0f, 0.0f, 0.0f, 1.0f}};

static Vector4 s_asDirection[4] = {{.x = 0.0f, .y = 0.0f, .z = 0.0f, .w = 1.0f},
                                   {.x = 0.0f, .y = 0.0f, .z = 0.0f, .w = 1.0f},
                                   {.x = 0.0f, .y = 0.0f, .z = 0.0f, .w = 1.0f},
                                   {.x = 0.0f, .y = 0.0f, .z = 0.0f, .w = 1.0f}};

u8 x1_CardInitialDataPack[40] = {0x00, 0x10, 0x10, 0x11, 0x11, 0x12, 0x12, 0x13, 0x13, 0x16, 0x17, 0x17, 0x18, 0x19,
                              0x19, 0x24, 0x24, 0x24, 0x21, 0x21, 0x21, 0x2B, 0x30, 0x31, 0x31, 0x31, 0x32, 0x32,
                              0x32, 0x53, 0x55, 0x56, 0x54, 0x54, 0x54, 0x5B, 0x5B, 0x5B, 0x6F, 0x6F};

u8 x1_SampleDeckA[40] = {0x00, 0x00, 0x00, 0x03, 0x04, 0x04, 0x07, 0x07, 0x0F, 0x0F, 0x14, 0x14, 0x14, 0x15,
                      0x15, 0x15, 0x16, 0x16, 0x16, 0x1E, 0x1F, 0x1F, 0x20, 0x23, 0x23, 0x24, 0x24, 0x24,
                      0x25, 0x2B, 0x2D, 0x2E, 0x33, 0x54, 0x54, 0x54, 0x56, 0x56, 0x64, 0x69};

u8 x1_SampleDeckB[40] = {0x00, 0x00, 0x00, 0x10, 0x10, 0x10, 0x15, 0x15, 0x15, 0x16, 0x16, 0x16, 0x42, 0x42,
                      0x42, 0x43, 0x43, 0x43, 0x48, 0x48, 0x48, 0x49, 0x49, 0x49, 0x4B, 0x5D, 0x5D, 0x5D,
                      0x5F, 0x5F, 0x61, 0x61, 0x6A, 0x6A, 0x6A, 0x74, 0x74, 0x74, 0x86, 0x88};

float x1_HalfColor[4][4] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.3f, 0.3f, 0.3f, 1.0f}};

float x1_MiddleColor[4][4] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.6f, 0.6f, 0.6f, 1.0f}};

float x1_CLColor[4][4] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.5f, 1.5f, 1.5f, 1.0f}};

float x1_CNColor[4][4] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.2f, 1.2f, 1.2f, 1.0f}};

float x1_CMColor[4][4] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.5f, 1.5f, 1.5f, 1.0f}};

float x1_BattlePos1P[4][3] = {{-0.54000002145767212f, -0.3970000147819519f, 0.0020000000949949026f},
                           {0.54000002145767212f, -0.3970000147819519f, 0.0020000000949949026f},
                           {-0.54000002145767212f, -1.1799999475479126f, 0.0020000000949949026f},
                           {0.54000002145767212f, -1.1799999475479126f, 0.0020000000949949026f}};

float x1_JunkPos1P[4][3] = {{2.2969999313354492f, -1.809999942779541f, 0.0020000000949949026f},
                         {2.2969999313354492f, -1.809999942779541f, 0.0020000000949949026f},
                         {2.2969999313354492f, -1.809999942779541f, 0.0020000000949949026f},
                         {2.2969999313354492f, -1.809999942779541f, 0.0020000000949949026f}};

float x1_DisposePos2P[4][3] = {
    {2.514f, 0.2222f, 0.002f}, {2.514f, 0.611f, 0.002f}, {2.514f, 1.0f, 0.002f}, {2.514f, 1.389f, 0.002f}};

float x1_OperationPos2P[4][3] = {
    {-2.514f, 0.2222f, 0.002f}, {-2.514f, 0.611f, 0.002f}, {-2.514f, 1.0f, 0.002f}, {-2.514f, 1.389f, 0.002f}};

float x1_BattlePos2P[4][3] = {
    {0.54f, 0.397f, 0.002f}, {-0.54f, 0.397f, 0.002f}, {0.54f, 1.18f, 0.002f}, {-0.54f, 1.18f, 0.002f}};

float x1_JunkPos2P[4][3] = {{-2.2969999313354492f, 1.809999942779541f, 0.0020000000949949026f},
                         {-1.878600001335144f, 1.8389999866485596f, 0.0020000000949949026f},
                         {-2.1972999572753906f, 1.8389999866485596f, 0.0020000000949949026f},
                         {-2.5160000324249268f, 1.8389999866485596f, 0.0020000000949949026f}};

/* TEXT: cells of the tables of this file that x1_text_mount fills. */
static const X1TextCell x1_text_cells[] = {
    X1_TEXT_ARRAY_CELL(x1_P1DeckLoadStr, X1_TEXT_OV10_P1_DECK_LOAD_STR),
    X1_TEXT_ARRAY_CELL(x1_P2DeckLoadStr, X1_TEXT_OV10_P2_DECK_LOAD_STR),
    X1_TEXT_ARRAY_CELL(x1_ModeEndMess0, X1_TEXT_OV10_MODE_END_MESS0),
    X1_TEXT_ARRAY_CELL(x1_ModeEndMess1, X1_TEXT_OV10_MODE_END_MESS1),
    X1_TEXT_ARRAY_CELL(x1_ModeEndMess2, X1_TEXT_OV10_MODE_END_MESS2),
    X1_TEXT_ARRAY_CELL(x1_ModeEndMess3, X1_TEXT_OV10_MODE_END_MESS3),
    X1_TEXT_ARRAY_CELL(x1_ModeContMess0, X1_TEXT_OV10_MODE_CONT_MESS0),
    X1_TEXT_ARRAY_CELL(x1_ModeContMess1, X1_TEXT_OV10_MODE_CONT_MESS1),
    X1_TEXT_ARRAY_CELL(x1_cardHelpLabel, X1_TEXT_OV10_CARD_HELP_LABEL),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt00, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT00),
    X1_TEXT_ARRAY_CELL(CardMenuMessTxt00, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT00),
    X1_TEXT_ARRAY_CELL(CardMenuMessTxt01, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT01),
    X1_TEXT_ARRAY_CELL(CardMenuMessTxt02, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT02),
    X1_TEXT_ARRAY_CELL(CardMenuMessTxt03, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT03),
    X1_TEXT_ARRAY_CELL(CardMenuMessTxt10, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT10),
    X1_TEXT_ARRAY_CELL(CardMenuMessTxt11, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT11),
    X1_TEXT_ARRAY_CELL(CardMenuMessTxt12, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT12),
    X1_TEXT_ARRAY_CELL(CardMenuMessTxt20, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT20),
    X1_TEXT_ARRAY_CELL(CardMenuMessTxt21, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT21),
    X1_TEXT_ARRAY_CELL(CardMenuMessTxt22, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT22),
    X1_TEXT_ARRAY_CELL(CardMenuMessTxt23, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT23),
    X1_TEXT_ARRAY_CELL(CardMenuMessTxt24, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT24),
    X1_TEXT_ARRAY_CELL(CardMenuMessTxt30, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT30),
    X1_TEXT_ARRAY_CELL(CardMenuMessTxt31, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_MENU_MESS_TXT31),
    X1_TEXT_ARRAY_CELL(CardExitMessTxt00, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT00),
    X1_TEXT_ARRAY_CELL(CardExitMessTxt02, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT02),
    X1_TEXT_ARRAY_CELL(CardExitMessTxt03, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT03),
    X1_TEXT_ARRAY_CELL(CardExitMessTxt01, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT01),
    X1_TEXT_ARRAY_CELL(CardExitMessTxt10, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT10),
    X1_TEXT_ARRAY_CELL(CardExitMessTxt11, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT11),
    X1_TEXT_ARRAY_CELL(CardExitMessTxt12, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT12),
    X1_TEXT_ARRAY_CELL(CardExitMessTxt13, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_EXIT_MESS_TXT13),
    X1_TEXT_ARRAY_CELL(CardErrTxt01, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_ERR_TXT01),
    X1_TEXT_ARRAY_CELL(CardErrTxt02, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_ERR_TXT02),
    X1_TEXT_ARRAY_CELL(CardErrTxt03, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_ERR_TXT03),
    X1_TEXT_ARRAY_CELL(CardErrTxt04, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_ERR_TXT04),
    X1_TEXT_ARRAY_CELL(CardErrTxt05, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_ERR_TXT05),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt01, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT01),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt02, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT02),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt03, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT03),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt04, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT04),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt05, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT05),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt06, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT06),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt07, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT07),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt08, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT08),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt09, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT09),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt10, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT10),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt11, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT11),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt12, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT12),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt13, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT13),
    X1_TEXT_ARRAY_CELL(CardPlayTMessTxt14, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_T_MESS_TXT14),
    X1_TEXT_ARRAY_CELL(CardPlayPMessTxt01, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_P_MESS_TXT01),
    X1_TEXT_ARRAY_CELL(CardPlayPMessTxt02, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_P_MESS_TXT02),
    X1_TEXT_ARRAY_CELL(CardPlayPMessTxt03, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_P_MESS_TXT03),
    X1_TEXT_ARRAY_CELL(CardPlayDMessTxt01, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT01),
    X1_TEXT_ARRAY_CELL(CardPlayDMessTxt02, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT02),
    X1_TEXT_ARRAY_CELL(CardPlayDMessTxt03, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT03),
    X1_TEXT_ARRAY_CELL(CardPlayDMessTxt04, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT04),
    X1_TEXT_ARRAY_CELL(CardPlayDMessTxt05, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT05),
    X1_TEXT_ARRAY_CELL(CardPlayDMessTxt11, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT11),
    X1_TEXT_ARRAY_CELL(CardPlayDMessTxt12, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT12),
    X1_TEXT_ARRAY_CELL(CardPlayDMessTxt13, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT13),
    X1_TEXT_ARRAY_CELL(CardPlayDMessTxt14, X1_TEXT_OV10_CARD_PLAY_SOUND1_CARD_PLAY_D_MESS_TXT14),
};
X1_TEXT_CELLS(x1_text_cells)
