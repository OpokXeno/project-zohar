#include "common.h"
#include "shared.h"

#include "main/m_math.h"
#include "main/sc_get.h"
#include "main/sefEffectRuntime.h"
#include "main/sefEffectTable.h"
#include "main/sefGeometry.h"
#include "main/seft.h"
#include "main/srs.h"
#include "main/vu0_matrix.h"
#include "main/sv_get_image_item.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "x3_original_defect.h"
#include "x3_step_audit.h"

/* The group table, its transform records, the saved groups and the studio block. The studio block is 64 bytes of flag
 * words that the files of the effect system read through their own bit views (it holds no pointer). */
SefEffectGroupTable x3_gSefEffectTable;
SefEffectTransform x3_gSefEffectTransforms[SEF_GROUP_COUNT];
SefSavedGroup x3_gEffectTable[SEF_GROUP_COUNT];
unsigned long long x3_gSbStudioBlock[8] = {0};

_Static_assert(sizeof(SefEffectTransform) == 0x40, "a transform record is 0x40 bytes");
_Static_assert(sizeof(SefSavedGroup) == 0x50, "a saved group is 0x50 bytes");
_Static_assert(sizeof(SefParticleKey) == 0x20, "a particle record is 0x20 bytes");

/* One 10-byte entry of a spec list in an effect file. */
typedef struct SefSpecEntry {
    unsigned short startFrame;
    unsigned short endFrame;
    unsigned short length;
    unsigned short tableOffset;
    unsigned char kind;
    unsigned char unmodeled_09;
} SefSpecEntry;
_Static_assert(sizeof(SefSpecEntry) == 10, "a spec entry is 10 bytes in the file");

extern SefCameraMatrixBlock x3_sefCameraMatrixBlock;
struct XglCamera *x3_xglStudioGetActiveCamera(void);
f32 x3_sefNoiseNext(void);
f32 x3_sefRandf(void);
void x3_sefNoiseNextVector(AlignedVector4 *vector);
void x3_sefGetEmissionOffset(void *destination, const SefCurveRecord *curve, void *owner, int kind);
void *x3_rotationMatrixToQuaternion(void *output, void *input);
int x3_sefGetBattlePoint(AlignedVector4 *dest, int index, int kind);
void x3_LOG(const void *loggedVector, const char *format, ...);
int x3_sefCreateScheduler(unsigned short *tableId, const SefLinkedContext *scheduleRequest,
                          const Vector4 *scheduleOffset, const void *loadTag, int reuseIndex);
SefEffectRecord *x3_sefGetScheduler(void);

/* Returns the first of the five 2D draw overrides. */
short x3_sefGetDraw2DOverride(void) {
    return x3_gSefEffectTable.draw2DOverride[0];
}

/* Returns the 3D draw override. */
short x3_sefGetDraw3DOverride(void) {
    return x3_gSefEffectTable.draw3DOverride;
}

/* PORT: the emissions and transform records of effect groups between two logic frames (see sefShowBegin in seft.c). */
#define SEF_SHOW_EMISSION_VALUES 7
#define SEF_SHOW_TRANSFORM_VALUES 6

static SefShowKept sefShowEmissions[SEF_EMISSION_COUNT];
static SefShowKept sefShowTransforms[SEF_GROUP_COUNT];

static void sefShowEmissionValues(SefEmission *emission, float *values[SEF_SHOW_VALUES_MAX]) {
    int component;

    for (component = 0; component < 3; component++) {
        values[component] = &emission->work[component];
        values[3 + component] = &(&emission->translation.x)[component];
    }
    values[6] = &emission->scale;
}

static void sefShowTransformValues(SefEffectTransform *transform, float *values[SEF_SHOW_VALUES_MAX]) {
    int component;

    for (component = 0; component < 3; component++) {
        values[component] = &(&transform->position.x)[component];
        values[3 + component] = &(&transform->scale.x)[component];
    }
}

static void sefShowForgetEmission(int index) {
    if (index >= 0 && index < SEF_EMISSION_COUNT) {
        x3_sefShowForget(&sefShowEmissions[index]);
    }
}

static void sefShowForgetTransform(int index) {
    if (index >= 0 && index < SEF_GROUP_COUNT) {
        x3_sefShowForget(&sefShowTransforms[index]);
    }
}

void x3_sefGroupShowKeep(unsigned long long logic) {
    float *values[SEF_SHOW_VALUES_MAX];
    int i;

    for (i = 0; i < SEF_EMISSION_COUNT; i++) {
        if (x3_gSefEffectTable.emissions[i].emitter == 0) {
            x3_sefShowForget(&sefShowEmissions[i]);
            continue;
        }
        sefShowEmissionValues(&x3_gSefEffectTable.emissions[i], values);
        x3_sefShowKeep(&sefShowEmissions[i], values, SEF_SHOW_EMISSION_VALUES, logic);
    }
    for (i = 0; i < SEF_GROUP_COUNT; i++) {
        if (x3_gSefEffectTransforms[i].position.w == 0.0f) {
            x3_sefShowForget(&sefShowTransforms[i]);
            continue;
        }
        sefShowTransformValues(&x3_gSefEffectTransforms[i], values);
        x3_sefShowKeep(&sefShowTransforms[i], values, SEF_SHOW_TRANSFORM_VALUES, logic);
    }
}

void x3_sefGroupShowPut(float r) {
    float *values[SEF_SHOW_VALUES_MAX];
    int i;

    for (i = 0; i < SEF_EMISSION_COUNT; i++) {
        if (sefShowEmissions[i].paired && x3_gSefEffectTable.emissions[i].emitter != 0) {
            sefShowEmissionValues(&x3_gSefEffectTable.emissions[i], values);
            x3_sefShowPut(&sefShowEmissions[i], values, SEF_SHOW_EMISSION_VALUES, r);
        }
    }
    for (i = 0; i < SEF_GROUP_COUNT; i++) {
        if (sefShowTransforms[i].paired && x3_gSefEffectTransforms[i].position.w != 0.0f) {
            sefShowTransformValues(&x3_gSefEffectTransforms[i], values);
            x3_sefShowPut(&sefShowTransforms[i], values, SEF_SHOW_TRANSFORM_VALUES, r);
        }
    }
}

