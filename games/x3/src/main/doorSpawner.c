#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "quadword.h"
#include "main/undulate.h"

typedef int s32;

typedef signed char s8;

typedef short s16;

typedef float f32;

/* One entry name of the state block table (0x70 bytes each). */
typedef struct {
    u8 unmodeled_00[0x70];
} StateEntryName;

/* Header of the entry matrices: the matrices of the table start entryOffset bytes after it. */
typedef struct {
    u8 unmodeled_00[0x68];
    s32 entryOffset; /* +0x68 */
} StateTableHeader;

typedef struct {
    s32 unk_00;
    s32 mode; /* +0x04, 3 = no extra reset flag on the models */
} StateModeBlock;

/* The game state block returned by stateBlockGet. */
typedef struct StateBlock {
    unsigned char unk_000[0x310];
    StateModeBlock modeBlock; /* +0x310 */
    unsigned char unk_318[0x834 - 0x318];
    f32 scale834; /* +0x834 */
    unsigned char unk_838[0x860 - 0x838];
    u8 lightSet[0x180]; /* +0x860 */
    unsigned char unk_9E0[0xc74 - 0x9e0];
    f32 modelAlpha; /* +0xC74 */
    unsigned char unk_C78[0xc94 - 0xc78];
    s32 entryCount;             /* +0xC94 */
    StateEntryName *entryNames; /* +0xC98 */
    StateTableHeader *table;    /* +0xC9C */
} StateBlock;

StateBlock *x3_stateBlockGet(void *, s32);

/* A request to create a map unit from an entry of the state block table. */
typedef struct {
    s32 resourceId; /* +0x00 */
    s32 index;      /* +0x04 */
    s32 variant;    /* +0x08 */
} TableSlotRequest;

typedef union {
    Vector4 v;
    s32 words[4];
} Vector4Words;

enum SpawnerKind {
    SPAWNER_KIND_NONE,
    SPAWNER_KIND_WIDTH = 0x7fffffff /* filler: only widens the enum */
};

enum SpawnerFlags {
    SPAWNER_FLAGS_NONE,
    SPAWNER_FLAGS_WIDTH = 0x7fffffff /* filler: only widens the enum */
};

/* The actor of a map unit (layout of the XenoActor made by XenoActorAlloc). */
typedef struct {
    s32 unk_00;
    s32 shape; /* +0x04: 0 = cylinder (x radius, y height), 1 = box */
    u8 unk_08[8];
    union {
        Vector4 size;
        s32 words[4];
    } extents;             /* +0x10 */
    Vector4Words position; /* +0x20 */
    Vector4 unk_30;
    Vector4 angle;    /* +0x40 */
    Vector4 rotation; /* +0x50 */
    Vector4 unk_60;
    Vector4 unk_70;
    Vector4 scale; /* +0x80 */
    s32 drawFlags; /* +0x90 */
    f32 alpha;     /* +0x94 */
    f32 unk_98;
    s16 unk_9C;
    s16 unk_9E;
    f32 unk_A0;
    u8 unk_A4[0xf8 - 0xa4];
    f32 targetHeight; /* +0xF8 */
    u8 unk_FC[0x12c - 0xfc];
    f32 unk_12C;
    u8 unk_130[0x140 - 0x130];
    u8 lightSet[0x180]; /* +0x140 */
    u8 unk_2C0[0x4ec - 0x2c0];
    s32 unk_4EC;
    u8 unk_4F0[0x510 - 0x4f0];
    void *unk_510;
    u8 unk_514[0x528 - 0x514];
    void *unk_528;
    u8 unk_52C[0x6a0 - 0x52c];
    u8 restartBlock[0x6aa - 0x6a0]; /* +0x6A0 */
    s16 playbackFlags;              /* +0x6AA */
    u8 unk_6AC[0x6b3 - 0x6ac];
    s8 playbackMode; /* +0x6B3 */
    u8 unk_6B4[0x6bc - 0x6b4];
    MapRecordGroup *playerHandle; /* +0x6BC */
    u8 unk_6C0[0x6cc - 0x6c0];
    f32 playRate; /* +0x6CC */
} SpawnedModel;

/* Matrix of 4 rows used by doors and map flag parts. */
typedef struct {
    Vector4 m[4];
} SlotMatrix;

/* Kind 2 and 4 units (people and cast characters): the stun effect lifetime and handle pairs. */
typedef struct {
    s32 unk_00;
    s32 unk_04;
    s32 effectLifetime; /* +0x08, kind 2 */
    s32 effectHandle;   /* +0x0C, kind 2 */
    s32 unk_10;
    s32 unk_14;
    s32 auxEffectLifetime; /* +0x18, kind 4 */
    s32 auxEffectHandle;   /* +0x1C, kind 4 */
} SpawnerState;

/* Kind 0x100 units (door leaves): one entry of the state block table (name, matrix) with its trigger and motion
 * parameters (door flags, motion mode, extents, closing distance, amount, frames, sounds). */
typedef struct {
    s32 tableIndex;       /* +0x00 */
    StateEntryName *name; /* +0x04 */
    SlotMatrix *matrix;   /* +0x08 */
    s32 unk_0C;
    SlotMatrix localMatrix; /* +0x10 */
    s32 flags;              /* +0x50 */
    enum SpawnerKind mode;  /* +0x54 */
    u8 unk_58[8];
    Vector4 extents;   /* +0x60 */
    f32 triggerRadius; /* +0x70 */
    f32 angle;         /* +0x74 */
    s32 rate;          /* +0x78 */
    s32 voiceA;        /* +0x7C */
    s32 voiceB;        /* +0x80 */
    s32 rateCopy;      /* +0x84 */
    f32 ratio;         /* +0x88 */
} SpawnerEntryState;

enum SpawnerResource {
    SPAWNER_RESOURCE_NONE,
    SPAWNER_RESOURCE_WIDTH = 0x7fffffff /* filler: only widens the enum */
};

