#include "common.h"
#include "shared.h"
#include "main/init_drill.h"
#include "main/act_1.h"
#include "main/exm_2.h"
#include "main/act_2.h"
#include "main/init_uwamono_sys.h"
#include "main/outer_product.h"
#include "main/sef.h"
#include "main/vibration.h"
#include "main/xgl_2.h"
#include "main/xgl_flags.h"
#include "main/xgl_font.h"
#include "main/xgl_sound.h"

/* The scene record contains a byte offset to its array of 4x4 matrices. */
#define DRILL_SCENE_MATRIX(index)                                                                                      \
    (((DrillMatrix *)((u8 *)x1_GameLoopState.sceneRoot->block + x1_GameLoopState.sceneRoot->block->matrixOffset))[index])

#define DRILL_ACTOR_COUNT 64
#define DRILL_ACTOR_HIDDEN 0x8 /* Actor.flags: inactive, skipped by hit checks */
#define DRILL_ENEMY_WORK_COUNT 16

/* Map unit flag set on the U-kun ball containers when they are placed. */
#define DRILL_UNIT_CONTAINER 0x200000

/* Container unit ids: 20 consecutive ids, in three groups that react to a hit with a different effect. */
#define DRILL_CONTAINER_FIRST 0x7014
#define DRILL_CONTAINER_COUNT 0x14
#define DRILL_CONTAINER_COUNT_UNSIGNED 20U
#define DRILL_CONTAINER_GROUP0_COUNT 4      /* 0x7014..0x7017, effect 1752 */
#define DRILL_CONTAINER_GROUP1_FIRST 0x7018 /* 12 ids, effect 1753 */
#define DRILL_CONTAINER_GROUP1_COUNT 12
#define DRILL_CONTAINER_GROUP2_FIRST 0x7024 /* 4 ids, effect 1754 */
#define DRILL_CONTAINER_GROUP2_COUNT 4
#define DRILL_RARE_CONTAINER_FIRST 0x701C /* 4 containers that may hold a rare item */
#define DRILL_RARE_CONTAINER_COUNT 4
#define DRILL_PLACE_TRIES 255

/* Item ids 501..540 are the U-kun ball items; 541..545 are the rare ones. */
#define DRILL_ITEM_FIRST 501
#define DRILL_RARE_ITEM_FIRST 0x21D
#define DRILL_RARE_ITEM_COUNT 5
#define DRILL_ITEM_RESET_COUNT 50
/* Event flag of an item: DRILL_ITEM_FLAG_BASE + item id. */
#define DRILL_ITEM_FLAG_BASE 0x79ec7
#define DRILL_RARE_ITEM_FLAG_FIRST (DRILL_ITEM_FLAG_BASE + DRILL_RARE_ITEM_FIRST)

/* DrillSave.flags */
enum {
    DRILL_FLAG_TIMER_SHOWN = 0x1,        /* the timer is displayed */
    DRILL_FLAG_COUNT_UP = 0x2,           /* elapsed time instead of time remaining */
    DRILL_FLAG_RARE_PLACED_FIRST = 0x10, /* one bit per rare item already placed (5 bits) */
    DRILL_FLAG_RARE_PLACED_MASK = 0x1F0
};
#define DRILL_FLAG_TIME_OVER 0x80000000

/* GameLoopState.flags while the drill minigame runs. */
enum { DRILL_GAME_RUNNING = 0x10000, DRILL_GAME_ENDED = 0x80000 };

/* Drill.phase */
enum {
    DRILL_PHASE_POWER_OFF = 0,
    DRILL_PHASE_STANDBY = 1,
    DRILL_PHASE_Z_MOVE = 2,
    DRILL_PHASE_Z_STOP = 3,
    DRILL_PHASE_X_MOVE = 4,
    DRILL_PHASE_CRASH = 5,
    DRILL_PHASE_RETURN = 6
};

/* DrillSave.command */
enum { DRILL_COMMAND_END = 1, DRILL_COMMAND_STOP = 2 };

/* Sound effects, started when the matching phase begins. */
enum {
    DRILL_SE_Z_MOVE = 0x30096,
    DRILL_SE_Z_STOP = 0x30097,
    DRILL_SE_X_MOVE = 0x30098,
    DRILL_SE_CRASH = 0x30099,
    DRILL_SE_ENEMY_HIT = 0x10003
};

/* Rest position of the drill and the limits of its two sweeps. */
#define DRILL_HOME_X (-2.9f)
#define DRILL_HOME_Y 4.5f
#define DRILL_HOME_Z (-12.5f)
#define DRILL_Z_LIMIT (-23.3f)
#define DRILL_X_LIMIT 4.3f

#define DRILL_FRAMES_PER_SECOND 30.0f
#define DRILL_TIME_DISPLAY_LIMIT 1000 /* the timer shows at most 999 */
#define DRILL_TEXT_OT 0xFFF0
#define DRILL_STOP_MIN_FRAMES 60 /* the stop command is refused below this much time left */
#define DRILL_CRASH_SPIN_FRAMES 16
#define DRILL_CRASH_BOUNCES 9
#define DRILL_CAMERA_PRESET_COUNT 3

typedef struct DrillMapUnitInfo {
    unsigned char unmodeled_00[2];
    u16 drill_reset_value;
    signed char hit;
    u8 spawnedItemKind;
    unsigned char unmodeled_06[0x27];
    signed char containerType;
    unsigned char unmodeled_2e[0x72];
} DrillMapUnitInfo;

/*
 * MapUnit[] entries are game-wide unit records; only the fields this TU
 * touches are named. The rest of the struct is unmodeled padding recovered
 * as its exact byte span so the struct size and member offsets stay exact.
 */
typedef struct DrillMapUnit {
    u32 flags;
    void *update;
    unsigned char unmodeled_08[8];
    AlignedVector4 position;
    unsigned char unmodeled_20[0x84];
    s16 serial;
    unsigned char unmodeled_a6[0x0a];
    float size[4];
    unsigned char unmodeled_c0[0xe0];
    /* DrillResetFlag tests this value against its cleanup range; other uses
     * of this field have not been identified. */
    DrillMapUnitInfo info;
    unsigned char unmodeled_240[0xc0];
} DrillMapUnit;

/* Map input supplies the same pad record read by the drill camera. */
typedef struct DrillPadLayout {
    unsigned char unmodeled_00[0x28];
    u16 half_28;
    u16 half_2a;
    unsigned char unmodeled_2c[0x36];
    unsigned char pitchDeadZone;
    unsigned char yawDeadZone;
    unsigned char unmodeled_64[2];
    signed char pitchStick;
    signed char yawStick;
} DrillPadLayout;

typedef struct Drill Drill;

typedef struct DrillCameraAngles {
    unsigned char unmodeled_00[4];
    float baseAngle;
    unsigned char unmodeled_08[8];
    float yaw;
    float pitch;
    float roll;
    unsigned char unmodeled_1c[4];
    float shakeOffsetX;
    float shakeOffsetY;
    float shakeOffsetZ;
    unsigned char unmodeled_2c[4];
    float shakeOffsetStepX;
    float shakeOffsetStepY;
    float shakeOffsetStepZ;
    unsigned char unmodeled_3c[4];
    float positionX;
    float positionY;
    float positionZ;
    unsigned char unmodeled_4c[4];
    float shakeVelocityX;
    float shakeVelocityY;
    float shakeVelocityZ;
    unsigned char unmodeled_5c[4];
    float shakeVelocityStepX;
    float shakeVelocityStepY;
    float shakeVelocityStepZ;
} DrillCameraAngles;

typedef struct DrillCamera {
    unsigned char unmodeled_000[4];
    u32 state;
    unsigned char unmodeled_008[0x88];
    DrillCameraAngles angles;
} DrillCamera;

