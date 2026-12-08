#include "common.h"
#include <stdlib.h>
#include "shared.h"

#include "main/filter.h"
#include "main/gs_packet_setup.h"
#include "main/m_math.h"
#include "main/sefEffectRuntime.h"
#include "main/sefEffectTable.h"
#include "main/sefGeometry.h"
#include "main/sefLinkedObject.h"
#include "main/sv_get_image_item.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"
#include "main/xgl_render.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "x3_draw.h"
#include "x3_frame.h"
#include "x3_page.h"

extern s32 x3_sefEffectRecordCount;
extern SefEffectRecord *x3_sefEffectRecords;
void x3_sefReleaseEffectRecord(s32 recordIndex);
s32 x3_sefRunEffectRecords(SefEffectRecord *only);
void x3_sefResetEffectWorld(void);
void x3_srsReleaseFileByName(signed char *name, s32 value);
void x3_slotReleaseFixedSlots(void);

/* The bit of the record flags that sefHandleSetFrozen sets and clears. */
#define SEF_RECORD_FROZEN 0x400000
/* The bit of the record flags that sefBufferOwnedEffects saves and sefReplayBufferedEffects restores. */
#define SEF_RECORD_FIXED_TIMING 0x4000000

/* Applies the masked link updates: flag 0x400000 sets the link flag to (linkedValue == 0), flag 0x200000 sets the
 * linked value. */
void x3_sefHandleApplyFlags(SefEffectObject *effectObject, s32 flagMask, s32 linkedValue) {
    if (effectObject != 0) {
        if (flagMask & 0x400000) {
            x3_sefHandleSetFrozen(effectObject, linkedValue == 0);
        }
        if (flagMask & 0x200000) {
            x3_sefHandleSetVisible(effectObject, linkedValue);
        }
    }
}

/* Applies sefHandleApplyFlags to the effect records and the groups of one effect key (the "linkedObject" argument of
 * the objectApplyLinked* wrappers is such a key). A key with bits 28-29 equal to 3 names a file and selects the records
 * whose image list carries that key, otherwise the records whose effect key is the key are selected (every record when
 * the key is negative). The groups are matched by their effect key in the same way. */
void x3_sefApplyLinkedFlagsByKey(s32 effectKey, s32 flagMask, s32 linkedValue) {
    s32 i;
    SefEffectGroup *group;

    if (effectKey > 0 && ((effectKey >> 28) & 3) == 3) {
        for (i = 0; i < x3_sefEffectRecordCount; i++) {
            if (x3_sefEffectRecords[i].inUse != 0) {
                if (x3_svResourceTypeLists[x3_sefEffectRecords[i].mapper].effectKey == effectKey) {
                    x3_sefHandleApplyFlags((SefEffectObject *)&x3_sefEffectRecords[i], flagMask, linkedValue);
                }
            }
        }
        return;
    }
    for (i = 0; i < x3_sefEffectRecordCount; i++) {
        if (x3_sefEffectRecords[i].inUse != 0) {
            if (effectKey < 0 || x3_sefEffectRecords[i].effectKey == effectKey) {
                x3_sefHandleApplyFlags((SefEffectObject *)&x3_sefEffectRecords[i], flagMask, linkedValue);
            }
        }
    }
    for (i = 0; i < SEF_GROUP_COUNT; i++) {
        group = x3_sefGetActorSlot(i);
        if (group != 0 && (group->effectKey == effectKey || effectKey < 0)) {
            x3_sefHandleApplyFlags((SefEffectObject *)group, flagMask, linkedValue);
        }
    }
}

/* Applies sefHandleApplyFlags to the effect records and the groups that belong to the source actor and to effect key
 * effectKey (every effect key when effectKey < 0). */
void x3_sefApplyLinkedFlagsByGroup(struct XenoActor *sourceActor, s32 effectKey, s32 flagMask, s32 linkedValue) {
    s32 i;
    SefEffectRecord *effectRecord;
    SefEffectGroup *group;

    for (i = 0; i < x3_sefEffectRecordCount; i++) {
        effectRecord = &x3_sefEffectRecords[i];
        if (effectRecord->inUse != 0 && effectRecord->sourceActor == sourceActor &&
            (effectRecord->effectKey == effectKey || effectKey < 0)) {
            x3_sefHandleApplyFlags((SefEffectObject *)effectRecord, flagMask, linkedValue);
        }
    }
    for (i = 0; i < SEF_GROUP_COUNT; i++) {
        group = x3_sefGetActorSlot(i);
        if (group != 0 && group->sourceActor == sourceActor && (group->effectKey == effectKey || effectKey < 0)) {
            x3_sefHandleApplyFlags((SefEffectObject *)group, flagMask, linkedValue);
        }
    }
}

/* Applies the linked value (flag 0x200000) to the objects that sefApplyLinkedFlagsByKey selects for the effect key. */
void x3_objectApplyLinkedValue(s32 effectKey, s32 linkedValue) {
    x3_sefApplyLinkedFlagsByKey(effectKey, 0x200000, linkedValue);
}

/* Applies the linked value (flag 0x200000) to the records and groups of the source actor and the effect key. */
void x3_objectApplyLinkedValueIndexed(struct XenoActor *sourceActor, s32 effectKey, s32 linkedValue) {
    x3_sefApplyLinkedFlagsByGroup(sourceActor, effectKey, 0x200000, linkedValue);
}

/* Applies the link flag (0x400000, set when linkEnabled is nonzero) to the objects that sefApplyLinkedFlagsByKey
 * selects for the effect key. */
void x3_objectApplyLinkedFlag(s32 effectKey, s32 linkEnabled) {
    x3_sefApplyLinkedFlagsByKey(effectKey, 0x400000, linkEnabled);
}

/* Applies the link flag (0x400000, set when linkEnabled is nonzero) to the records and groups of the source actor and
 * the effect key. */
void x3_objectApplyLinkedFlagIndexed(struct XenoActor *sourceActor, s32 effectKey, s32 linkEnabled) {
    x3_sefApplyLinkedFlagsByGroup(sourceActor, effectKey, 0x400000, linkEnabled);
}

/* Returns 1 when an effect record in use or a group has both the source actor and the effect key, 0 otherwise. */
s32 x3_sefGroupHasMatch(struct XenoActor *sourceActor, s32 effectKey) {
    s32 i;
    SefEffectRecord *effectRecord;
    SefEffectGroup *group;

    if (sourceActor != 0 && effectKey > 0) {
        effectRecord = x3_sefEffectRecords;
        for (i = 0; i < x3_sefEffectRecordCount; i++) {
            if (effectRecord->inUse != 0 && effectRecord->effectKey == effectKey &&
                effectRecord->sourceActor == sourceActor) {
                return 1;
            }
            effectRecord++;
        }
        for (i = 0; i < SEF_GROUP_COUNT; i++) {
            group = x3_sefGetActorSlot(i);
            if (group != 0 && group->effectKey == effectKey && group->sourceActor == sourceActor) {
                return 1;
            }
        }
    }
    return 0;
}

