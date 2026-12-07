/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_OV04_BOARD_H
#define INCLUDE_OV04_BOARD_H

#include "ov04/screen_mode_control.h"
#include "main/xgl_2.h"
#include "main/xenoActor.h"

#define BOARD_CELL_GROUPS 19
#define BOARD_ROWS 8
#define BOARD_COLUMNS 19
#define BOARD_CELL_COUNT (BOARD_CELL_GROUPS * BOARD_ROWS * BOARD_COLUMNS)

/* The index in BoardImage.cells of cell (group, row, column). */
#define BOARD_CELL_INDEX(group, row, column) ((row) * BOARD_COLUMNS + (group) * (BOARD_ROWS * BOARD_COLUMNS) + (column))

/* The board being played or edited, at gBoardTable (0x17D0 bytes). Cell (group, row, column) is
   cells[row * 0x13 + group * 0x98 + column]. */
typedef struct BoardImage {
    s16 cells[BOARD_CELL_COUNT];
    EntryCoord liftCoords[10]; /* 0x1690: the cell of each lift */
    s16 liftTravel[10];        /* 0x16CC: cells each lift travels, -1 no lift */
    s16 liftDirection[10];     /* 0x16E0: LIFT_DIRECTION_* */
    s16 quota;                 /* 0x16F4 */
    s16 characterCount;        /* 0x16F6 */
    u8 unmodeled_16F8[8];
    /* 0x1700: the camera saved with the board; boards load into ScreenModeControl.cameraFocus (+0xB30), +0xB58,
       cameraYaw and +0xB50. */
    TransformPosition cameraFocus;
    f32 cameraPitch;    /* 0x1710: not sure it is the pitch; 16.0 by default */
    f32 cameraYaw;      /* 0x1714 */
    f32 cameraDistance; /* 0x1718: not sure it is the distance; 1024.0 by default */
    u8 unmodeled_171C[4];
    char title[0x20]; /* 0x1720: text drawn on the editor screen */
    char hint[0x90];  /* 0x1740 */
} BoardImage;

/* A board is read from stage files and saved in the option image: its size is that of the file data. */
_Static_assert(sizeof(BoardImage) == 0x17D0, "BoardImage is 0x17D0 bytes");
_Static_assert(offsetof(BoardImage, cameraFocus) == 0x1700, "BoardImage camera at 0x1700");

extern BoardImage *x3_gBoardTable;

/* A cell of the current board. Some functions only match through this function: gBoardTable->cells[cellIndex]
   gives another order of the address instructions. */
static inline s16 *entryCellAt(s32 cellIndex) {
    return &x3_gBoardTable->cells[cellIndex];
}

extern BoardImage *x3_gSpareBoard; /* not sure: a spare board buffer (stage file loads, board swaps) */

/* The cell step of each direction: 0..3 along the board, 4 and 5 up and down (the same numbers as
 * BoardImage.liftDirection). */
extern s16 x3_gDirectionCellStepX[6];
extern s16 x3_gDirectionCellStepY[6];
extern s16 x3_gDirectionCellStepZ[6];
extern f32 x3_gDirectionFacingYaw[4]; /* radians, the facing of each of the four board directions */

/* The model and motion file numbers of each character (indexed by gOptionWords.characterIndex), as
   CHARACTER_FILES(index). gCharacterFiles is declared as words: actorTableStartCharacterSwap reads it as pairs
   of words, and only matches with an int array. */
typedef struct CharacterFiles {
    int modelFile;
    int motionFile;
    int unk_08; /* not sure; 1 to 15 */
} CharacterFiles;

extern int x3_gCharacterFiles[];
#define CHARACTER_FILES(index) (((CharacterFiles *)x3_gCharacterFiles)[index])

/* One 0x1C-byte entry of the cell kind table (the model, angle, standable flag and preview colour of a cell value; the
 * screen effect table has the same layout). */
