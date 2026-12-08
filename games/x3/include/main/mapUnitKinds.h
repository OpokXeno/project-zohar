/* header_harvest: hand-maintained (the kind blocks of the map units of main/doorSpawner, locatorTrigger, pickupCreate,
 * pickupHandlers, playerController, playerSpawner, terminalObject, trap, treasureBoxHandlers and treasureBoxSpawn). */
#ifndef INCLUDE_MAIN_MAPUNITKINDS_H
#define INCLUDE_MAIN_MAPUNITKINDS_H

/*
 * The kind blocks of a map unit. The unit table (rg_dispmodel.h) holds 255 units of one record. From +0x150 of the
 * console's record the creator of each kind laid its own block over the rest of the record, and the same offsets meant
 * different things in different kinds. Here the blocks are members of one union, RgDispModel.block, and every reader
 * reaches a value by the name of its member. Nothing depends on an offset: the blocks hold real pointers and are
 * larger than on the console. The offsets in the comments are the console's.
 */

#include "shared.h"
#include "engine/zgs_vec.h"

struct XenoActor;
struct SefEffectObject;
struct RgDispModel;

/* One row of the item table (mapUnitTables.c) that pickupEntryFind searches by its short key: it describes an item
 * pickup or a treasure box. */
typedef struct PickupEntry {
    s16 key;        /* +0x00: compared with the item key of the request */
    u8 flags;       /* +0x02: bit 0 selects the scale 5.0 (an E.S. size item), bit 1 the second box model */
    s8 tableIndex;  /* +0x03: the item category */
    s16 itemNumber; /* +0x04 */
    u16 quantity;   /* +0x06 */
} PickupEntry;

/* The record of a locator trigger (kind 0x1000): its two points, the fan limit and the facing direction, the half
 * height, the button mask and the kind of trigger (0 to 12). The unit's own block is this record. */
typedef struct LocatorRecord {
    AlignedVector4 pointA;  /* +0x00: the y of point A is the height of the trigger */
    AlignedVector4 pointB;  /* +0x10 */
    f32 halfAngleWeight;    /* +0x20: cos(angle / 2) + 1 */
    f32 angle;              /* +0x24: the fan angle */
    f32 sinValue;           /* +0x28: the facing direction (sine) */
    f32 cosValue;           /* +0x2C: the facing direction (cosine) */
    f32 halfHeight;         /* +0x30 */
    s32 buttonMask;         /* +0x34: tested against the repeated buttons of pad 0 */
    s32 triggerKind;        /* +0x38 */
    s32 cleared;            /* +0x3C */
} LocatorRecord;

/* The player (kind 1). The controller state drives the walk motion, the engine sound and the step thumps of an E.S.
 * and the movement vector. */
/* What the slide of an actor reports about the first body it ran into: the body and the hit point in its frame. */
typedef struct SlideProbeHit {
    struct XenoActor *entry;
    f32 localX;
    f32 localZ;
} SlideProbeHit;

typedef struct PlayerKindBlock {
    s32 characterId;                      /* +0x00: the character, the first argument of trapShotTableFind */
    s32 resourceWord;                     /* +0x04: the first word of the character's resource entry */
    s32 mode;                             /* +0x08: the movement mode, the switch value of playerFrameUpdate */
    u16 countdown;                        /* +0x0C: frames until the action ends */
    s16 thumpTimer;                       /* +0x0E: frames until the next step thump of an E.S. */
    struct SefEffectObject *effectObject; /* +0x10: the engine effect of an E.S. */
    f32 fadeLevel;                        /* +0x14: faded toward inputMagnitude by esEngineSoundUpdate */
    f32 moveSpeed;                        /* +0x18: the top speed of the movement vector */
    f32 inputMagnitude;                   /* +0x1C: the stick deflection, 0 when idle */
    f32 previousMagnitude;                /* +0x20: inputMagnitude of the previous frame */
    AlignedVector4 moveVector;            /* +0x30 */
    f32 cameraYaw;                        /* +0x40 */
    f32 previousCameraYaw;                /* +0x44 */
    Matrix4 cameraMatrix;                 /* +0x50: the yaw rotation of the camera */
    s16 requestedMode;                    /* +0x90: the motion mode asked for (0xC when the wait ends, 0 cleared) */
    s16 appliedMode;                      /* +0x92 */
    struct XenoActor *linkedA;            /* +0x94: the first held model */
    struct XenoActor *linkedB;            /* +0x98: the second held model */
    struct XenoActor *linkedNode;         /* +0x9C: the aim marker of a trap */
    AlignedVector4 targetPoint;           /* +0xA0: the point found by playerProbeForwardPoint */
    SlideProbeHit probeBlock;             /* +0xB0: the block passed to actorSlideMove */
    s32 talkEntry;      /* +0xC0: the examine entry of the chosen talk or examine target (bit 0x20000000: none) */
    s32 turnFramesLeft; /* +0xC4: the idle frames counted before the idle motion request */
    AlignedVector4 aimPoint; /* +0xD0: the point the trap is thrown at, w = the result of MMathCalcDir */
} PlayerKindBlock;

