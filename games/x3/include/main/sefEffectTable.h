/* Types of the effect group table of src/main/sefEffectTable.c, shared with the group step and drawing of the effect
 * system (sefRibbon.c) and the files that read a group.
 *
 * A group is the lighter object of the effect system: a transform, up to 32 emitters, and for each emitter the
 * emissions and the particle records they hold. The original kept all of them in one block of fixed pools (the group
 * table) and read it through many views. The port gives each object one real type with its pointers as real pointers,
 * so the objects grow on a 64-bit host and the pools are arrays of these types. The offsets in the comments are the
 * original's. Nothing in the pools is saved or read from a disc file. */
#ifndef INCLUDE_MAIN_SEFEFFECTTABLE_H
#define INCLUDE_MAIN_SEFEFFECTTABLE_H

#include "shared.h"

struct XenoActor;
struct ScScript;

#define SEF_PARTICLE_KEY_COUNT 5000
#define SEF_EMITTER_COUNT 400
#define SEF_EMISSION_COUNT 900
#define SEF_GROUP_COUNT 40
#define SEF_GROUP_EMITTER_COUNT 32

/* The particle record (a key of the key ring): the random start values of one particle. The position and the colour
 * are vectors that the emission offset code fills whole, the rotation and the scale follow in their w lanes. */
typedef struct SefParticleKey {
    union {
        AlignedVector4 position; /* +0x00: the position offset from the position curve */
        struct {
            float pos[3];
            float rot; /* +0x0C: random rotation in radians */
        };
    };
    union {
        AlignedVector4 colour; /* +0x10: the second vector from the second curve */
        struct {
            float col[3];
            float sc; /* +0x1C: random scale */
        };
    };
} SefParticleKey;

/* A curve record of an effect file (read in place): its kind at +0x0C selects what sefGetEmissionOffset reads. */
typedef struct SefCurveRecord {
    unsigned int word00;
    int word04[2];
    int kind; /* +0x0C */
} SefCurveRecord;

struct SefEmission;

/* Bits of SefEmitter.endFlags: the texture flag of the texture information and the end marks (0x1000) of the main key
 * table, the rotation track, the fifth table and the scale track. */
#define SEF_EMITTER_TEXTURE_FLAG 0x01
#define SEF_EMITTER_KEYS_END 0x02
#define SEF_EMITTER_ROTATION_END 0x04
#define SEF_EMITTER_FIFTH_END 0x08
#define SEF_EMITTER_SCALE_END 0x10

/* One emitter (an entry of a spec list in a running group), 0x70 bytes in the original. The track pointers point into
 * the loaded effect file. */
typedef struct SefEmitter {
    AlignedVector4 rotation;    /* +0x00: quaternion from the matrix source */
    AlignedVector4 translation; /* +0x10: translation from the matrix source */
    unsigned long long tex0;    /* +0x20: texture word of the picture and its palette (x3_effect_texture names them) */
    float textureParamA;        /* +0x28 */
    float textureParamB;        /* +0x2C */
    float keyScale;             /* +0x30: float of the main key table, the scale of every emission */
    float negPeriod;            /* +0x34: minus the emission period */
    const SefCurveRecord *positionCurve; /* +0x38: position curve of a particle */
    const SefCurveRecord *colourCurve;   /* +0x3C: second curve of a particle */
    const short *keys;                   /* +0x40: main key table (count at [-1], matrix source at [-2]) */
    const short *rotationTrack;          /* +0x44: rotation track (random range in degrees, a float, before it) */
    const short *fifthTrack;             /* +0x48 */
    const short *scaleTrack;             /* +0x4C: scale track (base scale and random part, floats, before it) */
    short particlesPerEmission;          /* +0x50: at least 1, 0 for a free emitter */
    short frameStart;                    /* +0x52 */
    short frameEnd;                      /* +0x54: 0x2000 for no end */
    short framePeriod;                   /* +0x56 */
    short group;                         /* +0x58: index of the group */
    unsigned char endFlags;              /* +0x5A: SEF_EMITTER_ bits */
    unsigned char textureWidth;          /* +0x5B */
    unsigned char textureHeight;         /* +0x5C */
    unsigned char textureByte;           /* +0x5D: byte of the texture information */
    unsigned char kind;                  /* +0x5E */
    unsigned char unmodeled5F;           /* +0x5F */
    struct SefEmission *head;            /* +0x60: first emission of the emitter */
} SefEmitter;