/* Kind 4 units (cast characters and field enemies): source id (the encounter code), variant and the three resource
 * words found for it. */
typedef struct {
    s32 sourceId;                   /* +0x00 */
    s32 variantId;                  /* +0x04 */
    s32 playingHandle;              /* +0x08 */
    enum SpawnerResource resourceA; /* +0x0C */
    enum SpawnerResource resourceB; /* +0x10 */
    enum SpawnerResource resourceC; /* +0x14 */
    s32 auxEffectLifetime;          /* +0x18 */
    s32 auxEffectHandle;            /* +0x1C */
} SpawnerChannelState;

/* Kind 0x2000 units (map parts on an elevator): one entry of the state block table, copied into the unit. */
typedef struct {
    s32 tableIndex;     /* +0x00 */
    s32 variant;        /* +0x04 */
    SlotMatrix *matrix; /* +0x08 */
    s32 unk_0C;
    SlotMatrix localMatrix; /* +0x10 */
} SpawnerTableState;

/* Units of kinds 0x10, 0x40 and 0x10000 (breakables and traps) keep their values here (shake class, break effect,
 * voice, countdown). */
typedef struct {
    s32 unk_00;
    s32 valueKind10000;  /* +0x04 */
    s32 valuesKind64[4]; /* +0x08 */
    u8 unk_18[0x50 - 0x18];
    s32 valuesKind16[4]; /* +0x50 */
} SpawnerValueState;

typedef union {
    SpawnerState effect;
    SpawnerEntryState entry;
    SpawnerChannelState channel;
    SpawnerTableState table;
    SpawnerValueState values;
} SpawnerSlotState;

#define SLOT_FLAG_LARGE 0x100           /* large variant (x5 scale) */
#define SLOT_FLAG_EFFECT_STARTED 0x2000 /* the effect was started once */
#define SLOT_FLAG_FOLLOW_HEIGHT 0x10000 /* the model follows the target height */

#define ENTRY_FLAG_OPEN 0x1     /* the slot is open */
#define ENTRY_FLAG_MOVING 0x8   /* the open or close motion is running */
#define ENTRY_FLAG_NORMAL 0x100 /* trigger mask of a normal entry */
#define ENTRY_FLAG_LARGE 0x200  /* trigger mask of a large entry */

/* Map unit slot of RgDispModelAlloc (stride 0x230); the kind selects the view of the kind block at +0x150. */
typedef struct SpawnerSlot {
    enum SpawnerFlags flags; /* +0x00 */
    s32 unk_04;
    unsigned int stateFlags;         /* +0x08 */
    unsigned int previousStateFlags; /* +0x0C */
    enum SpawnerKind kind;           /* +0x10 */
    s32 ownerModel;                  /* +0x14 */
    struct SpawnerSlot *partner;     /* +0x18 */
    void (*update)();                /* +0x1C */
    void (*release)();               /* +0x20 */
    SpawnedModel *model;             /* +0x24 */
    s32 requestId;                   /* +0x28 */
    s32 resourceId;                  /* +0x2C */
    s32 handle;                      /* +0x30 */
    u8 unk_34[0xc];
    Vector4 position; /* +0x40 */
    Vector4 vector50; /* +0x50 */
    Vector4 rotation; /* +0x60 */
    Vector4 vector70; /* +0x70 */
    u8 unk_80[0x12c - 0x80];
    f32 bounceVelocity; /* +0x12C */
    f32 bounceDamping;  /* +0x130 */
    f32 halfScale;      /* +0x134 */
    u8 unk_138[0x140 - 0x138];
    s16 modeValue;   /* +0x140 */
    s16 modeEnabled; /* +0x142 */
    u8 unk_144[0x150 - 0x144];
    SpawnerSlotState state; /* +0x150 */
} SpawnerSlot;

s32 x3_mapUnitFollowGround(SpawnerSlot *slot, f32 targetY);

s32 x3_mapUnitCollisionSet(SpawnerSlot *slot, s32 useAlternate);

void x3_mapUnitStateEdgeUpdate(SpawnerSlot *slot);

/* Kept as its own helper: merging it with QuadwordCopyT0 renumbers the compiler's labels. */
static inline void quadwordCopyVector(Vector4 *destination, const Vector4 *source) {
    __asm__ __volatile__("lq $8,0(%1)\n sq $8,0(%0)" : : "r"(destination), "r"(source) : "$8", "memory");
}

/* Kept as its own helper: merging it with QuadwordCopyMatrixT0 renumbers the compiler's labels. */
static inline void quadwordCopyMatrix(SlotMatrix *destination, SlotMatrix *source) {
    __asm__ __volatile__("lq $8,0(%1)\n lq $9,0x10(%1)\n lq $10,0x20(%1)\n lq $11,0x30(%1)\n sq $8,0(%0)\n sq "
                         "$9,0x10(%0)\n sq $10,0x20(%0)\n sq $11,0x30(%0)"
                         :
                         : "r"(destination), "r"(source)
                         : "$8", "$9", "$10", "$11", "memory");
}

/* Copies one Vector4 with a quadword load and store through $8. */
static inline void vectorCopy(Vector4 *destination, const Vector4 *source) {
    __asm__ __volatile__("lq $8, 0(%5)\n\tsq $8, 0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination), "r"(source), "m"(source->x), "m"(source->y), "m"(source->z), "m"(source->w)
                         : "$8");
}

/* Stores (1, 1, 1, 1) into destination (vmaxw of vf0 with its w component, which is 1). */
static inline void vectorSetOne(Vector4 *destination) {
    __asm__ __volatile__("vmaxw.xyzw $vf1, $vf0, $vf0w\n sqc2 $vf1, 0(%0)" : : "r"(destination) : "memory");
}

