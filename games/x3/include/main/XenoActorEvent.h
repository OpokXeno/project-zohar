/* The event player of the game: the event descriptor, the event file and its clusters (XenoActorEvent.c,
 * XenoActorEvent_Effect.c, XenoActorEvent_ReadItem.c, eventClusterRecords.c, EventViewer.c, xglCdReadRing.c and
 * xenoActorAdxSound.c).
 *
 * Port: the original kept the whole state of the player in one static block (sXevDesc in its asserts) and reached it
 * through many overlapping views of fixed offsets, some of them under separate symbols. Here it is one structure with
 * named members, defined once in XenoActorEvent.c. The offsets of the original block are given beside each member.
 * The members that held addresses are real pointers, so the structure is larger than the original's 0x4160 bytes. The
 * event file header and the clusters are file data read from the disc: they hold only 32-bit values and keep their
 * size, checked below. */
#ifndef INCLUDE_MAIN_XENOACTOREVENT_H
#define INCLUDE_MAIN_XENOACTOREVENT_H

#include "main/xenoActor.h"

#include <stddef.h>

/* One entry of the element list of the event header: a resource name and the number of actors that share it. */
typedef struct XevElement {
    char name[0x20]; /* +0x00 */
    u32 count;       /* +0x20 */
} XevElement;

/* The element list of the event header (+0x50), the resource list the loaders walk. */
typedef struct XevResourceList {
    u32 count;                /* +0x00 */
    u8 unk_04[0x0C];          /* +0x04 */
    XevElement elements[111]; /* +0x10: as many as fit before the cut list */
} XevResourceList;

/* The 0x1800-byte header of an event file (.xev). */
typedef struct XevHeader {
    char magic[4];        /* +0x00: "XEV " */
    float version;        /* +0x04 */
    u32 clusterCount;     /* +0x08 */
    s32 firstFrame;       /* +0x0C: the event range starts here (0 in every file) */
    s32 endFrame;         /* +0x10: and ends here */
    u32 clusterBytes;     /* +0x14: size of the cluster stream after the header */
    u8 unk_18[0x38];      /* +0x18 */
    XevResourceList list; /* +0x50 */
    u8 unk_FFC[4];        /* +0xFFC */
    u32 cutCount;         /* +0x1000 */
    u32 cutFrames[0x1FF]; /* +0x1004: the first frame of each shot */
} XevHeader;

/* The 0xB0-byte header of a cluster. Each pair is the count of a kind of element record and the offset of the first
 * one from the start of the cluster. */
typedef struct XevCluster {
    char magic[4];          /* +0x00: "CLST" */
    s32 startFrame;         /* +0x04 */
    s32 endFrame;           /* +0x08: the last frame, inclusive */
    s32 dataSize;           /* +0x0C: the cluster takes 0xB0 + dataSize bytes */
    u32 cameraCount;        /* +0x10: ECAM */
    s32 cameraOffset;       /* +0x14 */
    u32 characterCount;     /* +0x18: ECHR */
    s32 characterOffset;    /* +0x1C */
    u32 lightCount;         /* +0x20: ELGT */
    s32 lightOffset;        /* +0x24 */
    u32 unusedCount;        /* +0x28 */
    s32 unusedOffset;       /* +0x2C */
    u32 effectCount;        /* +0x30: EEFF */
    s32 effectOffset;       /* +0x34 */
    u32 setCount;           /* +0x38: EMAP */
    s32 setOffset;          /* +0x3C */
    u32 renderGlobalCount;  /* +0x40: ERGL */
    s32 renderGlobalOffset; /* +0x44 */
    u32 filterCount;        /* +0x48: EPEF */
    s32 filterOffset;       /* +0x4C */
    u32 windCount;          /* +0x50 */
    s32 windOffset;         /* +0x54 */
    u32 collisionCount;     /* +0x58: ECOL */
    s32 collisionOffset;    /* +0x5C */
    u8 unk_60[0x50];        /* +0x60 */
} XevCluster;

/* The fixed part of a character record (ECHR, 0x80 bytes). The actor keeps it as its xst entry. */
typedef struct XevCharacterRecord {
    char tag[4];      /* +0x00 */
    u8 unk_04[0x18];  /* +0x04 */
    s32 variableSize; /* +0x1C */
    u32 actorIndex;   /* +0x20 */
    u8 unk_24[0x0C];  /* +0x24 */
    s32 lookupId;     /* +0x30: the id an effect record finds its actor by */
    u8 unk_34[0x4C];  /* +0x34 */
} XevCharacterRecord;