/* A person (kind 2): the model key, the motion pack key and the stun effect of a trap. */
typedef struct PersonKindBlock {
    s32 modelKey;                       /* +0x00 */
    s32 motionKey;                      /* +0x04 */
    s32 stunCountdown;                  /* +0x08 */
    struct SefEffectObject *stunEffect; /* +0x0C */
} PersonKindBlock;

/* A cast character or a field enemy (kind 4). */
typedef struct CastCharacterKindBlock {
    s32 sourceId;                           /* +0x00: the encounter code */
    s32 variantId;                          /* +0x04 */
    s32 playingHandle;                      /* +0x08: -1 at the creation */
    s32 resourceA;                          /* +0x0C: the model key */
    s32 resourceB;                          /* +0x10: the field motion pack key */
    s32 resourceC;                          /* +0x14: the battle motion pack key */
    s32 stunCountdown;                      /* +0x18 */
    struct SefEffectObject *stunEffect;     /* +0x1C */
} CastCharacterKindBlock;

/* A breakable object with a model of its own (kind 0x40). */
typedef struct BreakableObjectKindBlock {
    s32 modelKey;     /* +0x00 */
    s32 motionKey;    /* +0x04 */
    s32 shakeClass;   /* +0x08: from the decoded shape record */
    s32 breakEffect;  /* +0x0C: the debris effect number */
    s32 breakVoice;   /* +0x10 */
    s32 countdown;    /* +0x14 */
} BreakableObjectKindBlock;

/* A treasure box (kind 0x200). */
typedef struct TreasureBoxKindBlock {
    u16 flags;                    /* +0x00: 0x10 opened, 0x40 waiting for the opening motion, 0x50 set by treasureBoxOpen */
    s32 handlerIndex;             /* +0x04: the row of the handler table */
    s32 itemKey;                  /* +0x08 */
    const PickupEntry *entry;     /* +0x0C: the row of the item table */
    s32 modelKey;                 /* +0x10: the key of the first box model */
    void *modelPayload;           /* +0x14: the resident payload of the second box model */
    f32 scale;                    /* +0x18 */
    s32 timer;                    /* +0x1C */
} TreasureBoxKindBlock;

/* A child map part (kind 0x20000): one row of the part table of the map and its matrix. */
typedef struct ChildPartKindBlock {
    s32 rowIndex;               /* +0x00 */
    const u8 *tableRow;         /* +0x04: the row of the part table (112 bytes), which starts with the name */
    Matrix4 *sourceMatrix;      /* +0x08 */
    Matrix4 matrix;             /* +0x10 */
} ChildPartKindBlock;

/* A breakable part of the map model (kind 0x10, src/main/breakablePart.c): the part row and its matrix as a child
 * part has them, then the break parameters (setParam selectors 3 to 6 set them). */
typedef struct BreakablePartKindBlock {
    s32 rowIndex;          /* +0x00: the part, its bit in the visibility mask of the map model */
    const u8 *tableRow;    /* +0x04: the row of the part table (112 bytes), which starts with the name */
    Matrix4 *sourceMatrix; /* +0x08 */
    Matrix4 matrix;        /* +0x10 */
    s32 shakeClass;        /* +0x50: from the decoded shape record */
    s32 breakEffect;       /* +0x54: the debris effect number */
    s32 breakVoice;        /* +0x58 */
    s32 countdown;         /* +0x5C: frames until the part breaks */
} BreakablePartKindBlock;