void x3_sefGroupShowTake(void) {
    float *values[SEF_SHOW_VALUES_MAX];
    int i;

    for (i = 0; i < SEF_EMISSION_COUNT; i++) {
        if (sefShowEmissions[i].put != 0) {
            sefShowEmissionValues(&x3_gSefEffectTable.emissions[i], values);
            x3_sefShowTake(&sefShowEmissions[i], values, SEF_SHOW_EMISSION_VALUES);
        }
    }
    for (i = 0; i < SEF_GROUP_COUNT; i++) {
        if (sefShowTransforms[i].put != 0) {
            sefShowTransformValues(&x3_gSefEffectTransforms[i], values);
            x3_sefShowTake(&sefShowTransforms[i], values, SEF_SHOW_TRANSFORM_VALUES);
        }
    }
}

static unsigned int sefGroupShowChecks;

void x3_sefGroupShowAudit(unsigned long long logic, float reached) {
    float place;
    int i;

    for (i = 0; i < SEF_EMISSION_COUNT; i++) {
        if (sefShowEmissions[i].paired && sefShowEmissions[i].logic + 1 == logic) {
            if (x3_sefShowDiffers(&sefShowEmissions[i], SEF_SHOW_EMISSION_VALUES, reached, &place)) {
                x3_step_pose_mismatch(X3_STEP_POSE_EFFECT, 0x10000 + i, logic, reached, place, 0.0f);
            }
            x3_step_pose_count(X3_STEP_POSE_EFFECT, ++sefGroupShowChecks);
        }
    }
    for (i = 0; i < SEF_GROUP_COUNT; i++) {
        if (sefShowTransforms[i].paired && sefShowTransforms[i].logic + 1 == logic) {
            if (x3_sefShowDiffers(&sefShowTransforms[i], SEF_SHOW_TRANSFORM_VALUES, reached, &place)) {
                x3_step_pose_mismatch(X3_STEP_POSE_EFFECT, 0x20000 + i, logic, reached, place, 0.0f);
            }
            x3_step_pose_count(X3_STEP_POSE_EFFECT, ++sefGroupShowChecks);
        }
    }
}

/* Clears the group table and the transform records. */
void x3_sefEffectTablesClear(void) {
    int i;

    memset(&x3_gSefEffectTable, 0, sizeof(x3_gSefEffectTable));
    memset(x3_gSefEffectTransforms, 0, sizeof(x3_gSefEffectTransforms));
    for (i = 0; i < SEF_EMISSION_COUNT; i++) {
        x3_sefShowForget(&sefShowEmissions[i]);
    }
    for (i = 0; i < SEF_GROUP_COUNT; i++) {
        x3_sefShowForget(&sefShowTransforms[i]);
    }
}

/* Zeroes the table of saved groups. */
void x3_clearEffectTable(void) {
    memset(x3_gEffectTable, 0, sizeof(x3_gEffectTable));
}

/* Fills a group that was just claimed: the visible flag, its keys and the image list of the effect. Returns nothing,
 * the callers take the index. */
static void sefGroupFill(SefEffectGroup *group, int index, int linkKey, int effectKey) {
    group->handleClass = 1;
    group->speed = 1.0f;
    group->flags |= SEF_GROUP_VISIBLE;
    group->key = linkKey;
    group->effectKey = effectKey;
    group->index = index;
    group->transform = x3_sefEffectTransformClaim();
    group->mapper = x3_svFindEffectMapperIndex(effectKey);
    x3_gSefEffectTable.groupsInUse++;
    memset(group->emitters, -1, sizeof(group->emitters));
}

/* Claims the first free group (no live emitters): marks it as a group with the visible flag and returns its index, or
 * -1. */
int x3_sefGroupClaim(int linkKey, int effectKey) {
    int index;

    for (index = 0; index < SEF_GROUP_COUNT; index++) {
        if (x3_gSefEffectTable.groups[index].liveEmitters == 0) {
            sefGroupFill(&x3_gSefEffectTable.groups[index], index, linkKey, effectKey);
            return index;
        }
    }
    return -1;
}

/* Claims group index when it is in range and free, else returns -1. */
int x3_sefGroupClaimAt(int index, int linkKey, int effectKey) {
    if (index >= 0 && index < SEF_GROUP_COUNT && x3_gSefEffectTable.groups[index].liveEmitters == 0) {
        sefGroupFill(&x3_gSefEffectTable.groups[index], index, linkKey, effectKey);
        return index;
    }
    return -1;
}

/* Returns 1 when the group is present and has live emitters, else 0. */
int x3_sefGroupIsAlive(const SefEffectGroup *group) {
    if (group == 0) {
        return 0;
    }
    return group->liveEmitters != 0;
}

/* Releases one group: frees its emitters and its transform record, drops its reference on the image list (releasing
 * the file at the last user) and clears it. */
void x3_sefEffectInstanceRelease(SefEffectGroup *group) {
    int emitterSlot;
    SvTypeList *list;

    if (group == 0) {
        return;
    }
    for (emitterSlot = 0; emitterSlot < SEF_GROUP_EMITTER_COUNT; emitterSlot++) {
        if (group->emitters[emitterSlot] >= 0) {
            x3_sefEffectPoolRelease(group->emitters[emitterSlot]);
        }
    }
    x3_sefEffectTransformClear(group->transform);
    if (group->mapper >= 0 && group->mapper < SV_TYPE_LIST_COUNT) {
        list = &x3_svResourceTypeLists[group->mapper];
        list->userCount--;
        if (list->userCount <= 0) {
            list->userCount = 0;
            if (list->releaseWhenUnused != 0) {
                x3_srsReleaseEffectRecordsByResource(list->file, 1);
            }
        }
    } else {
        /* B15: a group whose effect has no image list was released, the original indexed the list table
         * with a negative number. */
        X3_ORIGINAL_DEFECT(B15, "a group without an image list was released");
    }
    memset(group, 0, sizeof(*group));
    x3_gSefEffectTable.groupsInUse--;
    if (x3_gSefEffectTable.groupsInUse < 0) {
        x3_gSefEffectTable.groupsInUse = 0;
    }
}

