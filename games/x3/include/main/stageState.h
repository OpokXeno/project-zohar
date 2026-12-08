/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_STAGESTATE_H
#define INCLUDE_MAIN_STAGESTATE_H

/* The game state block of the current place (gGameStateBlock, 0x0055CC00) and the views of it shared with other files.
 */

#include "shared.h"
#include "main/sceneResourceList.h"
#include "main/xenoActor.h"

/* Header of the scene data (entry 0 of the 0xCF080000 archive): record counts and offsets of two record tables. */
typedef struct SceneData {
    u8 unmodeled_00[0x34];
    int recordCount;
    u8 unmodeled_38[0x30];
    int matrixTableOffset; /* +0x68: in the sub scene header, the offset of the part matrices (the doors and the
                              breakable parts read them) */
    int recordTableOffset;
    u8 unmodeled_70[0x60];
    int subSceneOffset;
} SceneData;

typedef struct VecEntry {
    f32 x;
    f32 y;
    f32 z;
    s16 value;
    u16 id;
} VecEntry;

/* One floor light ratio slot: the key of a floor light colour and the three weights it adds to light colour 0, light
 * colour 1 and the ambient colour. */
typedef struct PointSlot {
    int key;
    f32 x;
    f32 y;
    f32 z;
} PointSlot;

/* One jump point (an exit of the place): position (w = the direction markerPositionGet returns), id (-1 = free), the
 * place it leads to and the entry number in that place (0x20 bytes). */
typedef struct JumpPoint {
    f32 x;
    f32 y;
    f32 z;
    f32 w;
    s16 id;
    s16 destinationPlace;
    s16 destinationEntry;
    u8 unmodeled_16[0xA];
} JumpPoint;

#define JUMP_POINT_COUNT 16
#define FOOT_EFFECT_COUNT 100

/* The record of the current place (maps-and-collision.md, The game state block); the comments give the real use of the
 * fields whose names say otherwise. The offsets are the original's. The original reached four parts of it through
 * labels of their own (gGameStatePendingValueWord at pendingValue, gGameStatePendingRecordLists at pendingRecord,
 * gSlotLoadTokens at slotIds, gJumpPoints at jumpPoints, gEffectWordTable at footEffects): the port uses the members.
 * The block holds pointers after +0x830 and grows on a 64-bit host. Nothing saves it. */
typedef struct GameStateBlock {
    int headValue;    /* +0x000: set when a scene starts; nothing reads it */
    s16 pendingValue; /* +0x004: number of the place whose resource list is being read */
    u8 unk_06[0x2];
    SceneResourceList pendingRecord;
    s16 committedValue; /* +0x30C: the place number that was entered */
    u8 unk_30E[0x2];
    SceneResourceList committedRecord;
    int slotIds[2];   /* +0x614: the key held by map slot 0 and map slot 1 */
    int slotFlags[2]; /* +0x61C: 1 when the file of the slot has arrived */
    int currentSlot;  /* +0x624 */
    u8 unmodeled_628[0x630 - 0x628];
    JumpPoint jumpPoints[JUMP_POINT_COUNT]; /* +0x630 */
    XenoActor *stageModel;                  /* +0x830: the map model, an actor */
    f32 gravity;            /* +0x834: really the gravity of the stage (native setGravity), not a camera value */
    f32 gravityParam;       /* +0x838: really the bounce damping given to every new unit (second value of setGravity) */
    f32 unitRange;          /* +0x83C: really the default range (halfScale0) of every new unit, times the game scale */
    f32 unitHeightBand; /* +0x840: really the default height band (halfScale1) of every new unit, times the game scale
                         */
    u8 unmodeled_844[12];
    Vector4 vector850;              /* +0x850: the colour scale of the models, set by setMapColor */
    u8 light[0x180];                /* +0x860: the light set of the map */
    int floorLightId;               /* +0x9E0: the keep id of the floor light mesh (native setFloorLightID) */
    PointSlot floorLightRatios[16]; /* +0x9E4: the floor light ratio slots */
    int footEffects[FOOT_EFFECT_COUNT]; /* +0xAE4: the foot effect table, read by wordTableGet */
    f32 shadowStrength;             /* +0xC74: really the shadow strength of the place (0.2), nothing fades with it */
    SceneData *sceneData;           /* +0xC78: archive entry 0 */
    void *extraData;                /* +0xC7C: archive entry 1 */
    void *collisionData;            /* +0xC80: archive entry 2, the collision block */
    struct MapFixupEntry *markerTable; /* +0xC84: entry 0 of group 0x300, as the collision code keeps it */
    VecEntry *markerEntries;        /* +0xC88: its first row */
    int sceneRecordCount;
    u8 *sceneRecords;
    int subSceneRecordCount;
    u8 *subSceneRecords;
    SceneData *subSceneData;
    u8 partFlags[0x100];  /* +0xCA0: one flag byte per part of the map model */
    f32 partWeights[256]; /* +0xDA0: one weight per part */
} GameStateBlock;

/* Returns the game state block. Some files that do not include this header declare it returning their own views of
 * the block: those views are wrong on a 64-bit host past +0x830 and must use this type. */
GameStateBlock *x3_stateBlockGet(void);
void x3_stateBlockClear(void);
void x3_stateBlockSetHead(s32 newHeadValue);
void x3_stateBlockCommit(void);
void x3_stateBlockReset(void);
int x3_gameIdFileLoad(s16 id, s32 isPositive);
s32 x3_sceneSlotLoadRequest(s32 key, s32 slot, s32 channel);
s32 x3_slotLoadedId(s32 slotIndex);
void x3_sceneSlotIdsClear(s32 slotIndex);
s32 x3_slotZeroLoadDecode(void);
int x3_stageSetup(void);
f32 x3_markerPositionGet(DoublewordVector4 *outPosition, s16 id);
void x3_jumpPointsClear(void);
s32 x3_jumpPointAdd(s16 id, s16 destinationPlace, s16 destinationEntry, const Vector4 *offset);
JumpPoint *x3_jumpPointFind(s16 id);
JumpPoint *x3_jumpPointNearest(const Vector4 *position);
f32 x3_actorFacingError(XenoActor *actor, const Vector4 *point);
s32 x3_memoryBanksReserve(s32 memoryBankMask);
void x3_memoryBanksReset(s32 memoryBankMask);
void x3_studioCameraInit(void);
void x3_studioMainCameraSetup(void);

/* Sets the alpha of part `partIndex` of the map model: clears bit 0 of its part flag and stores `weight` (0..1, 0.99
 * and above = opaque) as its alpha byte. */
int x3_stagePartAlphaSet(s32 partIndex, f32 weight);

#endif /* INCLUDE_MAIN_STAGESTATE_H */