typedef struct DrillSave {
    unsigned char unmodeled_00[4];
    signed char hit;
    signed char startState;
    signed char containerCount;
    signed char containerSetup;
    s16 cameraPreset;
    signed char clearRequest;
    signed char resetRequest;
    float xSpeed;
    float fallSpeed;
    float zSpeed;
    float xReturnSpeed;
    float riseSpeed;
    float zReturnSpeed;
    float hitRadius;
    float initialCameraAngle;
    signed char returnLimit;
    unsigned char runState;
    signed char kind;
    unsigned char unmodeled_2f[3];
    signed char command;
    signed char hitCount;
    int partIndexA;
    int partIndexB;
    int returnCount;
    int frameCount;
    unsigned char unmodeled_44[8];
    SchedulerState *effect1;
    int partIndexC;
    int partIndexD;
    int flags;
    int frameLimit;
} DrillSave;

struct Drill {
    unsigned char unmodeled_000[4];
    void *update;
    unsigned char unmodeled_008[8];
    AlignedVector4 position;
    float rotationX;
    float rotationY;
    float rotationZ;
    unsigned char unmodeled_02c[0x54];
    struct DrillMatrix *matrix;
    unsigned char unmodeled_084[0x1c];
    u8 slot;
    unsigned char unmodeled_0a1;
    u8 phase;
    unsigned char unmodeled_0a3;
    s16 serial;
    unsigned char unmodeled_0a6[2];
    s16 crashTimer;
    s16 bounceCount;
    unsigned char unmodeled_0ac[0x3c];
    SchedulerState *effect3;
    unsigned char unmodeled_0ec[0xb4];
    DrillSave save;
    unsigned char unmodeled_200[0x20];
    float cameraYaw;
    float cameraPitch;
    unsigned char unmodeled_228[8];
    SchedulerState *effect2;
};

typedef struct DrillItemInfo {
    u16 state;
    u16 value;
} DrillItemInfo;

typedef struct DrillItemUnit {
    unsigned char unmodeled_000[0xa0];
    u8 itemKind;
    unsigned char unmodeled_0a1[0xff];
    DrillItemInfo info;
    unsigned char unmodeled_1a4;
    u8 spawnedItemKind;
    unsigned char unmodeled_1a6[0x15a];
} DrillItemUnit;

/* Partial view of MapUnitRecord (include/main/exm_2.h). Kept as is: the other layouts
 * tried (size/matrixRef gap names, a DrillContainerInfo cast on +0x1a0) change the
 * generated init_drill .text. */
typedef struct MapUnitRecordDrillView {
    u32 flags;
    void *update;
    unsigned char unmodeled_08[8];
    Vector4 position;
    float rotationX;
    float rotationY;
    float rotationZ;
    unsigned char unmodeled_2c[0x14];
    float matrix[4][4];
    float (*matrixRef)[4];
    unsigned char unmodeled_84[0x1c];
    u8 slot;
    unsigned char unmodeled_a1[3];
    s16 serial;
    unsigned char unmodeled_a6[0x0a];
    DoublewordAlignedVector4 size;
    unsigned char unmodeled_c0[0xe0];
    DrillContainerInfo info;
} MapUnitRecordDrillView;

typedef struct DrillItemBox {
    unsigned char unmodeled_00[3];
    signed char weight;
    unsigned char unmodeled_04[4];
} DrillItemBox;

typedef struct DrillMatrix {
    float m[4][4];
} DrillMatrix;

typedef struct DrillSceneBlock {
    unsigned char unmodeled_00[0x50];
    int matrixOffset;
} DrillSceneBlock;

typedef struct DrillSceneRoot {
    unsigned char unmodeled_00[4];
    DrillSceneBlock *block;
} DrillSceneRoot;

typedef struct DrillEnemyWork {
    unsigned char unmodeled_00[0x0c];
    float height;
    unsigned char unmodeled_10[0x38a0];
} DrillEnemyWork;

typedef struct DrillGameLoopState {
    unsigned char unmodeled_000[4];
    Actor *playerActor;
    unsigned char unmodeled_008[8];
    u32 flags;
    unsigned char unmodeled_014[0x40];
    DrillSceneRoot *sceneRoot;
} DrillGameLoopState;

typedef struct DrillMapUnitHitProbe {
    unsigned char unmodeled_00[0x10];
    Vector4 position;
    unsigned char unmodeled_20[0x9c8];
    float radius;
    unsigned char unmodeled_9ec[0x84];
} DrillMapUnitHitProbe;

extern DrillMapUnit x1_MapUnit[MAP_UNIT_COUNT];
extern DrillPadLayout x1_PadData;
extern DrillItemBox x1_ItemBoxTbl[];
extern Actor x1_actor[DRILL_ACTOR_COUNT];
extern DrillEnemyWork x1_enepc[DRILL_ENEMY_WORK_COUNT];

/* Data records defined outside this file. */
extern const char x1_initDrillDebugFormat[];

extern const char x1_rareItemPlacedFormat[];
extern const char x1_elapsedTimeText[];
extern const char x1_drillTimeoverMethodName[];
extern const char x1_timeRemainingText[];
extern char x1_drillTextControl[];
extern char x1_enemyBrokenMethodName[];
extern const char x1_drillPowerOffText[];
extern const char x1_drillStopText[];
extern const char x1_drillStandbyText[];
extern const char x1_drillStopMethodName[];
extern const char x1_setContainerFormat[];
extern DrillGameLoopState x1_GameLoopState;
extern const char x1_drillZMoveText[];
extern const char x1_drillZStandbyText[];
extern const char x1_drillXMoveText[];
extern const char x1_drillCrashFormat[];
extern const char x1_drillReturnText[];
extern const char x1_drillStandbyMethodName[];
extern const char x1_drillEndMethodName[];
extern const char x1_cameraControlText[16];
int x1_HitCheckContainerPosSize(Vector4 *position, int slot, float radius);
int x1_HitCheckEnemy(Vector4 *position, float radius);
DrillCamera *x1_xglStudioGetActiveCamera(void);
void x1_DrillHitCheck(Drill *drill);
void x1_DrillCalcCameraPos(DrillCamera *camera);
void x1_DrillResetCameraPos(Drill *drill, DrillCamera *camera);
void x1_DrillCameraControlFunc(Drill *drill, DrillCamera *camera);
void *x1_Unit_CreateUwamono(int identifier, int unit_id);
void x1_InitItemSymbol(void *item);
void x1_DrillClearContainer(void);
void x1_SetContainer(int count);
void x1_SetContainerItem(MapUnitRecordDrillView *unit, int value);
void x1_CreateUwamonoCommon(MapUnitRecordDrillView *unit);
void x1_MAP_updateUnitTrap(void);
void x1_SetContainerParam(MapUnitRecordDrillView *unit);
int x1_CalcPosContainer(MapUnitRecordDrillView *unit);
void x1_DrillPowerOffFunc(Drill *drill);
void x1_DrillStandbyFunc(Drill *drill);
void x1_DrillZMoveFunc(Drill *drill);
void x1_DrillZStopFunc(Drill *drill);
void x1_DrillXMoveFunc(Drill *drill);
void x1_DrillCrashFunc(Drill *drill);
void x1_DrillReturnFunc(Drill *drill);
void x1_MAP_updateUnitDrill(Drill *drill);
void x1_DrillResetFlag(Drill *drill);
void x1_GetPartsPos(Drill *drill);
int printf(const char *format, ...);
int x1_HexToStr(int value, char *text);
void x1_xglFontPrintDirectOT(int ot, const char *text);
void x1_Enemy_Command_Freeze(Actor *target, int frozen);
void x1_CallMethod_I(const char *method, int argument);
int x1_CreateContainer(int, int);
extern void x1_CallMethod(const char *method);
int x1_HitCheckMapUnitPosAt(DrillMapUnitHitProbe *probe, DrillMapUnit *unit);