/* Claims the first free emitter from the cursor, moves the cursor past it and returns it, or -1. */
int x3_sefEffectPoolClaim(void) {
    SefEffectGroupTable *table = &x3_gSefEffectTable;
    int emitterIndex = table->emitterCursor;
    int scanEnd = (emitterIndex - 1) % SEF_EMITTER_COUNT;

    while (emitterIndex != scanEnd) {
        if (table->emitters[emitterIndex].particlesPerEmission == 0) {
            table->emitterCursor = (emitterIndex + 1) % SEF_EMITTER_COUNT;
            return emitterIndex;
        }
        emitterIndex = (emitterIndex + 1) % SEF_EMITTER_COUNT;
        if (scanEnd != table->emitterCursor) {
            scanEnd = table->emitterCursor;
        }
    }
    return -1;
}

/* Claims one emission from the cursor (its emitter is null), counts it as used and returns its index, or -1 when the
 * table is full. */
int x3_sefEffectNodeClaim(void) {
    SefEffectGroupTable *table = &x3_gSefEffectTable;
    int candidate;
    int scanEnd;
    int next;

    if (table->emissionsInUse < SEF_EMISSION_COUNT) {
        candidate = table->emissionCursor;
        next = (candidate - 1) % SEF_EMISSION_COUNT;
        scanEnd = next;
        while (candidate != scanEnd) {
            if (table->emissions[candidate].emitter == 0) {
                table->emissionCursor = (candidate + 1) % SEF_EMISSION_COUNT;
                table->emissionsInUse++;
                sefShowForgetEmission(candidate);
                return candidate;
            }
            next = (candidate + 1) % SEF_EMISSION_COUNT;
            scanEnd = table->emissionCursor;
            if (next == scanEnd) {
                break;
            }
            candidate = next;
        }
    }
    return -1;
}

/* Frees emitter emitterIndex: releases its emissions, clears it and moves the cursor back to it. */
void x3_sefEffectPoolRelease(unsigned int emitterIndex) {
    SefEmitter *emitter;
    SefEmission *chain;
    SefEmission *freed;

    if (emitterIndex < SEF_EMITTER_COUNT) {
        emitter = &x3_gSefEffectTable.emitters[emitterIndex];
        chain = emitter->head;
        while (chain != 0) {
            freed = chain;
            chain = chain->next;
            x3_sefEffectNodeRelease(freed);
        }
        memset(emitter, 0, sizeof(*emitter));
        x3_gSefEffectTable.emitterCursor = emitterIndex;
    }
}

/* Frees one emission: releases its run of particle records, makes it the next free one, clears it and counts one less. */
void x3_sefEffectNodeRelease(SefEmission *emission) {
    x3_sefReleaseKeys(emission->firstKey, emission->keyCount);
    x3_gSefEffectTable.emissionCursor = emission->index;
    sefShowForgetEmission(emission->index);
    memset(emission, 0, sizeof(*emission));
    x3_gSefEffectTable.emissionsInUse--;
    if (x3_gSefEffectTable.emissionsInUse < 0) {
        x3_gSefEffectTable.emissionsInUse = 0;
    }
}

/* Takes up to emitter->particlesPerEmission free particle records from the ring for an emission, fills each one from
 * the curves and the noise of its emitter, and stores the first one and the count in the emission. Returns the count
 * taken, or 0 when the ring is full. */
int x3_sefTakeKeys(SefEmission *emission) {
    SefEffectGroupTable *table = &x3_gSefEffectTable;
    const SefEmitter *emitter = emission->emitter;
    const float *rotationRange = (const float *)emitter->rotationTrack;
    const float *scaleValues = (const float *)emitter->scaleTrack;
    int keyIndex;
    int scanEnd;
    int taken = 0;
    int firstKey = -1;

    keyIndex = table->ringStart;
    scanEnd = (keyIndex - 1) % SEF_PARTICLE_KEY_COUNT;
    if (table->ringCount >= SEF_PARTICLE_KEY_COUNT) {
        return 0;
    }
    while (keyIndex != scanEnd) {
        if (table->keyUsed[keyIndex] == 0) {
            SefParticleKey *key = &table->keys[keyIndex];

            if (emitter->positionCurve != 0) {
                x3_sefGetEmissionOffset(&key->position, emitter->positionCurve, 0, emitter->positionCurve->kind);
            }
            if (emitter->colourCurve != 0) {
                x3_sefGetEmissionOffset(&key->colour, emitter->colourCurve, key, emitter->colourCurve->kind);
            }
            if (rotationRange[-1] != 0.0f) {
                key->rot = x3_sefNoiseNext() * (rotationRange[-1] / 180.0f * 3.14159265f);
            }
            key->sc = scaleValues[-2] * (1.0f - x3_sefNoiseNext() * scaleValues[-1]);
            if (taken == 0) {
                firstKey = keyIndex;
            }
            table->keyUsed[keyIndex] = 1;
            taken++;
        } else {
            if (firstKey != -1) {
                break;
            }
        }
        if (taken == emitter->particlesPerEmission) {
            break;
        }
        keyIndex = (keyIndex + 1) % SEF_PARTICLE_KEY_COUNT;
        scanEnd = table->ringStart;
    }
    if (taken != 0) {
        emission->firstKey = firstKey;
        emission->keyCount = taken;
        table->ringStart = (keyIndex + 1) % SEF_PARTICLE_KEY_COUNT;
        table->ringCount += taken;
        return taken;
    }
    return 0;
}

