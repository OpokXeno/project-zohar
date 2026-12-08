/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_OV04_WORK_AREA_H
#define INCLUDE_OV04_WORK_AREA_H

#include "ov04/board.h"
#include "ov04/actor.h"
#include "ov04/placed_record.h"

/* The minigame's work area. The console build placed these buffers at fixed addresses from 0x980000. On the host they
   are one static object, x3_gMinigameWorkArea (defined in minigame_main.c), and the overlay's buffer pointers are
   initialized to its members. The members that hold structs are typed, so that their sizes follow the host layout. The
   spare board and the board table keep their original byte sizes because stage files are read into them whole. */
typedef struct MinigameWorkArea {
    union {
        BoardImage board;
        unsigned char bytes[0x4000];
    } spareBoard;                                        /* gSpareBoard */
    MovingActorSlot movingActorSlots[MOVING_ACTOR_COUNT]; /* gMovingActorSlots.slots */
    ActorFileSet actorFiles[4];                           /* gActorFiles */
    TransformPool transformPool;                          /* gTransformPool */
    PlacedRecord placedRecords[PLACED_RECORD_COUNT];      /* gPlacedRecordTable */
    union {
        BoardImage boards[BOARD_COUNT];
        unsigned char bytes[0x97CE0];
    } boardTable;                          /* gBoardTable */
    unsigned char passwordData[0x120];     /* gPasswordData */
    char passwordTextBuffers[2][0x230];    /* gPasswordTextBuffer and the word after it */
    char passwordText[0x230];              /* gPasswordText */
    char passwordTextCopy[0x230];          /* gPasswordTextCopy */
    char wrappedPasswordText[0x230];       /* gWrappedPasswordText */
} MinigameWorkArea;

extern MinigameWorkArea x3_gMinigameWorkArea;
#define MINIGAME_WORK_AREA (&x3_gMinigameWorkArea)

#endif