DrillContainerDef x1_container[31] = {
    {.type = 1,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.15000000596046448f, .y = 1.0f, .z = 0.15000000596046448f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 628, .itemBase = 501, .unmodeled_0c = 0}},
    {.type = 1,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.15000000596046448f, .y = 1.0f, .z = 0.15000000596046448f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 628, .itemBase = 503, .unmodeled_0c = 0}},
    {.type = 1,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.15000000596046448f, .y = 1.0f, .z = 0.15000000596046448f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 628, .itemBase = 505, .unmodeled_0c = 0}},
    {.type = 1,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.15000000596046448f, .y = 1.0f, .z = 0.15000000596046448f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 628, .itemBase = 507, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.25f, .y = 1.5f, .z = 0.25f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 602, .itemBase = 509, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.25f, .y = 1.5f, .z = 0.25f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 602, .itemBase = 511, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.25f, .y = 1.5f, .z = 0.25f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 602, .itemBase = 513, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.25f, .y = 1.5f, .z = 0.25f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 602, .itemBase = 515, .unmodeled_0c = 0}},
    {.type = 1,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.5f, .y = 1.0f, .z = 0.5f, .w = 0.0f},
     .model = {.hitMode = 2, .unmodeled_01 = {0, 0, 0}, .modelId = 648, .itemBase = 517, .unmodeled_0c = 0}},
    {.type = 1,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.5f, .y = 1.0f, .z = 0.5f, .w = 0.0f},
     .model = {.hitMode = 2, .unmodeled_01 = {0, 0, 0}, .modelId = 648, .itemBase = 519, .unmodeled_0c = 0}},
    {.type = 1,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.5f, .y = 1.0f, .z = 0.5f, .w = 0.0f},
     .model = {.hitMode = 2, .unmodeled_01 = {0, 0, 0}, .modelId = 648, .itemBase = 521, .unmodeled_0c = 0}},
    {.type = 1,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.5f, .y = 1.0f, .z = 0.5f, .w = 0.0f},
     .model = {.hitMode = 2, .unmodeled_01 = {0, 0, 0}, .modelId = 648, .itemBase = 523, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.5f, .y = 1.5f, .z = 0.5f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 602, .itemBase = 525, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.5f, .y = 1.5f, .z = 0.5f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 602, .itemBase = 527, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.5f, .y = 1.5f, .z = 0.5f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 602, .itemBase = 529, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.5f, .y = 1.5f, .z = 0.5f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 602, .itemBase = 531, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 1.0f, .y = 1.5f, .z = 1.0f, .w = 0.0f},
     .model = {.hitMode = 1, .unmodeled_01 = {0, 0, 0}, .modelId = 614, .itemBase = 533, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 1.0f, .y = 1.5f, .z = 1.0f, .w = 0.0f},
     .model = {.hitMode = 1, .unmodeled_01 = {0, 0, 0}, .modelId = 614, .itemBase = 535, .unmodeled_0c = 0}},
    {.type = 1,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 1.0f, .y = 1.5f, .z = 1.0f, .w = 0.0f},
     .model = {.hitMode = 1, .unmodeled_01 = {0, 0, 0}, .modelId = 642, .itemBase = 537, .unmodeled_0c = 0}},
    {.type = 1,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 1.0f, .y = 1.5f, .z = 1.0f, .w = 0.0f},
     .model = {.hitMode = 1, .unmodeled_01 = {0, 0, 0}, .modelId = 642, .itemBase = 539, .unmodeled_0c = 0}},
    {.type = 1,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.5f, .y = 1.0f, .z = 0.5f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 629, .itemBase = 1, .unmodeled_0c = 0}},
    {.type = 1,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 1.0f, .y = 1.0f, .z = 1.0f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 632, .itemBase = 3, .unmodeled_0c = 0}},
    {.type = 1,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 1.5f, .y = 1.0f, .z = 1.5f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 635, .itemBase = 5, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.5f, .y = 1.0f, .z = 0.5f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 601, .itemBase = 7, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 1.0f, .y = 1.0f, .z = 1.0f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 604, .itemBase = 9, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.15000000596046448f, .y = 1.5f, .z = 0.15000000596046448f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 601, .itemBase = 1, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.25f, .y = 1.5f, .z = 0.25f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 601, .itemBase = 3, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.40000000596046448f, .y = 1.5f, .z = 0.40000000596046448f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 601, .itemBase = 7, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.5f, .y = 1.5f, .z = 0.5f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 601, .itemBase = 8, .unmodeled_0c = 0}},
    {.type = 2,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 1.0f, .y = 1.5f, .z = 1.0f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 604, .itemBase = 9, .unmodeled_0c = 0}},
    {.type = 1,
     .unmodeled_01 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     .size = {.x = 0.15000000596046448f, .y = 1.0f, .z = 0.15000000596046448f, .w = 0.0f},
     .model = {.hitMode = 0, .unmodeled_01 = {0, 0, 0}, .modelId = 628, .itemBase = 10, .unmodeled_0c = 0}}};

static int *pDrillFlag;

/*
 * Initializes the drill: resets its phase and timers, rebuilds the containers when
 * requested, and creates its three effects.
 */
void x1_InitDrill(Drill *drill) {
    DrillSave *save = &drill->save;
    SchedulerState *effect;

    printf(x1_initDrillDebugFormat, save->partIndexA, save->partIndexB, drill->serial);
    x1_GetPartsPos(drill);
    save->runState = 0;
    drill->phase = DRILL_PHASE_POWER_OFF;
    drill->update = x1_MAP_updateUnitDrill;
    drill->crashTimer = 0;
    drill->bounceCount = 0;
    pDrillFlag = &save->flags;
    if (save->containerSetup != 0) {
        x1_DrillResetFlag(drill);
        x1_SetContainer(save->containerCount);
    }
    save->initialCameraAngle = x1_xglStudioGetActiveCamera()->angles.baseAngle;

    effect = x1_sefCreateEffectCf(1662, 0, 0);
    if (effect == 0) {
        effect = x1_sefCreateEffectCf(1539, 0, 0);
    }
    drill->effect3 = effect;
    effect->position.x = -3.2f;
    effect->position.y = 6.67f;
    effect->position.z = DRILL_HOME_Z;
    effect->display = 0;

    effect = x1_sefCreateEffectCf(1661, 0, 0);
    if (effect == 0) {
        effect = x1_sefCreateEffectCf(1539, 0, 0);
    }
    drill->effect2 = effect;
    effect->position.z = DRILL_HOME_Z;
    effect->position.x = -3.03f;
    effect->position.y = 6.23f;
    effect->display = 0;

    effect = x1_sefCreateEffectCf(1581, 0, 0);
    save->effect1 = effect;
    effect->display = 0;
    x1_DrillResetFlag(drill);
}

/*
 * Places count containers. A container whose random id cannot be placed is retried
 * with one of the first four ids.
 */
void x1_SetContainer(int count) {
    printf(x1_setContainerFormat);
    x1_DrillClearContainer();
    if (count > 0) {
        do {
            if (x1_CreateContainer(-1, (x1_xglSRand() % DRILL_CONTAINER_COUNT_UNSIGNED) + DRILL_CONTAINER_FIRST) == 0) {
                switch (x1_xglSRand() & 3) {
                case 0: x1_CreateContainer(-1, DRILL_CONTAINER_FIRST); break;
                case 1: x1_CreateContainer(-1, DRILL_CONTAINER_FIRST + 1); break;
                case 2: x1_CreateContainer(-1, DRILL_CONTAINER_FIRST + 2); break;
                case 3: x1_CreateContainer(-1, DRILL_CONTAINER_FIRST + 3); break;
                }
            }
        } while (--count != 0);
    }
}

