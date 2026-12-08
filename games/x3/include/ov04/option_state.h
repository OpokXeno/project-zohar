/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_OV04_OPTION_STATE_H
#define INCLUDE_OV04_OPTION_STATE_H

#include "shared.h"
#include "ov04/board.h"

/* The OV04 save image at gOptionWords (0x00AAD620, 0xF620 bytes): optionStateSave copies it out whole and
 * optionStateLoad copies it back. */
/* Bits of OptionState.flags that the cheat codes toggle. */
#define OPTION_STAGE_ONMEMORY 0x2000
#define OPTION_EDIT_UNLIMITED 0x4000 /* the board editor allows a placement after its warning */
#define OPTION_MASTER_CODE 0x8000

typedef struct OptionState {
    int bitmapWords[5];         /* 0x000: character bits in word 0, stage bits from word 1 */
    s16 bestTimeFrames[100][5]; /* 0x014: per stage, ascending; -1 when there is no result */
    s16 bestScores[100][5];     /* 0x3FC: per stage, descending; not sure of the score metric */
    s16 reverseCameraX;         /* 0x7E4: 1 negates the right stick X input */
    s16 reverseCameraY;         /* 0x7E6: 1 negates the right stick Y input */
    s16 cameraSpeed;            /* 0x7E8: 0..2; the camera input is scaled by cameraSpeed + 1 */
    s16 confirmButton;          /* 0x7EA: pad button that confirms, circle (0x20) or cross (0x40) */
    s16 characterIndex[4];      /* 0x7EC: the selected characters, 0..20 */
    int flags;                  /* 0x7F4: initialization, unlock, option and cheat bits */
    signed char liftPad[4];     /* 0x7F8: saved controller port of each lift lane */
    unsigned char unmodeled_7FC[4];
    BoardImage savedStages[10]; /* 0x800: the boards saved with the options (gBoardTable boards 82..91) */
} OptionState;

/* The image is saved whole: its size is the size in the save data. */
_Static_assert(sizeof(OptionState) == 0xF620, "OptionState is the 0xF620 byte save image");

extern OptionState x3_gOptionWords;
/* The OptionState in the save data of main (SaveImage.optionImage, 0x004B714C): only 4-aligned. The save image
 * macro x3_gOptionSaveImage is in main/mcSaveImage.h. As words, because a type made less aligned keeps its own
 * alignment inside a struct on Windows. */
typedef int SavedOptionState[sizeof(OptionState) / sizeof(int)];
extern s8 x3_gCheatCodesEnabled;
extern s8 x3_gMasterCodeActive;

/* Constants of ov04/best_records.c. */
#define BEST_RECORD_STAGES 100
#define BEST_RECORD_ROWS 5
#define BEST_RECORD_EMPTY -1

/* Constants of ov04/menus.c. */
#define OPTION_FLAG_SETTING_SET 0x200
#define OPTION_FLAG_SETTING_SECOND 0x400

/* Constants of ov04/minigame_main.c. */
#define SELECTED_CHARACTER_COUNT 4 /* gOptionWords.characterIndex */

/* Constants of ov04/options.c. */
#define OPTION_BITS_PER_WORD 32     /* bitmapWords holds 32 bits per word */
#define OPTION_STAGE_WORDS 4        /* bitmapWords[1..4] hold the stage bits */
#define OPTION_STAGE_LAST_BIT 99    /* the stage bits are 0 to 99 */
#define OPTION_SAVED_BOARD_FIRST 82 /* gBoardTable boards 82..91 are the saved stages */
#define OPTION_SAVED_BOARD_COUNT 10
#define OPTION_FLAG_INITIALIZED 0x1 /* the defaults are set */
#define OPTION_UNLOCK_GROUP_1 0x2   /* characters 0..5 */
#define OPTION_UNLOCK_GROUP_2 0x4   /* characters 6, 8..11, and unlockedStages 2 */
#define OPTION_UNLOCK_GROUP_3 0x8   /* characters 12..14, and unlockedStages 3 */
#define OPTION_UNLOCK_GROUP_4 0x10  /* characters 7, 15, 16, and unlockedStages 4 */
#define OPTION_UNLOCK_GROUP_5 0x20  /* characters 17..20, and unlockedStages 5 */
#define OPTION_UNLOCK_GROUPS 0x3E   /* the five groups above */
#define OPTION_UNLOCK_ALL 0x80      /* every group and unlockedStages 10 */

#endif
