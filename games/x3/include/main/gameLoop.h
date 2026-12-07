/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_GAMELOOP_H
#define INCLUDE_MAIN_GAMELOOP_H

#include "main/xgl_2.h"

/* The game loop runtime block at 0x003E46B0. Only the members some TU uses are named; several TUs still read it through
 * local views of their own (tu066.c, tu091.c, ...). */
typedef struct GameLoopBlock {
    int loopFlags; /* 0x000: LOOP_FLAG_* */
    int subFlags;  /* 0x004: the high flag word, LOOP_SUBFLAG_*. tu058 also tests both
                             words as one 64-bit word */
    union {
        long long placeWord; /* 0x008: the four place halfwords below read as one 64-bit word (low half: place number);
                                gameStartPlaceMusic compares it */
        struct {
            unsigned short placeNumber; /* 0x008: the current place number */
            unsigned short entryMarker; /* 0x00A: entry marker where the player appears (0xFFFF: a stored position) */
            short previousPlaceNumber;  /* 0x00C: the place left last */
            short previousEntryMarker;  /* 0x00E: its entry marker */
        };
    };
    short nextPlaceNumber;    /* 0x010: passed to placeChangeRequest by gameLoopStartMenuUpdate */
    short nextEntryMarker;    /* 0x012: its entry marker */
    unsigned char colorRed;   /* 0x014: sent to the scratchpad color command, then cleared */
    unsigned char colorGreen; /* 0x015 */
    unsigned char colorBlue;  /* 0x016 */
    unsigned char unk_017;    /* 0x017: set to 0x80 by gameRuntimeFullReset */
    float entryPosition[4]; /* 0x018: the position (x, y, z) and yaw where the player appears when entryMarker is 0xFFFF
                             */
    XglCamera *camera;      /* 0x028: the active studio camera, taken every frame (tu064) */
    unsigned char unk_02C[0x30 - 0x2C];
    Vector4 viewDirection;     /* 0x030: from the camera position to the aim point */
    Matrix4 viewMatrix;        /* 0x040: copy of the camera view matrix */
    Matrix4 rotationMatrix;    /* 0x080: rotation by the camera yaw */
    Matrix4 inverseViewMatrix; /* 0x0C0 */
    int *scaleObject;          /* 0x100: object whose flag word selects the scale (tu060) */
    short rosterCount;         /* 0x104: number of cached roster entry ids */
    short rosterIds[3];        /* 0x106: cached roster entry ids */
    short cursorEntryId;       /* 0x10C: entry id under the roster cursor; tu061 also looks it up with
                                         characterCodeGet as the stream handle index */
    short rosterSlot;          /* 0x10E: index of the cursor entry in rosterIds */
    unsigned short queueCount; /* 0x110: number of entries appended to queue */
    unsigned char unk_112[0x114 - 0x112];
    int queue[4];      /* 0x114: queued results (gameLoopRebuildQueue) */
    int effectHandle;  /* 0x124: released by sefEffectHandleRelease */
    int activeHandle;  /* 0x128 */
    int pendingHandle; /* 0x12C */
    unsigned char unk_130[0x15C - 0x130];
    short effectMode;         /* 0x15C */
    short unk_15E;            /* 0x15E */
    int param160;             /* 0x160 */
    int param164;             /* 0x164 */
    int param168;             /* 0x168 */
    float scale16C;           /* 0x16C: 5.0 or 1.0 by the scene setup */
    short trapCount;          /* 0x170: trap count */
    short pendingMovie;       /* 0x172: queued movie number intermissionScreenRun consumes */
    int scriptParamSlots[5];  /* 0x174 */
    int firstStreamAddress;   /* 0x188 */
    int streamAddress;        /* 0x18C */
    int firstStreamSize;      /* 0x190 */
    int streamSize;           /* 0x194 */
    char firstStreamName[8];  /* 0x198 */
    char secondStreamName[8]; /* 0x1A0 */
    unsigned char unk_1A8[0x1B0 - 0x1A8];
    int musicKey;            /* 0x1B0: the music key of the place, passed to musicQueuePlay (not a combo state) */
    int lastCommandId;       /* 0x1B4: last menu atlas file key queued by menuAtlasLoadForStoryProgress */
    int frameCountdown;      /* 0x1B8: gameLoopStartMenuUpdate counts it down while positive */
    int stepCount;           /* 0x1BC: gameLoopStartMenuUpdate steps it up while the flag is set */
    int waitFrames;          /* 0x1C0: set to 30 by gameStartWaitFrames */
    int unk_1C4;             /* 0x1C4: passed to stateBlockSetHead */
    float actorMs;           /* 0x1C8: milliseconds of the game loop sections, by profile name (tu064):
                                       "ActorDoit" */
    float actorDispMs;       /* 0x1CC: "ActorDisp" */
    float aiMs;              /* 0x1D0: "AI" */
    float effectMs;          /* 0x1D4: "Effect" */
    float cameraMs;          /* 0x1D8: "Camera" */
    float talkMs;            /* 0x1DC: "Talk" */
    float objMs;             /* 0x1E0: "Obj" */
    float pxyFlushMs;        /* 0x1E4: "pxyFlush" */
    float shadowPlaneTop;    /* 0x1E8: shadowPlaneTop and shadowPlaneBottom are the shadow plane limits passed to
                                XenoActorSetShadowPlanes */
    float shadowPlaneBottom; /* 0x1EC */
    int displayFlags;        /* 0x1F0: GAME_LOOP_DISPLAY_FLAG_* (tu064) */
} GameLoopBlock;