/* Releases the effect records in use and the groups that have the source actor and the effect key. */
void x3_sefReleaseGroupMatches(struct XenoActor *sourceActor, s32 effectKey) {
    s32 i;
    SefEffectGroup *group;

    if (sourceActor != 0 && effectKey > 0) {
        for (i = 0; i < x3_sefEffectRecordCount; i++) {
            if (x3_sefEffectRecords[i].inUse != 0 && x3_sefEffectRecords[i].effectKey == effectKey &&
                x3_sefEffectRecords[i].sourceActor == sourceActor) {
                x3_sefReleaseSlotsByKey(i, 1);
                x3_sefReleaseEffectRecord(i);
            }
        }
        for (i = 0; i < SEF_GROUP_COUNT; i++) {
            group = x3_sefGetActorSlot(i);
            if (group != 0 && group->effectKey == effectKey && group->sourceActor == sourceActor) {
                x3_sefEffectInstanceRelease(group);
            }
        }
    }
}

/* Initialises a debris burst request (the request of sefSpawnBurst): one effect, one piece, one group, no turn, at the
 * origin, with the scale (1, 1, 1, 1) and no volume. Returns the scale of the request. */
void *x3_sefBurstRequestInit(SefBurstRequest *request) {
    request->resourceId = 0;
    request->spawnCount = 1;
    request->groupCount = 1;
    request->yaw = 0.0f;
    Vu0SetOrigin(&request->position);
    request->scale.x = 1.0f;
    request->scale.y = 1.0f;
    request->scale.z = 1.0f;
    request->scale.w = 1.0f;
    Vu0SetOrigin(&request->volumeSize);
    return &request->scale;
}

/* Spawns a debris burst from the request prepared by sefBurstRequestInit and filled by the caller. The piece count is
 * the groupCount of the request, the second argument only repeats it. */
void x3_sefSpawnDebris(SefBurstRequest *request, s32 spawnTotal) {
    (void)spawnTotal;
    x3_sefSpawnBurst(request);
}

/* Resets the effect world and releases the files of lists 4 to 43 (srsReleaseFileByName with a null name). */
void x3_sefResetWorldAndFiles(void) {
    x3_sefResetEffectWorld();
    x3_srsReleaseFileByName(0, 1);
}

/* One buffered effect of the buffer: the four vectors and the spawn keys of an owned record, saved by
 * sefBufferOwnedEffects and respawned by sefReplayBufferedEffects. */
typedef struct SefBufferedEffect {
    AlignedVector4 vectors[4];
    struct XenoActor *sourceActor;
    struct XenoActor *targetActor;
    s32 effectKey;
    s32 reuseRecord;
    s32 frames;
    u8 fixedTimingFlag; /* nonzero: replayed for 20 frames at speed 10 instead of frames / 1000 */
} SefBufferedEffect;

#define SEF_BUFFERED_EFFECT_COUNT 40

static SefBufferedEffect gEffectBuffer[SEF_BUFFERED_EFFECT_COUNT];

/* Clears the buffer of saved effects and the saved groups. */
void x3_sefEffectBufferClear(void) {
    memset(gEffectBuffer, 0, sizeof(gEffectBuffer));
    x3_clearEffectTable();
}

/* Saves the owned effect records (in use, effect key > 0) into the buffer: the four vectors, the source and target
 * actors, the effect key, the record index, the time and the fixed timing flag, then runs
 * sefCompactActiveEffectRecords. */
void x3_sefBufferOwnedEffects(void) {
    s32 i;
    s32 copiedRecordCount;
    const SefEffectRecord *record;

    x3_sefEffectBufferClear();
    copiedRecordCount = 0;
    for (i = 0; i < SEF_EFFECT_RECORD_POOL_COUNT; i++) {
        record = &x3_sefEffectRecords[i];
        if (record->inUse != 0 && record->effectKey > 0 && copiedRecordCount < SEF_BUFFERED_EFFECT_COUNT) {
            SefBufferedEffect *buffered = &gEffectBuffer[copiedRecordCount];

            QuadwordCopyT0(&buffered->vectors[0], &record->position);
            QuadwordCopyT0(&buffered->vectors[1], &record->rotation);
            QuadwordCopyT0(&buffered->vectors[2], &record->scale);
            QuadwordCopyT0(&buffered->vectors[3], &record->color);
            buffered->effectKey = record->effectKey;
            buffered->reuseRecord = record->recordIndex;
            buffered->frames = record->time;
            buffered->sourceActor = record->actors[0];
            buffered->targetActor = record->actors[1];
            buffered->fixedTimingFlag = (record->flags & SEF_RECORD_FIXED_TIMING) >> 26;
            copiedRecordCount++;
        }
    }
    x3_sefCompactActiveEffectRecords();
}

/* Replays the buffered effects: each one with an effect key is respawned from its vectors and actors and runs for its
 * frames (20 frames at speed 10 when fixedTimingFlag is set). Then sefRunCompactedEffects runs. */
void x3_sefReplayBufferedEffects(void) {
    s32 i;
    SefSpawnRequest spawnRequest;
    SefEffectObject *spawned;

    x3_sefRequestInitPlaced(&spawnRequest);
    for (i = 0; i < SEF_BUFFERED_EFFECT_COUNT; i++) {
        s32 effectKey = gEffectBuffer[i].effectKey;

        if (effectKey > 0) {
            QuadwordCopyT0(&spawnRequest.vector40, &gEffectBuffer[i].vectors[0]);
            QuadwordCopyT0(&spawnRequest.vector50, &gEffectBuffer[i].vectors[1]);
            QuadwordCopyT0(&spawnRequest.vector60, &gEffectBuffer[i].vectors[2]);
            QuadwordCopyT0(&spawnRequest.vector70, &gEffectBuffer[i].vectors[3]);
            spawnRequest.sourceActor = gEffectBuffer[i].sourceActor;
            spawnRequest.target = gEffectBuffer[i].targetActor;
            spawnRequest.effectKey = effectKey;
            spawnRequest.reuseRecord = gEffectBuffer[i].reuseRecord;
            spawned = x3_sefSpawnEffectFromRequest(&spawnRequest);
            if (spawned != 0) {
                if (gEffectBuffer[i].fixedTimingFlag != 0) {
                    x3_sefRunEffectFrames(spawned, 20.0f, 10.0f);
                } else {
                    x3_sefRunEffectFrames(spawned, (f32)gEffectBuffer[i].frames / 1000.0f, 1.0f);
                }
            }
            continue;
        }
        break;
    }
    x3_sefRunCompactedEffects();
}

/* Sets the source actor: a record keeps it and tells its keyed group, a group keeps it itself. */
void x3_sefHandleSetSource(SefEffectObject *effectObject, struct XenoActor *sourceActor) {
    if (effectObject != 0) {
        if (effectObject->handleClass == 0) {
            SefEffectRecord *record = (SefEffectRecord *)effectObject;

            record->sourceActor = sourceActor;
            x3_sefSetSlotValueByKey(record->recordIndex, sourceActor);
        } else {
            ((SefEffectGroup *)effectObject)->sourceActor = sourceActor;
        }
    }
}

