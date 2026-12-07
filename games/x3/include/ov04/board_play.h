/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_BOARD_PLAY_H
#define INCLUDE_OV04_BOARD_PLAY_H

#include "ov04/screen_mode_control.h"

/* Functions of ov04/board_play.c that other OV04 files call. */
void x3_boardCellCenter(EntryCoord *coord, TransformPosition *position);
void x3_boardLoadStart(s16 stage, s16 mode);
void x3_boardEditorShowKindName(void);
int x3_boardLoadStageFile(s16 destination, s16 stage);
int x3_actorTableFindCollision(s16 actorIndex);
s32 x3_boardLacksKindC(void);
void x3_boardLiftsUpdate(void);
void x3_boardPlayStart(void);
void x3_boardRemoveLift(EntryCoord *coord);
void x3_boardSaveStageFile(s16 source, s16 stage);

void x3_boardEditorOpen(s8 resetText);

void x3_boardCellModelCreate(EntryCoord *coord);
void x3_boardCellTransformSetup(s16 slot, EntryCoord *coord, s16 kind);
void x3_boardEditorShowMessage(s16 message);
void x3_transformPoolStartGrow(void);
void x3_boardSwapFirstTwo(void);

/* A saved stage file: the BMP header, 48 x 48 pixels of 3 bytes, then the BoardImage. */
#define STAGE_FILE_HEADER_SIZE 0x36
#define STAGE_FILE_PIXELS_SIZE 0x1B00
#define STAGE_FILE_BOARD_OFFSET 0x1B36 /* STAGE_FILE_HEADER_SIZE + STAGE_FILE_PIXELS_SIZE */

/* Individually written BMP header values; 32-bit file fields occupy 64-bit locals. */
typedef struct BoardBitmapHeader {
    u16 signature;            /* 0x00 */
    u64 fileSize;             /* 0x08 */
    u16 reservedA;            /* 0x10 */
    u16 reservedB;            /* 0x12 */
    u64 pixelOffset;          /* 0x18 */
    u64 headerSize;           /* 0x20 */
    u64 width;                /* 0x28 */
    u64 height;               /* 0x30 */
    u16 planes;               /* 0x38 */
    u16 bitsPerPixel;         /* 0x3A */
    u64 compression;          /* 0x40 */
    u64 imageSize;            /* 0x48 */
    u64 horizontalResolution; /* 0x50 */
    u64 verticalResolution;   /* 0x58 */
    u64 colorCount;           /* 0x60 */
    u64 importantColorCount;  /* 0x68 */
} BoardBitmapHeader;

/* Not sure: the two texts boardPlayStart shows. */
extern char gGimmickSpeedNoticeLine1[];
extern char gGimmickSpeedNoticeLine2[];
void x3_actorTableUpdate(void);
void x3_transformPoolUpdateDraw(void);
void x3_boardLoadUpdate(void);
void x3_boardEditorUpdate(void);

/* Constants of ov04/board_play.c. */
#define BMP_SIGNATURE 0x4D42
#define BMP_INFO_HEADER_SIZE 0x28
#define STAGE_IMAGE_SIZE 48
#define STAGE_IMAGE_BITS_PER_PIXEL 24

#endif
