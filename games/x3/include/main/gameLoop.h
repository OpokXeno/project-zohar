/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_GAMELOOP_H
#define INCLUDE_MAIN_GAMELOOP_H

#include "main/xgl_2.h"

struct RgDispModel;
struct SefEffectObject;

/* The game loop block, shared by all field code. The original kept it at a fixed place in memory (0x200 bytes)
 * and many files read it through views of their own. In the port it is one object of this type with real pointers:
 * the members up to camera keep their original offsets, and the block grows after scaleObject, so code must reach
 * it by member names and never by offsets. Nothing saves it whole. Three labels of other files lay inside it in the
 * original (gTrapCount at trapCount, gPendingIntermission from pendingMovie, gFirstStreamName from
 * firstStreamName): they are these members now. */
typedef struct GameLoopBlock {
    int loopFlags; /* 0x000: LOOP_FLAG_* */
    int subFlags;  /* 0x004: the high flag word, LOOP_SUBFLAG_*. Some code tests both words as one 64-bit word */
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
    unsigned char colorRed;   /* 0x014: sent to the renderer when a place starts, then cleared */
    unsigned char colorGreen; /* 0x015 */
    unsigned char colorBlue;  /* 0x016 */
    unsigned char unk_017;    /* 0x017: set to 0x80 by gameRuntimeFullReset */
    float entryPosition[4]; /* 0x018: the position (x, y, z) and yaw where the player appears when entryMarker is 0xFFFF
                             */
    XglCamera *camera;      /* 0x028: the active studio camera, taken every frame. The original's pointer was 4 bytes
                               followed by 4 unused bytes, so viewDirection keeps its offset */
    Vector4 viewDirection;     /* 0x030: from the camera position to the aim point */
    Matrix4 viewMatrix;        /* 0x040: copy of the camera view matrix */
    Matrix4 rotationMatrix;    /* 0x080: rotation by the camera yaw */
    Matrix4 inverseViewMatrix; /* 0x0C0 */
    struct RgDispModel *scaleObject; /* 0x100: the player unit, whose flag 0x100 (E.S.) selects the scale */
    short rosterCount;         /* 0x104: number of cached roster entry ids */
    short rosterIds[3];        /* 0x106: cached roster entry ids */
    short cursorEntryId;       /* 0x10C: entry id under the roster cursor, the leader. Also the index of the
                                         leader's character code */
    short rosterSlot;          /* 0x10E: index of the cursor entry in rosterIds */
    unsigned short queueCount; /* 0x110: number of entries appended to queue */
    unsigned char unk_112[2];
    int queue[4];      /* 0x114: queued results (gameLoopRebuildQueue) */
    struct SefEffectObject *effectHandle; /* 0x124: the warning effect, released by sefEffectHandleRelease */
    int activeHandle;  /* 0x128: a second map key set by the native setBattleMap */
    int pendingHandle; /* 0x12C: a second script image to load when the place starts */
    unsigned char unk_130[0x15C - 0x130];
    short effectMode;         /* 0x15C: the mode of a battle requested by a script */
    short unk_15E;            /* 0x15E */
    int param160;             /* 0x160 */
    int param164;             /* 0x164 */
    int param168;             /* 0x168 */
    float scale16C;           /* 0x16C: 5.0 or 1.0 by the scene setup, the scale of the place */
    short trapCount;          /* 0x170: number of traps on the map (gTrapCount of playerController.c) */
    short pendingMovie;       /* 0x172: queued intermission picture that intermissionScreenRun consumes */
    int scriptParamSlots[5];  /* 0x174: five words of the native setColorFilter */
    int firstStreamAddress;   /* 0x188: number of the sound module's store of the map sound bank list */
    int streamAddress;        /* 0x18C: number of the store of the footstep bank */
    int firstStreamSize;      /* 0x190 */
    int streamSize;           /* 0x194 */
    char firstStreamName[8];  /* 0x198 */
    /* 0x1A0: the name of the footstep bank. The original names it with 8 bytes, but the name it copies here
     * ("fs_" with a character code and the map's bank name) runs into the 8 unused bytes after it, so the member
     * holds both. */
    char secondStreamName[16];
    int musicKey;            /* 0x1B0: the music key of the place, passed to musicQueuePlay */
    int lastCommandId;       /* 0x1B4: last menu atlas file key queued by menuAtlasLoadForStoryProgress */
    int frameCountdown;      /* 0x1B8: gameLoopStartMenuUpdate counts it down while positive */
    int stepCount;           /* 0x1BC: gameLoopStartMenuUpdate steps it up while the flag is set */
    int waitFrames;          /* 0x1C0: wait frames of the frame of play */
    int unk_1C4;             /* 0x1C4: the map mode of the debug stage menu, passed to stateBlockSetHead */
    float actorMs;           /* 0x1C8: milliseconds of the game loop sections, by profile name: "ActorDoit" */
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
    int displayFlags;        /* 0x1F0: GAME_LOOP_DISPLAY_FLAG_* */
    unsigned char unk_1F4[0x200 - 0x1F4];
} GameLoopBlock;

/* Bits of GameLoopBlock.loopFlags. */
#define LOOP_FLAG_ENTRY_POSITION 0x800000 /* the player appears at entryPosition instead of a marker */
#define LOOP_FLAG_KEEP_PICTURE (1 << 28) /* the place being left is a 6000 place: its picture stays on screen */
#define LOOP_FLAG_MUSIC_FADE 0x20000000   /* the music fades out between two places */
#define LOOP_FLAG_BUSY 0x80000000         /* a battle or a place change has started: the pause menu cannot open */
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
/* Whether the overlay that holds a function is the current one, reported once when it is not (gameLoop.c). */
int x3_gameLoopOverlayIsCurrent(int overlay, const char *function);

/* The block itself, defined in gameLoop.c. */
extern GameLoopBlock x3_gGameLoopRuntimeStorage;

#define GAME_LOOP_BLOCK (&x3_gGameLoopRuntimeStorage)

/* Preloads the place behind the nearest exit: when loop flag 0x400000 is clear, finds the player unit, takes the jump
 * point nearest its position and loads the place it leads to with gameIdFileLoad (mode 1). */
void x3_jumpPointPreload(void);

/* Returns 1 when START was pressed this frame while the soft reset combination (PAD_SOFT_RESET_HELD) is held, otherwise
 * 0. */
s32 x3_padStartAndSoftResetHeld(void);

/* Enemy contact test: returns 1 when the player unit exists without flag 0x200 (blinking) and the unit of the actor it
 * touched is an enemy, otherwise 0. */
s32 x3_playerEnemyContact(void);

/* Leaves the place by an exit. Standing on a ground kind whose high bits are not 0x100 clears subFlags bit 0x10.
 * Otherwise the jump point of the exit (kind low byte + 1) is looked up: none found sets subFlags bit 0x10, one found
 * clears it and requests the place change to it. The ground kind is the kind of the triangle under the actor, in its
 * collision object. */
void x3_playerExitTriangleCheck(void);

void x3_warningEffectRelease(void);

void x3_warningEffectUpdate(void);

/* PORT: begins a frame of a loop that advances by pieces (main/xgl_thread.h), running the field's pose checks at
 * logic frame boundaries. Returns 1 when the frame holds the start of a logic frame, 0 for a draw-only frame. */
int x3_GameStepFrameBegin(void);

/* PORT: draws the field's logic frame again for the remaining pieces of a logic frame when a loop of whole frames
 * takes over in the middle of it (x3_xglSleepFinish). */
void x3_GameFieldDrawAgain(void);

#endif /* INCLUDE_MAIN_GAMELOOP_H */