/* Sets the target actor: a record keeps it and tells its keyed group, a group keeps it itself. */
void x3_sefHandleSetTarget(SefEffectObject *effectObject, struct XenoActor *targetActor) {
    if (effectObject != 0) {
        if (effectObject->handleClass == 0) {
            SefEffectRecord *record = (SefEffectRecord *)effectObject;

            record->actors[1] = targetActor;
            x3_sefSetEntryValueById(record->recordIndex, targetActor);
        } else {
            ((SefEffectGroup *)effectObject)->targetActor = targetActor;
        }
    }
}

/* Sets the speed: a record keeps it and tells its keyed group, a group keeps it itself. */
void x3_sefHandleSetSpeed(SefEffectObject *effectObject, f32 speed) {
    if (effectObject != 0) {
        if (effectObject->handleClass == 0) {
            SefEffectRecord *record = (SefEffectRecord *)effectObject;

            record->speed = speed;
            x3_sefSetEntryWeightById(record->recordIndex, speed);
        } else {
            ((SefEffectGroup *)effectObject)->speed = speed;
        }
    }
}

/* Copies the 16-byte position: a record keeps it and tells its keyed group, a group writes it to its transform. */
void x3_sefHandleSetPosition(SefEffectObject *effectObject, const void *position) {
    if (effectObject != 0) {
        if (effectObject->handleClass == 0) {
            SefEffectRecord *record = (SefEffectRecord *)effectObject;

            QuadwordCopyT0(&record->position, position);
            x3_sefSetSlotRecordPos(record->recordIndex, position);
        } else {
            SefEffectTransform *transform = x3_sefGetEffectTransform(((SefEffectGroup *)effectObject)->transform);

            if (transform != 0) {
                QuadwordCopyT0(&transform->position, position);
            }
        }
    }
}

/* Copies the 16-byte rotation of a record handle, a group handle has none. */
void x3_sefHandleSetRotation(SefEffectObject *effectObject, const void *rotationVector) {
    if ((effectObject != 0) && (effectObject->handleClass == 0)) {
        QuadwordCopyT0(&((SefEffectRecord *)effectObject)->rotation, rotationVector);
    }
}

/* Copies the 16-byte scale: a record keeps it and tells its keyed group, a group writes it to its transform. */
void x3_sefHandleSetScale(SefEffectObject *effectObject, const void *vector) {
    if (effectObject != 0) {
        if (effectObject->handleClass == 0) {
            SefEffectRecord *record = (SefEffectRecord *)effectObject;

            QuadwordCopyT0(&record->scale, vector);
            x3_sefSetSlotRecordVectorQ(record->recordIndex, vector);
        } else {
            SefEffectTransform *transform = x3_sefGetEffectTransform(((SefEffectGroup *)effectObject)->transform);

            if (transform != 0) {
                QuadwordCopyT0(&transform->scale, vector);
            }
        }
    }
}

/* Copies the 16-byte colour: a record keeps it and tells its keyed group, a group writes it to its transform. */
void x3_sefHandleSetColour(SefEffectObject *effectObject, const void *vector) {
    if (effectObject != 0) {
        if (effectObject->handleClass == 0) {
            SefEffectRecord *record = (SefEffectRecord *)effectObject;

            QuadwordCopyT0(&record->color, vector);
            x3_sefSetSlotRecordVectorR(record->recordIndex, vector);
        } else {
            SefEffectTransform *transform = x3_sefGetEffectTransform(((SefEffectGroup *)effectObject)->transform);

            if (transform != 0) {
                QuadwordCopyT0(&transform->colour, vector);
            }
        }
    }
}

/* Sets the alpha: a record keeps it and tells its keyed group, a group writes it to its transform. */
void x3_sefHandleSetAlpha(SefEffectObject *effectObject, f32 alpha) {
    if (effectObject != 0) {
        if (effectObject->handleClass == 0) {
            SefEffectRecord *record = (SefEffectRecord *)effectObject;

            record->color.w = alpha;
            x3_sefSetSlotRecordVectorRW(record->recordIndex, alpha);
            return;
        }
        {
            SefEffectTransform *transform = x3_sefGetEffectTransform(((SefEffectGroup *)effectObject)->transform);

            if (transform != 0) {
                transform->colour.w = alpha;
            }
        }
    }
}

/* Sets the visibility: a record keeps the value in its gate and tells its keyed group, a group keeps it as its visible
 * flag. */
void x3_sefHandleSetVisible(SefEffectObject *effectObject, s32 linkedValue) {
    if (effectObject != 0) {
        if (effectObject->handleClass == 0) {
            SefEffectRecord *record = (SefEffectRecord *)effectObject;

            record->gate = (s16)linkedValue;
            x3_sefSetSlotLinkedValueByKey(record->recordIndex, linkedValue);
        } else {
            SefEffectGroup *group = (SefEffectGroup *)effectObject;

            group->flags = (group->flags & ~SEF_GROUP_VISIBLE) | ((linkedValue & 1) << 8);
        }
    }
}

/* Sets or clears the frozen bit of a record and tells its keyed group, a group keeps it as its frozen flag. The flag
 * freezes the effect. */
void x3_sefHandleSetFrozen(SefEffectObject *effectObject, s32 linkEnabled) {
    if (effectObject != 0) {
        if (effectObject->handleClass == 0) {
            SefEffectRecord *record = (SefEffectRecord *)effectObject;

            if (linkEnabled != 0) {
                record->flags |= SEF_RECORD_FROZEN;
            } else {
                record->flags &= ~(unsigned int)SEF_RECORD_FROZEN;
            }
            x3_sefSetSlotLinkedFlagByKey(record->recordIndex, linkEnabled);
        } else {
            SefEffectGroup *group = (SefEffectGroup *)effectObject;

            group->flags = (group->flags & ~SEF_GROUP_FROZEN) | ((linkEnabled & 1) << 9);
        }
    }
}

/* The screen rectangle of the effect: the x and y of its centre in the picture of 512 by 448 and its size, as
 * left, top, width and height. */
static void sefRectToRecord(const s32 *rect, AlignedVector4 *position, AlignedVector4 *scale) {
    position->x = ((f32)rect[0] - 256.0f) + (f32)rect[2] * 0.5f;
    position->y = -(((f32)rect[1] - 224.0f) + (f32)rect[3] * 0.5f) * 0.875f;
    scale->x = (f32)rect[2] * 0.03125f;
    scale->y = (f32)rect[3] * 0.03125f;
}

/* Spawns the screen rectangle effect (ce100_042) for the four words of a source rectangle (left, top, width, height)
 * and the scale. Returns the index of the spawned record, or -1 when nothing spawned. */
s32 x3_sefSpawnLinkedEffect(const s32 *rect, f32 scale) {
    SefSpawnRequest spawnRequest;
    SefEffectObject *spawned;

    x3_sefRequestInitPlaced(&spawnRequest);
    spawnRequest.vector70.w = scale;
    sefRectToRecord(rect, &spawnRequest.vector40, &spawnRequest.vector60);
    spawnRequest.effectName = "ce100_042.esd";

    spawned = x3_sefSpawnEffectFromRequest(&spawnRequest);
    if (spawned != 0 && spawned->handleClass == 0) {
        SefEffectRecord *record = (SefEffectRecord *)spawned;

        x3_sefRunEffectRecords(record);
        record->flags |= 0x10;
        return record->recordIndex;
    }
    return -1;
}