/*
 * Creates a container unit for unit_id and gives it an item: a rare item when the
 * rare roll succeeds and one is still unplaced, otherwise an item chosen by weight
 * from the container's item box. Returns the unit, or 0 when no position is found.
 */
int x1_CreateContainer(int identifier, int unit_id) {
    MapUnitRecordDrillView *unit;
    DrillItemBox *table;
    u16 roll;
    int base;
    int weight;
    int tries;
    int slot;
    int pick;
    int item;

    unit = x1_Unit_CreateUwamono(identifier, unit_id);
    if (unit == 0) {
        return 0;
    }
    unit->serial = unit_id;
    x1_SetContainerParam(unit);
    if (x1_CalcPosContainer(unit) == 0) {
        unit->update = 0;
        unit->serial = -1;
        return 0;
    }
    if ((u16)(unit->serial - DRILL_RARE_CONTAINER_FIRST) < DRILL_RARE_CONTAINER_COUNT && (x1_xglSRand() & 0xF) == 0) {
        tries = 0;
        slot = x1_xglSRand() % 5U;
        do {
            pick = (slot + tries) % DRILL_RARE_ITEM_COUNT;
            tries++;
            slot = pick;
            if (!(*pDrillFlag & (DRILL_FLAG_RARE_PLACED_FIRST << pick))) {
                *pDrillFlag |= DRILL_FLAG_RARE_PLACED_FIRST << pick;
                item = pick + DRILL_RARE_ITEM_FIRST;
                if (x1_xglFlagsGet1(pick + DRILL_RARE_ITEM_FLAG_FIRST) == 0) {
                    x1_SetContainerItem(unit, item);
                    printf(x1_rareItemPlacedFormat, item);
                    return (int)unit;
                }
            }
        } while (tries < DRILL_RARE_ITEM_COUNT);
    }
    table = x1_ItemBoxTbl;
    base = unit->serial - DRILL_CONTAINER_FIRST;
    base = x1_container[base].model.itemBase;
    weight = table[base].weight;
    roll = x1_xglSRand() % 100U;
    if (roll < weight) {
        x1_SetContainerItem(unit, base);
    } else {
        base++;
        weight += table[base].weight;
        if (roll < weight) {
            x1_SetContainerItem(unit, base);
        }
    }
    return (int)unit;
}

/* Clears the update hook and serial of the container units and of the hidden units. */
void x1_DrillClearContainer(void) {
    int i;

    for (i = 0; i < MAP_UNIT_COUNT; i++) {
        DrillMapUnit *unit = &x1_MapUnit[i];

        if ((u16)(unit->serial - DRILL_CONTAINER_FIRST) < DRILL_CONTAINER_COUNT) {
            unit->serial = -1;
        } else if ((unit->flags & MAP_UNIT_HIDDEN) != 0) {
            unit->serial = -1;
        } else {
            continue;
        }
        unit->update = 0;
    }
}

/* Sets the container's type, model, size and update hook from its serial's table entry. */
void x1_SetContainerParam(MapUnitRecordDrillView *unit) {
    DrillContainerInfo *info = &unit->info;
    int index;

    unit->flags = (unit->flags & ~MAP_UNIT_NO_DRAW) | DRILL_UNIT_CONTAINER;
    if (info->extraId == -1) {
        info->extraId = 0;
    }
    info->active = 1;
    index = unit->serial - DRILL_CONTAINER_FIRST;
    info->containerType = x1_container[index].type;
    info->hitMode = x1_container[index].model.hitMode;
    unit->size = x1_container[index].size;
    if (info->modelId == -1) {
        info->modelId = x1_container[index].model.modelId;
    }
    x1_CreateUwamonoCommon(unit);
    unit->update = x1_MAP_updateUnitTrap;
    unit->matrixRef = unit->matrix;
    if (info->containerSerial == -1) {
        info->containerSerial = unit->serial;
    }
}

/* Creates a special item unit that holds value, and hides the container. */
void x1_SetContainerItem(MapUnitRecordDrillView *x1_container, int value) {
    DrillItemUnit *item;

    item = x1_Unit_CreateUwamono(-1, UWAMONO_ID_SPECIAL_FIRST);
    if (item != 0) {
        DrillItemInfo *info = &item->info;

        info->value = value;
        info->state = 5;
        x1_InitItemSymbol(item);
        x1_container->info.spawnedItemKind = item->itemKind;
        x1_SetHideObject(x1_container);
    }
}

/*
 * Picks a random position for the container that does not overlap other units,
 * stacking it on top of a unit when needed. Returns 1 when a free spot is found,
 * otherwise 0.
 */
int x1_CalcPosContainer(MapUnitRecordDrillView *unit) {
    DrillContainerInfo *info = &unit->info;
    float radius;
    float distance;
    int hit;
    int tries;

    tries = 0;
    unit->rotationX = 0.0f;
    unit->rotationY = x1_xglFRand();
    unit->rotationZ = 0.0f;
    do {
        unit->position.x = -1.5f;
        unit->position.y = 0.01f;
        unit->position.z = -23.3f;
        unit->position.x += (x1_xglSRand() % 500U) / 100.0f;
        unit->position.z += (x1_xglSRand() % 1100U) / 100.0f;
        x1_xglMatrixStackUnit();
        x1_xglMatrixStackTrans(&unit->position.x);
        x1_xglMatrixStackRotX(unit->rotationX);
        x1_xglMatrixStackRotY(unit->rotationY);
        x1_xglMatrixStackRotZ(unit->rotationZ);
        x1_xglMatrixStackSave(unit->matrix);
        radius = unit->size.x;
        if (info->containerType == 2) {
            radius *= 1.5f;
        }
        hit = x1_HitCheckContainerPosSize(&unit->position, unit->slot, radius);
        if (hit == -1) {
            return 1;
        }
        distance = x1_CheckDist2D(&unit->position, &x1_MapUnit[hit].position);
        if (distance < x1_MapUnit[hit].size[0] - radius) {
            unit->position.y = x1_MapUnit[hit].position.y + x1_MapUnit[hit].size[1];
            hit = x1_HitCheckContainerPosSize(&unit->position, unit->slot, radius);
            if (hit == -1) {
                return 1;
            }
            distance = x1_CheckDist2D(&unit->position, &x1_MapUnit[hit].position);
            if (distance < x1_MapUnit[hit].size[0] - radius) {
                unit->position.y = x1_MapUnit[hit].position.y + x1_MapUnit[hit].size[1];
                if (x1_HitCheckContainerPosSize(&unit->position, unit->slot, radius) == -1) {
                    return 1;
                }
            }
        }
        tries++;
    } while (tries < DRILL_PLACE_TRIES);
    return 0;
}

/*
 * Per-frame update of the drill: runs the handler of its current phase, draws the
 * timer, copies its position into the part matrices and handles the game's requests.
 */
