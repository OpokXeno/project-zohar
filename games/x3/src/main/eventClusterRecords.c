#include "common.h"
#include "x3_original_defect.h"
#include "main/XenoActorEvent.h"

#include "main/xenoActorLight.h"
/* The walkers of the element records of a cluster, the reset of the event descriptor, the mode word setters and the
 * actor registration.
 *
 * Port: the walkers take the cluster header and read the offset of the first record from its named member. The
 * records are file data of 32-bit values, so a record is reached by its size in the file. The descriptor is the one
 * structure of XenoActorEvent.h instead of a view of fixed offsets. */

/* The fixed part of each kind of element record: its size and where the size of its variable part is. */
typedef struct XevVariableSize {
    s32 variableSize;
} XevVariableSize;

#define XEV_WIND_RECORD_BYTES 0x90
#define XEV_WIND_VARIABLE_AT 0x50
#define XEV_COLLISION_RECORD_BYTES 0x150
#define XEV_COLLISION_VARIABLE_AT 0x110
#define XEV_FILTER_RECORD_BYTES 0xD4
#define XEV_FILTER_VARIABLE_AT 0x90
#define XEV_RENDER_RECORD_BYTES 0x60
#define XEV_RENDER_VARIABLE_AT 0x10
#define XEV_CAMERA_RECORD_BYTES 0x20
#define XEV_CAMERA_VARIABLE_AT 0x10

/* The record recordSteps records after first: each step adds the fixed part of a record and its variable size. */
static u8 *xevWalkRecords(u8 *first, u32 recordSteps, s32 recordStride, s32 variableAt) {
    u32 stepsDone;
    u8 *cursor;

    stepsDone = 0;
    cursor = first;
    if (recordSteps != 0) {
        do {
            stepsDone += 1;
            cursor = (cursor + recordStride) + ((const XevVariableSize *)(cursor + variableAt))->variableSize;
        } while (stepsDone < recordSteps);
    }
    return cursor;
}

/* Returns the wind record recordSteps records after the first (0x90-byte records, variable size at +0x50). */
u8 *x3_eventRecordAt144(const XevCluster *cluster, u32 recordSteps) {
    return xevWalkRecords((u8 *)cluster + cluster->windOffset, recordSteps, XEV_WIND_RECORD_BYTES,
                          XEV_WIND_VARIABLE_AT);
}

/* The same walk for the collision records (0x150 bytes, variable size at +0x110). */
u8 *x3_xenoActorEntryAt336(const XevCluster *cluster, u32 recordSteps) {
    return xevWalkRecords((u8 *)cluster + cluster->collisionOffset, recordSteps, XEV_COLLISION_RECORD_BYTES,
                          XEV_COLLISION_VARIABLE_AT);
}

/* The same walk for the screen-filter records (0xD4 bytes, variable size at +0x90). */
u8 *x3_actorRecordsEnd(const XevCluster *cluster, u32 recordSteps) {
    return xevWalkRecords((u8 *)cluster + cluster->filterOffset, recordSteps, XEV_FILTER_RECORD_BYTES,
                          XEV_FILTER_VARIABLE_AT);
}

/* The same walk for the render global records (0x60 bytes, variable size at +0x10). */
u8 *x3_xenoActorEntryAt96(const XevCluster *cluster, u32 recordSteps) {
    return xevWalkRecords((u8 *)cluster + cluster->renderGlobalOffset, recordSteps, XEV_RENDER_RECORD_BYTES,
                          XEV_RENDER_VARIABLE_AT);
}

/* The same walk for the camera records (0x20 bytes, variable size at +0x10). */
u8 *x3_tiSlotTableEnd(const XevCluster *cluster, s32 unused_arg1, u32 slotSteps) {
    (void)unused_arg1;
    return xevWalkRecords((u8 *)cluster + cluster->cameraOffset, slotSteps, XEV_CAMERA_RECORD_BYTES,
                          XEV_CAMERA_VARIABLE_AT);
}

/* The set record recordSteps records after the first, or 0 unless recordSteps is below the count of set records. */
XevSetRecord *x3_xenoActorCountedEntryAt96(const XevCluster *cluster, s32 unused_arg1, u32 recordSteps) {
    (void)unused_arg1;
    if (recordSteps < cluster->setCount) {
        return (XevSetRecord *)xevWalkRecords((u8 *)cluster + cluster->setOffset, recordSteps, sizeof(XevSetRecord),
                                              offsetof(XevSetRecord, variableSize));
    }
    return 0;
}