/* Writes record effectRecordIndex from the four words of a source rectangle (left, top, width, height): its centre,
 * its size and the scale, then refreshes the record through sefRunEffectRecords. */
void x3_sefSetRecordRect(const s32 *rect, s32 effectRecordIndex, f32 scale) {
    SefEffectRecord *record = &x3_sefEffectRecords[effectRecordIndex];

    sefRectToRecord(rect, &record->position, &record->scale);
    record->color.w = scale;
    x3_sefRunEffectRecords(record);
}

/* Releases the effects of key 0x1006402A (the screen rectangle effects, ce100_042) when errorCode is negative,
 * otherwise releases the effect record of that index. */
void x3_sefRectEffectRelease(s32 errorCode) {
    if (errorCode < 0) {
        x3_sefReleaseOwnerEffects(0x1006402A);
        return;
    }
    x3_sefReleaseEffectRecord(errorCode);
}

/* The screen-break transition. shatterTransitionStart installs it as the state frame callback of the render state,
 * gShatterState steps it: 0 builds the shards, 1 shows the still screen for two frames, 2 lets the shards fly until
 * none is left, 3 ends it and clears the callback. The screen is cut into SHATTER_ROWS x SHATTER_COLUMNS hexagons laid
 * on the camera's near plane, each is drawn as a textured triangle fan from a half-size copy of the screen. */
#define SHATTER_ROWS 29
/* PORT: maximum horizontal shard rows for widescreen pictures (covers up to 32:9 / width <= 1718). */
#define SHATTER_MAX_ROWS 96
#define SHATTER_COLUMNS 14
#define SHATTER_PI 3.1415927f
/* The depth test word of the draws: on, always passing (the depth is never written). */
#define SHATTER_TEST_ALWAYS 0x30000u
/* The vertex words of the picture's corners (512 by 448) and of the half-size copy (256 by 256). */
#define SHATTER_LEFT 0x6FF8
#define SHATTER_TOP 0x71F7
#define SHATTER_RIGHT 0x8FF8
#define SHATTER_BOTTOM 0x8DF7
#define SHATTER_COPY_RIGHT 0x7FF8
#define SHATTER_COPY_BOTTOM 0x81F7
/* The texture size of the copy in sixteenths of a texel. */
#define SHATTER_COPY_UNITS 4096

/* The pages of the render state this effect uses: the page that holds the shown screen, the half-size copy the shards
 * are textured from, the page the outlines are drawn to and the two pages of the glow. */
#define SHATTER_SCREEN_PAGE (x3_gRenderStateBlock.display_buffer_base)
#define SHATTER_COPY_PAGE (x3_gRenderStateBlock.aux_page)
#define SHATTER_OUTLINE_PAGE (x3_gRenderStateBlock.work_buffer_base)
#define SHATTER_GLOW_SOURCE_PAGE (x3_gRenderStateBlock.texture_base)
#define SHATTER_GLOW_PAGE (x3_gRenderStateBlock.aux_page2)

/* A vector of the effect. The projected corners are read back through words: MMathRotTransPers leaves the fixed-point
 * x, y and z of the projection in them. */
typedef union ShatterVector {
    Vector4 vector;
    float floatLanes[4];
    int wordLanes[4];
} ShatterVector;

/* One flying hexagon of the screen-break effect. */
typedef struct ShatterShard {
    ShatterVector position; /* w: the alpha, 128 when built, falling by 10 per frame once the shard has flown off */
    ShatterVector velocity; /* w: the frames left before the shard starts to move, then counts down to -2 */
    ShatterVector spin;     /* added to angle every frame */
    ShatterVector angle;    /* the rotation about x, y and z */
} ShatterShard;

unsigned int x3_gShatterState = 3;
/* The shards still visible in the last frame of state 2. */
static int gShatterActiveShardCount = 0;
/* PORT: horizontal shard count and grid width seeded from the wide picture width (29 and 512 at 4:3, wider on
 * widescreen so hexagons stay regular and cover the full wide picture without horizontal stretching). */
static s32 gShatterRows = SHATTER_ROWS;
static s32 gShatterWidth = 512;
static ShatterShard gShatterShards[SHATTER_MAX_ROWS][SHATTER_COLUMNS];
/* PORT: between-frame snapshot of the shatter transition shards so draw runs and sub-step pictures interpolate
 * without mutating gShatterShards. */
static ShatterShard shatterBefore[SHATTER_MAX_ROWS][SHATTER_COLUMNS];
static ShatterShard shatterAfter[SHATTER_MAX_ROWS][SHATTER_COLUMNS];
static unsigned char shatterDrawn[SHATTER_MAX_ROWS][SHATTER_COLUMNS];
static unsigned int shatterKeptState = 3;
static int shatterKeptValid = 0;
static unsigned long long shatterKeptLogic = ~0ull;

float x3_xglSin(float angle);
void x3_sceneShatterTransitionUpdate(XglPacket *packet);

/* Returns 1 when the shatter transition is over (gShatterState is 3). */
s32 x3_shatterTransitionDone(void) {
    return x3_gShatterState == 3;
}

/* Starts the shatter transition: sets its state gShatterState to 0, releases the fixed slots and installs
 * sceneShatterTransitionUpdate as the state frame callback. */
void x3_shatterTransitionStart(void) {
    x3_gShatterState = 0;
    shatterKeptValid = 0;
    shatterKeptLogic = ~0ull;
    x3_slotReleaseFixedSlots();
    x3_gRenderStateBlock.finalPacketCallbacks[X3_RENDER_HOOK_STATE_FRAME] = x3_sceneShatterTransitionUpdate;
}

/* The state of a draw of the effect: into the page at targetBase, from the page at textureBase (-1 for none), bilinear,
 * over the whole picture, the depth test always passing, the colours written and the alpha kept. */
static void shatterDrawValues(X3PageDraw *draw, s32 targetBase, s32 textureBase) {
    x3_pageDrawValues(draw, x3_pageOfBase((unsigned int)targetBase),
                      textureBase < 0 ? -1 : x3_pageOfBase((unsigned int)textureBase), 0, 1);
    if (textureBase >= 0) {
        draw->texelWidth = x3_pageTexelWidth((unsigned int)textureBase);
    }
    x3_pageDrawScissor(draw, 0, 511, 0, 447);
    draw->test = SHATTER_TEST_ALWAYS;
    draw->colorMask = ZR_WRITE_RGB;
}

/* The texture place of a hexagon corner in the half-size copy, in sixteenths of a texel. The corner is given in the
 * texels of the picture (spanning width wide-picture pixels), offset by one picture width so that it stays positive.
 * The original let the texture repeat at its edges, here a place outside the copy takes the edge texel. */