/* One emission (a burst of particles of an emitter), 0x60 bytes in the original. */
typedef struct SefEmission {
    AlignedVector4 rotation;    /* +0x00 */
    AlignedVector4 translation; /* +0x10 */
    float work[8];              /* +0x20: the emission's own floats, read by the group step */
    float scale;                /* +0x40: the keyScale of the emitter */
    union {
        short cursors[4]; /* +0x44: the cursors of the tracks, -1 for a track with no keys to follow */
        int cursorWords[2];
    };
    short firstKey; /* +0x4C: first particle record of the emission */
    short keyCount; /* +0x4E: particle records it holds */
    short index;    /* +0x50: index in the emission pool */
    short word52;   /* +0x52 */
    struct SefEmission *next;  /* +0x54: next emission of the emitter */
    struct SefEmitter *emitter; /* +0x58: the emitter, null for a free emission */
    int word5C;                 /* +0x5C */
} SefEmission;

/* Bits of SefEffectGroup.flags. */
#define SEF_GROUP_KIND_MASK 0xFF
#define SEF_GROUP_VISIBLE 0x100
#define SEF_GROUP_FROZEN 0x200
#define SEF_GROUP_ORDER_MASK 0xC00
#define SEF_GROUP_ORDER_SORT 0x400
#define SEF_GROUP_ORDER_SORT_DRAW0 0x800

/* One effect group (an effect handle of class 1), 0x64 bytes in the original. A group is in use while liveEmitters is
 * not 0. */
typedef struct SefEffectGroup {
    int handleClass;               /* +0x00: 1 in a group, 0 in an effect record */
    struct XenoActor *sourceActor; /* +0x04 */
    struct XenoActor *targetActor; /* +0x08 */
    int time;                      /* +0x0C: time since the start in thousandths of a frame */
    float speed;                   /* +0x10: 1.0 when claimed */
    int effectKey;                 /* +0x14 */
    short emitters[SEF_GROUP_EMITTER_COUNT]; /* +0x18: emitter indices, -1 for none */
    short key;                     /* +0x58: index of the record the group is linked to, or -1 */
    short index;                   /* +0x5A: index of the group itself */
    short transform;               /* +0x5C: index of its transform record */
    signed char liveEmitters;      /* +0x5E */
    signed char mapper;            /* +0x5F: image list of the effect, the group holds one reference on it */
    unsigned int flags;            /* +0x60: SEF_GROUP_ bits */
} SefEffectGroup;

/* The group table (0x494C0 bytes in the original). */
typedef struct SefEffectGroupTable {
    SefParticleKey keys[SEF_PARTICLE_KEY_COUNT];
    SefEmitter emitters[SEF_EMITTER_COUNT];
    SefEmission emissions[SEF_EMISSION_COUNT];
    SefEffectGroup groups[SEF_GROUP_COUNT];
    signed char keyUsed[SEF_PARTICLE_KEY_COUNT]; /* +0x48120 */
    short ringStart;       /* +0x494A8: first free particle record */
    short ringCount;       /* +0x494AA: particle records in use */
    short emitterCursor;   /* +0x494AC */
    short emissionCursor;  /* +0x494AE */
    short emissionsInUse;  /* +0x494B0 */
    short groupsInUse;     /* +0x494B2: groups in use, the group scans run only when it is not 0 */
    short draw3DOverride;  /* +0x494B4 */
    short draw2DOverride[5]; /* +0x494B6 */
} SefEffectGroupTable;

extern SefEffectGroupTable x3_gSefEffectTable;

/* One transform record of a group (0x40 bytes), claimed while the w of its position is not 0. */
typedef struct SefEffectTransform {
    AlignedVector4 position; /* +0x00: w is 1.0 while the record is in use */
    AlignedVector4 scale;    /* +0x10 */
    AlignedVector4 colour;   /* +0x20: w is the alpha */
    float particleScale;     /* +0x30: particle count scale when the group is built again from a saved copy */
    int startFrame;          /* +0x34: start frame offset of the spec list, the group number of a debris burst */
    int effectKey;           /* +0x38 */
    int word3C;              /* +0x3C */
} SefEffectTransform;