typedef struct CellKindEntry {
    int modelKind; /* 0x00 */
    int angle;     /* 0x04: degrees */
    int standable; /* 0x08: 1 when an actor can stand on the cell (boardSolidSlotAtPoint) */
    int enabled;   /* 0x0C */
    u8 red;        /* 0x10: preview red */
    u8 unmodeled_11[3];
    u8 green; /* 0x14: preview green */
    u8 unmodeled_15[3];
    u8 blue; /* 0x18: preview blue */
    u8 unmodeled_19[3];
} CellKindEntry;

extern CellKindEntry x3_gBoardCellKindTable[25]; /* by cell value 0..24 */

/* Entry `kind` of the cell kind table, addressed by a 16-bit word index: the original truncates kind * 7 to a short in
   the functions that use this; gBoardCellKindTable[kind] does not. */
static inline CellKindEntry *cellKindEntry(s16 wordIndex) {
    return (CellKindEntry *)((int *)x3_gBoardCellKindTable + wordIndex);
}
#define CELL_KIND_ENTRY(kind) cellKindEntry((kind) * (sizeof(CellKindEntry) / sizeof(int)))

/* TransformSlot.flags bits. */
#define TRANSFORM_FLAG_FALLING 0x2 /* moves by velocity, which loses 0.02 of y per frame */
#define TRANSFORM_FLAG_SPINNING 0x4
#define TRANSFORM_FLAG_SHRINKING 0x8 /* shrinks and disappears after lifetime frames */

/* One 0xC0-byte transform of the pool at gTransformPool. */
typedef struct TransformSlot {
    s16 kind;         /* 0x00: model kind, -1 hidden */
    s16 lifetime;     /* 0x02: not sure; 30 for the effects of transformParticleSpawn */
    s16 phase;        /* 0x04: not sure; a random 0..59 when the transform is set up */
    EntryCoord coord; /* 0x06 */
    u8 unmodeled_0C[4];
    TransformPosition position;    /* 0x10 */
    TransformPosition destination; /* 0x20 */
    TransformPosition rotation;    /* 0x30: radians, w = 1 */
    TransformPosition scale;       /* 0x40 */
    Vector4 velocity;              /* 0x50: w = 1 */
    f32 opacity;                   /* 0x60: passed to nmlModelSetTransparency, 1 opaque */
    u8 unmodeled_64[0xC];
    Matrix4 matrix; /* 0x70 */
    int flags;      /* 0xB0: TRANSFORM_FLAG_* */
    u8 unmodeled_B4[0xC];
} TransformSlot;

/* The parts of the transform pool. */
#define TRANSFORM_POOL_COUNT 277
#define TRANSFORM_POOL_FIRST_GENERAL 7 /* 7..156: the models of the cells */
#define LIFT_COUNT 10
#define LIFT_FIRST_SLOT 157        /* 157..166: the lifts */
#define LIFT_GHOST_FIRST_SLOT 167  /* 167..176: a second model of each lift, at its far end; not sure what it shows */
#define SPAWN_POINT_FIRST_SLOT 177 /* 177..180: the models of the start cells (kind C) */
#define LIFT_RAIL_FIRST_SLOT 181   /* 181..: LIFT_RAIL_SLOTS rail models per lift */
#define LIFT_RAIL_SLOTS 6
/* BoardImage.liftDirection and ScreenModeControl.targetDirection: indices of gDirectionCellStepX/Y/Z. */
#define LIFT_DIRECTION_NONE -1 /* the lift does not move */
#define LIFT_DIRECTION_COLUMN_DOWN 0
#define LIFT_DIRECTION_GROUP_UP 1
#define LIFT_DIRECTION_COLUMN_UP 2
#define LIFT_DIRECTION_GROUP_DOWN 3
#define LIFT_DIRECTION_ROW_DOWN 4
#define LIFT_DIRECTION_ROW_UP 5
#define MOVING_ACTOR_TRANSFORM_FIRST 241 /* the transforms of the moving actors follow the other pool users */
#define PARTICLE_FIRST_SLOT 245          /* 245..276: the particles (transformParticleSpawn) */

typedef struct TransformPool {
    TransformSlot slots[TRANSFORM_POOL_COUNT];
} TransformPool;

extern TransformPool *x3_gTransformPool;