static s32 shatterTextureU(s32 textureX, s32 width) {
    s32 place =
        (s32)zgs_console_to_ulong((f32)(textureX << 4) * zgs_console_div(256.0f, (f32)width) + 4.0f) - SHATTER_COPY_UNITS;

    return place < 0 ? 0 : (place > SHATTER_COPY_UNITS - 1 ? SHATTER_COPY_UNITS - 1 : place);
}

static s32 shatterTextureV(s32 textureY) {
    s32 place = (s32)zgs_console_to_ulong((f32)(textureY << 4) * (256.0f / 448.0f) + 4.0f) - SHATTER_COPY_UNITS;

    return place < 0 ? 0 : (place > SHATTER_COPY_UNITS - 1 ? SHATTER_COPY_UNITS - 1 : place);
}

/* One vertex of a projected hexagon corner, relative to the active camera's horizontal drawing origin originX16. */
static void shatterVertex(X3DrawVertex *vertex, const ShatterVector *corner, s32 originX16, u32 rgba, s32 u, s32 v) {
    vertex->x = corner->wordLanes[0] - originX16;
    vertex->y = X3_DRAW_Y(corner->wordLanes[1]);
    vertex->z = (u32)corner->wordLanes[2];
    vertex->rgba = rgba;
    vertex->u = u;
    vertex->v = v;
}

/* Seeds the shards: a random turn about y of the push away from the screen, a random spin, the position of the
 * hexagon's centre scaled up into the push, and the delay before it moves (its distance from the centre). */
static void shatterSeedShards(void) {
    s32 row;
    s32 column;
    s32 width;
    Vector4 direction;
    Matrix4 turn;
    s32 gridLeft;

    width = x3_frame_picture_width();
    if (width < 512) {
        width = 512;
    }
    if (width > (SHATTER_MAX_ROWS - 1) * 18 + 8) {
        width = (SHATTER_MAX_ROWS - 1) * 18 + 8;
    }
    gShatterWidth = width;
    gShatterRows = (gShatterWidth + 8) / 18 + 1;
    if (gShatterRows > SHATTER_MAX_ROWS) {
        gShatterRows = SHATTER_MAX_ROWS;
    }

    for (row = 0; row < gShatterRows; row++) {
        for (column = 0; column < SHATTER_COLUMNS; column++) {
            ShatterShard *shard = &gShatterShards[row][column];

            memset(&direction, 0, sizeof(direction));
            direction.z = -10.0f;
            Vu0SetOrigin(&shard->position.vector);
            Vu0SetOrigin(&shard->velocity.vector);
            Vu0SetOrigin(&shard->angle.vector);
            Vu0CopyUnitMatrix(&turn, &x3_MMathUnitMatrix);
            x3_MMathRotateMatrixY(&turn, &turn, rand() % 360 / 180.0f * SHATTER_PI);
            x3_MMathApplyMatrix(&shard->velocity.vector, &turn, &direction);
            shard->spin.floatLanes[0] = (rand() % 100 - 50) / 10.0f / 180.0f * SHATTER_PI;
            shard->spin.floatLanes[1] = (rand() % 100 - 50) / 10.0f / 180.0f * SHATTER_PI;
            shard->spin.floatLanes[2] = (rand() % 100 - 50) / 10.0f / 180.0f * SHATTER_PI;
            Vu0SetOrigin(&direction);
            gridLeft = row * 18;
            if (column & 1) {
                direction.x = zgs_console_div((f32)(gridLeft + 9), (f32)gShatterWidth) - 0.5f;
            } else {
                direction.x = zgs_console_div((f32)gridLeft, (f32)gShatterWidth) - 0.5f;
            }
            direction.y = -((column * 36) / 448.0f - 0.5f);
            Vu0SefScaleVectorXYZ(&direction, &direction, 10.0f);
            Vu0AddVectorXYZ(&shard->velocity.vector, &shard->velocity.vector, &direction);
            Vu0SefScaleVectorXYZ(&direction, &direction, 2.0f);
            shard->velocity.floatLanes[3] = (int)x3_MMathCalcLengthXY(&direction) + 1;
            shard->position.floatLanes[3] = 128.0f;
        }
    }
}

/* Draws the shown screen into the half-size copy the shards are textured from: the top left quarter of its page. */
static void shatterCopyScreen(void) {
    X3PageDraw draw;

    shatterDrawValues(&draw, SHATTER_SCREEN_PAGE, -1);
    x3_pageDrawValues(&draw, x3_pageOfBase(SHATTER_COPY_PAGE), x3_pageOfBase(SHATTER_SCREEN_PAGE), 0, 1);
    draw.texelWidth = x3_pageTexelWidth(SHATTER_SCREEN_PAGE);
    x3_pageDrawScissor(&draw, 0, 511, 0, 447);
    draw.test = SHATTER_TEST_ALWAYS;
    draw.colorMask = ZR_WRITE_RGB;
    x3_pageDrawBlend(&draw, 0, 2, 2, 2, 0x80);
    x3_pageDrawSprite(&draw, SHATTER_LEFT, SHATTER_TOP, SHATTER_COPY_RIGHT, SHATTER_COPY_BOTTOM, 0, 0, 0x2000, 0x1C00,
                      0, 0x00808080u);
    x3_pageDone();
}

/* Clears the outline page to black (its alpha is kept). */
static void shatterClearOutlinePage(void) {
    X3PageDraw draw;

    shatterDrawValues(&draw, SHATTER_OUTLINE_PAGE, -1);
    x3_pageDrawBlend(&draw, 0, 2, 2, 2, 0x80);
    x3_pageDrawFill(&draw, SHATTER_LEFT, SHATTER_TOP, SHATTER_RIGHT, SHATTER_BOTTOM, 0, 0x80000000u);
    x3_pageDone();
}

/* The still screen (state 1): the copy drawn over the whole picture, then the edge of the picture as a line strip of
 * its border texels. */
static void shatterDrawStillScreen(void) {
    X3PageDraw draw;
    X3DrawVertex border[5];
    static const s32 borderUv[5][2] = {{0x10, 0x10}, {0xFF0, 0x10}, {0xFF0, 0xFF0}, {0x10, 0xFF0}, {0x10, 0x10}};
    static const s32 borderWord[5][2] = {{SHATTER_LEFT, SHATTER_TOP},
                                         {SHATTER_RIGHT, SHATTER_TOP},
                                         {SHATTER_RIGHT, SHATTER_BOTTOM},
                                         {SHATTER_LEFT, SHATTER_BOTTOM},
                                         {SHATTER_LEFT, SHATTER_TOP}};
    s32 i;

    shatterDrawValues(&draw, SHATTER_SCREEN_PAGE, SHATTER_COPY_PAGE);
    x3_pageDrawBlend(&draw, 0, 1, 0, 1, 0x80);
    x3_pageDrawSprite(&draw, SHATTER_LEFT, SHATTER_TOP, SHATTER_RIGHT, SHATTER_BOTTOM, 0, 0, 0x1000, 0x1000, 0,
                      0x80808080u);
    for (i = 0; i < 5; i++) {
        border[i].x = X3_DRAW_X(borderWord[i][0]);
        border[i].y = X3_DRAW_Y(borderWord[i][1]);
        border[i].z = 0;
        border[i].rgba = 0x80808080u;
        border[i].u = borderUv[i][0];
        border[i].v = borderUv[i][1];
    }
    x3_pageDrawPrimitives(&draw, X3_DRAW_LINE_STRIP, border, 5);
    x3_pageDone();
}