/* Releases keyCount particle records from keyStart (wrapping at 5000) and moves the ring start back to keyStart. */
void x3_sefReleaseKeys(int keyStart, int keyCount) {
    SefEffectGroupTable *table = &x3_gSefEffectTable;
    int keyEnd = keyStart + keyCount;

    if (keyCount == 0) {
        return;
    }
    if (keyCount >= 2 && keyEnd > SEF_PARTICLE_KEY_COUNT) {
        keyEnd -= SEF_PARTICLE_KEY_COUNT;
        memset(&table->keyUsed[keyStart], 0, SEF_PARTICLE_KEY_COUNT - keyStart);
        memset(table->keyUsed, 0, keyEnd + 1);
    } else {
        memset(&table->keyUsed[keyStart], 0, keyCount);
    }
    table->ringStart = keyStart;
    table->ringCount -= keyCount;
}

/* Claims the first transform record whose position w is 0 (sets it to 1); returns its index or -1. */
int x3_sefEffectTransformClaim(void) {
    int recordNumber;

    for (recordNumber = 0; recordNumber < SEF_GROUP_COUNT; recordNumber++) {
        if (x3_gSefEffectTransforms[recordNumber].position.w == 0.0f) {
            x3_gSefEffectTransforms[recordNumber].position.w = 1.0f;
            sefShowForgetTransform(recordNumber);
            return recordNumber;
        }
    }
    return -1;
}

/* Zeroes transform record recordNumber, numbers past the 40 records are ignored. */
void x3_sefEffectTransformClear(unsigned int recordNumber) {
    if (recordNumber < SEF_GROUP_COUNT) {
        memset(&x3_gSefEffectTransforms[recordNumber], 0, sizeof(SefEffectTransform));
        sefShowForgetTransform((int)recordNumber);
    }
}

/* The texture word the group drawing reads from an emitter: the image by its base block and its palette by its block,
 * the buffer width in units of 64 pixels, the pixel format, the width and height exponents, the texture's alpha used,
 * modulated by the colour, and a palette of 32-bit colours loaded with the draw. x3_effect_texture finds the picture
 * of the pair by the two blocks. */
static unsigned long long sefMakeTex0(const SvTypeListEntry *image, const SvTypeListEntry *palette, int format) {
    return ((unsigned long long)image->basePointer & 0x3FFF) |
           ((unsigned long long)((image->bufferWidthPixels >> 6) & 0x3F) << 14) |
           ((unsigned long long)(format & 0x3F) << 20) |
           ((unsigned long long)(image->textureWidthExponent & 0xF) << 26) |
           ((unsigned long long)(image->textureHeightExponent & 0xF) << 30) | (1ULL << 34) |
           ((unsigned long long)palette->basePointer & 0x3FFF) << 37 | (1ULL << 61);
}

#define SEF_FORMAT_INDEX8 0x13
#define SEF_FORMAT_INDEX4 0x14

/* Sets rotation and translation from a matrix: the quaternion of its rotation and its row 3. */
static void sefSetFromMatrix(AlignedVector4 *rotation, AlignedVector4 *translation, void *matrix) {
    x3_rotationMatrixToQuaternion(rotation, matrix);
    QuadwordCopyT0(translation, (unsigned char *)matrix + 48);
}

/* Sets rotation and translation from the local matrix of an actor, the battle point 3 on the ground for the source 324.
 * An actor that is missing leaves the origin. */
static void sefSetFromActor(AlignedVector4 *rotation, AlignedVector4 *translation, struct XenoActor *actor,
                            int matrixSource) {
    float matrix[4][4];

    if (actor != 0) {
        memcpy(matrix, actor->localMatrix, sizeof(matrix));
        x3_rotationMatrixToQuaternion(rotation, matrix);
        if (matrixSource == 324 || matrixSource == 0x144) {
            x3_sefGetBattlePoint(translation, 3, 1);
            translation->y = 0.0f;
        } else {
            QuadwordCopyT0(translation, matrix[3]);
        }
    } else {
        Vu0SetOrigin(rotation);
        Vu0SetOrigin(translation);
    }
}

/* The matrix of the active studio camera. */
static void *sefStudioCameraMatrix(void) {
    return &x3_xglStudioGetActiveCamera()->travel.transform;
}

/* Builds the emitters of one group from the spec list of the effect file tag: each entry takes an emitter from the
 * pool, its tables, texture and frame from the file, and its frame from the matrix source. Returns the group, or 0 when
 * no emitter was made. */
