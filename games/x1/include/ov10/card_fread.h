#ifndef INCLUDE_OV10_CARD_FREAD_H
#define INCLUDE_OV10_CARD_FREAD_H

#include "shared.h"
#include "ov10/cgp.h"
#include "ov10/card_play_sound1.h"

#define CARD_ID_COUNT 150 /* card ids: entries of CardCommandPlay and of CardGameWork.ownedCount */

/* Layout of the card data and of the owned-card counts. */
#define CARD_OPERATION_SLOTS 4 /* operation cards a side counts (OperationPos1P has four positions) */

/*
 * The card files. The original read every file of data\carddata to a fixed address of upper memory
 * and drew from those addresses. Here each file has an allocation of its own and is found by the name
 * the CardFread call gave it ("game\\mat_fg.xtx"). The four functions belong to the port module
 * x1_card_files (games/x1/include/x1_card_files.h), declared here until it is part of the tree.
 */
void *x1_card_file_load(const char *name);
void *x1_card_file(const char *name);
int x1_card_file_size(const char *name);
void x1_card_files_release(void);

/* The byte at offset of the loaded card file name, null when the file is not loaded. */
static inline void *x1_CardFileAt(const char *name, int offset) {
    unsigned char *data = (unsigned char *)x1_card_file(name);

    return data ? data + offset : 0;
}
#define CARD_FILE(name) x1_CardFileAt(name, 0)

/* card.dat: the card table. The texts of a definition are found by offsets from the start of the
 * file (nameOffset, captionOffset). */
#define CARD_DATA_FILE "card.dat"
#define CARD_DATA_BUFFER ((char *)CARD_FILE(CARD_DATA_FILE))

/*
 * The 62 small layouts CardMainInit reads one after the other, 0x400 bytes apart, from 0x01C80000:
 * o0..o9, s0..s9, the nine Ftype_*, the eight Btype_*, the four Atype_*, L0..L9, R0..R9 and
 * game\field.lex. The original found a model of a family by base + index * 0x400. Here the index in
 * this order selects the file (x1_CardSmallLex).
 */
#define CARD_SMALL_LEX_COUNT 62
#define CARD_SMALL_LEX_O 0      /* o0..o9: card digits (0x01C80000) */
#define CARD_SMALL_LEX_S 10     /* s0..s9 (0x01C82800) */
#define CARD_SMALL_LEX_FTYPE 20 /* requirement icons (0x01C85000) */
#define CARD_SMALL_LEX_BTYPE 29 /* icon bank: attribute icons H, R, M, G, U, W (indices 0..5, CardDisp, CardDispAttr), \
                                   generation markers (CGCPGeneDispSub) and the equipment icon (0x01C87400) */
#define CARD_SMALL_LEX_ATYPE 37 /* attack type icons (0x01C89400) */
#define CARD_SMALL_LEX_L 41     /* L0..L9: digits of the help pages and the deck builder (0x01C8A400) */
#define CARD_SMALL_LEX_R 51     /* R0..R9 (0x01C8CC00) */
#define CARD_SMALL_LEX_FIELD 61 /* game\field.lex (0x01C8F400) */
#define CARD_ICON_MODEL_BASE CARD_SMALL_LEX_BTYPE
#define CARD_MODEL_STRIDE 1 /* models of one icon family were 0x400 apart: one index apart here */
extern const char *const x1_CardSmallLexNames[CARD_SMALL_LEX_COUNT];
/* The small layout at index (see above), null outside the 62 or when it is not loaded. */
extern void *x1_CardSmallLex(int index);

/* The card models are entered with nmlModelEntryCard (main/nml_model_set.c). */
struct NmlModel;
extern void x1_nmlModelEntryCard(struct NmlModel *model);
/* The card game enters its models through the recorder of ov10/card_show.h. */
extern void x1_cardShowEntryCard(void *model);
/* Enters a card model. A file that is not loaded gives a null model, which enters nothing: the
 * original entered whatever bytes lay at the fixed address. */