/* Draws the screen of the glow: the outline page blurred into the glow page in five steps and added over the shown
 * screen. */
static void shatterDrawGlow(void) {
    s32 row;
    f32 glowStep;

    x3_drawRectOnPageColour(SHATTER_GLOW_SOURCE_PAGE, 0, 0, 0, 0x100, 0xE0);
    x3_drawAreaSetExtended(SHATTER_OUTLINE_PAGE, 8, 0, SHATTER_GLOW_PAGE, 4, 0, 0x80, 3, 0, 0, 0x200, 0x1C0, 0, 0,
                           0x100, 0xE0);
    x3_drawEnvSendRecordPacket();
    glowStep = 4.0f;
    for (row = 0; row < 5; row++) {
        int alpha = glowStep * (5 - row);
        x3_drawAreaSetExtended(SHATTER_GLOW_PAGE, 4, 0, SHATTER_GLOW_SOURCE_PAGE, 4, 0, alpha, 1, 1, 1, 0x100, 0xE0,
                               row + 1, row + 1, row + 0x100, row + 0xE0);
        x3_drawEnvSendRecordPacket();
        x3_drawAreaSetExtended(SHATTER_GLOW_PAGE, 4, 0, SHATTER_GLOW_SOURCE_PAGE, 4, 0, alpha, 1, 0, 1, 0xFF, 0xE0,
                               -row, row + 1, 0xFF - row, row + 0xE0);
        x3_drawEnvSendRecordPacket();
        x3_drawAreaSetExtended(SHATTER_GLOW_PAGE, 4, 0, SHATTER_GLOW_SOURCE_PAGE, 4, 0, alpha, 1, 1, 0, 0x100, 0xDF,
                               row + 1, -row, row + 0x100, 0xDF - row);
        x3_drawEnvSendRecordPacket();
        x3_drawAreaSetExtended(SHATTER_GLOW_PAGE, 4, 0, SHATTER_GLOW_SOURCE_PAGE, 4, 0, alpha, 1, 0, 0, 0xFF, 0xDF,
                               -row, -row, 0xFF - row, 0xDF - row);
        x3_drawEnvSendRecordPacket();
    }
    x3_drawAreaSetExtended(SHATTER_GLOW_SOURCE_PAGE, 4, 0, SHATTER_SCREEN_PAGE, 8, 0, 0x80, 1, 1, 1, 0xFF, 0xDF, 1, 1,
                           0x1FF, 0x1BF);
    x3_drawEnvSendRecordPacket();
    x3_drawAreaSetExtended(SHATTER_GLOW_SOURCE_PAGE, 4, 0, SHATTER_SCREEN_PAGE, 8, 0, 0x80, 1, 0, 0, 0xFF, 0xDF, -1, -1,
                           0x1FF, 0x1BF);
    x3_drawEnvSendRecordPacket();
    x3_drawAreaSetWindow(0x80, 1, 0, 0, 0x200, 0x1C0, 0, 0, 0x200, 0x1C0);
    x3_drawEnvSendWorkDisplayArea();
}

/* Draws the shatter shards for state 2 (or a fading 2 -> 3 frame) without mutating gShatterShards. When interpolate
 * is nonzero, each drawn shard lerps position[0..2], angle[0..2] and alpha (>= 0) from shatterBefore to shatterAfter
 * at r; otherwise it draws the exact end-of-step shards directly. */