SefEffectGroup *x3_sefBuildSpecEntries(SefEffectGroup *group, int groupIndex, const void *specList,
                                       const ScScript *tag, int effectKey, int frameBase, float scale) {
    SefEffectGroupTable *table = &x3_gSefEffectTable;
    SefSpecEntry *spec = (SefSpecEntry *)specList;
    int i;
    int specKindSum = 0;
    int specIndex = 0;

    (void)effectKey;
    for (i = 0; spec[specIndex].startFrame < 0x1000 && i < SEF_GROUP_EMITTER_COUNT; i++) {
        int claimedEmitter = x3_sefEffectPoolClaim();
        SefEmitter *emitter;
        unsigned short *specTable;
        short *texInfo;
        int usedValue;
        short keyCount;
        int matrixSource;

        group->emitters[i] = claimedEmitter;
        if ((short)claimedEmitter < 0) {
            return 0;
        }
        emitter = &table->emitters[claimedEmitter];
        specTable = x3_scGetImmAdrImmIdx2(tag, (unsigned short *)&spec[specIndex], 3);
        texInfo = x3_scGetImmAdrImmIdx2(tag, specTable, 4);
        emitter->keys = x3_scGetImmAdrImmIdx2(tag, specTable, 0);
        emitter->positionCurve = x3_scGetImmAdrImmIdx2(tag, specTable, 1);
        emitter->colourCurve = x3_scGetImmAdrImmIdx2(tag, specTable, 2);
        emitter->rotationTrack = x3_scGetImmAdrImmIdx2(tag, specTable, 3);
        emitter->fifthTrack = x3_scGetImmAdrImmIdx2(tag, specTable, 5);
        emitter->scaleTrack = x3_scGetImmAdrImmIdx2(tag, specTable, 6);
        emitter->frameStart = spec[specIndex].startFrame + frameBase;
        emitter->frameEnd =
            spec[specIndex].endFrame == 0x2000 ? spec[specIndex].endFrame : (short)spec[specIndex].endFrame + frameBase;
        emitter->framePeriod = spec[specIndex].length;
        emitter->kind = spec[specIndex].kind;
        emitter->group = groupIndex;
        specKindSum += emitter->kind;
        emitter->endFlags = 0;
        keyCount = emitter->keys[-1];
        if (keyCount == 1) {
            usedValue = (unsigned short)emitter->keys[-1];
        } else {
            usedValue = (float)keyCount * scale;
        }
        emitter->particlesPerEmission = usedValue;
        if ((short)usedValue == 0) {
            emitter->particlesPerEmission = 1;
        }
        if (texInfo != 0) {
            const SvTypeListEntry *texture = x3_svGetImageListItem(group->mapper, texInfo[2]);
            const SvTypeListEntry *clut = x3_svGetImageListItem(group->mapper, texInfo[3]);

            if (texture != 0 && clut != 0) {
                emitter->tex0 =
                    sefMakeTex0(texture, clut, texture->bitsPerPixel == 8 ? SEF_FORMAT_INDEX8 : SEF_FORMAT_INDEX4);
                emitter->textureWidth = texture->width;
                emitter->textureHeight = texture->height;
                emitter->textureParamA = ((float *)texInfo)[-4];
                emitter->textureParamB = ((float *)texInfo)[-3];
                emitter->textureByte = ((unsigned char *)texInfo)[-0x14];
                emitter->endFlags = (emitter->endFlags & ~SEF_EMITTER_TEXTURE_FLAG) |
                                    ((((unsigned char *)texInfo)[3] >> 5) & 1);
            }
        }
        emitter->keyScale = ((const float *)emitter->keys)[-4];
        emitter->negPeriod = -emitter->framePeriod;
        if (emitter->keys[14] == 0x1000) {
            emitter->endFlags |= SEF_EMITTER_KEYS_END;
        }
        if (emitter->rotationTrack[6] == 0x1000) {
            emitter->endFlags |= SEF_EMITTER_ROTATION_END;
        }
        if (emitter->fifthTrack[24] == 0x1000) {
            emitter->endFlags |= SEF_EMITTER_FIFTH_END;
        }
        if (emitter->scaleTrack[6] == 0x1000) {
            emitter->endFlags |= SEF_EMITTER_SCALE_END;
        }
        /* keys[-2] is the matrix source: 4 and 5 take the effect camera matrix, 6 the active camera, the source actor
         * numbers the matrix of the source actor of the group. */
        matrixSource = emitter->keys[-2];
        if (matrixSource == 4 || matrixSource == 5) {
            sefSetFromMatrix(&emitter->rotation, &emitter->translation, &x3_sefCameraMatrixBlock.m0);
        } else if (matrixSource == 6) {
            sefSetFromMatrix(&emitter->rotation, &emitter->translation, sefStudioCameraMatrix());
        } else if (matrixSource == 59 || matrixSource == 60 || matrixSource == 57 || matrixSource == 58 ||
                   matrixSource == 324) {
            sefSetFromActor(&emitter->rotation, &emitter->translation, group->sourceActor, matrixSource);
        }
        group->liveEmitters++;
        specIndex++;
    }
    /* Bits 10-11 of the flags: a spec list whose header word is set and whose group is linked gets 0x800, otherwise
     * bit 10 says whether any spec kind is set. */
    if (((const short *)specList)[-1] != 0 && group->key >= 0) {
        group->flags = (group->flags & ~SEF_GROUP_ORDER_MASK) | SEF_GROUP_ORDER_SORT_DRAW0;
    } else {
        int kindPresent = specKindSum != 0;

        group->flags = (group->flags & ~SEF_GROUP_ORDER_MASK) | (kindPresent << 10);
    }
    if (group->liveEmitters != 0) {
        return group;
    }
    return 0;
}

/* The group of index groupIndex when it is in range and live, else 0. */
static SefEffectGroup *sefLiveGroup(unsigned int groupIndex) {
    if (groupIndex < SEF_GROUP_COUNT && x3_gSefEffectTable.groups[groupIndex].liveEmitters != 0) {
        return &x3_gSefEffectTable.groups[groupIndex];
    }
    return 0;
}

/* Adds an emission to emitter: it takes its frame from the matrix source (the camera, the studio camera or the source
 * actor of the group), marks the cursors of the tracks without keys and takes its particle records. */
void x3_sefEffectPoolAddNode(SefEmitter *emitter) {
    SefEffectGroupTable *table = &x3_gSefEffectTable;
    int allocatedIndex = x3_sefEffectNodeClaim();
    SefEmission *emission;
    SefEmission *oldHead;
    int matrixSource;

    if (allocatedIndex < 0) {
        return;
    }
    emission = &table->emissions[allocatedIndex];
    memset(emission, 0, sizeof(*emission));
    oldHead = emitter->head;
    emission->next = oldHead;
    emission->index = allocatedIndex;
    emission->scale = emitter->keyScale;
    emitter->head = emission;
    emission->emitter = emitter;
    if (emitter->endFlags & SEF_EMITTER_KEYS_END) {
        emission->cursors[0] = -1;
    }
    if (emitter->endFlags & SEF_EMITTER_ROTATION_END) {
        emission->cursors[1] = -1;
    }
    if (emitter->endFlags & SEF_EMITTER_FIFTH_END) {
        emission->cursors[2] = -1;
    }
    if (emitter->endFlags & SEF_EMITTER_SCALE_END) {
        emission->cursors[3] = -1;
    }
    matrixSource = emitter->keys[-2];
    if (matrixSource == 5) {
        sefSetFromMatrix(&emission->rotation, &emission->translation, &x3_sefCameraMatrixBlock.m0);
    } else if (matrixSource == 6) {
        sefSetFromMatrix(&emission->rotation, &emission->translation, sefStudioCameraMatrix());
    } else if (matrixSource == 0x3C || matrixSource == 0x3A || matrixSource == 0x144) {
        SefEffectGroup *owner = sefLiveGroup(emitter->group);

        if (owner == 0) {
            /* B16: an emitter of a group that is gone adds an emission, the original read the source
             * actor through a null group. */
            X3_ORIGINAL_DEFECT(B16, "an emitter added an emission with no live group");
        }
        sefSetFromActor(&emission->rotation, &emission->translation, owner != 0 ? owner->sourceActor : 0,
                        matrixSource);
    } else {
        QuadwordCopyT0(&emission->rotation, &emitter->rotation);
        QuadwordCopyT0(&emission->translation, &emitter->translation);
    }
    x3_sefTakeKeys(emission);
}