/* The fixed part of a set record (EMAP, 0x60 bytes). */
typedef struct XevSetRecord {
    char tag[4];          /* +0x00 */
    u8 unk_04[8];         /* +0x04 */
    u32 actorIndex;       /* +0x0C */
    s32 variableSize;     /* +0x10 */
    u32 placementCount;   /* +0x14 */
    s32 placementOffset;  /* +0x18 */
    s32 extraFlag;        /* +0x1C */
    s32 extraOffset;      /* +0x20 */
    s32 lookupId;         /* +0x24: the id an effect record finds its actor by, when lookupKind is 1 */
    s32 lookupKind;       /* +0x28 */
    u8 unk_2C[0x34];      /* +0x2C */
} XevSetRecord;

/* The fixed part of an effect record (EEFF, 0x60 bytes). */
typedef struct XevEffectRecord {
    char tag[4];      /* +0x00 */
    u8 unk_04[0x10];  /* +0x04 */
    s32 variableSize; /* +0x14 */
    s32 actorId;      /* +0x18: the actor the effect follows, -1 for none */
    u8 unk_1C[4];     /* +0x1C */
    s32 group;        /* +0x20: the effect ee<group>_<part> */
    s32 part;         /* +0x24 */
    u8 unk_28[0x38];  /* +0x28 */
} XevEffectRecord;

_Static_assert(sizeof(XevHeader) == 0x1800, "the event header keeps its file size");
_Static_assert(offsetof(XevHeader, list) == 0x50, "the element list of the event header");
_Static_assert(offsetof(XevHeader, cutCount) == 0x1000, "the cut list of the event header");
_Static_assert(sizeof(XevCluster) == 0xB0, "the cluster header keeps its file size");
_Static_assert(sizeof(XevCharacterRecord) == 0x80, "the character record keeps its file size");
_Static_assert(sizeof(XevSetRecord) == 0x60, "the set record keeps its file size");
_Static_assert(sizeof(XevEffectRecord) == 0x60, "the effect record keeps its file size");

struct SefEffectObject;

/* One effect group of the descriptor (0x90 bytes in the original): the values of one effect record at the current
 * frame and the effects spawned for it. The first 0x40 bytes are copied whole into a spawn request. */
typedef struct XevEffectGroup {
    float position[4];                   /* +0x00 */
    float rotation[4];                   /* +0x10 */
    float scale[4];                      /* +0x20 */
    float colour[4];                     /* +0x30 */
    float speed;                         /* +0x40 */
    u8 visible;                          /* +0x44 */
    u8 unk_45;                           /* +0x45 */
    u16 startFrames;                     /* +0x46 */
    struct SefEffectObject *handles[16]; /* +0x48 */
} XevEffectGroup;

/* The event descriptor. */
typedef struct XevDesc {
    XevHeader header;              /* +0x0000: the header of the .xev, read by the prefetch */
    XevCluster *ringEntry[4];      /* +0x1800: the four cluster buffers of the read ring */
    char pathXev[0x40];            /* +0x1810: buffer A, evt\NAME.xev */
    char pathXep[0x40];            /* +0x1850: buffer B, evt\NAME.xep */
    char name[0x40];               /* +0x1890: buffer C, the bare event name */
    XevHeader *eventHeader;        /* +0x18D0: the header, once the prefetch has read it */
    XevCluster *cluster;           /* +0x18D4: the current cluster */
    XenoActor *actors[128];        /* +0x18D8: the registered actors */
    XevEffectGroup effects[64];    /* +0x1B00 */
    u32 ringReadIndex;             /* +0x3F00: the buffer the next disc read fills */
    u32 ringEntryIndex;            /* +0x3F04: the buffer of the current cluster */
    s32 readStage;                 /* +0x3F08: 0 idle, 1 reading, 2 start the next read */
    u32 actorCount;                /* +0x3F0C */
    s32 loadedBytes;               /* +0x3F10 */
    u32 itemCount;                 /* +0x3F14: the resource items the header announces */
    u32 readOffset;                /* +0x3F18: in the .xev */
    s32 state;                     /* +0x3F1C: 1 after opening, raised at every cluster change */
    s32 clusterFrame;              /* +0x3F20: the frame within the current cluster */
    s32 globalFrame;               /* +0x3F24 */
    u32 *cutCount;                 /* +0x3F28: the cut count of the header */
    u32 *cutFrames;                /* +0x3F2C: the cut frames of the header */
    s32 extraUpdates;              /* +0x3F30: extra updates of the current second */
    s32 extraUpdatesLatched;       /* +0x3F34 */
    s32 extraUpdatesTotal;         /* +0x3F38 */
    s32 characterBytes;            /* +0x3F3C */
    s32 modelBytes;                /* +0x3F40 */
    s32 effectBytes;               /* +0x3F44 */
    s32 payloadBytes;              /* +0x3F48: the payload size of the unpacked .xep */
    s32 mode;                      /* +0x3F4C: the mode word */
    s32 frameStatus;               /* +0x3F50: the frame status word */
    XenoMatrix *matrixTable[128];  /* +0x3F54: one matrix block per resource source */
    u8 *streamCursor;              /* +0x4154: the unpacked .xep payload */
    s32 packFileSize;              /* +0x4158: the size of the .xep, -1 when not known yet */
    s32 packPayloadSize;           /* +0x415C: word 1 of the .xep, -1 when not known yet */
} XevDesc;