static void shatterDrawShards(ShatterShard (*shards)[SHATTER_COLUMNS], int interpolate, float r) {
    Vector4 nearOrigin;
    Vector4 nearRight;
    Vector4 nearTop;
    Vector4 nearWidth;
    Vector4 nearHeight;
    Matrix viewMatrix;
    Vector4 grid[SHATTER_MAX_ROWS][SHATTER_COLUMNS];
    Matrix4 rotation;
    Vector4 scaled;
    ShatterVector screen[SHATTER_COLUMNS][7];
    s32 shown[SHATTER_COLUMNS];
    int drawnAlpha[SHATTER_COLUMNS];
    int drawnDelay[SHATTER_COLUMNS];
    s32 row;
    s32 column;
    s32 rows;
    s32 gridWidth;
    s32 frameWidth;
    s32 pictureWidth;
    s32 originX16;
    Matrix4 *cameraView;
    struct XglCamera *camera;
    f32 gridScaleX;
    f32 gridScaleY;
    f32 gridX;
    f32 gridY;
    X3PageDraw fanDraw;
    X3PageDraw outlineDraw;

    rows = gShatterRows;
    if (rows < 1) {
        rows = SHATTER_ROWS;
    } else if (rows > SHATTER_MAX_ROWS) {
        rows = SHATTER_MAX_ROWS;
    }
    gridWidth = gShatterWidth >= 512 ? gShatterWidth : 512;
    frameWidth = x3_gRenderStateBlock.frame_width >= 512 ? x3_gRenderStateBlock.frame_width : 512;
    pictureWidth = x3_frame_picture_width();
    if (pictureWidth < 512) {
        pictureWidth = 512;
    }
    originX16 = (2048 - frameWidth / 2) << 4;

    viewMatrix = x3_xglStudioGetActiveCamera()->travel.transform;
    viewMatrix.rows[3][0] = viewMatrix.rows[3][1] = viewMatrix.rows[3][2] = 0.0f;
    viewMatrix.rows[3][3] = 1.0f;
    nearOrigin = x3_xglStudioGetActiveCamera()->volume[0].vertex[2].vector;
    nearRight = x3_xglStudioGetActiveCamera()->volume[0].vertex[3].vector;
    nearTop = x3_xglStudioGetActiveCamera()->volume[0].vertex[0].vector;
    Vu0SubVectorXYZ(&nearWidth, &nearRight, &nearOrigin);
    Vu0SubVectorXYZ(&nearHeight, &nearTop, &nearOrigin);
    gridScaleX = zgs_console_div(x3_MMathCalcLength(&nearWidth), (f32)gridWidth) * 1.01f;
    gridScaleY = x3_MMathCalcLength(&nearHeight) / 448.0f * 1.01f;
    for (row = 0; row < rows; row++) {
        for (column = 0; column < SHATTER_COLUMNS; column++) {
            if (column & 1) {
                gridX = zgs_console_div((f32)(row * 18 + 9), (f32)gridWidth);
            } else {
                gridX = zgs_console_div((f32)(row * 18), (f32)gridWidth);
            }
            gridY = (column * 36) / 448.0f;
            Vu0SefScaleVectorXYZ(&scaled, &nearWidth, gridX);
            Vu0AddVectorXYZ(&grid[row][column], &nearOrigin, &scaled);
            Vu0SefScaleVectorXYZ(&scaled, &nearHeight, gridY);
            Vu0AddVectorXYZ(&grid[row][column], &grid[row][column], &scaled);
        }
    }

    shatterClearOutlinePage();

    /* The shards of state 2: the fans are drawn into the shown screen from the copy with the alpha of the shard, the
     * outlines of the flying ones into the outline page. PORT: MMathRotTransPers already projects across the wide
     * camera frustum, so draw in wide-picture coordinates (ZR_ANCHOR_PICTURE) rather than scaling X a second time
     * under ZR_ANCHOR_FILL, then restore ZR_ANCHOR_FILL before the full-screen glow pass. */
    x3_pageAnchorSet(ZR_ANCHOR_PICTURE);
    shatterDrawValues(&fanDraw, SHATTER_SCREEN_PAGE, SHATTER_COPY_PAGE);
    x3_pageDrawScissor(&fanDraw, 0, pictureWidth - 1, 0, 447);
    x3_pageDrawBlend(&fanDraw, 0, 1, 0, 1, 0x80);
    shatterDrawValues(&outlineDraw, SHATTER_OUTLINE_PAGE, -1);
    x3_pageDrawScissor(&outlineDraw, 0, pictureWidth - 1, 0, 447);
    x3_pageDrawBlend(&outlineDraw, 0, 1, 0, 1, 0x80);

    for (row = 0; row < rows; row++) {
        for (column = 0; column < SHATTER_COLUMNS; column++) {
            const ShatterShard *shard = &shards[row][column];
            f32 halfWidth = gridScaleX * 18.0f * 0.5f;
            f32 halfHeight = gridScaleY * 48.0f * 0.5f;
            f32 quarterHeight = gridScaleY * 24.0f * 0.5f;
            ShatterVector hexagon[7] = {
                {{0.0f, 0.0f, 0.0f, 1.0f}},
                {{0.0f, halfHeight, 0.0f, 1.0f}},
                {{halfWidth, quarterHeight, 0.0f, 1.0f}},
                {{halfWidth, -quarterHeight, 0.0f, 1.0f}},
                {{0.0f, -halfHeight, 0.0f, 1.0f}},
                {{-halfWidth, -quarterHeight, 0.0f, 1.0f}},
                {{-halfWidth, quarterHeight, 0.0f, 1.0f}},
            };
            Matrix4 worldMatrix;
            Vector4 driftOffset;
            ShatterVector shardPosition;
            f32 shardAngle[3];
            f32 shardAlpha;
            f32 shardDelay;
            s32 corner;

            shown[column] = 0;
            if (!shatterDrawn[row][column]) {
                continue;
            }
            cameraView = &x3_xglStudioGetActiveCamera()->volume[0].viewMatrix;
            shardDelay = shard->velocity.floatLanes[3];
            if (interpolate) {
                const ShatterShard *before = &shatterBefore[row][column];

                shardPosition.floatLanes[0] =
                    before->position.floatLanes[0] + (shard->position.floatLanes[0] - before->position.floatLanes[0]) * r;
                shardPosition.floatLanes[1] =
                    before->position.floatLanes[1] + (shard->position.floatLanes[1] - before->position.floatLanes[1]) * r;
                shardPosition.floatLanes[2] =
                    before->position.floatLanes[2] + (shard->position.floatLanes[2] - before->position.floatLanes[2]) * r;
                shardAlpha =
                    before->position.floatLanes[3] + (shard->position.floatLanes[3] - before->position.floatLanes[3]) * r;
                if (shardAlpha < 0.0f) {
                    shardAlpha = 0.0f;
                }
                shardPosition.floatLanes[3] = shardAlpha;
                shardAngle[0] =
                    before->angle.floatLanes[0] + (shard->angle.floatLanes[0] - before->angle.floatLanes[0]) * r;
                shardAngle[1] =
                    before->angle.floatLanes[1] + (shard->angle.floatLanes[1] - before->angle.floatLanes[1]) * r;
                shardAngle[2] =
                    before->angle.floatLanes[2] + (shard->angle.floatLanes[2] - before->angle.floatLanes[2]) * r;
            } else {
                shardPosition = shard->position;
                shardAlpha = shard->position.floatLanes[3];
                shardAngle[0] = shard->angle.floatLanes[0];
                shardAngle[1] = shard->angle.floatLanes[1];
                shardAngle[2] = shard->angle.floatLanes[2];
            }
            Vu0CopyUnitMatrix(&rotation, &x3_MMathUnitMatrix);
            if (shardDelay <= -2.0f) {
                x3_MMathRotateMatrixZ(&rotation, &rotation, shardAngle[2]);
                x3_MMathRotateMatrixX(&rotation, &rotation, shardAngle[0]);
                x3_MMathRotateMatrixY(&rotation, &rotation, shardAngle[1]);
            }
            x3_MMathMulMatrix(&worldMatrix, &viewMatrix.rows, &rotation);
            for (corner = 0; corner < 7; corner++) {
                x3_MMathApplyMatrix(&hexagon[corner].vector, &worldMatrix, &hexagon[corner].vector);
            }
            if (shardDelay <= -2.0f) {
                Vu0SefScaleVectorXYZ(&driftOffset, &shardPosition.vector, gridScaleX);
                x3_MMathApplyMatrix(&driftOffset, &viewMatrix.rows, &driftOffset);
                for (corner = 0; corner < 7; corner++) {
                    Vu0AddVectorXYZ(&hexagon[corner].vector, &hexagon[corner].vector, &driftOffset);
                }
            }
            for (corner = 0; corner < 7; corner++) {
                Vu0AddVectorXYZ(&hexagon[corner].vector, &hexagon[corner].vector, &grid[row][column]);
            }
            camera = x3_xglStudioGetActiveCamera();
            for (corner = 0; corner < 7; corner++) {
                x3_MMathRotTransPers(&screen[column][corner].vector, camera, cameraView, &hexagon[corner].vector);
            }
            shown[column] = 1;
            drawnAlpha[column] = (int)shardAlpha;
            drawnDelay[column] = (int)shardDelay;
            {
                X3DrawVertex fan[8];
                s32 textureX;
                s32 textureY;
                s32 centerU;
                s32 rightU;
                s32 leftU;
                s32 firstV;
                s32 upperV;
                s32 lowerV;
                s32 lastV;
                s32 centerV;
                u32 rgba;

                /* The offsets keep the texture places positive, the same as the original's. */
                textureX = (column & 1) ? row * 18 + 9 : row * 18;
                textureX += gridWidth;
                textureY = column * 36 + 448;
                rgba = 0x80808080u & 0x00FFFFFFu;
                rgba |=
                    (u32)(int)((1.0f - x3_xglSin((shardAlpha / 128.0f * 90.0f + 90.0f) / 180.0f * SHATTER_PI)) * 128.0f)
                    << 24;
                centerU = shatterTextureU(textureX, gridWidth);
                centerV = shatterTextureV(textureY);
                firstV = shatterTextureV(textureY - 24);
                rightU = shatterTextureU(textureX + 9, gridWidth);
                upperV = shatterTextureV(textureY - 12);
                lowerV = shatterTextureV(textureY + 12);
                lastV = shatterTextureV(textureY + 24);
                leftU = shatterTextureU(textureX - 9, gridWidth);
                shatterVertex(&fan[0], &screen[column][0], originX16, rgba, centerU, centerV);
                shatterVertex(&fan[1], &screen[column][1], originX16, rgba, centerU, firstV);
                shatterVertex(&fan[2], &screen[column][2], originX16, rgba, rightU, upperV);
                shatterVertex(&fan[3], &screen[column][3], originX16, rgba, rightU, lowerV);
                shatterVertex(&fan[4], &screen[column][4], originX16, rgba, centerU, lastV);
                shatterVertex(&fan[5], &screen[column][5], originX16, rgba, leftU, lowerV);
                shatterVertex(&fan[6], &screen[column][6], originX16, rgba, leftU, upperV);
                fan[7] = fan[1];
                x3_pageDrawPrimitives(&fanDraw, X3_DRAW_TRIANGLE_FAN, fan, 8);
            }
        }
        for (column = 0; column < SHATTER_COLUMNS; column++) {
            if (shown[column] && drawnDelay[column] <= 0 && drawnAlpha[column] > 0) {
                int alpha = drawnAlpha[column];
                X3DrawVertex outline[7];
                f32 brightness = alpha / 128.0f;
                int red = (int)(brightness * 32.0f);
                int green = (int)(brightness * 127.0f) + 0x80;
                int blue = (int)(brightness * -95.0f) + 0xFF;
                u32 rgba = (u32)(red & 0xFF) | ((u32)(green & 0xFF) << 8) | ((u32)(blue & 0xFF) << 16) |
                           ((u32)(alpha & 0xFF) << 24);
                s32 corner;

                for (corner = 0; corner < 6; corner++) {
                    shatterVertex(&outline[corner], &screen[column][corner + 1], originX16, rgba, 0, 0);
                }
                outline[6] = outline[0];
                x3_pageDrawPrimitives(&outlineDraw, X3_DRAW_LINE_STRIP, outline, 7);
            }
        }
    }
    x3_pageDone();
    x3_pageAnchorSet(ZR_ANCHOR_FILL);
    shatterDrawGlow();
}