/* Claims a group for the effect, copies the actors and the kind byte of the script into it and builds its emitters;
 * the group is released again when none could be built. Returns the group index or -1. */
int x3_sefGroupSpawn(const void *specList, const ScScript *tag, int linkKey, int effectKey,
                     struct XenoActor *sourceActor, struct XenoActor *targetActor) {
    int groupIndex = x3_sefGroupClaim(linkKey, effectKey);
    SefEffectGroup *group;

    if (groupIndex >= 0) {
        group = &x3_gSefEffectTable.groups[groupIndex];
        group->flags = (group->flags & ~SEF_GROUP_KIND_MASK) | ((const unsigned char *)tag)[0x16];
        group->sourceActor = sourceActor;
        group->targetActor = targetActor;
        if (x3_sefBuildSpecEntries(group, groupIndex, specList, tag, effectKey, 0, 1.0f) != 0) {
            return groupIndex;
        }
        x3_sefEffectInstanceRelease(group);
    }
    return -1;
}

/* Spawns a debris burst: the pieces of the request are spread over the groups and each gets a transform record at the
 * burst position or scattered in the volume. Returns 0, or -1 when the effect has no script. */
int x3_sefSpawnBurst(SefBurstRequest *burstRequest) {
    SefLinkedContext key;
    Matrix4 rotation;
    signed char cellUse[27];
    signed char groupSpawns[SEF_GROUP_COUNT];
    AlignedVector4 scatterOffset;
    int resourceTableLength;
    int burstGroupIndex;
    int resourceId;
    ScScript *resourceTable;
    int burstGroupCount;
    int emittedCount;
    AlignedVector4 *volume;
    signed char *groupCursor;
    int spawnLimit;
    int schedIndex;
    float scale;
    int countDelta;
    int spawnIndex;
    int slotId;
    int groupPick;
    int cellIndex;
    int tryIndex;
    int transformIndex;
    SefEffectGroup *burstGroup;
    float meanExtent;
    float minExtent;

    scale = 1.0f;
    resourceId = burstRequest->resourceId;
    resourceTable = x3_scScriptLookup(resourceId, &resourceTableLength, 0, 0);
    if (resourceTable == 0) {
        return -1;
    }
    spawnLimit = burstRequest->spawnCount;
    if (spawnLimit > SEF_GROUP_COUNT) {
        spawnLimit = SEF_GROUP_COUNT;
    }
    if (resourceTableLength != 0) {
        memset(&key, 0, sizeof(key));
        key.effectKey = resourceId;
        key.scale = scale;
        /* Start the burst's scheduler and give it the request's position and scale. */
        schedIndex = x3_sefCreateScheduler((unsigned short *)resourceTable + resourceTableLength, &key, 0,
                                           resourceTable, -1);
        if (schedIndex >= 0) {
            SefEffectRecord *scheduler = &x3_sefGetScheduler()[schedIndex];

            QuadwordCopyT0(&scheduler->position, &burstRequest->position);
            QuadwordCopyT0(&scheduler->scale, &burstRequest->scale);
            x3_svResourceTypeLists[scheduler->mapper].userCount++;
        }
        if (x3_sefSpecListAddress == 0) {
            return 0;
        }
    } else if (x3_sefSpecListAddress == 0) {
        return -1;
    }
    volume = &burstRequest->volumeSize;
    /* Burst scale comes from the volume: its mean extent when moderate, else its smallest side or half the spawn limit,
     * clamped to [0.9, 8]. */
    meanExtent = (volume->x + volume->y + volume->z) / 3.0f;
    minExtent = volume->x < volume->y ? volume->x : volume->y;
    minExtent = minExtent < volume->z ? minExtent : volume->z;
    if (1.0f < meanExtent && meanExtent < 6.0f) {
        scale = meanExtent / 2.5f;
    } else if (minExtent < (float)spawnLimit) {
        scale = minExtent;
    } else {
        scale = (float)(spawnLimit / 2);
    }
    if (8.0f < scale) {
        scale = 8.0f;
    }
    if (scale < 0.9f) {
        scale = 0.9f;
    }
    memset(cellUse, 0, sizeof(cellUse));
    x3_vu0SetCurrentRotationY(burstRequest->yaw);
    emittedCount = 0;
    x3_vu0GetCurrentMatrix(rotation);
    /* Resource kind 100 spawns into several groups, every other kind is one group. */
    if (((burstRequest->resourceId >> 12) & 0x3FF) == 100) {
        x3_LOG(volume, "Block size scale %f", scale);
        for (spawnIndex = 0; spawnIndex < burstRequest->groupCount; spawnIndex++) {
            groupSpawns[spawnIndex] = 1;
        }
        if (burstRequest->spawnCount >= burstRequest->groupCount) {
            countDelta = burstRequest->spawnCount - burstRequest->groupCount;
            for (spawnIndex = 0; spawnIndex < countDelta; spawnIndex++) {
                groupSpawns[x3_MMathRandomNext() % burstRequest->groupCount] += 1;
            }
        } else {
            countDelta = burstRequest->groupCount - burstRequest->spawnCount;
            while (countDelta > 0) {
                groupPick = x3_MMathRandomNext() % (burstRequest->groupCount - 1) + 1;
                if (groupSpawns[groupPick] > 0) {
                    groupSpawns[groupPick] -= 1;
                    countDelta--;
                }
            }
        }
        burstGroupCount = burstRequest->groupCount;
    } else {
        burstGroupCount = 1;
        groupSpawns[0] = 1;
    }
    burstGroupIndex = 0;
    if (burstGroupCount > 0) {
        groupCursor = groupSpawns;
        do {
            spawnIndex = 0;
            if (*groupCursor > 0) {
                do {
                    slotId = x3_sefGroupClaim(-1, resourceId);
                    emittedCount++;
                    if (slotId < 0) {
                        break;
                    }
                    burstGroup = x3_sefBuildSpecEntries(&x3_gSefEffectTable.groups[slotId], slotId,
                                                        x3_sefSpecListAddress, resourceTable, resourceId,
                                                        burstGroupIndex, 1.0f);
                    if (burstGroup != 0) {
                        SefEffectTransform *transform;

                        transformIndex = x3_gSefEffectTable.groups[slotId].transform;
                        transform = &x3_gSefEffectTransforms[transformIndex];
                        burstGroup->speed = x3_sefRandf() * 0.1f + 0.9f;
                        /* The first record sits at the burst position (raised by half the volume height), later ones
                         * are scattered. */
                        if (emittedCount == 1) {
                            transform->position.x = burstRequest->position.x;
                            transform->position.y = burstRequest->position.y + burstRequest->volumeSize.y * 0.5f;
                            transform->position.z = burstRequest->position.z;
                            transform->position.w = 1.0f;
                            cellUse[13] = 1;
                        } else {
                            /* Draw up to five random offsets in the 3x3x3 cell grid and stop at the first free
                             * cell. */
                            for (tryIndex = 0; tryIndex < 5; tryIndex++) {
                                x3_sefNoiseNextVector(&scatterOffset);
                                scatterOffset.y = scatterOffset.y + 0.5f;
                                cellIndex = (int)(scatterOffset.y * 3.0f) * 3 +
                                            (int)((scatterOffset.x + 0.5f) * 3.0f) * 9 +
                                            (int)((scatterOffset.z + 0.5f) * 3.0f);
                                if (cellUse[cellIndex] == 0) {
                                    break;
                                }
                            }
                            cellUse[cellIndex] += 1;
                            Vu0SefMulVectorXYZ(&scatterOffset, &scatterOffset, volume);
                            x3_MMathApplyMatrix(&scatterOffset, &rotation, &scatterOffset);
                            Vu0AddVectorXYZ(&transform->position, &burstRequest->position, &scatterOffset);
                        }
                        QuadwordCopyT0(&transform->scale, &burstRequest->scale);
                        Vu0SefScaleVectorXYZ(&transform->scale, &transform->scale,
                                             scale * (x3_sefRandf() * 0.4f + 0.6f));
                        transform->colour.x = 1.0f;
                        transform->colour.y = 1.0f;
                        transform->colour.z = 1.0f;
                        transform->colour.w = 1.0f;
                        transform->particleScale = 1.0f;
                        transform->startFrame = burstGroupIndex;
                        transform->effectKey = burstRequest->resourceId;
                        x3_svResourceTypeLists[burstGroup->mapper].userCount++;
                    } else {
                        /* No emitter could be built: release the group just taken. */
                        x3_sefEffectInstanceRelease(&x3_gSefEffectTable.groups[slotId]);
                        break;
                    }
                    spawnIndex++;
                } while (spawnIndex < *groupCursor);
            }
            burstGroupIndex++;
            groupCursor++;
        } while (burstGroupIndex < burstGroupCount);
    }
    return 0;
}