void x1_MAP_updateUnitDrill(Drill *drill) {
    DrillSave *save = &drill->save;
    DrillMatrix *matrix;
    DrillMatrix *part;
    DrillCamera *camera;
    char text[64];
    u32 flags;
    int seconds;
    int length;

    switch (drill->phase) {
    case DRILL_PHASE_POWER_OFF: x1_DrillPowerOffFunc(drill); break;
    case DRILL_PHASE_STANDBY: x1_DrillStandbyFunc(drill); break;
    case DRILL_PHASE_Z_MOVE: x1_DrillZMoveFunc(drill); break;
    case DRILL_PHASE_Z_STOP: x1_DrillZStopFunc(drill); break;
    case DRILL_PHASE_X_MOVE: x1_DrillXMoveFunc(drill); break;
    case DRILL_PHASE_CRASH: x1_DrillCrashFunc(drill); break;
    case DRILL_PHASE_RETURN: x1_DrillReturnFunc(drill); break;
    }

    /* Draws the timer while the drill is active: elapsed time when counting up, otherwise time left. */
    if (drill->phase != DRILL_PHASE_POWER_OFF) {
        memset(text, 0, sizeof(text));
        flags = save->flags;
        if ((flags & DRILL_FLAG_TIMER_SHOWN) != 0) {
            if ((flags & DRILL_FLAG_COUNT_UP) != 0) {
                seconds = (int)((float)save->frameCount / DRILL_FRAMES_PER_SECOND);
                seconds = seconds < DRILL_TIME_DISPLAY_LIMIT ? seconds : DRILL_TIME_DISPLAY_LIMIT - 1;
                length = x1_HexToStr(seconds, text);
                x1_xglFontPrint(336, 24, DRILL_TEXT_OT, x1_elapsedTimeText);
                x1_xglFontPrint(472 - length * 10, 24, DRILL_TEXT_OT, text);
                x1_xglFontPrintDirectOT(DRILL_TEXT_OT, x1_drillTextControl);
            } else {
                seconds = (int)((float)(save->frameLimit - save->frameCount) / DRILL_FRAMES_PER_SECOND);
                seconds = seconds < DRILL_TIME_DISPLAY_LIMIT ? seconds : DRILL_TIME_DISPLAY_LIMIT - 1;
                if (seconds <= 0) {
                    if (!(flags & DRILL_FLAG_TIME_OVER)) {
                        x1_CallMethod(x1_drillTimeoverMethodName);
                        save->flags |= DRILL_FLAG_TIME_OVER;
                        if (drill->phase != DRILL_PHASE_CRASH) {
                            SchedulerState *effect;

                            drill->phase = DRILL_PHASE_RETURN;
                            effect = drill->effect3;
                            effect->display = 0;
                            effect = save->effect1;
                            effect->display = 0;
                        }
                    }
                    seconds = 0;
                }
                length = x1_HexToStr(seconds, text);
                x1_xglFontPrint(328, 24, DRILL_TEXT_OT, x1_timeRemainingText);
                x1_xglFontPrint(480 - length * 10, 24, DRILL_TEXT_OT, text);
                x1_xglFontPrintDirectOT(DRILL_TEXT_OT, x1_drillTextControl);
            }
        }
        if (save->command != DRILL_COMMAND_STOP) {
            save->frameCount++;
        }
    }

    /* Copies the drill position into its matrix and into the part matrices. */
    matrix = drill->matrix;
    matrix->m[3][0] = drill->position.x;
    matrix->m[3][1] = drill->position.y;
    part = &DRILL_SCENE_MATRIX(save->partIndexA);
    part->m[3][2] = matrix->m[3][2] = drill->position.z;
    part = &DRILL_SCENE_MATRIX(save->partIndexB);
    part->m[3][0] = matrix->m[3][0];
    part->m[3][2] = matrix->m[3][2];
    if (save->partIndexC != -1) {
        DrillMatrix *copy = &DRILL_SCENE_MATRIX(save->partIndexC);

        *copy = *matrix;
    }
    if (save->partIndexD != -1) {
        DrillMatrix *copy = &DRILL_SCENE_MATRIX(save->partIndexD);

        *copy = *matrix;
    }

    /* Handles the game's requests: clear the containers, reset the run, or end the run. */
    if (save->clearRequest != 0) {
        x1_DrillClearContainer();
        save->clearRequest = 0;
    } else if (save->resetRequest != 0) {
        x1_DrillResetFlag(drill);
        x1_SetContainer(save->containerCount);
        save->resetRequest = 0;
    } else if (save->command == DRILL_COMMAND_END) {
        camera = x1_xglStudioGetActiveCamera();
        x1_GameLoopState.flags |= DRILL_GAME_ENDED;
        camera->state = 4;
        x1_GameLoopState.flags &= ~DRILL_GAME_RUNNING;
        drill->phase = DRILL_PHASE_POWER_OFF;
        save->hit = 0;
        save->command = 0;
    }
}

/* Parks the drill at its home position and resets the run state. A set hit flag starts a new run. */
void x1_DrillPowerOffFunc(Drill *drill) {
    DrillSave *save = &drill->save;
    Actor *x1_actor = x1_GameLoopState.playerActor;
    DrillCamera *camera;
    float initialAngle;
    SchedulerState *effect;
    signed char hit;

    x1_xglFontDebugPrintf(8, 16, x1_drillPowerOffText);
    drill->position.x = DRILL_HOME_X;
    drill->position.y = DRILL_HOME_Y;
    drill->position.z = DRILL_HOME_Z;
    save->returnCount = 0;
    save->startState = 0;
    save->hitCount = 0;
    save->command = 0;
    camera = x1_xglStudioGetActiveCamera();
    initialAngle = save->initialCameraAngle;
    save->cameraPreset = 0;
    camera->angles.baseAngle = initialAngle;
    x1_xglSoundEffectStopID(DRILL_SE_Z_MOVE, 0);
    x1_xglSoundEffectStopID(DRILL_SE_X_MOVE, 0);
    hit = save->hit;
    if (hit == 1) {
        drill->phase = hit;
        x1_GameLoopState.flags |= DRILL_GAME_RUNNING;
        x1_ACT_setMotion2(x1_actor, 0, 9);
        x1_DrillResetCameraPos(drill, camera);
        save->returnCount = hit;
        save->frameCount = 0;
        x1_GameLoopState.flags &= ~DRILL_GAME_ENDED;
        save->flags &= ~DRILL_FLAG_TIME_OVER;
    }
    effect = drill->effect2;
    effect->display = 0;
    effect = save->effect1;
    effect->display = 0;
}

/*
 * Waits for input: the pad moves the camera and cycles its presets, square starts
 * the Z move and cross requests a stop when enough time is left.
 */
void x1_DrillStandbyFunc(Drill *drill) {
    DrillSave *save = &drill->save;
    DrillCamera *camera = x1_xglStudioGetActiveCamera();

    if (save->command == DRILL_COMMAND_STOP) {
        save->cameraPreset = 1;
        x1_xglFontDebugPrintf(8, 16, x1_drillStopText);
        x1_DrillResetCameraPos(drill, camera);
        return;
    } else if (save->command == DRILL_COMMAND_END) {
        x1_GameLoopState.flags |= DRILL_GAME_ENDED;
        camera->state = 4;
        x1_GameLoopState.flags &= ~DRILL_GAME_RUNNING;
        drill->phase = DRILL_PHASE_POWER_OFF;
        save->hit = 0;
        save->command = 0;
    } else {
        x1_xglFontDebugPrintf(8, 16, x1_drillStandbyText);
        if (save->flags >= 0) {
            x1_DrillCameraControlFunc(drill, camera);
            drill->crashTimer = 0;
            drill->bounceCount = 0;
            if ((x1_PadData.half_2a & PAD_R2) != 0) {
                x1_DrillResetCameraPos(drill, camera);
                save->cameraPreset++;
                save->cameraPreset %= DRILL_CAMERA_PRESET_COUNT;
            }
            if ((x1_PadData.half_2a & PAD_SQUARE) != 0) {
                camera->angles.shakeVelocityX = 0.0f;
                camera->angles.shakeVelocityY = 0.0f;
                camera->angles.shakeVelocityZ = 0.0f;
                camera->angles.shakeOffsetX = 0.0f;
                camera->angles.shakeOffsetY = 0.0f;
                camera->angles.shakeOffsetZ = 0.0f;
                drill->phase = DRILL_PHASE_Z_MOVE;
                x1_xglSoundEffectNormalID(DRILL_SE_Z_MOVE, 0);
                return;
            }
            if ((x1_PadData.half_2a & PAD_CROSS) != 0 &&
                ((save->flags & DRILL_FLAG_TIMER_SHOWN) == 0 ||
                 save->frameLimit - save->frameCount >= DRILL_STOP_MIN_FRAMES) &&
                save->command != DRILL_COMMAND_END) {
                save->command = DRILL_COMMAND_STOP;
                x1_CallMethod(x1_drillStopMethodName);
            }
        }
    }
}

