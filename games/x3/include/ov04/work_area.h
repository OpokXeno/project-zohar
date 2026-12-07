/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_OV04_WORK_AREA_H
#define INCLUDE_OV04_WORK_AREA_H

/* The minigame's fixed work area in main RAM from 0x980000 (the same region main uses as a scratch buffer for item
   reads). The overlay does not allocate it: its buffer pointers are initialized to these fixed places. */
typedef struct MinigameWorkArea {
    unsigned char spareBoard[0x4000];      /* 0x00000: gSpareBoard */
    unsigned char movingActorSlots[0xA80]; /* 0x04000: gMovingActorSlots.slots */
    unsigned char actorFiles[0x140];       /* 0x04A80: gActorFiles */
    unsigned char transformPool[0xCFC0];   /* 0x04BC0: gTransformPool */
    unsigned char placedRecords[0x3F10];   /* 0x11B80: gPlacedRecordTable */
    unsigned char boardTable[0x97CE0];     /* 0x15A90: gBoardTable */
    unsigned char passwordData[0x120];     /* 0xAD770: gPasswordData */
    char passwordTextBuffers[2][0x230];    /* 0xAD890: gPasswordTextBuffer and the word after it */
    char passwordText[0x230];              /* 0xADCF0: gPasswordText */
    char passwordTextCopy[0x230];          /* 0xADF20: gPasswordTextCopy */
    char wrappedPasswordText[0x230];       /* 0xAE150: gWrappedPasswordText */
} MinigameWorkArea;

#define MINIGAME_WORK_AREA ((MinigameWorkArea *)0x00980000)

#endif