/* Copies the translation row (+0x30) of a SlotMatrix into destination, with w set to 1 (vmove.w from vf0). */
static inline void matrixTranslationCopy(Vector4 *destination, SlotMatrix *source) {
    __asm__ __volatile__("lqc2 $vf1, 0x30(%5)\n vmove.w $vf1,$vf0\n sqc2 $vf1, 0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination), "r"(source));
}

SpawnerSlot *x3_RgDispModelAlloc();
SpawnedModel *x3_XenoActorAlloc();
f32 x3_MMathCalcLengthXZ(Vector4 *);
s32 x3_mapUnitRelease(void *);
void x3_MMathCalcAngleMatrixZ();
void x3_MMathRotateMatrixY(SlotMatrix *, SlotMatrix *, f32);
void x3_MMathRotateMatrixX(SlotMatrix *, SlotMatrix *, f32);
void x3_slotSetValueSelector();
void x3_slotApplyPendingFlags();


void x3_doorUpdate(SpawnerSlot *slot);

void x3_doorBindGround(SpawnerSlot *slot, s32 newResourceId);
s32 x3_slotBindingClaim();

/* Stores source multiplied by factor into destination (the factor goes into vf2.x, vmulx). */
static inline void vectorScaleAll(Vector4 *destination, Vector4 *source, f32 factor) {
    __asm__ __volatile__(
        "mfc1 $8, %6\n qmtc2 $8, $vf2\n lqc2 $vf1,0(%5)\n vmulx.xyzw $vf1,$vf1,$vf2x\n sqc2 $vf1, 0(%4)"
        : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
        : "r"(destination), "r"(source), "f"(factor)
        : "$8");
}

/* Creates one leaf of a door (kind 0x100) from a part of the map model (native setNumber argument 3; with argument 4
 * the native makes a second leaf with key + 1 and links the two): copies the part matrix, sets the default parameters
 * (reach 1.5, extents 1.5 x 2.25 x 0.25; five times larger with the E.S. sounds and trigger mask for parts not named
 * "door_c"), creates the box actor and binds it to the ground. */
int x3_doorLeafCreate(TableSlotRequest *request) {
    StateBlock *stateBlock;
    SpawnerSlot *slot;
    SpawnerEntryState *entry;
    SpawnedModel *model;
    stateBlock = ((StateBlock * (*)()) x3_stateBlockGet)();
    if (request->index < 0 || request->index >= stateBlock->entryCount) {
        return 0;
    }
    slot = x3_RgDispModelAlloc(request->resourceId);
    if (slot == 0) {
        return 0;
    }
    entry = &slot->state.entry;
    slot->requestId = request->resourceId;
    slot->kind = 0x100;
    slot->update = x3_doorUpdate;
    entry->name = &stateBlock->entryNames[request->index];
    entry->tableIndex = request->index;
    slot->halfScale = 1.5f;
    entry->matrix = (SlotMatrix *)((u8 *)stateBlock->table + stateBlock->table->entryOffset) + request->index;
    quadwordCopyMatrix(&entry->localMatrix, entry->matrix);
    entry->extents.x = 1.5f;
    entry->extents.y = 2.25f;
    entry->extents.z = 0.25f;
    entry->extents.w = 0.75f;
    entry->triggerRadius = slot->halfScale * 3.0f;
    entry->angle = 1.5f;
    entry->rate = 20;
    entry->flags = 0;
    entry->mode = 0;
    entry->rateCopy = 0;
    if (strncmp(entry->name, "door_c", 6) == 0) {
        entry->voiceA = 0x60;
        entry->voiceB = 0x61;
        entry->flags |= ENTRY_FLAG_NORMAL;
    } else {
        slot->halfScale *= 5.0f;
        slot->flags |= SLOT_FLAG_LARGE;
        entry->flags |= ENTRY_FLAG_LARGE;
        vectorScaleAll(&entry->extents, &entry->extents, 5.0f);
        entry->triggerRadius *= 5.0f;
        entry->angle *= 5.0f;
        entry->voiceA = 0x62;
        entry->voiceB = 0x63;
    }
    model = x3_XenoActorAlloc();
    slot->model = model;
    if (model == 0) {
        x3_mapUnitRelease(slot);
        return 0;
    }
    model->shape = 1;
    quadwordCopyVector(&model->extents.size, &entry->extents);
    model->extents.size.w = x3_MMathCalcLengthXZ(&model->extents.size) * 0.5f;
    matrixTranslationCopy(&model->position.v, entry->matrix);
    x3_MMathCalcAngleMatrixZ(&model->rotation, entry->matrix);
    vectorSetOne(&model->scale);
    vectorCopy(&slot->position, &model->position.v);
    quadwordCopyVector(&slot->rotation, &model->rotation);
    x3_MMathRotateMatrixY(&entry->localMatrix, &entry->localMatrix, -model->rotation.y);
    x3_MMathRotateMatrixX(&entry->localMatrix, &entry->localMatrix, -model->rotation.x);
    x3_doorBindGround(slot, -1);
    slot->handle = x3_slotBindingClaim(model);
    x3_slotSetValueSelector(slot->handle, 0);
    x3_slotApplyPendingFlags(slot->handle);
    return 1;
}

/* Ground binder of kind 0x100 (doors, bits 0, class 3): resets the collision object of the actor, binds the ground mesh
 * of the given keep id and saves the radius. */
void x3_doorBindGround(SpawnerSlot *slot, s32 newResourceId) {
    f32 playRate;
    MapRecordGroup *playerHandle;
    s32 resourceId;
    SpawnedModel *model;

    resourceId = newResourceId;
    slot->resourceId = resourceId;
    model = slot->model;
    if (model != 0) {
        /* kept: restartBlock is the 10-byte head of the 0x30-byte MapCollisionObject the callee writes */
        x3_mapCollisionObjectInit((MapCollisionObject *)model->restartBlock);
        model->playbackMode = 3;
        model->playbackFlags = 0;
        playerHandle = x3_mapRecordGroupFind(0x100, slot->resourceId);
        playRate = model->extents.size.w;
        model->playRate = playRate;
        model->playerHandle = playerHandle;
    }
}

SpawnerSlot *x3_RgDispModelFindByKey(s32 kind);

void x3_doorMotionStep(SpawnerSlot *slot);

void x3_doorPadEventPost(SpawnerSlot *slot);

void x3_doorOpenOnPad(SpawnerSlot *slot);

/* Door frame (map-units.md The door frame): while a motion runs it steps the motion; otherwise it needs the player
 * (with a matching size), tests the action button (doorPadEventPost), and unless door flag 2 is set closes an open door
 * when the player is far (doorCloseWhenFar) or opens a closed one on the button (doorOpenOnPad). */
void x3_doorUpdate(SpawnerSlot *slot) {
    SpawnerEntryState *entry;
    SpawnerSlot *leader;
    s32 mask;

    entry = &slot->state.entry;
    if (entry->flags & ENTRY_FLAG_MOVING) {
        x3_doorMotionStep(slot);
        return;
    }
    leader = x3_RgDispModelFindByKey(0);
    if (leader == 0) {
        return;
    }
    mask = (leader->flags & SLOT_FLAG_LARGE) ? ENTRY_FLAG_LARGE : ENTRY_FLAG_NORMAL;
    if ((entry->flags & mask) == 0) {
        return;
    }
    x3_doorPadEventPost(slot);
    if (entry->flags & 0x2) {
        return;
    }
    if (entry->flags & ENTRY_FLAG_OPEN) {
        x3_doorCloseWhenFar(slot);
    } else {
        x3_doorOpenOnPad(slot);
    }
}

/* Stores vf0 (the VU0 zero vector, 0, 0, 0, 1) into destination. */
static inline void vectorZeroQuad(Vector4 *destination) {
    __asm__ __volatile__("sqc2 $vf0, 0(%0)" : : "r"(destination) : "memory");
}

void x3_MMathApplyMatrix();
void x3_mapUnitSetPosition();

/* Steps the running door motion by one frame: mode 0 slides the door along the local X axis, mode 1 turns it around Y
 * (switching its collision child off once it has opened), mode 2 slides it along Y; the position goes through
 * mapUnitSetPosition. */
void x3_doorMotionStep(SpawnerSlot *slot) {
    Vector4 offset;
    SpawnerEntryState *entry = &slot->state.entry;
    if (--entry->rateCopy <= 0) {
        entry->flags &= ~ENTRY_FLAG_MOVING;
    }
    switch (entry->mode) {
    case 0:
        vectorZeroQuad(&offset);
        offset.x = entry->ratio;
        x3_MMathApplyMatrix(&offset, entry->matrix, &offset);
        x3_mapUnitSetPosition(slot, &offset);
        break;
    case 1:
        x3_MMathRotateMatrixY(entry->matrix, entry->matrix, entry->ratio);
        if (entry->flags & ENTRY_FLAG_MOVING) {
            break;
        }
        if (entry->flags & ENTRY_FLAG_OPEN) {
            x3_mapUnitCollisionSet(slot, 0);
        }
        break;
    case 2:
        vectorZeroQuad(&offset);
        offset.y = entry->ratio;
        x3_MMathApplyMatrix(&offset, entry->matrix, &offset);
        x3_mapUnitSetPosition(slot, &offset);
        break;
    }
}

f32 x3_MMathCalcDist(void *, void *);
f32 x3_actorFacingError(void *state, void *vector);
s32 x3_sbEventMessagePost(s32 mode, s32 count, s32 flag);
extern u16 gPadDataPressed[];

/* Posts event 6 to the place script with the smaller key of the two leaves when the player operates the door: the door
 * is closed and still, the action button is pressed (or door flag 4 is set), the player is within reach and faces the
 * door within 60 degrees, and slot flag 0x800 is clear. */
void x3_doorPadEventPost(SpawnerSlot *slot) {
    SpawnerSlot *leader;
    SpawnerEntryState *entry;
    SpawnedModel *leaderModel;
    Vector4 *position;
    f32 distance;
    s32 slotLimit;
    u16 padFlags;
    s32 partnerLimit;

    entry = &slot->state.entry;
    leader = x3_RgDispModelFindByKey(0);
    padFlags = gPadDataPressed[0];
    if ((entry->flags & (ENTRY_FLAG_OPEN | ENTRY_FLAG_MOVING)) || (!(entry->flags & 0x4) && !(padFlags & 0x20))) {
        return;
    }
    position = &slot->position;
    distance = x3_MMathCalcDist(position, &leader->position);
    leaderModel = leader->model;
    if (slot->halfScale < distance - leaderModel->extents.size.x) {
        return;
    }
    if (1.04719758f < x3_actorFacingError(leaderModel, position)) {
        return;
    }
    if (slot->flags & 0x800) {
        return;
    }
    slotLimit = slot->requestId;
    if (slot->partner != 0) {
        partnerLimit = slot->partner->requestId;
        if (partnerLimit < slotLimit) {
            slotLimit = partnerLimit;
        }
    }
    do {
        x3_sbEventMessagePost(6, slotLimit, 0);
    } while (0);
}

/* Opens both leaves of the door when the action button is pressed (or door flag 4 is set) with the player in reach and
 * facing the door. */
void x3_doorOpenOnPad(SpawnerSlot *slot) {
    SpawnerEntryState *entry;
    SpawnerSlot *leader;
    SpawnedModel *leaderModel;
    unsigned short padPressed;
    f32 distance;

    entry = &slot->state.entry;
    leader = x3_RgDispModelFindByKey(0);
    padPressed = gPadDataPressed[0];
    if ((entry->flags & 0x4) == 0 && (padPressed & 0x20) == 0) {
        return;
    }
    distance = x3_MMathCalcDist(&slot->position, &leader->position);
    leaderModel = leader->model;
    if (slot->halfScale < distance - leaderModel->extents.size.x) {
        return;
    }
    if (1.04719758f < x3_actorFacingError(leaderModel, &slot->position)) {
        return;
    }
    x3_doorMotionStart(slot, 0, 1);
    x3_doorMotionStart(slot->partner, 0, 0);
}

/* Closes both leaves of the door once the player is farther than the closing distance from both. */
void x3_doorCloseWhenFar(SpawnerSlot *slot) {
    SpawnerEntryState *entry;
    SpawnerSlot *leader;

    entry = &slot->state.entry;
    leader = x3_RgDispModelFindByKey(0);
    if (x3_MMathCalcDist(&slot->position, &leader->position) < entry->triggerRadius) {
        return;
    }
    if (slot->partner != 0) {
        if (x3_MMathCalcDist(&slot->partner->position, &leader->position) < entry->triggerRadius) {
            return;
        }
    }
    x3_doorMotionStart(slot, 1, 1);
    x3_doorMotionStart(slot->partner, 1, 0);
}

void x3_seVoiceStartDefault(unsigned int handle);

/* Starts the opening (mode 0) or closing (mode 1) motion of a door leaf (step = amount / frames) and plays its sound;
 * returns 0 for a null unit. */
s32 x3_doorMotionStart(SpawnerSlot *slot, unsigned int mode, s32 startVoice) {
    SpawnerEntryState *entry;

    if (slot == 0) {
        return 0;
    }
    entry = &slot->state.entry;
    switch (mode) {
    case 0: {
        s32 flags;
        s32 rate;
        f32 ratio;

        flags = entry->flags;
        if ((flags & ENTRY_FLAG_MOVING) == 0) {
            if ((flags & ENTRY_FLAG_OPEN) == 0) {
                rate = entry->rate;
                entry->flags = flags | (ENTRY_FLAG_OPEN | ENTRY_FLAG_MOVING);
                entry->rateCopy = rate;
                ratio = entry->angle / (f32)rate;
                entry->ratio = ratio;
                if (startVoice != 0) {
                    x3_seVoiceStartDefault(entry->voiceA);
                }
            }
        }
        break;
    }
    case 1: {
        s32 flags;
        s32 rate;
        f32 ratio;

        flags = entry->flags;
        if ((flags & ENTRY_FLAG_MOVING) == 0) {
            if ((flags & ENTRY_FLAG_OPEN) != 0) {
                rate = entry->rate;
                ratio = -entry->angle / (f32)rate;
                entry->flags = (flags & ~ENTRY_FLAG_OPEN) | ENTRY_FLAG_MOVING;
                entry->rateCopy = rate;
                entry->ratio = ratio;
                if (entry->mode == mode) {
                    x3_mapUnitCollisionSet(slot, mode);
                }
                if (startVoice != 0) {
                    x3_seVoiceStartDefault(entry->voiceB);
                }
            }
        }
        break;
    }
    }
    return 1;
}

/* Finishes the door motion at once (native openDoor with now set): applies the full move or turn and marks it done. */
s32 x3_doorMotionFinish(SpawnerSlot *slot) {
    AlignedVector4 point;
    SpawnerEntryState *entry;
    s32 result;

    result = 0;
    if (slot != 0) {
        entry = &slot->state.entry;
        entry->flags = (entry->flags & ~ENTRY_FLAG_MOVING) | ENTRY_FLAG_OPEN;
        switch (entry->mode) {
        case 0:
            Vu0SetOrigin(&point);
            point.x = entry->angle;
            x3_MMathApplyMatrix(&point, entry->matrix, &point);
            x3_mapUnitSetPosition(slot, &point);
            break;
        case 1:
            x3_MMathRotateMatrixY(entry->matrix, entry->matrix, entry->angle);
            x3_mapUnitCollisionSet(slot, 0);
            break;
        case 2:
            Vu0SetOrigin(&point);
            point.y = entry->angle;
            x3_MMathApplyMatrix(&point, entry->matrix, &point);
            x3_mapUnitSetPosition(slot, &point);
            break;
        }
        result = 1;
    }
    return result;
}

/* Effect query filled by sefRequestInitPlaced and started by sefSpawnEffectFromRequest. */
typedef struct {
    s32 resourceId; /* +0x00 */
    u8 unk_04[0x28];
    s32 effectCode; /* +0x2C */
    u8 unk_30[0x10];
    Vector4 position; /* +0x40 */
    Vector4 rotation; /* +0x50 */
    u8 unk_60[0x20];
} EffectQuery;

typedef struct {
    s32 id;
    s32 sourceId;
    s32 variantId;
} EffectSlotRequest;

typedef struct {
    u8 unmodeled_00[0x24];
    s32 resourceId; /* +0x24 */
} EffectSource;

void x3_sefRequestInitPlaced();
s32 x3_sefSpawnEffectFromRequest();
void x3_scriptEffectUpdate(SpawnerSlot *slot);
void x3_scriptEffectRelease(SpawnerSlot *slot);

/* Creates a script effect (kind 0x4000): places a visual effect looked up from the request (argument 3 is the effect
 * file name, argument 4 the key of another unit whose actor it follows) as a unit the objx natives can move; releases
 * the unit when the effect cannot be started. */
int x3_effectSlotCreate(EffectSlotRequest *request) {
    EffectQuery query;
    SpawnerSlot *slot = x3_RgDispModelAlloc(request->id);
    EffectSource *source;
    s32 lookup;
    s32 resource;

    if (slot == 0) {
        return 0;
    }
    {
        SpawnerChannelState *channel = &slot->state.channel;
        slot->kind = 0x4000;
        slot->requestId = request->id;
        slot->update = x3_scriptEffectUpdate;
        channel->sourceId = request->sourceId;
        channel->variantId = request->variantId;
        slot->release = x3_scriptEffectRelease;
        x3_sefRequestInitPlaced(&query);
        query.effectCode = channel->variantId;
        lookup = channel->sourceId;
        if (lookup >= 0) {
            source = ((EffectSource * (*)()) x3_RgDispModelFindByKey)(lookup);
            if (source) {
                resource = source->resourceId;
                if (resource != 0) {
                    query.resourceId = resource;
                }
            }
        }
        lookup = x3_sefSpawnEffectFromRequest(&query);
        channel->playingHandle = lookup;
        if (lookup == 0) {
            x3_mapUnitRelease(slot);
            return 0;
        }
        return 1;
    }
}

void x3_sefEffectHandleRelease(s32);

/* Release handler of a script effect (kind 0x4000): frees the effect when its handle is set. */
void x3_scriptEffectRelease(SpawnerSlot *slot) {
    s32 playingHandle;

    playingHandle = slot->state.channel.playingHandle;
    if (playingHandle != 0) {
        x3_sefEffectHandleRelease(playingHandle);
    }
}

s32 x3_sefEffectIsAlive(s32);

/* Update handler of a script effect (kind 0x4000): releases the unit as soon as its effect has ended. */
void x3_scriptEffectUpdate(SpawnerSlot *slot) {
    if (x3_sefEffectIsAlive(slot->state.channel.playingHandle) == 0) {
        x3_mapUnitRelease(slot);
    }
}

void x3_elevatorPartUpdate(void);
void x3_elevatorBind(s32 resourceId, s32 variant, SpawnerSlot *slot);

/* Kept as its own helper: merging it with vectorCopy renumbers the compiler's labels. */
static inline void vectorCopyToSlot(Vector4 *destination, const Vector4 *source) {
    __asm__ __volatile__("lq $8, 0(%5)\n\tsq $8, 0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination), "r"(source), "m"(source->x), "m"(source->y), "m"(source->z), "m"(source->w)
                         : "$8");
}

/* Creates a map part on an elevator (kind 0x2000): a 1 x 1 x 1 box actor at the part matrix, a copy of the part matrix
 * and the empty update handler; elevatorBind then binds it to map flag slot n (1 to 8), which moves it. */
s32 x3_elevatorPartCreate(TableSlotRequest *request) {
    StateBlock *stateBlock;
    SpawnerSlot *slot;
    SpawnedModel *model;
    SpawnerTableState *table;
    StateTableHeader *header;
    SlotMatrix *entry;
    SlotMatrix *source;
    SlotMatrix *matrix;
    stateBlock = ((StateBlock * (*)(void)) x3_stateBlockGet)();
    if (request->index < 0 || request->index >= stateBlock->entryCount) {
        return 0;
    }
    slot = x3_RgDispModelAlloc(request->resourceId);
    if (slot == 0) {
        return 0;
    }
    slot->update = x3_elevatorPartUpdate;
    slot->requestId = request->resourceId;
    slot->kind = 0x2000;
    table = &slot->state.table;
    table->tableIndex = request->index;
    table->variant = request->variant;
    header = stateBlock->table;
    entry = (SlotMatrix *)((u8 *)header + header->entryOffset) + request->index;
    table->matrix = entry;
    matrix = &slot->state.table.localMatrix;
    QuadwordCopyMatrixT0(matrix, entry);
    model = x3_XenoActorAlloc();
    slot->model = model;
    if (model == 0) {
        x3_mapUnitRelease(slot);
        return 0;
    }
    model->shape = 1;
    __asm__ __volatile__("vmaxw.xyzw vf1, vf0, vf0w\n\tsqc2 vf1, 0(%0)" : : "r"(&model->extents.size) : "memory");
    model->extents.size.w = x3_MMathCalcLengthXZ(&model->extents.size) * 0.5f;
    source = table->matrix;
    __asm__ __volatile__("lqc2 vf1, 48(%1)\n\tvmove.w vf1w, vf0w\n\tsqc2 vf1, 0(%0)"
                         :
                         : "r"(&model->position.v), "r"(source)
                         : "memory");
    x3_MMathCalcAngleMatrixZ(&model->rotation, source);
    __asm__ __volatile__("vmaxw.xyzw vf1, vf0, vf0w\n\tsqc2 vf1, 0(%0)" : : "r"(&model->scale) : "memory");
    vectorCopyToSlot(&slot->position, &model->position.v);
    vectorCopyToSlot(&slot->rotation, &model->rotation);
    x3_MMathRotateMatrixY(matrix, matrix, -model->rotation.y);
    x3_MMathRotateMatrixX(matrix, matrix, -model->rotation.x);
    x3_elevatorBind(request->resourceId, request->variant, slot);
    return 1;
}

/* Update handler of the map parts on an elevator (kind 0x2000): does nothing. */
void x3_elevatorPartUpdate(void) {}

void x3_castCharacterBindGround(SpawnerSlot *slot, s32 newResourceId);
void x3_castCharacterRelease(SpawnerSlot *slot);
s32 x3_saveWordTestBit(s32 index, s32 flag);
typedef struct {
    u8 unmodeled_00[4];
    s16 flags; /* +0x04 */
} SourceRecord;

SourceRecord *x3_encounterCodeFind(s32 index);
s32 x3_characterInfoHasFlag800(s32 variant);
s32 *x3_characterResourceGet(s32 variant);
s32 x3_poolBlockFindByTag(s32 a0, s32 a1, s32 a2, s32 a3);
s32 x3_poolBlockTagWordGet(s32 block, s32 flags);
s32 x3_motionPackKeyFieldGet(s32 value);
s32 x3_motionPackKeyBattleGet(s32 value);
s32 x3_actorModelLoad(SpawnedModel *model, s32 value);
s32 x3_actorModelSectionELoad(SpawnedModel *model, s32 value, s32 flags);
s32 x3_XenoActorRebuildBuffers(SpawnedModel *model);
s32 x3_XenoActorSetBlendFrames(SpawnedModel *model, f32 value);
s32 x3_XenoActorSetMode(SpawnedModel *model, s32 mode);
s32 x3_slotBindingClaimFirst(SpawnedModel *model);
void x3_slotRecordOpen(s32 handle, s32 a1, s32 a2, s32 a3);
void x3_slotRecordFlushNoop(void);
s32 x3_slotRecordOpenAt(s32 handle, s32 a1, s32 a2, s32 a3);

void x3_castCharacterUpdate(SpawnerSlot *slot);

/* Kept as its own helper: merging it with vectorSetOne renumbers the compiler's labels. */
static inline void vectorSetOneScale(Vector4 *destination) {
    __asm__ __volatile__("vmaxw.xyzw $vf1, $vf0, $vf0w\n sqc2 $vf1, 0(%0)" : : "r"(destination) : "memory");
}

/* Stores vf0 (the VU0 zero vector, 0, 0, 0, 1) into destination. */
static inline void vectorClear(Vector4 *destination) {
    __asm__ __volatile__("sqc2 $vf0, 0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination));
}

typedef struct {
    s32 sourceId;       /* +0x00 */
    s32 slotResourceId; /* +0x04 */
    s32 variantId;      /* +0x08 */
    s32 result;         /* +0x0C */
} KindFourSlotRequest;

typedef struct {
    s32 flags; /* +0x00 */
    u8 unk_04[0x1ec];
    s32 modelOptionBits; /* +0x1F0 */
    u8 unk_1F4[0x200];
} RuntimeStorageView;

extern RuntimeStorageView x3_gGameLoopRuntimeStorage[];

/* Returns flags bit 2 when current differs from reference, otherwise flags bit 1. */
static inline s32 pickFlagBit(s16 flags, s32 current, s32 reference) {
    if (current != reference) {
        return flags & 2;
    }
    return flags & 1;
}

/* Creates a character from the cast table (kind 4; field enemies come through here with an encounter code): returns 1
 * without creating anything when the enemy was beaten and its respawn flags do not allow it, otherwise builds the unit
 * with its actor (draw flags and size depend on the 0x100 flag); returns 0 when the pool or the model is exhausted. */
int x3_castCharacterCreate(KindFourSlotRequest *request) {
    StateBlock *stateBlock = ((StateBlock * (*)(void)) x3_stateBlockGet)();
    SpawnerSlot *slot;
    SpawnedModel *model;
    s32 flagBit;
    s32 *resourceWords;
    s32 created;
    StateModeBlock *modeBlock;
    if (request->sourceId != 0) {
        flagBit = (x3_gGameLoopRuntimeStorage[0].flags >> 21) & 1;
        if (x3_saveWordTestBit(request->sourceId, flagBit)) {
            if (!pickFlagBit(x3_encounterCodeFind(request->sourceId)->flags, flagBit, 0)) {
                request->result = 0;
                created = 1;
                return created;
            }
        }
    }
    slot = x3_RgDispModelAlloc(request->slotResourceId);
    if (slot == 0) {
        return 0;
    }
    slot->flags |= (SLOT_FLAG_FOLLOW_HEIGHT | 0x20);
    if (x3_characterInfoHasFlag800(request->variantId)) {
        slot->flags |= SLOT_FLAG_LARGE;
    } else {
        slot->flags |= 0x80;
    }
    {
        SpawnerChannelState *channel = &slot->state.channel;
        slot->bounceDamping = 0;
        slot->requestId = request->slotResourceId;
        slot->kind = 4;
        channel->sourceId = request->sourceId;
        slot->update = x3_castCharacterUpdate;
        slot->release = x3_castCharacterRelease;
        channel->variantId = request->variantId;
        channel->playingHandle = -1;
        resourceWords = x3_characterResourceGet(channel->variantId);
        if (resourceWords == 0) {
            channel->resourceA = x3_poolBlockTagWordGet(x3_poolBlockFindByTag(0, 1, 0xCF010100, -1), 0);
            channel->resourceB = x3_poolBlockTagWordGet(x3_poolBlockFindByTag(0, 1, 0xCF010300, -1), 0);
            channel->resourceC = x3_poolBlockTagWordGet(x3_poolBlockFindByTag(0, 1, 0xCF020000, -1), 0);
        } else {
            channel->resourceA = *resourceWords;
            channel->resourceB = x3_motionPackKeyFieldGet(*resourceWords);
            channel->resourceC = x3_motionPackKeyBattleGet(channel->resourceA);
        }
        model = x3_XenoActorAlloc();
        slot->model = model;
        if (model == 0) {
            x3_mapUnitRelease(slot);
            return 0;
        }
        model->drawFlags |= 0x24008;
        model->drawFlags |= (x3_gGameLoopRuntimeStorage[0].modelOptionBits & 2) ? 0x8000 : 0;
        model->drawFlags |= (x3_gGameLoopRuntimeStorage[0].modelOptionBits & 4) ? 0x4000000 : 0;
        modeBlock = &stateBlock->modeBlock;
        if (modeBlock != 0 && modeBlock->mode != 3) {
            model->unk_4EC |= 0x8000;
        }
        model->unk_9C = 1;
        model->unk_A0 = stateBlock->modelAlpha;
        model->unk_12C = 1.5f;
        model->targetHeight = 0;
        vectorClear(&model->extents.size);
        model->shape = 0;
        model->extents.size.x = model->extents.size.w = (slot->flags & SLOT_FLAG_LARGE) ? 4.5f : 0.64f;
        model->extents.size.y = (slot->flags & SLOT_FLAG_LARGE) ? 8.0f : 1.5f;
        vectorClear(&model->position.v);
        vectorClear(&model->rotation);
        vectorSetOneScale(&model->scale);
        x3_actorModelLoad(model, channel->resourceA);
        x3_actorModelSectionELoad(model, channel->resourceB, 0);
        x3_XenoActorRebuildBuffers(model);
        x3_XenoActorSetBlendFrames(model, 12.0f);
        x3_XenoActorSetMode(model, 0);
        x3_castCharacterBindGround(slot, -1);
        slot->handle = x3_slotBindingClaimFirst(model);
        x3_slotRecordOpen(slot->handle, 0, 0, 1);
        x3_slotRecordFlushNoop();
        x3_slotRecordOpenAt(slot->handle, 0, 7, 0x28);
        x3_slotRecordFlushNoop();
        x3_slotSetValueSelector(slot->handle, 0);
        x3_slotApplyPendingFlags(slot->handle);
        created = 1;
        request->result = created;
        return created;
    }
}

/* Ground binder of kind 4 (characters, bits 0x2112, class 2): resets the collision object of the actor, binds the
 * ground mesh and saves the radius. */
void x3_castCharacterBindGround(SpawnerSlot *slot, s32 newResourceId) {
    f32 playRate;
    MapRecordGroup *playerHandle;
    s32 resourceId;
    SpawnedModel *model;

    resourceId = newResourceId;
    slot->resourceId = resourceId;
    model = slot->model;
    if (model != 0) {
        /* kept: restartBlock is the 10-byte head of the 0x30-byte MapCollisionObject the callee writes */
        x3_mapCollisionObjectInit((MapCollisionObject *)model->restartBlock);
        model->playbackFlags = 0x2112;
        model->playbackMode = 2;
        playerHandle = x3_mapRecordGroupFind(0x100, slot->resourceId);
        playRate = model->extents.size.x;
        model->playRate = playRate;
        model->playerHandle = playerHandle;
    }
}

SpawnerSlot *x3_RgDispModelNextByKind(s32 kind, SpawnerSlot *previous);

/* Cuts every running stun of a cast character with at most 300 frames left down to 2 frames (called when the field
 * resumes after a battle); returns how many were cut. */
s32 x3_castCharacterStunsCut(void) {
    SpawnerSlot *slot;
    SpawnerChannelState *channel;
    s32 armedCount;

    armedCount = 0;
    slot = 0;
    while ((slot = x3_RgDispModelNextByKind(4, slot)) != 0) {
        channel = &slot->state.channel;
        if ((slot->flags & SLOT_FLAG_EFFECT_STARTED) != 0) {
            if (channel->auxEffectLifetime < 301) {
                channel->auxEffectLifetime = 2;
                armedCount++;
            }
        }
    }
    return armedCount;
}

/* Release handler of kind 4: frees the stun effect handle and clears it. */
void x3_castCharacterRelease(SpawnerSlot *slot) {
    SpawnerChannelState *channel;
    s32 auxEffectHandle;

    channel = &slot->state.channel;
    auxEffectHandle = channel->auxEffectHandle;
    if (auxEffectHandle != 0) {
        x3_sefEffectHandleRelease(auxEffectHandle);
        channel->auxEffectHandle = 0;
    }
}

int x3_castCharacterAppearEffect(SpawnerSlot *slot);
void x3_sefHandleSetPosition(s32 handle, void *vector);
void x3_slotClearResetPath(s32 handle);
void x3_scGroundEffectUpdate(SpawnerSlot *slot);
f32 x3_slotGetScale(s32 handle);

/* Update handler of kind 4: on the wake bit 0x40 clears bits 0x48, switches the collision child on and plays the
 * appearance effect; then follows the ground, runs the stun countdown (freeing the effect and resuming the path at 0)
 * and updates the edge flags. */
void x3_castCharacterUpdate(SpawnerSlot *slot) {
    SpawnerChannelState *channel;
    s32 auxEffectHandle;

    channel = &slot->state.channel;
    if ((slot->flags & 0x40) != 0) {
        slot->flags &= ~0x48;
        x3_mapUnitCollisionSet(slot, 1);
        x3_castCharacterAppearEffect(slot);
    }
    x3_mapUnitFollowGround(slot, x3_slotGetScale(slot->handle));
    if ((slot->flags & SLOT_FLAG_EFFECT_STARTED) != 0) {
        x3_sefHandleSetPosition(channel->auxEffectHandle, &slot->position);
        channel->auxEffectLifetime -= 1;
        if (channel->auxEffectLifetime <= 0) {
            auxEffectHandle = channel->auxEffectHandle;
            slot->flags &= ~SLOT_FLAG_EFFECT_STARTED;
            if (auxEffectHandle != 0) {
                x3_sefEffectHandleRelease(auxEffectHandle);
                channel->auxEffectHandle = 0;
            }
            x3_slotClearResetPath(slot->handle);
        }
    }
    x3_mapUnitStateEdgeUpdate(slot);
    x3_scGroundEffectUpdate(slot);
}

/* Kept as its own helper: merging it with vectorCopy renumbers the compiler's labels. */
static inline void vectorCopyToQuery(Vector4 *destination, Vector4 *source) {
    __asm__ __volatile__("lq $8,0(%5)\n sq $8,0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination), "r"(source), "m"(source->x), "m"(source->y), "m"(source->z), "m"(source->w)
                         : "$8");
}

/* Plays the appearance effect of a cast character: effect 0x1006401D for a large (E.S.) unit or 0x1006401C otherwise,
 * at the position and rotation of the unit. */
int x3_castCharacterAppearEffect(SpawnerSlot *slot) {
    EffectQuery query;

    x3_sefRequestInitPlaced(&query);
    query.effectCode = (slot->flags & SLOT_FLAG_LARGE) ? 0x1006401D : 0x1006401C;
    vectorCopyToQuery(&query.position, &slot->position);
    QuadwordCopyT0(&query.rotation, &slot->rotation);
    x3_sefSpawnEffectFromRequest(&query);
}
