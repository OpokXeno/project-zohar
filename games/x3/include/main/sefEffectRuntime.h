/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SEFEFFECTRUNTIME_H
#define INCLUDE_MAIN_SEFEFFECTRUNTIME_H

/* Types owned by main/sefEffectRuntime and shared with other TUs. */

#include "shared.h"

/* Sef entry table in .data at 0x4541A0: 24 entries of 0x15A0 bytes, then the entry count at +0x20710. */
typedef struct SefEntry {
    float matrices[51][4][4]; /* +0x000: the matrices of the entry's parts (sefCopyKindTableMatrix), the local matrices of
                                 the probe points */
    union {
        Vector4 slotVectors[64]; /* +0xCC0 */
        struct {
            Vector4 cameraPoints[51]; /* +0xCC0: the probe points in the camera view (sefRefreshProbePoints) */
            Vector4 localPoints[51];  /* +0xFF0: the probe points in the actor's space */
        };
    };
    Vector4 lightPoints[16];             /* +0x1320: the effect light points lent to the actor (sefAddLightPointsNearPoint) */
    Vector4 lightColors[16];             /* +0x1420: their colours, w is 0 */
    signed char lightPointFlags[16];     /* +0x1520: set for a point of the request's source or target */
    Vector4 clearedVector0;  /* +0x1530: zeroed by sefRebuildEntryTable */
    Vector4 clearedVector1;  /* +0x1540: zeroed by sefRebuildEntryTable */
    struct XenoActor *owner; /* +0x1550: the actor the entry belongs to, the key of sefFindEntryById */
    int effectEntryFlags;    /* +0x1554 */
    float halfHeight;        /* +0x1558: the scale sefGetEntryScale returns */
    union {
        signed char slotFlags[51];    /* +0x155C: bit 0 = slot set, one for each of the 51 points */
        unsigned char pointFlags[51]; /* +0x155C: 1 when the probe point was read this frame */
    };
    unsigned char unmodeled_158F[0x1590 - 0x158F];
    short modeValue;      /* +0x1590: the value given at registration, 2 marks an entry without lights */
    union {
        short lightPointCount; /* +0x1592: the light points held, cleared by sefResetEntryFlagsAndOrigin */
        short unmodeled_1592;  /* the old name seft.c still uses */
    };
    short modeZero;          /* +0x1594 */
    short lightHandoverFlag; /* +0x1596: set while the actor's light slots 3 to 5 hold the entry's points */
    unsigned char unmodeled_1598[0x15A0 - 0x1598];
} SefEntry;

/* The entry table of the effect system in .data at 0x4541A0: 24 entries of 0x15A0 bytes, then the entry count at
 * +0x20710. */
typedef struct SefEntryTable {
    SefEntry effectEntries[24];
    unsigned char unmodeled_20700[0x10];
    int effectEntryCount; /* +0x20710 */
    unsigned char unmodeled_20714[0x0C];
} SefEntryTable;

/* The game loop block (x3_gGameLoopRuntimeStorage) has one type, GameLoopBlock of main/gameLoop.h. */
#include "main/gameLoop.h"

/* Clears the status words of gRenderStateBlock; takes no argument. */
void x3_sefResetDrawState(void);

struct XenoActor;

/* One spawn request (the argument of sefSpawnEffectFromRequest); the unk_ words keep their offsets. */
typedef struct SefSpawnRequest {
    struct XenoActor *sourceActor; /* +0x00: the actor the effect is attached to */
    struct XenoActor *target;      /* +0x04 */
    struct XenoActor *children[4]; /* +0x08: children 0, 1, 2 and 3 of the sourceActor (the large unit's parts) */
    int unk_18;
    int unk_1C;
    int unk_20;
    int playState; /* +0x24: play state (0 attaches the effect to its actors; any other value places it with the vectors
                      below) */
    const char *effectName;      /* +0x28: name of the effect; when not null the effect key is
                                    srsParseEffectFileName(effectName) */
    int effectKey;               /* +0x2C: effect key */
    float speed;                 /* +0x30: speed (1.0 by default) */
    int reuseRecord;             /* +0x34: record to reuse, or -1 for a new one */
    unsigned short spawnCounter; /* +0x38: copied into the scheduler entry */
    unsigned short unk_3A;
    unsigned short unk_3C;
    unsigned short unk_3E;
    AlignedVector4 vector40; /* +0x40 */
    AlignedVector4 vector50; /* +0x50 */
    AlignedVector4 vector60; /* +0x60 */
    AlignedVector4 vector70; /* +0x70 */
} SefSpawnRequest;

/* An effect handle: the first word of an effect record (0) and of an effect group (1) tells them apart. The handle
 * functions take the record (SefEffectRecord of main/sefGeometry.h) or the group (SefEffectGroup of
 * main/sefEffectTable.h) through this type and cast by the class. */
typedef struct SefEffectObject {
    int handleClass;
} SefEffectObject;

void x3_sefRunEffectFrames(SefEffectObject *effectObject, float frames, float frameStep);
void x3_sefRequestInitAttached(SefSpawnRequest *request);
void x3_sefRequestInitPlaced(SefSpawnRequest *request);
void x3_sefRequestInitPlacedStop(SefSpawnRequest *request);
SefEffectObject *x3_sefSpawnEffectFromRequest(SefSpawnRequest *request);
int x3_sefActorFlagsGet(struct XenoActor *actor);

/* Releases the effects of the records whose owner key is effectKey (-1 for every record). */
void x3_sefReleaseOwnerEffects(int effectKey);

#endif