/* Bits of GameLoopBlock.loopFlags. */
#define LOOP_FLAG_WARNING_EFFECT 0x4 /* the warning effect is on */
#define LOOP_FLAG_RUN_SCRIPTS 0x10
#define LOOP_FLAG_SLOT_SETUP 0x40          /* set up a fixed slot before drawing (tu064) */
#define LOOP_FLAG_BATTLE_NO_GAME_OVER 0x80 /* the requested battle cannot end the game */
#define LOOP_FLAG_SCENE_ENABLED 0x100
#define LOOP_FLAG_SLOT_CHANGE_PENDING 0x200
#define LOOP_FLAG_STREAM_LOADED 0x1000   /* the first stream file was already requested */
#define LOOP_FLAG_DROP_TEX_MAPS 0x2000   /* pxySetTranslucentFirstAll before drawing */
#define LOOP_FLAG_START_MENU_OPEN 0x4000 /* the game loop skips its update while set */
#define LOOP_FLAG_STEP_FRAME 0x8000
#define LOOP_FLAG_BATTLE_GROUP 0x20000 /* the battle request carries its own enemy numbers */
#define LOOP_FLAG_FRAME_ENABLED 0x100000
#define LOOP_FLAG_SCENE_RETURN                                                                                         \
    0x200000 /* a temporary scene runs and sceneReturn of the save image holds the way back */
#define LOOP_FLAG_RANDOM_ROLL 0x01000000 /* lets itemHeldOrWornTest select the override value */
#define LOOP_FLAG_ABORT                                                                                                \
    0x04000000 /* abort flag: soft reset or native abort; the place shuts down and the session ends (also quits after  \
                  the synopsis) */

/* Bits of GameLoopBlock.subFlags. */
#define LOOP_SUBFLAG_SHOW_PROFILE 0x80000   /* draw the per-section timings on screen */
#define LOOP_SUBFLAG_ROLL_BYPASS 0x04000000 /* resourceKeyReplace takes the table value without a roll */

void x3_gameAbortRequest(void);

/* Unsized on purpose: a known-size extern this small would be addressed gp-relative, and the block lives outside the
 * gp window. */
extern unsigned char x3_gGameLoopRuntimeStorage[];

#define GAME_LOOP_BLOCK ((GameLoopBlock *)x3_gGameLoopRuntimeStorage)

#endif /* INCLUDE_MAIN_GAMELOOP_H */