/* An item pickup (kind 0x400). */
typedef struct PickupKindBlock {
    s16 flags;                  /* +0x00: the flags byte of the entry */
    s32 mode;                   /* +0x04: 0 lying, 1 from a box, 2 from a crate, 3 woken */
    s32 itemKey;                /* +0x08: the bit of the pickup bitmap */
    const PickupEntry *entry;   /* +0x0C */
    s32 category;               /* +0x10: 10 is money */
    s32 itemNumber;             /* +0x14 */
    s32 quantity;               /* +0x18 */
    const char *itemName;       /* +0x1C */
    s32 modelClass;             /* +0x20 */
    const char *labelText;      /* +0x24 */
    void *modelPayload;         /* +0x28 */
    f32 scale;                  /* +0x2C: 1 or 5 */
    s32 frameCounter;           /* +0x30 */
    f32 liftStep;               /* +0x34 */
} PickupKindBlock;

/* A trap (kind 0x10000). */
typedef struct TrapKindBlock {
    s32 startDelay;                       /* +0x00: frames before the first effect, counted down by trapStageStart */
    s32 hitCount;                         /* +0x04: remaining hits, counted down by trapStageFuse */
    s32 timer;                            /* +0x08: frames left of the final effect */
    struct SefEffectObject *effectObject; /* +0x0C: the effect started by mapUnitEffectSpawn */
} TrapKindBlock;

/* A save point or terminal (kind 0x8000). */
typedef struct TerminalKindBlock {
    u16 flags;           /* +0x00: bit 0 set while the player is inside the range */
    u32 row;             /* +0x04: the row of gTerminalRingTable and the screen (0 save, 1 U.M.N. scene list, 3 shop) */
    s32 voiceArgument;   /* +0x08: the argument of shopOpenGuarded */
    s32 modelKey;        /* +0x0C */
    s32 waitFrames;      /* +0x10: frames to wait before the screen opens, 75 at the creation */
    f32 scale;           /* +0x14: 1.0 or 5.0 */
    s32 spawnCountdown;  /* +0x18 */
    f32 rate;            /* +0x1C: the spin rate, scaled by 0.95 each frame down to 6 degrees */
} TerminalKindBlock;

/* A door leaf (kind 0x100): one part of the map model with its trigger and motion parameters. */
typedef struct DoorKindBlock {
    s32 tableIndex;         /* +0x00 */
    const char *name;       /* +0x04: the name at the start of the part record */
    Matrix4 *matrix;        /* +0x08: the part matrix in the table of the map */
    Matrix4 localMatrix;    /* +0x10 */
    s32 flags;              /* +0x50: 1 open, 2 no automatic motion, 4 forced, 8 moving, 0x100 and 0x200 trigger masks */
    s32 mode;               /* +0x54: 0 slides along X, 1 turns around Y, 2 slides along Y */
    Vector4 extents;        /* +0x60 */
    f32 triggerRadius;      /* +0x70 */
    f32 angle;              /* +0x74: the amount of the motion */
    s32 rate;               /* +0x78: the frames of the motion */
    s32 voiceA;             /* +0x7C */
    s32 voiceB;             /* +0x80 */
    s32 rateCopy;           /* +0x84 */
    f32 ratio;              /* +0x88 */
} DoorKindBlock;

/* A map part on a map flag (kind 0x2000, an elevator). */
typedef struct MapPartKindBlock {
    s32 tableIndex;         /* +0x00 */
    s32 variant;            /* +0x04 */
    Matrix4 *matrix;        /* +0x08 */
    Matrix4 localMatrix;    /* +0x10 */
} MapPartKindBlock;

/* A script effect (kind 0x4000). */
typedef struct ScriptEffectKindBlock {
    s32 sourceId;                         /* +0x00 */
    s32 variantId;                        /* +0x04 */
    struct SefEffectObject *effectObject; /* +0x08 */
} ScriptEffectKindBlock;

/* The blocks of the kinds above. The room keeps the union as large as the console's record had room for. */
typedef union MapUnitKindBlock {
    PlayerKindBlock player;
    PersonKindBlock person;
    CastCharacterKindBlock castCharacter;
    BreakableObjectKindBlock breakableObject;
    TreasureBoxKindBlock treasureBox;
    ChildPartKindBlock childPart;
    BreakablePartKindBlock breakablePart;
    PickupKindBlock pickup;
    TrapKindBlock trap;
    TerminalKindBlock terminal;
    LocatorRecord locator;
    DoorKindBlock door;
    MapPartKindBlock mapPart;
    ScriptEffectKindBlock scriptEffect;
    AlignedVector4 room[16];
} MapUnitKindBlock;