/* Saves the transforms of the live groups in group order into x3_gEffectTable: each entry keeps its group's three
 * vectors, particle scale, start frame and effect key, its group index and its time. */
void x3_sefCompactActiveEffectRecords(void) {
    SefEffectGroupTable *table = &x3_gSefEffectTable;
    int i;
    int compactIndex = 0;
    int activeCount = table->groupsInUse;

    if (activeCount == 0) {
        return;
    }
    for (i = 0; i < SEF_GROUP_COUNT && activeCount > 0; i++) {
        if (table->groups[i].liveEmitters != 0) {
            int recordIndex = table->groups[i].transform;

            if (recordIndex >= 0 && recordIndex < SEF_GROUP_COUNT && compactIndex < SEF_GROUP_COUNT) {
                const SefEffectTransform *transform = &x3_gSefEffectTransforms[recordIndex];
                SefSavedGroup *saved = &x3_gEffectTable[compactIndex];

                QuadwordCopyT0(&saved->position, &transform->position);
                QuadwordCopyT0(&saved->scale, &transform->scale);
                QuadwordCopyT0(&saved->colour, &transform->colour);
                saved->particleScale = transform->particleScale;
                saved->startFrame = transform->startFrame;
                saved->effectKey = transform->effectKey;
                saved->group = table->groups[i].index;
                saved->timeMs = table->groups[i].time;
                compactIndex++;
            }
        }
    }
}

/* Builds the saved groups again, each at its place: spawns it through sefBuildSpecEntries, copies its vectors back
 * into its transform record, takes a reference on its image list and runs its frames up to the saved time. */
void x3_sefRunCompactedEffects(void) {
    int entryIndex;
    int tableLength;
    ScScript *tag = 0;
    int prevKey = 0;

    for (entryIndex = 0; entryIndex < SEF_GROUP_COUNT; entryIndex++) {
        const SefSavedGroup *saved = &x3_gEffectTable[entryIndex];
        int key;

        if (saved->position.w == 0.0f) {
            return;
        }
        key = saved->effectKey;
        if (key != prevKey) {
            tag = x3_scScriptLookup(key, &tableLength, 0, 0);
        }
        if (tag != 0) {
            int slotIndex;
            SefEffectGroup *spawned;

            if (x3_sefSpecListAddress == 0) {
                return;
            }
            slotIndex = x3_sefGroupClaimAt(saved->group, -1, key);
            if (slotIndex < 0) {
                return;
            }
            spawned = x3_sefBuildSpecEntries(&x3_gSefEffectTable.groups[slotIndex], slotIndex, x3_sefSpecListAddress,
                                             tag, key, saved->startFrame, saved->particleScale);
            if (spawned != 0) {
                SefEffectTransform *transform = &x3_gSefEffectTransforms[spawned->transform];

                QuadwordCopyT0(&transform->position, &saved->position);
                QuadwordCopyT0(&transform->scale, &saved->scale);
                QuadwordCopyT0(&transform->colour, &saved->colour);
                transform->particleScale = saved->particleScale;
                transform->startFrame = saved->startFrame;
                transform->effectKey = saved->effectKey;
                x3_svResourceTypeLists[spawned->mapper].userCount++;
                x3_sefRunEffectFrames((SefEffectObject *)sefLiveGroup(slotIndex), (float)saved->timeMs / 1000.0f,
                                      1.0f);
            } else {
                x3_sefEffectInstanceRelease(&x3_gSefEffectTable.groups[slotIndex]);
                return;
            }
        }
        prevKey = key;
    }
}

