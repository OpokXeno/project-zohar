#ifndef CARD_PLAY_SOUND1_H
#define CARD_PLAY_SOUND1_H

#include "ov10/cgp.h"
#include "ov10/card_play_sound1.h"
#include "ov10/card_fread.h"
#include "ov10/card_deck_chk.h"
#include "ov10/card_disp.h"
#include "main/nml_model_set.h"
#include "main/xgl_2.h"
#include "main/xgl_studio.h"
#include "main/xgl_font.h"

/* CardSaveData.flags bits this TU uses (cgp.h names CARD_SAVE_ROTATE_STAGE). */
#define CARD_SAVE_LARGE_CARDS 0x20 /* toggled from the title menu */
#define CARD_SAVE_TUNED_CIRCUIT_GIVEN                                                                                  \
    0x40 /* the first cup won awarded the Tuned Circuit; later cups give a promotional card */

/* Font colour strings the earlier title functions emitted first. */
typedef struct CardFontCode5 {
    char text[5];
} CardFontCode5;

typedef struct CardFontCode8 {
    char text[8];
} CardFontCode8;

/* The original eight-byte item contains a five-byte font code and its
 * three zero tail bytes. */
typedef struct CardFontCodeRecord {
    CardFontCode5 code;
    char trailing[3];
} CardFontCodeRecord;

extern const CardFontCodeRecord x1_cardHelpFontCodes;
extern const CardFontCode8 x1_cardPlayerLabelFontCodes;
extern const CardFontCodeRecord x1_cardPlayerAutoLabel;
extern char x1_cardHelpLabel[];
extern char x1_cardMenuFooterFontCode[];
extern char x1_cardMenuFooterEndCode[];
extern char x1_cardBattleWin1LexName[];
extern char x1_cardBattleWin2LexName[];
extern char x1_cardBattleWin3LexName[];
extern char x1_cardBattleWin4LexName[];
extern char x1_cardBattleWin5LexName[];
extern char x1_cardBattleWinBinName[];

extern void x1_CardPlaySound1(void);
extern void x1_CardPlaySound2(void);
extern void x1_CardMainItemGetSub(int *prizes, int round);
extern void x1_CardMainAddItemSub(CardGameWork *work, int *prizes);
extern int x1_CardGameProc(int exiting, CardListWindow *list, CardGameWork *work, int round);
extern void x1_CardGameInit(CardGameWork *work);
extern void x1_xglLightIntensityAmbient(void *light, void *ambient);
extern int x1_xglFlagsGet(int flag, int count);
extern void x1_xglSoundLoadRequestSmd(const char *name, void *buffer);
extern void x1_xglRenderGlobalFadeSet(float red, float green, float blue, float alpha);
extern void x1_CGPRefreshFieldHP(CardGameWork *work);

#endif