/* The request of trapCreate: where the trap is set, its start delay and the keep id of the ground mesh it is bound to. */
typedef struct TrapRequest {
    AlignedVector4 position; /* +0x00 */
    s32 startDelay;          /* +0x10 */
    s32 groundId;            /* +0x14 */
} TrapRequest;

s32 x3_trapCreate(TrapRequest *request);

/* The request of pickupCreate (the native setNumber): the index to create the unit at, the mode (0 to 3), the item key
 * and the flag pickupCreate sets to 1 when it made a pickup and to 0 when the item was collected before. */
typedef struct PickupRequest {
    s32 scanFromIndex; /* +0x00 */
    s32 scanMode;      /* +0x04 */
    s32 itemKey;       /* +0x08 */
    s32 found;         /* +0x0C */
} PickupRequest;

s32 x3_pickupCreate(PickupRequest *request);

/* The request of the create natives of a person and a breakable object: the key of the unit and the model key. */
typedef struct ModelSlotRequest {
    s32 key;   /* +0x00 */
    s32 value; /* +0x04 */
} ModelSlotRequest;

s32 x3_personCreate(ModelSlotRequest *request);
s32 x3_breakableObjectCreate(ModelSlotRequest *request);
struct RgDispModel *x3_playerSlotCreate(void);
s32 x3_trapSetStart(float x, float y, float z);
s32 x3_trapShootAim(void);

/* The request of servicePointCreate: the key of the unit, the entry of the model table (0 to 3) and the argument
 * handed to the screen. */
typedef struct PointRequest {
    s32 id;       /* +0x00 */
    s32 index;    /* +0x04 */
    s32 argument; /* +0x08 */
} PointRequest;

s32 x3_servicePointCreate(PointRequest *request);


/* The requests of the create natives of the unit kinds of doorSpawner.c: a part of the map model (door leaf or
 * elevator part), a script effect and a cast character. */
typedef struct TableSlotRequest {
    s32 resourceId; /* +0x00: the key of the unit */
    s32 index;      /* +0x04: the row of the part table */
    s32 variant;    /* +0x08 */
} TableSlotRequest;

typedef struct ScriptEffectRequest {
    s32 id;        /* +0x00: the key of the unit */
    s32 sourceId;  /* +0x04: the key of the unit whose actor the effect follows, or a negative number */
    s32 variantId; /* +0x08: the effect key */
} ScriptEffectRequest;

typedef struct CastCharacterRequest {
    s32 sourceId;       /* +0x00: the encounter code */
    s32 slotResourceId; /* +0x04: the key of the unit */
    s32 variantId;      /* +0x08: the character */
    s32 result;         /* +0x0C: 1 when the unit was made */
} CastCharacterRequest;

s32 x3_doorLeafCreate(TableSlotRequest *request);
s32 x3_elevatorPartCreate(TableSlotRequest *request);
s32 x3_effectSlotCreate(ScriptEffectRequest *request);
s32 x3_castCharacterCreate(CastCharacterRequest *request);

/* The setters of spawnSlotSetters.c: write the vector into the unit and pass it on to the actor, the part matrix, the
 * locator points or the effect of the unit's kind. */
void x3_mapUnitSetPosition(struct RgDispModel *slot, AlignedVector4 *newPosition);
void x3_mapUnitSetRotation(struct RgDispModel *slot, AlignedVector4 *newRotation);
void x3_mapUnitSetScale(struct RgDispModel *slot, AlignedVector4 *newScale);

/* The vector (value, value, value, 1). The three lanes are the constant register's lane plus the scalar, as the
 * coprocessor's add of a broadcast scalar to that register gave them, and w is the constant register's 1. */
static inline void MapUnitSetUniform(void *destination, f32 value) {
    zgs_vec_store(destination, zgs_vec_make(0.0f + value, 0.0f + value, 0.0f + value, 1.0f));
}

/* The vector (1, 1, 1, 1): the maximum of the constant register (0, 0, 0, 1) and its w lane in every lane. */
static inline void MapUnitSetOne(void *destination) {
    zgs_vec_store(destination, zgs_vec_make(zgs_vec_max(0.0f, 1.0f), zgs_vec_max(0.0f, 1.0f), zgs_vec_max(0.0f, 1.0f),
                                            zgs_vec_max(1.0f, 1.0f)));
}

#endif /* INCLUDE_MAIN_MAPUNITKINDS_H */