/* The address of transform slot index, as a byte offset from the pool address. */
static inline TransformSlot *transformSlotAt(s32 index) {
    return (TransformSlot *)((char *)x3_gTransformPool + index * sizeof(TransformSlot));
}

/* MovingActorSlot.motionState values whose meaning the code proves; the others stay literal. */
#define ACTOR_STATE_IDLE 0
#define ACTOR_STATE_WALKING 1
#define ACTOR_STATE_SLOPE 2         /* walking up or down a slope cell */
#define ACTOR_STATE_SPAWNING 3      /* only its marker moves, down to the spawn point */
#define ACTOR_STATE_SPAWN_HURRIED 4 /* the marker goes straight to the spawn point */
#define ACTOR_STATE_APPEARING 5
#define ACTOR_STATE_ENTERING_GOAL 6
#define ACTOR_STATE_SWAPPING 7 /* rises and fades out; respawns with the new character's files */
#define ACTOR_STATE_FELL_OFF 8
#define ACTOR_STATE_CRUSHED 9
#define ACTOR_STATE_FADING_OUT 10

/* MovingActorSlot.eventFlags bits. */
#define ACTOR_EVENT_SHOWN 0x2 /* the model is drawn */
#define ACTOR_EVENT_BELOW_SURFACE 0x100
#define ACTOR_EVENT_LANDING_SOUND 0x80

typedef struct MovingActorSlot {
    int id;           /* 0x000: -1 when the entry is free */
    XenoActor *model; /* 0x004 */
    int eventFlags;   /* 0x008: ACTOR_EVENT_* */
    u8 unmodeled_00C[4];
    TransformPosition position;         /* 0x010 */
    TransformPosition previousPosition; /* 0x020: position before this frame's move */
    Vector4 velocity;                   /* 0x030 */
    TransformPosition rotation;         /* 0x040: radians; x pitch, y heading, z roll (copied to XenoActor.rotation) */
    TransformPosition scale;            /* 0x050: copied to the model's XenoActor.scale (+0x80) */
    f32 fadeAlpha;                      /* 0x060: 1 -> 0 while fading out */
    u8 unmodeled_064[0xC];
    TransformPosition positionFrom; /* 0x070: interpolation start */
    TransformPosition positionTo;   /* 0x080: interpolation end */
    TransformPosition rotationFrom; /* 0x090 */
    TransformPosition rotationTo;   /* 0x0A0 */
    TransformPosition scaleFrom;    /* 0x0B0 */
    TransformPosition scaleTo;      /* 0x0C0 */
    f32 alphaFrom;                  /* 0x0D0 */
    f32 alphaTo;                    /* 0x0D4 */
    u8 unmodeled_0D8[8];
    /* 0x0E0: the light blends of X2's UwamonoRecord (+0x0F0 there); only reset in OV04. The reset clears four entries
       of each three-entry array, so it runs into the next one. */
    TransformPosition startA[3];
    TransformPosition followA[3];
    TransformPosition startB[3];
    TransformPosition followB[3];
    TransformPosition startD;  /* 0x1A0 */
    TransformPosition followD; /* 0x1B0 */
    f32 blendStart;            /* 0x1C0 */
    f32 blendEnd;              /* 0x1C4 */
    u8 unmodeled_1C8[8];
    TransformPosition startC;     /* 0x1D0 */
    TransformPosition followC;    /* 0x1E0 */
    ScreenVector4 screenPosition; /* 0x1F0: the projected position (boardProjectToScreen) */
    f32 targetPitch;              /* 0x200 */
    f32 targetHeading;            /* 0x204 */
    f32 targetRoll;               /* 0x208 */
    s16 positionStep;             /* 0x20C */
    s16 positionDuration;         /* 0x20E */
    s16 rotationStep;             /* 0x210 */
    s16 rotationDuration;         /* 0x212 */
    s16 scaleStep;                /* 0x214 */
    s16 scaleDuration;            /* 0x216 */
    s16 alphaStep;                /* 0x218 */
    s16 alphaDuration;            /* 0x21A */
    /* 0x21C: the steps and durations of the light blends. */
    s16 cursorA[3];
    s16 countA[3];
    s16 cursorB[3];
    s16 countB[3];
    s16 cursorD;
    s16 countD;
    s16 cursorE;
    s16 totalE;
    s16 cursorC;
    s16 countC;
    s16 fallFrames;  /* 0x240: frames spent falling */
    s16 stillFrames; /* 0x242: frames the actor has not moved while off a lift */
    int lightArea;   /* 0x244: not sure (X2 resets its lightArea to -1); only cleared here */
    u8 unmodeled_248[8];
    TransformPosition extent; /* 0x250: half size */
    s16 motionState;          /* 0x260: ACTOR_STATE_* */
    s16 timer;                /* 0x262 */
    u8 unmodeled_264[0xC];
    TransformPosition walkTarget; /* 0x270: the point the actor walks to; lifts carry it along */
    s16 direction;                /* 0x280: 0..3 walk direction or last lift push, -1 none */
    u8 unmodeled_282[2];
    int frameCount; /* 0x284 */
    s16 liftIndex;  /* 0x288: the lift the actor stands on, -1 none */
    u8 unmodeled_28A[2];
    int voiceHandle;       /* 0x28C */
    int soundHandles[2];   /* 0x290 */
    int characterWords[2]; /* 0x298: not sure; the CharacterFiles of the actor's character (gCharacterFiles) */
} MovingActorSlot;