extern XevDesc x3_gXevDesc;

/* The four cluster buffers of the read ring, 256 KiB each (0x980000 to 0xA80000 in the original). The resource
 * loader of the event uses the same 1 MiB before the ring starts, for the pieces of the pack and for a costume. */
#define XEV_RING_BUFFER_BYTES 0x40000
#define XEV_READ_AREA_BYTES (4 * XEV_RING_BUFFER_BYTES)
u8 *x3_xevReadArea(void);

/* Readers of the descriptor that other files call. */
s32 x3_xevGetMode(void);
void x3_xevSetMode(s32 mode);
void x3_xevAddModeBits(s32 bitsToSet);
s32 x3_xevGetFrameStatus(void);
s32 x3_xevModeIsGame(void);
s32 x3_xevModeLooseFiles(void);
s32 x3_xevHalfRateMode(void);
s32 x3_xevGetGlobalFrame(void);
s32 x3_xevCurrentCut(void);
/* PORT: cut detection for the frame evaluated by x3_xenoActorEventFrameUpdate before
 * x3_xenoActorEventAudioSyncStep advances globalFrame. */
void x3_xevStepCutBegin(void);
int x3_xevStepCutHit(void);
int x3_xevEvaluatedCut(void);
char *x3_xenoActorEventGetBufferA(void);
char *x3_xenoActorEventGetBufferB(void);
char *x3_xenoActorEventGetBufferC(void);
XenoActor *x3_eventActorRegister(void);
void x3_xenoActorMatrixTableLoad(XenoActor *actor, s32 index);
void x3_xenoActorMatrixTableStore(XenoActor *actor, s32 index);
s32 x3_xglCdGetCachedFileSize(void);
s32 x3_xglCdGetSectorAlignedFileSize(void);
void x3_xenoActorEventOpenFile(const char *path);
void x3_xenoActorEventPrefetchBlock(void);
u8 *x3_xenoActorEventReadDispatch(u8 *request);
void x3_xenoActorEventReadNextChunk(void);
void x3_xenoActorEventFrameUpdate(s32 paused);
void x3_xenoActorEventAdvanceCounters(void);
void x3_xenoActorEventResetEffects(void);
void x3_xevResetEffectsOnReset(void);
void x3_xevResetGameMode(void);
void x3_xglCdInitReadRing(void);
void x3_eventDescReset(void);

/* The record walkers of eventClusterRecords.c and the two of the effect and resource files. */
u8 *x3_eventRecordAt144(const XevCluster *cluster, u32 recordSteps);
u8 *x3_xenoActorEntryAt336(const XevCluster *cluster, u32 recordSteps);
u8 *x3_actorRecordsEnd(const XevCluster *cluster, u32 recordSteps);
u8 *x3_xenoActorEntryAt96(const XevCluster *cluster, u32 recordSteps);
u8 *x3_tiSlotTableEnd(const XevCluster *cluster, s32 unused_arg1, u32 slotSteps);
XevSetRecord *x3_xenoActorCountedEntryAt96(const XevCluster *cluster, s32 unused_arg1, u32 recordSteps);
XevCharacterRecord *x3_xenoActorCountedEntryAt128(const XevCluster *cluster, s32 unused_arg1, u32 recordSteps);
u8 *x3_xevResourceAt(const XevCluster *cluster, u32 itemsToSkip);
XevEffectRecord *x3_xenoActorEventTableGetEntry(const XevCluster *cluster, u32 entriesToSkip);

#endif