/* Moves the drill back along Z while square is held, up to the Z limit, then stops it. */
void x1_DrillZMoveFunc(Drill *drill) {
    DrillSave *save = &drill->save;
    SchedulerState *effect;

    x1_xglFontDebugPrintf(8, 16, x1_drillZMoveText);
    x1_Vibration_Set_Strong(128, 128, 2);
    save->cameraPreset = 1;

    if ((x1_PadData.half_28 & PAD_SQUARE) != 0) {
        drill->position.z -= save->zSpeed;
    } else {
        drill->phase = DRILL_PHASE_Z_STOP;
        x1_xglSoundEffectStopID(DRILL_SE_Z_MOVE, 0);
        x1_xglSoundEffectNormalID(DRILL_SE_Z_STOP, 0);
    }

    if (drill->position.z < DRILL_Z_LIMIT) {
        drill->position.z = DRILL_Z_LIMIT;
        drill->phase = DRILL_PHASE_Z_STOP;
        x1_xglSoundEffectStopID(DRILL_SE_Z_MOVE, 0);
        x1_xglSoundEffectNormalID(DRILL_SE_Z_STOP, 0);
    }

    effect = drill->effect2;
    x1_sefRewindEffectCf(effect);
    effect->display = 1;
    effect->position.z = drill->position.z;

    effect = save->effect1;
    x1_sefRewindEffectCf(effect);
    effect->display = 1;
    effect->position.x = -4.0f;
    effect->position.y = 1.5f;
    effect->position.z = drill->position.z + 0.5f;
}

/* Lets the camera be adjusted while the drill is stopped on Z. Square starts the X move. */
void x1_DrillZStopFunc(Drill *drill) {
    DrillSave *save = &drill->save;
    DrillCamera *camera;
    SchedulerState *effect;

    x1_xglFontDebugPrintf(8, 16, x1_drillZStandbyText);
    camera = x1_xglStudioGetActiveCamera();
    x1_DrillCameraControlFunc(drill, camera);

    if ((x1_PadData.half_2a & PAD_R2) != 0) {
        x1_DrillResetCameraPos(drill, camera);
        save->cameraPreset++;
        save->cameraPreset %= DRILL_CAMERA_PRESET_COUNT;
    }

    if ((x1_PadData.half_2a & PAD_SQUARE) != 0) {
        camera->angles.shakeVelocityX = 0.0f;
        camera->angles.shakeVelocityY = 0.0f;
        camera->angles.shakeVelocityZ = 0.0f;
        camera->angles.shakeOffsetX = 0.0f;
        camera->angles.shakeOffsetY = 0.0f;
        camera->angles.shakeOffsetZ = 0.0f;
        camera->state = 0;
        drill->phase = DRILL_PHASE_X_MOVE;
        x1_xglSoundEffectNormalID(DRILL_SE_X_MOVE, 0);
    }

    effect = drill->effect2;
    effect->display = 0;
    effect = save->effect1;
    effect->display = 0;
}

/*
 * Moves the drill along X while square is held or it is left of -1.9. Otherwise,
 * and at the far X limit, it starts the crash.
 */
void x1_DrillXMoveFunc(Drill *drill) {
    DrillSave *save = &drill->save;
    DrillCamera *camera;
    SchedulerState *effect;

    camera = x1_xglStudioGetActiveCamera();
    x1_xglFontDebugPrintf(8, 16, x1_drillXMoveText);
    x1_Vibration_Set_Strong(128, 128, 2);

    if ((x1_PadData.half_28 & PAD_SQUARE) != 0) {
        drill->position.x += save->xSpeed;
    } else if (drill->position.x < -1.9000001f) {
        drill->position.x += save->xSpeed;
    } else {
        drill->phase = DRILL_PHASE_CRASH;

        effect = x1_sefCreateEffectCf(1594, 0, 0);
        effect->position = drill->position;
        effect->flags &= ~0x10;
        effect->position.y = 0.0f;

        effect = x1_sefCreateEffectCf(1657, 0, 0);
        effect->flags &= ~0x400;
        effect->casterUnit = (MapUnitRecord *)drill;

        drill->cameraYaw = camera->angles.yaw;
        drill->cameraPitch = camera->angles.pitch;

        x1_xglSoundEffectStopID(DRILL_SE_X_MOVE, 0);
        x1_xglSoundEffectNormalID(DRILL_SE_CRASH, 0);
        return;
    }

    if (drill->position.x > DRILL_X_LIMIT) {
        drill->position.x = DRILL_X_LIMIT;
        drill->phase = DRILL_PHASE_CRASH;

        effect = x1_sefCreateEffectCf(1594, 0, 0);
        effect->position = drill->position;
        effect->flags &= ~0x10;
        effect->position.y = 0.0f;

        effect = x1_sefCreateEffectCf(1657, 0, 0);
        effect->flags &= ~0x400;
        effect->casterUnit = (MapUnitRecord *)drill;

        drill->cameraYaw = camera->angles.yaw;
        drill->cameraPitch = camera->angles.pitch;

        x1_xglSoundEffectStopID(DRILL_SE_X_MOVE, 0);
        x1_xglSoundEffectNormalID(DRILL_SE_CRASH, 0);
    }

    effect = drill->effect3;
    x1_sefRewindEffectCf(effect);
    effect->display = 1;
    effect->position.x = drill->position.x;
    effect->position.z = drill->position.z;

    effect = save->effect1;
    x1_sefRewindEffectCf(effect);
    effect->display = 1;
    effect->position.x = drill->position.x;
    effect->position.y = 6.0f;
    effect->position.z = drill->position.z;
}

/*
 * Spins the drill after a crash, then bounces it down until the bounce count is
 * reached. The camera is then restored and the drill returns.
 */
void x1_DrillCrashFunc(Drill *drill) {
    DrillSave *save = &drill->save;
    DrillCamera *camera;
    SchedulerState *effect;

    effect = drill->effect3;
    effect->display = 0;
    effect = save->effect1;
    effect->display = 0;
    camera = x1_xglStudioGetActiveCamera();
    x1_xglFontDebugPrintf(8, 16, x1_drillCrashFormat, save->hitCount);

    drill->crashTimer++;
    drill->rotationY += drill->crashTimer * 0.1f;
    drill->rotationX = 0.0f;
    drill->rotationZ = 0.0f;
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackRotY(drill->rotationY);
    x1_xglMatrixStackSave(drill->matrix->m);

    camera->angles.positionX = drill->position.x + 4.0f;
    camera->angles.positionY = drill->position.y + 5.0f;
    camera->angles.positionZ = drill->position.z - 4.0f;
    camera->angles.yaw = -0.78539819f;
    camera->angles.pitch = 2.3561945f;
    camera->angles.roll = 0.0f;

    if (drill->crashTimer >= DRILL_CRASH_SPIN_FRAMES) {
        drill->crashTimer = DRILL_CRASH_SPIN_FRAMES;
        drill->position.y -= save->fallSpeed;
        x1_DrillHitCheck(drill);
        if (drill->position.y < 0.0f) {
            if (drill->bounceCount == 0) {
                x1_sefCreateEffectCf(1721, &drill->position, 0);
            }
            drill->bounceCount++;
            drill->position.y = 0.0f;
            if (drill->bounceCount >= DRILL_CRASH_BOUNCES) {
                camera->angles.yaw = drill->cameraYaw;
                camera->angles.pitch = drill->cameraPitch;
                x1_DrillCalcCameraPos(camera);
                drill->phase = DRILL_PHASE_RETURN;
            }
        }
    }
}