/* The pointer to the four moving actors. Reading it through a struct gives it its own alias set: boardLiftsUpdate
   loads it again after each walkTarget copy, as the original does. */
typedef struct MovingActorTable {
    MovingActorSlot *slots;
} MovingActorTable;

extern MovingActorTable x3_gMovingActorSlots;

/* Moving actor slots, board cell kinds and the goal cells. */
#define MOVING_ACTOR_SLOT_COUNT 4     /* gMovingActorSlots: the four moving actors */
#define CELL_KIND_SLOPE_DIRECTION_0 2 /* slope cells 2..5: cellKind - 2 is the direction the slope faces */
#define CELL_KIND_SLOPE_DIRECTION_1 3
#define CELL_KIND_SLOPE_DIRECTION_2 4
#define CELL_KIND_SLOPE_DIRECTION_3 5
#define CELL_KIND_GIMMICK_FIRST                                                                                        \
    6 /* cells 6..13: gimmick cells, 6..9 the lift pad buttons circle, cross, triangle, square */
#define CELL_KIND_GIMMICK_LAST 13
#define CELL_KIND_FLOOR_FIRST 14 /* cells 14..23: walkable floor */
#define CELL_KIND_FLOOR_LAST 23
#define CELL_KIND_GOAL 23                 /* the goal cell of the moving actors */
#define CELL_KIND_GOAL_FIRST_CHARACTER 19 /* 19 + character id: the goal cell of that character */

/* Constants of ov04/actor_reset.c. */
#define MOVING_ACTOR_COUNT 4

/* Constants of ov04/board_play.c. */
#define SPAWN_POINT_COUNT 4

/* Constants of ov04/board_setup.c. */
#define BOARD_COUNT 102
#define CELL_KIND_RAIL 24
#define BOARD_INTERIOR_LAST_GROUP 17
#define BOARD_INTERIOR_LAST_ROW 7
#define BOARD_INTERIOR_LAST_COLUMN 17
#define PLACED_RANDOM_BLOCK_COUNT 16

/* Constants of ov04/options.c. */
#define LIFT_TRAVEL_NONE -1 /* liftTravel of a lift that does not exist */

/* Constants of ov04/password.c. */
#define BOARD_CELL_START_FIRST 14    /* 14..18: the start cells, each kind is its value minus 14 */
#define BOARD_CELL_START_END 19      /* the first cell kind after the start cells */
#define BOARD_CELL_LIFT_FIRST 6      /* 6..9: a lift cell, 6 plus its LIFT kind (0..3) */
#define BOARD_CELL_LIFT_END_FIRST 10 /* 10..13: the far end of a lift, 10 plus its kind */
#define BOARD_CELL_LIFT_RAIL 0x18    /* the cells between a lift and its far end */

/* Lift lanes: the four lift buttons. */
#define LIFT_LANE_COUNT 4

#endif