/* Returns the first live group whose link key is linkKey (the search runs only while groups are in use), else 0. */
static SefEffectGroup *sefFindGroupByKey(int linkKey) {
    int i;

    if (x3_gSefEffectTable.groupsInUse != 0) {
        for (i = 0; i < SEF_GROUP_COUNT; i++) {
            if (x3_gSefEffectTable.groups[i].key == linkKey && x3_gSefEffectTable.groups[i].liveEmitters != 0) {
                return &x3_gSefEffectTable.groups[i];
            }
        }
    }
    return 0;
}

/* The transform record of index recordIndex when it is in range and claimed, else 0. */
static SefEffectTransform *sefTransformAt(unsigned int recordIndex) {
    if (recordIndex < SEF_GROUP_COUNT && x3_gSefEffectTransforms[recordIndex].position.w != 0.0f) {
        return &x3_gSefEffectTransforms[recordIndex];
    }
    return 0;
}

/* Releases every live group whose link key is linkKey. A group whose kind byte is not 56 is only marked (draw order 1)
 * unless force is set. */
void x3_sefReleaseSlotsByKey(int linkKey, int force) {
    int i;

    if (x3_gSefEffectTable.groupsInUse != 0) {
        for (i = 0; i < SEF_GROUP_COUNT; i++) {
            SefEffectGroup *group = sefLiveGroup(i);

            if (group != 0 && group->key == linkKey) {
                if ((signed char)(group->flags & SEF_GROUP_KIND_MASK) == 56 || force != 0) {
                    x3_sefEffectInstanceRelease(group);
                } else {
                    group->flags = (group->flags & ~SEF_GROUP_ORDER_MASK) | SEF_GROUP_ORDER_SORT;
                }
            }
        }
    }
}

/* Stores the source actor in the live group of the link key. */
void x3_sefSetSlotValueByKey(int linkKey, struct XenoActor *sourceActor) {
    SefEffectGroup *group = sefFindGroupByKey(linkKey);

    if (group != 0) {
        group->sourceActor = sourceActor;
    }
}

/* Stores the target actor in the live group of the link key. */
void x3_sefSetEntryValueById(int linkKey, struct XenoActor *targetActor) {
    SefEffectGroup *group = sefFindGroupByKey(linkKey);

    if (group != 0) {
        group->targetActor = targetActor;
    }
}

/* Stores the speed of the live group of the link key. */
void x3_sefSetEntryWeightById(int linkKey, float speed) {
    SefEffectGroup *group = sefFindGroupByKey(linkKey);

    if (group != 0) {
        group->speed = speed;
    }
}

/* Copies the 16-byte position into the transform record of the group of the link key. */
void x3_sefSetSlotRecordPos(int linkKey, const void *position) {
    SefEffectGroup *group = sefFindGroupByKey(linkKey);
    SefEffectTransform *transform;

    if (group != 0) {
        transform = sefTransformAt(group->transform);
        if (transform != 0) {
            QuadwordCopyT0(&transform->position, position);
        }
    }
}

/* Copies the 16-byte scale into the transform record of the group of the link key. */
void x3_sefSetSlotRecordVectorQ(int linkKey, const void *scale) {
    SefEffectGroup *group = sefFindGroupByKey(linkKey);
    SefEffectTransform *transform;

    if (group != 0) {
        transform = sefTransformAt(group->transform);
        if (transform != 0) {
            QuadwordCopyT0(&transform->scale, scale);
        }
    }
}

/* Copies the 16-byte colour into the transform record of the group of the link key. */
void x3_sefSetSlotRecordVectorR(int linkKey, const void *colour) {
    SefEffectGroup *group = sefFindGroupByKey(linkKey);
    SefEffectTransform *transform;

    if (group != 0) {
        transform = sefTransformAt(group->transform);
        if (transform != 0) {
            QuadwordCopyT0(&transform->colour, colour);
        }
    }
}

/* Stores the alpha in the colour of the transform record of the group of the link key. */
void x3_sefSetSlotRecordVectorRW(int linkKey, float alpha) {
    SefEffectGroup *group = sefFindGroupByKey(linkKey);
    SefEffectTransform *transform;

    if (group != 0) {
        transform = sefTransformAt(group->transform);
        if (transform != 0) {
            transform->colour.w = alpha;
        }
    }
}

/* Sets the visible flag (bit 8) of the group of the link key to the low bit of value. */
void x3_sefSetSlotLinkedValueByKey(int linkKey, int value) {
    SefEffectGroup *group = sefFindGroupByKey(linkKey);

    if (group != 0) {
        group->flags = (group->flags & ~SEF_GROUP_VISIBLE) | ((value & 1) << 8);
    }
}

/* Sets the frozen flag (bit 9) of the group of the link key to the low bit of value. */
void x3_sefSetSlotLinkedFlagByKey(int linkKey, int value) {
    SefEffectGroup *group = sefFindGroupByKey(linkKey);

    if (group != 0) {
        group->flags = (group->flags & ~SEF_GROUP_FROZEN) | ((value & 1) << 9);
    }
}

/* Returns whether the group of the link key is alive. */
int x3_sefKeyedSlotIsFlagged(int linkKey) {
    return x3_sefGroupIsAlive(sefFindGroupByKey(linkKey));
}