static inline void x1_CardModelEntry(void *model) {
    if (model)
        x1_cardShowEntryCard(model);
}
/* nmlModelEntry for a card model, null entering nothing (port/x1_card_models.c: ov10/cgp.h declares
 * nmlModelEntry with an integer parameter). */
extern void x1_card_model_entry(void *model);
/*
 * CardDispLight light bits (the fourth argument): each bit applies the card light
 * (CCColor, asDir) to one part before its model is entered.
 */
#define CARD_LIGHT_FRAME 0x01      /* frame, overlay and back models (andi 0x1, 0x00a09544) */
#define CARD_LIGHT_HIT_POINTS 0x02 /* hit point digits (andi 0x2, 0x00a09668) */
#define CARD_LIGHT_POWER 0x04      /* power digits (andi 0x4, 0x00a09834) */
#define CARD_LIGHT_RESERVE 0x08    /* reserve cost digit (andi 0x8, 0x00a09a78) */
#define CARD_LIGHT_ATTRIBUTE 0x10  /* attribute icon (andi 0x10, 0x00a09bc0) */
#define CARD_LIGHT_NEED 0x20       /* requirement icons (andi 0x20, 0x00a09d34) */
#define CARD_LIGHT_ATTACK 0x40     /* attack type icon (andi 0x40, 0x00a09e90) */
#define CARD_LIGHT_RARITY 0x80     /* rarity mark (andi 0x80, 0x00a09f14) */
#define CARD_LIGHT_ALL 0xFF        /* every part lit */

#define CARD_ICON_TEXTURE ((const char *)CARD_FILE("CardInfo0.bin")) /* lui 0x00a096fc: 0x01C91000 */
#define CARD_COUNT_BITS 2                            /* bits of one owned-copy count in CardSaveData.cardCounts */
#define CARD_COUNT_MAX 3                             /* most copies of a card that are counted */
#define CARD_COUNTS_PER_BYTE 4                       /* card ids packed in one cardCounts byte (8 / CARD_COUNT_BITS) */
#define CARD_COUNT_MASK(field)                                                                                         \
    (CARD_COUNT_MAX << ((field) * CARD_COUNT_BITS)) /* bits of the count of id % 4 == field: 0x03, 0x0C, 0x30, 0xC0 */
#define CARD_COUNT_STEP(field) (1 << ((field) * CARD_COUNT_BITS)) /* one copy in that field: 0x01, 0x04, 0x10, 0x40 */
#define CARD_COUNT_KEEP(field) (0xFF ^ CARD_COUNT_MASK(field))    /* the other three fields: 0xFC, 0xF3, 0xCF, 0x3F */

/* Functions and data used by other translation units. */

/* ov10/card_fread.c: the card data file, the card and deck list displays, the deck lists and the board of the card
 * game. */
extern u16 x1_CardCommandPlay[CARD_ID_COUNT];