/* Screen shatter transition: state 0 seeds a random velocity and spin per hexagonal shard (SHATTER_ROWS x
 * SHATTER_COLUMNS grid) and copies the screen, states 1 and 2 draw the copy as shards (1: still, 2: flying and fading)
 * and draw the blur glow, state 3 clears the callback. */
void x3_sceneShatterTransitionUpdate(XglPacket *packet) {
    unsigned int prevState;
    s32 row;
    s32 column;

    (void)packet;
    if (x3_StepDrawRun) {
        if (!shatterKeptValid || shatterKeptLogic != x3_xglStepPictureLogicFrame()) {
            return;
        }
        if (shatterKeptState == 1) {
            shatterClearOutlinePage();
            shatterDrawStillScreen();
            return;
        }
        if (shatterKeptState == 2) {
            shatterDrawShards(shatterAfter, x3_StepShown < 1.0f, x3_StepShown);
        } else if (shatterKeptState == 3 && x3_StepShown < 1.0f) {
            shatterDrawShards(shatterAfter, 1, x3_StepShown);
        }
        return;
    }

    prevState = x3_gShatterState;
    switch (x3_gShatterState) {
    case 0:
        gShatterActiveShardCount = 0;
        shatterCopyScreen();
        shatterSeedShards();
        x3_gShatterState = 1;
    case 1:
        if (++gShatterActiveShardCount < 2) {
            break;
        }
        x3_gShatterState = 2;
        gShatterActiveShardCount = -1;
    case 2:
        if (gShatterActiveShardCount != 0) {
            gShatterActiveShardCount = 0;
            break;
        }
        x3_gShatterState = 3;
    case 3:
        x3_gRenderStateBlock.finalPacketCallbacks[X3_RENDER_HOOK_STATE_FRAME] = 0;
        if (zstep_active() && prevState == 2 && shatterKeptValid) {
            int anyVisible = 0;

            for (row = 0; row < gShatterRows; row++) {
                for (column = 0; column < SHATTER_COLUMNS; column++) {
                    shatterBefore[row][column] = gShatterShards[row][column];
                    shatterAfter[row][column] = gShatterShards[row][column];
                    shatterAfter[row][column].position.floatLanes[3] = 0.0f;
                    shatterDrawn[row][column] = (unsigned char)(shatterBefore[row][column].position.floatLanes[3] > 0.0f);
                    if (shatterDrawn[row][column]) {
                        anyVisible = 1;
                    }
                }
            }
            shatterKeptState = 3;
            shatterKeptValid = anyVisible;
            shatterKeptLogic = x3_xglStepPictureLogicFrame();
            if (anyVisible && x3_StepShown < 1.0f) {
                shatterDrawShards(shatterAfter, 1, x3_StepShown);
            }
        } else {
            shatterKeptState = 3;
            shatterKeptValid = 0;
        }
        return;
    }

    if (x3_gShatterState == 1) {
        if (zstep_active()) {
            shatterKeptState = 1;
            shatterKeptValid = 1;
            shatterKeptLogic = x3_xglStepPictureLogicFrame();
        }
        shatterClearOutlinePage();
        shatterDrawStillScreen();
        return;
    }

    if (zstep_active()) {
        memcpy(shatterBefore, gShatterShards, (size_t)gShatterRows * sizeof(gShatterShards[0]));
    }
    for (row = 0; row < gShatterRows; row++) {
        for (column = 0; column < SHATTER_COLUMNS; column++) {
            ShatterShard *shard = &gShatterShards[row][column];

            shatterDrawn[row][column] = 0;
            if (shard->velocity.floatLanes[3] > 0.0f) {
                shard->velocity.floatLanes[3] -= 1.0f;
                if (shard->velocity.floatLanes[3] <= 0.0f) {
                    shard->velocity.floatLanes[3] = 0.0f;
                }
                gShatterActiveShardCount++;
            } else if (shard->velocity.floatLanes[3] <= 0.0f && shard->velocity.floatLanes[3] >= -2.0f) {
                shard->velocity.floatLanes[3] -= 1.0f;
            } else if (shard->position.floatLanes[3] > 0.0f) {
                shard->position.floatLanes[3] -= 10.0f;
                gShatterActiveShardCount++;
            } else {
                shard->position.floatLanes[3] = 0.0f;
                continue;
            }
            if (shard->velocity.floatLanes[3] <= -2.0f) {
                Vu0AddVectorXYZ(&shard->angle.vector, &shard->angle.vector, &shard->spin.vector);
                Vu0AddVectorXYZ(&shard->position.vector, &shard->position.vector, &shard->velocity.vector);
            }
            shatterDrawn[row][column] = 1;
        }
    }
    if (zstep_active()) {
        memcpy(shatterAfter, gShatterShards, (size_t)gShatterRows * sizeof(gShatterShards[0]));
        shatterKeptState = 2;
        shatterKeptValid = 1;
        shatterKeptLogic = x3_xglStepPictureLogicFrame();
        if (x3_StepShown < 1.0f) {
            shatterDrawShards(shatterAfter, 1, x3_StepShown);
            return;
        }
    }
    shatterDrawShards(gShatterShards, 0, 1.0f);
}