/*
 * Returns the drill to its home position: spins down after a crash, then rises,
 * slides back along X and returns along Z.
 */
void x1_DrillReturnFunc(Drill *drill) {
    DrillSave *save = &drill->save;
    SchedulerState *effect;
    DrillCamera *camera;

    x1_xglFontDebugPrintf(8, 16, x1_drillReturnText);
    if (drill->crashTimer > 0) {
        drill->crashTimer--;
        drill->rotationY += drill->crashTimer * 0.1f;
        drill->rotationX = 0.0f;
        drill->rotationZ = 0.0f;
        x1_xglMatrixStackUnit();
        x1_xglMatrixStackRotY(drill->rotationY);
        x1_xglMatrixStackSave(drill->matrix->m);
        x1_DrillHitCheck(drill);
        return;
    }

    if (drill->position.y < DRILL_HOME_Y) {
        drill->position.y += save->riseSpeed;
        if (drill->position.y >= DRILL_HOME_Y) {
            drill->position.y = DRILL_HOME_Y;
            x1_xglSoundEffectNormalID(DRILL_SE_X_MOVE, 0);
        }
        return;
    }

    drill->position.y = DRILL_HOME_Y;
    if (drill->position.x > DRILL_HOME_X) {
        drill->position.x -= save->xReturnSpeed;
        if (drill->position.x <= DRILL_HOME_X) {
            drill->position.x = DRILL_HOME_X;
            x1_xglSoundEffectStopID(DRILL_SE_X_MOVE, 0);
            x1_xglSoundEffectNormalID(DRILL_SE_Z_MOVE, 0);
        }
        effect = drill->effect3;
        x1_sefRewindEffectCf(effect);
        effect->display = 1;
        effect->position.x = drill->position.x;
        effect->position.z = drill->position.z;
        effect = save->effect1;
        x1_sefRewindEffectCf(effect);
        effect->display = 1;
        effect->position.x = drill->position.x;
        effect->position.y = 6.0f;
        effect->position.z = drill->position.z;
        return;
    }

    drill->position.x = DRILL_HOME_X;
    effect = drill->effect3;
    effect->display = 0;
    if (drill->position.z < DRILL_HOME_Z) {
        drill->position.z += save->zReturnSpeed;
        if (drill->position.z >= DRILL_HOME_Z) {
            drill->position.z = DRILL_HOME_Z;
            x1_xglSoundEffectStopID(DRILL_SE_Z_MOVE, 0);
            x1_xglSoundEffectNormalID(DRILL_SE_Z_STOP, 0);
        }
        effect = drill->effect2;
        x1_sefRewindEffectCf(effect);
        effect->display = 1;
        effect->position.z = drill->position.z;
        effect = save->effect1;
        effect->position.x = -4.0f;
        effect->position.y = 1.5f;
        effect->position.z = drill->position.z - 0.5f;
        return;
    }

    drill->phase = DRILL_PHASE_STANDBY;
    drill->position.z = DRILL_HOME_Z;
    effect = drill->effect2;
    effect->display = 0;
    effect = save->effect1;
    effect->display = 0;
    save->returnCount++;
    if (save->returnLimit == -1) {
        x1_xglSoundEffectStopID(DRILL_SE_Z_MOVE, 0);
        x1_xglSoundEffectStopID(DRILL_SE_X_MOVE, 0);
        x1_CallMethod(x1_drillStandbyMethodName);
        return;
    }
    if (save->returnLimit < save->returnCount) {
        camera = x1_xglStudioGetActiveCamera();
        camera->state = 4;
        x1_GameLoopState.flags &= ~DRILL_GAME_RUNNING;
        drill->phase = DRILL_PHASE_POWER_OFF;
        x1_GameLoopState.flags |= DRILL_GAME_ENDED;
        save->hit = 0;
        x1_xglSoundEffectStopID(DRILL_SE_Z_MOVE, 0);
        x1_xglSoundEffectStopID(DRILL_SE_X_MOVE, 0);
        x1_CallMethod(x1_drillEndMethodName);
    } else {
        x1_xglSoundEffectStopID(DRILL_SE_Z_MOVE, 0);
        x1_xglSoundEffectStopID(DRILL_SE_X_MOVE, 0);
        x1_CallMethod(x1_drillStandbyMethodName);
    }
}

/*
 * Clears the camera shake, applies the pad's pitch and yaw input within their limits,
 * and recalculates the camera position.
 */
void x1_DrillCameraControlFunc(Drill *drill, DrillCamera *camera) {
    DrillSave *save;
    DrillCameraAngles *angles = &camera->angles;

    x1_xglFontDebugPrintf(8, 32, x1_cameraControlText);
    save = &drill->save;

    camera->state = 0;
    angles->shakeOffsetStepX = 0.0f;
    angles->shakeOffsetStepY = 0.0f;
    angles->shakeOffsetStepZ = 0.0f;
    angles->shakeVelocityStepX = 0.0f;
    angles->shakeVelocityStepY = 0.0f;
    angles->shakeVelocityStepZ = 0.0f;
    angles->shakeOffsetX = 0.0f;
    angles->shakeOffsetY = 0.0f;
    angles->shakeOffsetZ = 0.0f;
    angles->shakeVelocityX = 0.0f;
    angles->shakeVelocityY = 0.0f;
    angles->shakeVelocityZ = 0.0f;

    if (x1_PadData.pitchStick < 0) {
        angles->pitch += (x1_PadData.pitchStick + x1_PadData.pitchDeadZone) * 0.00052359881f;
    }
    if (x1_PadData.pitchStick > 0) {
        angles->pitch += (x1_PadData.pitchStick - x1_PadData.pitchDeadZone) * 0.00052359881f;
    }

    if (x1_PadData.yawStick < 0) {
        angles->yaw += (x1_PadData.yawStick + x1_PadData.yawDeadZone) * 0.00030000001f;
    }
    if (x1_PadData.yawStick > 0) {
        angles->yaw += (x1_PadData.yawStick - x1_PadData.yawDeadZone) * 0.00030000001f;
    }

    if (angles->yaw > -0.20943953f) {
        angles->yaw = -0.20943953f;
    }
    if (angles->yaw < -1.5707964f) {
        angles->yaw = -1.5707964f;
    }

    if (save->kind == 0) {
        if (angles->pitch < 0.0f) {
            angles->pitch = 0.0f;
        }
        if (angles->pitch > 1.5707964f) {
            angles->pitch = 1.5707964f;
        }
    }

    x1_DrillCalcCameraPos(camera);
}

/* Computes the camera position from its yaw and pitch angles. */
void x1_DrillCalcCameraPos(DrillCamera *camera) {
    DrillCameraAngles *angles = &camera->angles;
    float radius;

    /*
     * 0.7f alone folds to 0x3f333333 under this compiler; the original
     * constant is 0x3f333334, so the literal is spelled with the extra
     * digit that rounds to that exact bit pattern.
     */
    camera->angles.positionX = 0.70000005f;
    camera->angles.positionY = 0.5f;
    camera->angles.positionZ = -17.9f;

    camera->angles.positionY -= x1_xglSin(angles->yaw) * 20.0f;
    radius = x1_xglCos(angles->yaw) * 15.0f;
    camera->angles.positionX += radius * x1_xglSin(angles->pitch);
    camera->angles.positionZ += radius * x1_xglCos(angles->pitch);
    camera->angles.positionX -= 1.2f;
}