extern int x1_CardFread(void *address, char *filename);
extern void x1_CardModelFadeOut(CardGameWork *work);
extern void x1_CardModelFadeIn(CardGameWork *work);
extern void x1_CardFadeOut(CardGameWork *work);
extern void x1_CardFadeIn(CardGameWork *work);
extern int x1_CardMakeDispList(CardListEntry *entries, u16 filter, CardDefinition *definitions, int cardCount);
extern s32 x1_CardGetDeckAllCnt(CardListWindow *deck);
extern s32 x1_CardGetDeckCardCnt(s16 cardId, CardListWindow *deck);
extern s32 x1_CardAddDeck(CardListWindow *deck, s16 cardId);
extern int x1_CardDelDeck(CardListWindow *deck, s16 cardId);
extern void x1_CardDeckDisp(CardListWindow *deck, CardDefinition *definitions);
extern void x1_CardDispTxtSub(u16 x, u16 y, unsigned char *text, u16 colorIndex);
extern void x1_CardDispTxtSub2(u16 x, u16 y, unsigned char *text);
extern void x1_CardDispLight(Matrix4 *matrix, s16 cardId, s16 enabled, u8 light);
extern void x1_CardDispCard(Matrix4 *matrix, s16 cardId, s16 enabled);
extern void x1_CardDisp(Matrix4 *matrix, s16 cardId, s16 owned, s16 selected);
extern void x1_CardSampleInitDeck0(s16 *deck);
extern void x1_CardSampleInitDeck1(s16 *deck);
extern void x1_CardSampleInitDeck2(s16 *deck);
extern void x1_CardSampleInitDeck3(s16 *deck);
extern void x1_CardSampleInitDeck4(s16 *deck);
extern void x1_CardSampleInitDeck5(s16 *deck);
extern void x1_CardSampleInitDeck6(s16 *deck);
extern void x1_CardSampleInitDeck7(s16 *deck);
extern void x1_CardSampleInitDeck8(s16 *deck);
extern void x1_CardSampleInitDeck9(s16 *deck);
extern void x1_CardCopyRom2Deck(s16 *deck, s32 enemyId);
extern void x1_CardCopyRam2Deck(s16 *deck, CardGameWork *work, s32 slot);
extern void x1_CardCopyRam2CLD(CardListWindow *list, CardGameWork *work, s32 slot);
extern void x1_CardCopyCLD2Ram(CardListWindow *list, CardGameWork *work, s32 slot);
extern s32 x1_CardChkDeckRam(CardGameWork *work, int unused, s32 slot);
extern int x1_CardCntList(CardGameWork *work, int index);
extern int x1_CardAddList(CardGameWork *work, int cardId);
extern void x1_CardPlayInitWork(CardPlaySide *side, s16 *deck);
extern void x1_CPIWsub(CardPlaySide *side, s16 *deck);
extern void x1_CardPlayNoInitWork(CardPlaySide *side, s16 *deck);
extern void x1_CardPlayInitWorkFake(CardPlaySide *side, s16 *deck, CardDefinition *definitions);
extern void x1_CardPlayShuffleYama(CardPlaySide *side);
extern s32 x1_CardPlayDrawCard(CardPlaySide *side);
extern s32 x1_CardPlayDrawSute(CardPlaySide *side);
extern s32 x1_CardPlayRecavery(CardPlaySide *side);
extern void x1_CardPlayCleanHand(CardHand *hand);
extern void x1_CardPlayCleanYama(CardPlaySide *side);
extern void x1_CardPlayCleanJunk(CardPlaySide *side);
extern s32 x1_CardPlayDesertCard(CardPlaySide *side, s32 index);
extern int x1_CardPlayDesert2Card(CardPlaySide *side, s32 firstIndex, s32 secondIndex);
extern s32 x1_CardPlayDesertOperation(CardPlaySide *side, s32 operationIndex);
extern s32 x1_CardPlayDesertBattle(CardPlaySide *side, CardLayerStack *battle);
extern s32 x1_CardPlayCostCard(CardPlaySide *side);
extern int x1_CardPlayReturnCard(CardHand *hand, CardLayerStack *battle, s16 index);
extern s32 x1_CardPlayYamaCnt(CardPlaySide *side);
extern s32 x1_CardPlaySuteCnt(CardPlaySide *side);
extern s32 x1_CardPlayJunkCnt(CardPlaySide *side);
extern s32 x1_CardPlayOperationCnt(CardPlaySide *side);
extern s32 x1_CardPlayDisposeCnt(CardPlaySide *side);
extern s32 x1_CardPlayHandCnt(CardHand *hand);
extern s32 x1_CardPlayBattleCnt(CardPlaySide *side);
extern void x1_CardPlayTypeSort(CardDefinition *definitions, s16 *cards, s32 count, s8 *order);
extern s32 x1_CardPlayChkCost(CardDefinition *definitions, CardPlaySide *side, s32 cardId, CardGameWork *work);
extern void x1_CardCountGeneration(u8 *counts, CardDefinition *definitions, CardPlaySide *side);
extern s32 x1_CardPlayChkCondition(CardDefinition *definitions, CardPlaySide *side, s32 cardId, CardGameWork *work);
extern s32 x1_CardChkAttackType(CardDefinition *definitions, CardLayerStack *card);
extern void x1_CPCMSub(CardCursorControl *x1_cursor, CardPlaySide *side, u16 buttons, u16 drawFlags, s32 previousZone);
extern void x1_CardPlayCursorMove(CardCursorControl *x1_cursor, CardPlaySide *side, u16 buttons, u16 drawFlags);
extern void x1_CardListDisp(CardListWindow *list, CardGameWork *work);
extern void x1_CardDeckListDisp(CardListWindow *list);
extern void x1_CardStrListDisp(CardListWindow *list, char **strings, int index);
extern void x1_CardEnemyListDisp(CardListWindow *list, s32 *entries, int index);
extern s32 x1_CardPlayCntPower(CardGameWork *work, CardLayerStack *slot);
extern void x1_CardPlayDispBattle(s32 side, CardGameWork *work, CardPlaySide *ownSide, Matrix4 matrix);
extern void x1_CardPlayDispHand(s32 side, s32 faceUp, CardPlaySide *ownSide, Matrix4 matrix);
extern void x1_CardPlayDispJunk(s32 side, CardPlaySide *ownSide, Matrix4 matrix);
extern void x1_CardPlayDispDispose(s32 side, CardPlaySide *ownSide, Matrix4 matrix);
extern void x1_CardPlayDispOperation(s32 side, CardPlaySide *ownSide, Matrix4 matrix);
extern void x1_CardPlayDispYama(s32 side, CardPlaySide *ownSide, Matrix4 matrix);
extern void x1_CardPlayDispSute(s32 side, CardPlaySide *ownSide, Matrix4 matrix);
extern void x1_CardCursorPassive(CardCursorControl *x1_cursor);
extern void x1_CardCursorActive(CardCursorControl *x1_cursor, CardCursorPosition *position, int mode);
extern void x1_CardPlayDispCursor(s32 mode, CardGameWork *work, Matrix4 matrix);
extern int x1_CardPlayIdentityCheck(CardGameWork *work, CardPlaySide *side, u16 identity);
extern void x1_CGCPHandDispSubCore(CardHand *hand, int selected, Matrix4 *matrix, int flipped);
extern void x1_CGCPNeedDispSub(int flipped, u8 *need, Matrix4 *matrix, u8 *counts);
extern void x1_CGCPGeneDispSub(int flipped, CardDefinition *definitions, CardPlaySide *side, Matrix4 baseMatrix,
                            u8 *counts);