extern SefEffectTransform x3_gSefEffectTransforms[SEF_GROUP_COUNT];

/* A group saved for the replay after a battle (0x50 bytes in the original): its transform and where it was built. */
typedef struct SefSavedGroup {
    AlignedVector4 position; /* +0x00 */
    AlignedVector4 scale;    /* +0x10 */
    AlignedVector4 colour;   /* +0x20 */
    float particleScale;     /* +0x30 */
    int startFrame;          /* +0x34 */
    int effectKey;           /* +0x38 */
    int group;               /* +0x3C: index of the group, the place it is built at again */
    int timeMs;              /* +0x40: its time */
    int pad[3];
} SefSavedGroup;

extern SefSavedGroup x3_gEffectTable[SEF_GROUP_COUNT];

/* The request of a debris burst (sefSpawnBurst): the key of the effect, the pieces, the groups the pieces are spread
 * over, the yaw, the position, the base scale of the pieces and the size of the volume. */
typedef struct SefBurstRequest {
    int resourceId;            /* +0x00 */
    int spawnCount;            /* +0x04 */
    int groupCount;            /* +0x08 */
    float yaw;                 /* +0x0C */
    AlignedVector4 position;   /* +0x10 */
    AlignedVector4 scale;      /* +0x20 */
    AlignedVector4 volumeSize; /* +0x30 */
} SefBurstRequest;

/* The studio block, 64 bytes of flag words (the files that read it name the bits). */
extern unsigned long long x3_gSbStudioBlock[8];

SefEffectGroup *x3_sefGetActorSlot(int index);
SefEffectGroup *x3_sefFindEffectById(int entryKey);
SefEffectTransform *x3_sefGetEffectTransform(unsigned int index);

int x3_sefGroupClaim(int linkKey, int effectKey);
int x3_sefGroupClaimAt(int index, int linkKey, int effectKey);
int x3_sefGroupIsAlive(const SefEffectGroup *group);
void x3_sefEffectInstanceRelease(SefEffectGroup *group);
int x3_sefEffectPoolClaim(void);
int x3_sefEffectNodeClaim(void);
void x3_sefEffectPoolRelease(unsigned int emitterIndex);
void x3_sefEffectNodeRelease(SefEmission *emission);
void x3_sefEffectPoolAddNode(SefEmitter *emitter);
int x3_sefTakeKeys(SefEmission *emission);
void x3_sefReleaseKeys(int keyStart, int keyCount);
int x3_sefEffectTransformClaim(void);
void x3_sefEffectTransformClear(unsigned int index);
SefEffectGroup *x3_sefBuildSpecEntries(SefEffectGroup *group, int groupIndex, const void *specList,
                                       const struct ScScript *tag, int effectKey, int frameBase, float scale);
int x3_sefGroupSpawn(const void *specList, const struct ScScript *tag, int linkKey, int effectKey,
                     struct XenoActor *sourceActor, struct XenoActor *targetActor);
int x3_sefSpawnBurst(SefBurstRequest *request);
void x3_sefReleaseSlotsByKey(int linkKey, int force);
void x3_sefSetSlotValueByKey(int linkKey, struct XenoActor *sourceActor);
void x3_sefSetEntryValueById(int linkKey, struct XenoActor *targetActor);
void x3_sefSetEntryWeightById(int linkKey, float speed);
void x3_sefSetSlotRecordPos(int linkKey, const void *position);
void x3_sefSetSlotRecordVectorQ(int linkKey, const void *scale);
void x3_sefSetSlotRecordVectorR(int linkKey, const void *colour);
void x3_sefSetSlotRecordVectorRW(int linkKey, float alpha);
void x3_sefSetSlotLinkedValueByKey(int linkKey, int value);
void x3_sefSetSlotLinkedFlagByKey(int linkKey, int value);
int x3_sefKeyedSlotIsFlagged(int linkKey);
void x3_sefEffectTablesClear(void);
void x3_clearEffectTable(void);
void x3_sefCompactActiveEffectRecords(void);
void x3_sefRunCompactedEffects(void);
short x3_sefGetDraw2DOverride(void);
short x3_sefGetDraw3DOverride(void);

#endif /* INCLUDE_MAIN_SEFEFFECTTABLE_H */