/* Resets the camera angles to the preset selected by cameraPreset, then recalculates its position. */
void x1_DrillResetCameraPos(Drill *drill, DrillCamera *camera) {
    camera->state = 0;
    if (drill->save.cameraPreset == 0) {
        camera->angles.yaw = -0.20943953f;
        camera->angles.pitch = 1.5707964f;
        camera->angles.roll = 0.0f;
        x1_DrillCalcCameraPos(camera);
    } else {
        if (drill->save.cameraPreset == 1) {
            camera->angles.pitch = 0.0f;
            camera->angles.yaw = -0.20943953f;
            camera->angles.roll = 0.0f;
            x1_DrillCalcCameraPos(camera);
        } else {
            if (drill->save.cameraPreset == 2) {
                camera->angles.pitch = 0.0f;
                camera->angles.yaw = -1.5707964f;
                camera->angles.roll = 0.0f;
                x1_DrillCalcCameraPos(camera);
            }
        }
    }
}

/*
 * Clears the placed rare-item bits and the item event flags, then removes the item
 * units whose drill reset value is in range.
 */
void x1_DrillResetFlag(Drill *drill) {
    DrillSave *save = &drill->save;
    int i;

    save->flags &= ~DRILL_FLAG_RARE_PLACED_MASK;

    for (i = DRILL_ITEM_FIRST; i < DRILL_RARE_ITEM_FIRST; i++) {
        x1_xglFlagsSet1(DRILL_ITEM_FLAG_BASE + i, 0);
    }

    for (i = 0; i < MAP_UNIT_COUNT; i++) {
        DrillMapUnit *unit = &x1_MapUnit[i];

        if (unit->serial == UWAMONO_ID_SPECIAL_FIRST || unit->serial == 0x7009) {
            if ((u32)(unit->info.drill_reset_value - DRILL_ITEM_FIRST) < DRILL_ITEM_RESET_COUNT) {
                unit->serial = -1;
                unit->update = 0;
            }
        }
    }
}

/*
 * Checks the drill's tip against the containers. A hit container is marked and gets
 * the effect of its group; when no container is hit, the enemies are checked.
 */
void x1_DrillHitCheck(Drill *drill) {
    DrillSave *save = &drill->save;
    Vector4 *position = &drill->position;
    int hit;
    DrillMapUnitInfo *x1_container;

    hit = x1_HitCheckContainerPosSize(position, drill->slot, save->hitRadius);
    if (hit != -1) {
        x1_container = &x1_MapUnit[hit].info;
        x1_container->hit = 1;
        save->hitCount++;
        if ((u16)(x1_MapUnit[hit].serial - DRILL_CONTAINER_FIRST) < DRILL_CONTAINER_GROUP0_COUNT) {
            x1_sefCreateEffectCf(1752, 0, 0);
        } else if ((u16)(x1_MapUnit[hit].serial - DRILL_CONTAINER_GROUP1_FIRST) < DRILL_CONTAINER_GROUP1_COUNT) {
            x1_sefCreateEffectCf(1753, 0, 0);
        } else if ((u16)(x1_MapUnit[hit].serial - DRILL_CONTAINER_GROUP2_FIRST) < DRILL_CONTAINER_GROUP2_COUNT) {
            x1_sefCreateEffectCf(1754, 0, 0);
        }
    } else {
        x1_HitCheckEnemy(position, save->hitRadius);
    }
}

/*
 * Returns the index of the first active container unit, other than slot and not yet
 * hit, that overlaps the sphere at position, or -1.
 */
int x1_HitCheckContainerPosSize(Vector4 *position, int slot, float radius) {
    DrillMapUnitHitProbe probe;
    int i;
    DrillMapUnitInfo *x1_container;

    probe.position = *position;
    probe.radius = radius;
    for (i = 0; i < MAP_UNIT_COUNT; i++) {
        x1_container = &x1_MapUnit[i].info;
        if (x1_MapUnit[i].serial == -1) {
            continue;
        }
        if (x1_container->hit != 0) {
            continue;
        }
        if (i == slot) {
            continue;
        }
        if (x1_container->containerType == 0) {
            continue;
        }
        if ((x1_MapUnit[i].flags & MAP_UNIT_ACTIVE) == 0) {
            continue;
        }
        if (x1_HitCheckMapUnitPosAt(&probe, &x1_MapUnit[i]) != 0) {
            return i;
        }
    }
    return -1;
}

/*
 * Finds the first visible enemy below position that is within reach of it, hides it,
 * freezes it and calls its broken method. Returns its index, or -1.
 */
int x1_HitCheckEnemy(Vector4 *position, float radius) {
    DrillEnemyWork *work;
    int i;

    for (i = 0; i < DRILL_ACTOR_COUNT; i++) {
        Actor *target = &x1_actor[i];

        work = x1_enepc;

        if (target->inUseId == 0) {
            continue;
        }
        if ((target->flags & DRILL_ACTOR_HIDDEN) != 0) {
            continue;
        }
        if (target->position.y + work[target->number].height < position->y) {
            continue;
        }
        if (target->position.y < position->y) {
            continue;
        }
        if (x1_CheckDist2D(position, &target->position) < radius + target->body_radius) {
            target->flags |= DRILL_ACTOR_HIDDEN;
            x1_sefCreateEffectCf(635, &target->position, 0);
            x1_xglSoundEffectNormalID(DRILL_SE_ENEMY_HIT, 0);
            x1_Enemy_Command_Freeze(target, 1);
            x1_CallMethod_I(x1_enemyBrokenMethodName, target->args.methodArg);
            return i;
        }
    }
    return -1;
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_initDrillDebugFormat[32] = "InitDrill D1=%d D2=%d D3=%d\n";

const char x1_setContainerFormat[] = "SetContainer\n";

/* JP: うーくんボールに%dのレアアイテムが入った\n
 * EN: Rare item %d was placed in the U-kun Ball.\n */
const char x1_rareItemPlacedFormat[48] =
    "\244\246\241\274\244\257\244\363\245\334\241\274\245\353\244\313%"
    "d\244\316\245\354\245\242\245\242\245\244\245\306\245\340\244\254\306\376\244\303\244\277\n";

/* Text: {effect 0}{style 3}Elapsed Time{proportional 1} */
const char x1_elapsedTimeText[24] = "\r\000\031\003Elapsed Time\025\002\004\001";

const char x1_drillTimeoverMethodName[16] = "drill_timeover";

/* Text: {effect 0}{style 3}Time Remaining{proportional 1} */
const char x1_timeRemainingText[24] = "\r\000\031\003Time Remaining\025\002\004\001";

const char x1_drillPowerOffText[16] = "DRILL POWEROFF";

const char x1_drillStopText[16] = "DRILL STOP";

const char x1_drillStandbyText[16] = "DRILL STANDBY";

const char x1_drillStopMethodName[16] = "drill_stop";

const char x1_drillZMoveText[] = "DRILL ZMOVE";

const char x1_drillZStandbyText[] = "DRILL ZSTANDBY";

const char x1_drillXMoveText[] = "DRILL XMOVE";

const char x1_drillCrashFormat[] = "DRILL CRASH %2d";

const char x1_drillReturnText[] = "DRILL RETURN";

const char x1_drillStandbyMethodName[] = "drill_stanby";

const char x1_drillEndMethodName[] = "drill_end";

const char x1_cameraControlText[16] = "CAMERA CONTROL";

/* Text: {proportional 0} */
char x1_drillTextControl[8] = "\025\002\004";

char x1_enemyBrokenMethodName[8] = "broken";

short x1_Times = 0;

short x1_NowTester = 0;