/* The character record recordSteps records after the first, or 0 unless recordSteps is below their count. */
XevCharacterRecord *x3_xenoActorCountedEntryAt128(const XevCluster *cluster, s32 unused_arg1, u32 recordSteps) {
    (void)unused_arg1;
    if (recordSteps < cluster->characterCount) {
        return (XevCharacterRecord *)xevWalkRecords((u8 *)cluster + cluster->characterOffset, recordSteps,
                                                    sizeof(XevCharacterRecord),
                                                    offsetof(XevCharacterRecord, variableSize));
    }
    return 0;
}

/* Resets the cluster read ring counters of the event descriptor (the state word to 1, the counters and the frame
 * status word to 0), then resets the event effects. */
void x3_xglCdInitReadRing(void) {
    x3_gXevDesc.state = 1;
    x3_gXevDesc.globalFrame = 0;
    x3_gXevDesc.extraUpdates = 0;
    x3_gXevDesc.extraUpdatesLatched = 0;
    x3_gXevDesc.extraUpdatesTotal = 0;
    x3_gXevDesc.frameStatus = 0;
    x3_xenoActorEventResetEffects();
}

/* Stores mode in the mode word of the event player. */
void x3_xevSetMode(s32 mode) {
    x3_gXevDesc.mode = mode;
}

/* ORs bitsToSet into the mode word of the event player. */
void x3_xevAddModeBits(s32 bitsToSet) {
    s32 combined;

    combined = x3_gXevDesc.mode | bitsToSet;
    x3_gXevDesc.mode = combined;
}

void x3_xglDebFileNameSet(const char *path);

/* Sets mode bit 0x1 (game mode), sets the effect file path to host0:/home/xeno/work/_particle/ and resets the whole
 * event descriptor. */
void x3_xevResetGameMode(void) {
    s32 combined;

    combined = x3_gXevDesc.mode | 1;
    x3_gXevDesc.mode = combined;
    x3_xglDebFileNameSet("host0:/home/xeno/work/_particle/");
    x3_eventDescReset();
}

/* Returns the frame status word of the event player. */
s32 x3_xevGetFrameStatus(void) {
    return x3_gXevDesc.frameStatus;
}

/* Returns the mode word of the event player. */
s32 x3_xevGetMode(void) {
    return x3_gXevDesc.mode;
}

XenoActor *x3_XenoActorAlloc(void);

/* Resets the event descriptor between events: the read ring counters, the cluster pointers, the registered actors,
 * the counters and the matrix tables, then the effects and the event light state. */
void x3_eventDescReset(void) {
    s32 i;

    x3_xglCdInitReadRing();
    x3_gXevDesc.clusterFrame = 0;
    x3_gXevDesc.eventHeader = 0;
    x3_gXevDesc.cluster = 0;
    x3_gXevDesc.actorCount = 0;
    x3_gXevDesc.loadedBytes = 0;
    x3_gXevDesc.itemCount = 0;
    x3_gXevDesc.ringEntry[0] = 0;
    x3_gXevDesc.ringEntry[1] = 0;
    x3_gXevDesc.readStage = 0;
    x3_gXevDesc.characterBytes = 0;
    x3_gXevDesc.modelBytes = 0;
    x3_gXevDesc.effectBytes = 0;
    x3_gXevDesc.payloadBytes = 0;
    x3_gXevDesc.streamCursor = 0;
    x3_gXevDesc.frameStatus = 0;
    for (i = 0; i < 128; i++) {
        x3_gXevDesc.actors[i] = 0;
        x3_gXevDesc.matrixTable[i] = 0;
    }
    x3_xevResetEffectsOnReset();
    x3_xenoActorLightStateInit();
}

/* Gets a new actor from XenoActorAlloc and appends it to the registered actors. */
XenoActor *x3_eventActorRegister(void) {
    XenoActor *actor;

    actor = x3_XenoActorAlloc();
    /* B51: an event that registers more than 128 actors. The original appended without a limit and wrote
     * past the table into the effect groups. Here an actor past the table is not registered. */
    if (x3_gXevDesc.actorCount >= sizeof(x3_gXevDesc.actors) / sizeof(x3_gXevDesc.actors[0])) {
        X3_ORIGINAL_DEFECT(B51, "an event registers more actors than its table holds");
        return actor;
    }
    x3_gXevDesc.actors[x3_gXevDesc.actorCount] = actor;
    x3_gXevDesc.actorCount += 1;
    return actor;
}