extern void x1_CGCPHandDispSub3(CardDefinition *definitions, CardPlaySide *side, int selected, int mode, int option);
extern void x1_CGCPHandDispSub2(CardDefinition *definitions, CardPlaySide *side, int selected, int mode);
extern void x1_CGCPHandDispSub(CardHand *hand, int selected, int flipped);
extern void x1_CGCPYamaDispSub(CardPlaySide *side, int selectedOffset, int count, u16 flags, int style);
extern void x1_CGCPJunkDispSub(CardPlaySide *side, int selected);
extern s32 x1_CardPlayCntAllOpe(CardGameWork *work, s16 opId);
extern s32 x1_CardPlayCntOpe(CardPlaySide *side, s16 opId);
extern int x1_CardPlayCntDsp(CardPlaySide *side, s16 cardId);
extern int x1_CardPlayCntBtl(CardPlaySide *side, s16 cardId);
extern s32 x1_CardPlayCntLight(CardGameWork *work, CardPlaySide *side);
extern s32 x1_CardPlayCntHeavy(CardGameWork *work, CardPlaySide *side);
extern s32 x1_CardEquipCntHeavy(CardGameWork *work, CardPlaySide *side, s32 cardId);
extern int x1_CardPlayCntFld(CardGameWork *work, s16 cardId);

/* nmlModelSet* setters as main/nml_model_set.h declares them (card_disp.c cannot include that header: it
 * declares nmlModelSetRenderLevel locally with a void return). */
extern void x1_nmlModelSetLight(Matrix4 *colorMatrix, Matrix4 *normalMatrix);

#endif /* INCLUDE_OV10_CARD_FREAD_H */
