#include "common.h"
#include "shared.h"
#include <string.h>
#include "main/sefRibbon.h"
#include "main/sefEffectTable.h"
#include "main/sefGeometry.h"
#include "main/seft.h"
#include "main/sdv.h"
#include "main/xgl_2.h"
#include "main/m_math.h"
#include "main/vu0_matrix.h"
#include "main/vu0_rotate.h"
#include "main/vu0_vector.h"
#include "main/sv_get_image_item.h"
#include "main/xgl_render.h"
#include "vu0_macro.h"
#include "quadword.h"
#include "x3_effect.h"

/* The group step and the line drawing of the effect groups.
 *
 * An emission (SefEmission) follows four tracks of its emitter (SefEmitter): the position curve of 16-byte keys
 * (the keys table), the rotation track (float keys), the colour track (vector keys, the fifth table) and the scale
 * track (float keys). Its four cursors hold the key indices of these tracks and its work floats their times, after
 * the output position of the curve. The original read the emission through one view per track. Here every track
 * function takes the emission.
 *
 * The line drawing ran on the original's second vector unit: the C code sent the state, a draw block, a header per
 * emission and the keys in batches, and the effect program built one camera-facing quad per key. The port builds the
 * quads in C, as the program did, and draws them through the effect glue (x3_effect.h). */

/* Functions of other files. */
float x3_sefEaseCurve(int easeMode, float time, float duration);
void x3_MMathHermiteKeyNeighbors(const SefTrackKey16 *key, Vector4 **first, Vector4 **second, Vector4 **third,
                                 Vector4 **fourth);
Matrix *x3_vu0QuatToMatrix(Matrix *matrix, AlignedVector4 *quaternion);
void x3_sefFillRequestKeyBlock(struct XenoActor *source, struct XenoActor *target, struct XenoActor *actor0,
                               struct XenoActor *actor1, struct XenoActor *actor2, struct XenoActor *actor3);
struct XglCamera *x3_xglStudioGetActiveCamera(void);
void x3_sefTransformClipPoint(Vector4 *outPoint, const Vector4 *inPoint);
Matrix4 *x3_sefResolveKindPoint(Vector4 *dest, const Vector4 *sourcePoint, int kind);

extern int x3_svEffectSceneFlag;

extern SefCameraMatrixBlock x3_sefCameraMatrixBlock;
extern const u64 x3_sdvAlphaBlendTable[4];

/* The frame step of the current record (gSdvFrameDelta): every track moves by it. */
#define SEF_TRACK_STEP (x3_sefKeyframeStepBlock.recordStep)

/* The time a track stops at: a key time of 4096 ends a track. */
#define SEF_TRACK_END_TIME 4096.0f

/* The keys of the four tracks of an emitter (the table pointers of SefEmitter). */
static inline SefTrackKey16 *sefCurveKeys(const SefEmitter *emitter) {
    return (SefTrackKey16 *)(void *)emitter->keys;
}

static inline SefRibbonKey *sefRotationKeys(const SefEmitter *emitter) {
    return (SefRibbonKey *)(void *)emitter->rotationTrack;
}

static inline SefRibbonVectorKey *sefColourKeys(const SefEmitter *emitter) {
    return (SefRibbonVectorKey *)(void *)emitter->fifthTrack;
}

static inline SefRibbonKey *sefScaleKeys(const SefEmitter *emitter) {
    return (SefRibbonKey *)(void *)emitter->scaleTrack;
}

/* The cursors and the times of the four tracks in an emission. */
enum { SEF_TRACK_CURVE = 0, SEF_TRACK_ROTATION = 1, SEF_TRACK_COLOUR = 2, SEF_TRACK_SCALE = 3 };

/* The time of track (work floats 4 to 7, +0x30 to +0x3C). */
#define SEF_TRACK_TIME(emission, track) ((emission)->work[4 + (track)])
/* The output position of the curve (work floats 0 to 3, +0x20). */
#define SEF_EMISSION_OUTPUT(emission) ((AlignedVector4 *)(void *)&(emission)->work[0])

/*
 * Advances the position curve of an emission by one frame and returns the key it now sits on (0 when the track has no
 * key index). A key whose successor is negative only moves the index forward.
 */
SefTrackKey16 *x3_sefAdvanceCurveTrack16(SefEmission *emission) {
    SefTrackKey16 *keys;
    SefTrackKey16 *currentKey;
    signed char nextIndex;
    float trackTime;
    float overshoot;

    currentKey = 0;
    if (emission->cursors[SEF_TRACK_CURVE] >= 0) {
        keys = sefCurveKeys(emission->emitter);
        currentKey = &keys[emission->cursors[SEF_TRACK_CURVE]];
        trackTime = SEF_TRACK_TIME(emission, SEF_TRACK_CURVE);
        trackTime += SEF_TRACK_STEP;
        if (trackTime < SEF_TRACK_END_TIME) {
            overshoot = trackTime - (float)currentKey[1].key;
            if (overshoot > 0.0f) {
                currentKey = currentKey + 1;
                nextIndex = currentKey->nextKeyIndex;
                if (nextIndex >= 0) {
                    emission->cursors[SEF_TRACK_CURVE] = nextIndex;
                    currentKey = &keys[nextIndex];
                    trackTime = (float)currentKey->key + overshoot;
                } else {
                    emission->cursors[SEF_TRACK_CURVE] = emission->cursors[SEF_TRACK_CURVE] + 1;
                }
            }
        }
        SEF_TRACK_TIME(emission, SEF_TRACK_CURVE) = trackTime;
    }
    return currentKey;
}

/* One frame of a float track: the time moves by the step, and past the next key's time the cursor goes to the key the
 * next key links to (the time keeps the overshoot) or one key on when it links nowhere. */
static void sefAdvanceFloatTrack(SefEmission *emission, const SefRibbonKey *keys, int track) {
    const SefRibbonKey *currentKey;
    short nextIndex;
    float trackTime;
    float overshoot;

    trackTime = SEF_TRACK_TIME(emission, track);
    trackTime += SEF_TRACK_STEP;
    currentKey = &keys[emission->cursors[track]];
    if (trackTime < SEF_TRACK_END_TIME) {
        overshoot = trackTime - (float)currentKey[1].time;
        if (overshoot > 0.0f) {
            nextIndex = currentKey[1].next;
            if (nextIndex >= 0) {
                emission->cursors[track] = currentKey[1].next;
                trackTime = (float)keys[nextIndex].time + overshoot;
            } else {
                emission->cursors[track] = emission->cursors[track] + 1;
            }
        }
    }
    SEF_TRACK_TIME(emission, track) = trackTime;
}

/* Advances the rotation track of an emission by one frame. */
void x3_sefAdvanceKeyframeTrack(SefEmission *emission) {
    sefAdvanceFloatTrack(emission, sefRotationKeys(emission->emitter), SEF_TRACK_ROTATION);
}

/* Advances the scale track of an emission by one frame. */
void x3_sefAdvanceShiftedKeyframeTrack(SefEmission *emission) {
    sefAdvanceFloatTrack(emission, sefScaleKeys(emission->emitter), SEF_TRACK_SCALE);
}

/* Advances the colour track of an emission by one frame (the same steps on the vector keys). */
void x3_sefAdvanceVectorKeyframeTrack(SefEmission *emission) {
    const SefRibbonVectorKey *keys = sefColourKeys(emission->emitter);
    const SefRibbonVectorKey *currentKey;
    short nextIndex;
    float trackTime;
    float overshoot;

    trackTime = SEF_TRACK_TIME(emission, SEF_TRACK_COLOUR);
    trackTime += SEF_TRACK_STEP;
    currentKey = &keys[emission->cursors[SEF_TRACK_COLOUR]];
    if (trackTime < SEF_TRACK_END_TIME) {
        overshoot = trackTime - (float)currentKey[1].time;
        if (overshoot > 0.0f) {
            nextIndex = currentKey[1].next;
            if (nextIndex >= 0) {
                emission->cursors[SEF_TRACK_COLOUR] = currentKey[1].next;
                trackTime = (float)keys[nextIndex].time + overshoot;
            } else {
                emission->cursors[SEF_TRACK_COLOUR] = emission->cursors[SEF_TRACK_COLOUR] + 1;
            }
        }
    }
    SEF_TRACK_TIME(emission, SEF_TRACK_COLOUR) = trackTime;
}

/* The kind of the position curve (the short in front of the keys table, header index -2). */
static inline int sefCurveKind(const SefEmitter *emitter) {
    return SEF_KEY_HEADER(emitter->keys, -2);
}

/* The 16-byte key as the vector its first three floats make (the key time, link and flags fill the w lane). */
static inline const Vector4 *sefKeyVector(const SefTrackKey16 *key) {
    return (const Vector4 *)(const void *)key;
}

/*
 * Updates the position of an emission for one frame: the position curve is advanced and eased between the two keys
 * around its time, then the result is written to the emission's output through the emission's rotation, as an offset
 * of its translation, or as a point of the curve's kind. For kinds 4 to 6 the camera matrix of the effects is the
 * emission's rotation and translation while the point is resolved, and is restored after.
 */
void x3_sefUpdateCurveObject(SefEmission *emission) {
    Matrix savedCamera;
    AlignedVector4 value;
    Vector4 tangents[2];
    Vector4 *hermitePoints[4];
    SefTrackKey16 *entry;
    float span;
    float eased;
    int kind;

    entry = x3_sefAdvanceCurveTrack16(emission);
    kind = sefCurveKind(emission->emitter);
    if (kind >= 4 && kind <= 6) {
        QuadwordCopyMatrix(savedCamera.rows, &x3_sefCameraMatrixBlock.m0);
        x3_vu0QuatToMatrix((Matrix *)(void *)&x3_sefCameraMatrixBlock.m0, &emission->rotation);
        QuadwordCopy(&x3_sefCameraMatrixBlock.m0.r[3], &emission->translation);
    }
    if (entry != 0) {
        span = (float)(entry[1].key - entry->key);
        if (span != 0.0f) {
            eased =
                x3_sefEaseCurve(entry->curveFlags >> 4, SEF_TRACK_TIME(emission, SEF_TRACK_CURVE) - entry->key, span);
            switch (entry->curveFlags & 15) {
            case 0:
            default: x3_MMathLerpKeyPoint(&value, sefKeyVector(entry), sefKeyVector(entry + 1), eased); break;
            case 1:
                x3_MMathHermiteKeyNeighbors(entry, &hermitePoints[0], &hermitePoints[1], &hermitePoints[2],
                                            &hermitePoints[3]);
                x3_MMathCalcHermitePrm(&tangents[0], &tangents[1], hermitePoints[0], hermitePoints[1], hermitePoints[2],
                                       hermitePoints[3]);
                x3_MMathCalcHermite(&value.x, &tangents[0], &tangents[1], hermitePoints[1], hermitePoints[2], eased);
                break;
            }
        } else {
            /* B28: two keys of the position curve share a time, and the original then used the value
             * register it had not set. The port takes the second key's point. */
            QuadwordCopy(&value, sefKeyVector(entry + 1));
        }
    } else {
        QuadwordCopy(&value, emission->emitter->keys);
    }
    if (kind == 0x3B || kind == 0x3C) {
        x3_vu0QuatToMatrix(&savedCamera, &emission->rotation);
        QuadwordCopy(&savedCamera.vectors[3], &emission->translation);
        x3_MMathApplyMatrix(SEF_EMISSION_OUTPUT(emission), &savedCamera.rows, &value);
    } else if (kind == 0x39 || kind == 0x3A || kind == 0x144) {
        Vu0AddVectorXYZ(SEF_EMISSION_OUTPUT(emission), &value, &emission->translation);
    } else {
        x3_sefResolveKindPoint(SEF_EMISSION_OUTPUT(emission), &value, kind);
    }
    if (kind >= 4 && kind <= 6) {
        QuadwordCopyMatrix(&x3_sefCameraMatrixBlock.m0, savedCamera.rows);
    }
}

/*
 * Evaluates a float track into result: linear interpolation between the current key and the next one, or the next
 * key's value when the two keys share a time.
 */
static void sefEvalFloatTrack(float *result, const SefRibbonKey *keys, const SefEmission *emission, int track) {
    const SefRibbonKey *currentKey;
    float weight;

    currentKey = &keys[emission->cursors[track]];
    weight = currentKey[1].time - currentKey[0].time;
    if (weight != 0.0f) {
        weight = zgs_console_div((SEF_TRACK_TIME(emission, track) - currentKey[0].time), weight);
        *result = currentKey[1].value * weight + currentKey[0].value * (1.0f - weight);
    } else {
        *result = currentKey[1].value;
    }
}

/* The rotation track of an emission at its time. */
void x3_sefEvalKeyframeTrack(float *result, const SefEmission *emission) {
    sefEvalFloatTrack(result, sefRotationKeys(emission->emitter), emission, SEF_TRACK_ROTATION);
}

/* The scale track of an emission at its time. */
void x3_sefEvalShiftedKeyframeTrack(float *result, const SefEmission *emission) {
    sefEvalFloatTrack(result, sefScaleKeys(emission->emitter), emission, SEF_TRACK_SCALE);
}

/* A float lane as the vector unit's float to integer conversion with no fraction bits gave it: truncated toward zero
 * and saturated to the 32-bit range. */
static inline int sefFloatToInt(float value) {
    if (value >= 2147483647.0f) {
        return 0x7FFFFFFF;
    }
    if (value <= -2147483648.0f) {
        return (int)0x80000000u;
    }
    return (int)value;
}

/*
 * Writes the colour track of an emission at its time as four integers: (next - current) * fraction + current in every
 * lane, truncated. With a zero span only the next key's colour is stored.
 */
void x3_sefEvalVectorKeyframeInts(int out[4], const SefEmission *emission) {
    const SefRibbonVectorKey *currentKey;
    float span;
    float fraction;
    int lane;

    currentKey = &sefColourKeys(emission->emitter)[emission->cursors[SEF_TRACK_COLOUR]];
    span = currentKey[1].time - currentKey[0].time;
    if (span != 0.0f) {
        fraction = (SEF_TRACK_TIME(emission, SEF_TRACK_COLOUR) - currentKey[0].time) / span;
        for (lane = 0; lane < 4; lane++) {
            float value = currentKey[1].value[lane] - currentKey[0].value[lane];

            value = value * fraction;
            value = value + currentKey[0].value[lane];
            out[lane] = sefFloatToInt(value);
        }
    } else {
        for (lane = 0; lane < 4; lane++) {
            out[lane] = sefFloatToInt(currentKey[1].value[lane]);
        }
    }
}

/* The emitter at index (400 emitters), or 0 for an index out of range. */
static inline SefEmitter *sefEmitterAt(int index) {
    if ((unsigned int)index < SEF_EMITTER_COUNT) {
        return &x3_gSefEffectTable.emitters[index];
    }
    return 0;
}

/* The emitter's scene bit (bit 0 of endFlags, bit 0x10000 of the doubleword at +0x58): the emitter draws in the effect
 * scene pass. */
static inline int sefEmitterInEffectScene(const SefEmitter *emitter) {
    return (emitter->endFlags & SEF_EMITTER_TEXTURE_FLAG) != 0;
}

/* Counts one emitter in the counter of its pass (the two override words of the table). */
static inline void sefCountEmitter(const SefEmitter *emitter) {
    if (sefEmitterInEffectScene(emitter)) {
        x3_gSefEffectTable.draw3DOverride++;
    } else {
        x3_gSefEffectTable.draw2DOverride[0]++;
    }
}

/* Bits 2 and 3 of the third word of the studio block: the studio mode, not 0 in the effect viewer. */
static inline int sefStudioMode(void) {
    return (int)((x3_gSbStudioBlock[2] >> 2) & 3);
}

/*
 * Steps one effect group by one frame: its emitters emit (sefEffectPoolAddNode), their emissions age by the scaled
 * step and are then updated or freed. Emitters that are out of time are released (sefEffectPoolRelease). A frozen
 * group only counts its live emitters, and a group whose emitters are all gone is released (sefEffectInstanceRelease).
 */
void x3_sefEffectGroupStep(SefEffectGroup *group) {
    int i;
    int activeLeft;
    float timeSeconds;
    SefEmitter *emitter;
    SefEmission *emission;
    SefEmission *previous;
    int period;
    float delta;

    if (group == 0) {
        return;
    }
    if (group->flags & SEF_GROUP_FROZEN) {
        int remaining = group->liveEmitters;
        int j;

        for (j = 0; j < SEF_GROUP_EMITTER_COUNT && remaining > 0; j++) {
            SefEmitter *counted = sefEmitterAt(group->emitters[j]);

            if (counted != 0) {
                remaining--;
                if (group->flags & SEF_GROUP_VISIBLE) {
                    sefCountEmitter(counted);
                }
            }
        }
        return;
    }
    activeLeft = group->liveEmitters;
    timeSeconds = (float)group->time / 1000.0f;
    x3_sefKeyframeStepBlock.frameStep = (float)(int)((x3_xglStudioGetCamera2(0)->defaultScale *
                                                          ((float)x3_sefKeyframeStepBlock.stepThousandths / 1000.0f) +
                                                      0.0001f) *
                                                     1000.0f) /
                                        1000.0f;
    x3_sefKeyframeStepBlock.recordStep = x3_sefKeyframeStepBlock.frameStep * group->speed;
    x3_sefFillRequestKeyBlock(group->sourceActor, group->targetActor, 0, 0, 0, 0);
    for (i = 0; i < SEF_GROUP_EMITTER_COUNT && activeLeft > 0; i++) {
        emitter = sefEmitterAt(group->emitters[i]);
        if (emitter == 0) {
            continue;
        }
        activeLeft--;
        if (emitter->frameEnd <= timeSeconds && emitter->frameEnd != 0x2000 && emitter->head == 0) {
            x3_sefEffectPoolRelease(group->emitters[i]);
            group->emitters[i] = -1;
            if (--group->liveEmitters < 0) {
                group->liveEmitters = 0;
                break;
            }
            continue;
        }
        if (group->flags & SEF_GROUP_VISIBLE) {
            sefCountEmitter(emitter);
        }
        if (emitter->frameStart <= timeSeconds && (timeSeconds < emitter->frameEnd || emitter->frameEnd == 0x2000)) {
            period = emitter->framePeriod;
            if (period == -1) {
                if (timeSeconds == emitter->frameStart) {
                    x3_sefEffectPoolAddNode(emitter);
                } else if (emitter->head == 0) {
                    x3_sefEffectPoolRelease(group->emitters[i]);
                    group->emitters[i] = period;
                    if (--group->liveEmitters < 0) {
                        group->liveEmitters = 0;
                        break;
                    }
                    continue;
                }
            } else if (sefStudioMode() != 0) {
                /* negPeriod holds the time of the last emission (minus the period before the first). */
                if (period <= timeSeconds - emitter->negPeriod) {
                    x3_sefEffectPoolAddNode(emitter);
                    emitter->negPeriod = timeSeconds;
                }
            } else {
                if (emitter->negPeriod < 0.0f) {
                    delta = timeSeconds - emitter->frameStart;
                    if (delta == 0.0f) {
                        delta = period;
                    }
                } else {
                    delta = timeSeconds - emitter->negPeriod;
                }
                while (emitter->framePeriod <= delta) {
                    x3_sefEffectPoolAddNode(emitter);
                    emitter->negPeriod = timeSeconds;
                    delta -= emitter->framePeriod;
                }
            }
        }
        emission = emitter->head;
        previous = 0;
        while (emission != 0) {
            /* +0x40 of an emission is its life left, set from the emitter's keyScale. */
            emission->scale -= x3_sefKeyframeStepBlock.recordStep;
            if (emission->scale < 0.0f) {
                if (sefStudioMode() != 0) {
                    x3_sefEffectNodeRelease(emission);
                    if (previous != 0) {
                        previous->next = 0;
                    } else {
                        emitter->head = 0;
                    }
                    break;
                } else {
                    SefEmission *dead = emission;

                    if (previous != 0) {
                        previous->next = emission->next;
                    } else {
                        emitter->head = emission->next;
                    }
                    emission = emission->next;
                    x3_sefEffectNodeRelease(dead);
                }
            } else {
                if (emission->keyCount != 0) {
                    x3_sefUpdateCurveObject(emission);
                    if (emission->cursors[SEF_TRACK_ROTATION] >= 0) {
                        x3_sefAdvanceKeyframeTrack(emission);
                    }
                    if (emission->cursors[SEF_TRACK_COLOUR] >= 0) {
                        x3_sefAdvanceVectorKeyframeTrack(emission);
                    }
                    if (emission->cursors[SEF_TRACK_SCALE] >= 0) {
                        x3_sefAdvanceShiftedKeyframeTrack(emission);
                    }
                } else {
                    x3_sefTakeKeys(emission);
                }
                previous = emission;
                emission = previous->next;
            }
        }
    }
    if (group->liveEmitters <= 0) {
        x3_sefEffectInstanceRelease(group);
        return;
    }
    group->time += (int)((x3_sefKeyframeStepBlock.recordStep + 0.0001f) * 1000.0f);
}

/* The group at index when it is in use (index below 40), otherwise 0. */
static inline SefEffectGroup *sefGroupAt(unsigned int index) {
    if (index < SEF_GROUP_COUNT && x3_gSefEffectTable.groups[index].liveEmitters != 0) {
        return &x3_gSefEffectTable.groups[index];
    }
    return 0;
}

/*
 * Steps the groups in use once: at most groupsInUse of the 40 groups are stepped through sefEffectGroupStep. The two
 * pass counters are cleared first.
 */
void x3_sefUpdateAllEffectGroups(void) {
    int remaining;
    int i;

    x3_gSefEffectTable.draw3DOverride = 0;
    x3_gSefEffectTable.draw2DOverride[0] = 0;
    remaining = x3_gSefEffectTable.groupsInUse;
    for (i = 0; i < SEF_GROUP_COUNT && remaining > 0; i++) {
        SefEffectGroup *group = sefGroupAt(i);

        if (group != 0) {
            remaining--;
            x3_sefEffectGroupStep(group);
        }
    }
}

/* The group in use with this key, when groups are in use, otherwise 0. */
SefEffectGroup *x3_sefFindEffectById(int entryKey) {
    int i;

    if (x3_gSefEffectTable.groupsInUse != 0) {
        for (i = 0; i < SEF_GROUP_COUNT; i++) {
            if (x3_gSefEffectTable.groups[i].key == entryKey && x3_gSefEffectTable.groups[i].liveEmitters != 0) {
                return &x3_gSefEffectTable.groups[i];
            }
        }
    }
    return 0;
}

/*
 * Lists the emitters of the group with this key into requests from index count on, when the group's flags read 0x900
 * under mask 0xD00 (visible, sorted when drawn second): every emitter with an emission. Returns the new count.
 */
int x3_sefWriteEffectRequests(int id, SefEffectRequest *requests, int count) {
    SefEffectGroup *group = x3_sefFindEffectById(id);
    int i;

    if (group != 0 && (group->flags & 0xD00) == 0x900) {
        for (i = 0; i < SEF_GROUP_EMITTER_COUNT; i++) {
            SefEmitter *emitter = sefEmitterAt(group->emitters[i]);

            if (emitter != 0 && emitter->head != 0) {
                requests[count].slot = group->emitters[i];
                requests[count].kind = emitter->kind;
                requests[count].on = 1;
                count++;
            }
        }
    }
    return count;
}

/* One entry of the visible list of the effect draw (svVisibleSlots of sv_get_image_item.c): the index, the kind (2
 * for a group) and the clip depth. */
typedef struct SefVisibleHit {
    short index;
    short kind;
    float depth;
} SefVisibleHit;

extern SefVisibleHit x3_svVisibleSlots[];
extern int x3_svVisibleEntryCount;

/* The transform record at index (below 40) while it is claimed (the w of its position is not 0), otherwise 0. */
SefEffectTransform *x3_sefGetEffectTransform(unsigned int index) {
    if (index < SEF_GROUP_COUNT && x3_gSefEffectTransforms[index].position.w != 0.0f) {
        return &x3_gSefEffectTransforms[index];
    }
    return 0;
}

/*
 * Appends one hit per visible group in use whose transform record is claimed: the hit gets the group index and the
 * clip depth of the transform's position. The count goes on from svVisibleEntryCount.
 */
void x3_sefAppendVisibleEffectHits(void) {
    AlignedVector4 clipPoint;
    SefEffectGroup *group;
    SefEffectTransform *transform;
    int hitCount;
    int i;
    SefVisibleHit *nextHit;

    if (x3_gSefEffectTable.groupsInUse != 0) {
        hitCount = x3_svVisibleEntryCount;
        nextHit = &x3_svVisibleSlots[hitCount];
        for (i = 0; i < SEF_GROUP_COUNT; i++) {
            group = sefGroupAt(i);
            if (group != 0 && group->liveEmitters != 0 && (group->flags & SEF_GROUP_VISIBLE) != 0) {
                transform = x3_sefGetEffectTransform(group->transform);
                if (transform != 0) {
                    hitCount++;
                    x3_sefTransformClipPoint(&clipPoint, &transform->position);
                    nextHit->index = i;
                    nextHit->kind = 2;
                    nextHit->depth = clipPoint.z;
                    nextHit++;
                }
            }
        }
        x3_svVisibleEntryCount = hitCount;
    }
}

/* The group at index (below 40) when it is in use, otherwise 0. The release loops of the effect system walk the groups
 * through it. */
SefEffectGroup *x3_sefGetActorSlot(int index) {
    return sefGroupAt((unsigned int)index);
}

/* ---- The line drawing ---- */

/* The TEST_1 word of the line quads: alpha test GREATER than 0 with the depth test GEQUAL. */
#define SEF_RIBBON_TEST 0x5000DULL
/* CLAMP_1 of the line quads: clamped in s and t when the emitter's texture byte is set, repeated otherwise. */
#define SEF_RIBBON_CLAMP_CLAMPED 5
#define SEF_RIBBON_CLAMP_REPEAT 0
/* The half width and height of a quad per unit of the emitter's texture size bytes. */
#define SEF_RIBBON_HALF_SIZE_UNIT 0.005f
/* The particle records of the ring. */
#define SEF_RIBBON_KEY_RING SEF_PARTICLE_KEY_COUNT

/*
 * What the effect program kept while it drew the quads of one emitter: the state, the half size of a quad, the world
 * to clip matrix of the camera, the offset and scale of the emitter's transform, and per emission the size factor,
 * the texture offset, the position offset, the colour and the orientation of the quads.
 */
typedef struct SefRibbonDraw {
    ZrState state;
    float stScale[2];
    int perKeyMatrix;       /* VU1 0x006 x: every key carries its matrix */
    float half[2];          /* 0x007: half width and half height */
    const float (*clip)[4]; /* 0x008: the camera's world to clip matrix */
    AlignedVector4 offset;  /* 0x00E: added to every centre, zero without a transform */
    AlignedVector4 scale;   /* 0x00F: x, y, z scale the position, w the quad size, ones without a transform */
    float sizeFactor;       /* 0x011 x */
    float texU;             /* 0x011 y */
    float texV;             /* 0x011 z */
    AlignedVector4 node;    /* 0x012: the emission's position */
    int rgba[4];            /* 0x013: the colour of every quad */
    Matrix4 roll;           /* 0x014: orientation of the quads when the keys carry none */
} SefRibbonDraw;

/* The draw block of an emitter (sefBuildDrawPacket): the state words (the emitter's texture word, the clamp of its
 * texture byte, the blend of its colour track's header) and the view of the program. Returns 0 when the texture word
 * names no picture, which leaves the emitter undrawn. */
static int sefBuildDrawPacket(SefRibbonDraw *draw, const SefEmitter *emitter, const SefEffectTransform *transform,
                              int perKeyMatrix) {
    struct XglCamera *camera = x3_xglStudioGetActiveCamera();
    int blend = SEF_KEY_HEADER(emitter->fifthTrack, -1);
    u64 alpha;

    if ((unsigned int)blend >= 4) {
        /* B29: the colour track names a blend past the four of sdvAlphaBlendTable, and the original read
         * the word after the table. The port blends as entry 0. */
        blend = 0;
    }
    alpha = x3_sdvAlphaBlendTable[blend];
    if (!x3_effect_state(&draw->state, emitter->tex0, SEF_RIBBON_TEST, alpha,
                         emitter->textureByte != 0 ? SEF_RIBBON_CLAMP_CLAMPED : SEF_RIBBON_CLAMP_REPEAT,
                         draw->stScale)) {
        return 0;
    }
    draw->perKeyMatrix = perKeyMatrix;
    draw->half[0] = emitter->textureWidth * SEF_RIBBON_HALF_SIZE_UNIT;
    draw->half[1] = emitter->textureHeight * SEF_RIBBON_HALF_SIZE_UNIT;
    draw->clip = (const float (*)[4])camera->volume[0].viewMatrix;
    if (transform != 0) {
        draw->offset = transform->position;
        draw->scale.x = transform->scale.x;
        draw->scale.y = transform->scale.y;
        draw->scale.z = transform->scale.z;
        draw->scale.w = (transform->scale.x + transform->scale.y + transform->scale.z) / 3.0f;
    } else {
        draw->offset = zgs_vec_make(0.0f, 0.0f, 0.0f, 0.0f);
        draw->scale = zgs_vec_make(1.0f, 1.0f, 1.0f, 1.0f);
    }
    return 1;
}

/* The orientation of the quads rolled by angle (radians) about the view axis: the identity rotated about z, times the
 * camera's matrix (sefCameraMatrix). */
static void sefRibbonRollMatrix(Matrix4 out, float angle) {
    x3_vu0SetCurrentIdentity();
    x3_vu0RotateCurrentZ(angle);
    x3_vu0CurMatrixMulRight((Vector4 *)(void *)x3_sefCameraMatrix[0]);
    memcpy(out, x3_vu0CurrentMatrix, sizeof(Matrix4));
}

/* A point through the rows 0 to 2 of matrix (no translation), all four lanes as the original's multiply gave them. */
static void sefRibbonRotatePoint(AlignedVector4 *point, const float (*matrix)[4]) {
    float in[3] = {point->x, point->y, point->z};
    float out[4];
    int lane;

    for (lane = 0; lane < 4; lane++) {
        out[lane] = matrix[0][lane] * in[0];
        out[lane] = out[lane] + matrix[1][lane] * in[1];
        out[lane] = out[lane] + matrix[2][lane] * in[2];
    }
    point->x = out[0];
    point->y = out[1];
    point->z = out[2];
    point->w = out[3];
}

/* A homogeneous clip-space ribbon corner with its texture coordinates, for near-plane clipping. */
typedef struct SefRibbonClipVertex {
    float clip[4];
    float uv[2];
} SefRibbonClipVertex;

/* Whether all four lanes of a clip-space point are finite (rejects NaN and infinity). */
static int sefRibbonClipFinite(const float point[4]) {
    return (point[0] - point[0] == 0.0f) && (point[1] - point[1] == 0.0f) && (point[2] - point[2] == 0.0f) &&
           (point[3] - point[3] == 0.0f);
}

/* Linearly interpolates an edge from inside (dIn > 0) to outside (dOut < 0) onto the near clip
 * plane (clip.z + clip.w == 0, where clip.z / clip.w == -1 maps to reversed-Z 0xFFFFFF). */
static void sefRibbonClipLerpNear(SefRibbonClipVertex *out, const SefRibbonClipVertex *inVert,
                                  const SefRibbonClipVertex *outVert, float dIn, float dOut) {
    float t = zgs_console_div(dIn, dIn - dOut);

    if (t < 0.0f) {
        t = 0.0f;
    } else if (t > 1.0f) {
        t = 1.0f;
    }
    out->clip[0] = inVert->clip[0] + (outVert->clip[0] - inVert->clip[0]) * t;
    out->clip[1] = inVert->clip[1] + (outVert->clip[1] - inVert->clip[1]) * t;
    out->clip[3] = inVert->clip[3] + (outVert->clip[3] - inVert->clip[3]) * t;
    out->clip[2] = -out->clip[3];
    out->uv[0] = inVert->uv[0] + (outVert->uv[0] - inVert->uv[0]) * t;
    out->uv[1] = inVert->uv[1] + (outVert->uv[1] - inVert->uv[1]) * t;
}

/* Clips a strip-ordered quad (perimeter 0, 1, 3, 2) against the homogeneous near plane
 * clip.z + clip.w >= 0. Returns the clipped polygon vertex count (0, or 3..6). */
static int sefRibbonClipQuadNear(SefRibbonClipVertex out[6], const float clip[4][4], const float uv[4][2]) {
    static const int perimeter[4] = {0, 1, 3, 2};
    SefRibbonClipVertex in[4];
    int outCount = 0;
    int i;

    for (i = 0; i < 4; i++) {
        int idx = perimeter[i];

        memcpy(in[i].clip, clip[idx], sizeof(in[i].clip));
        in[i].uv[0] = uv[idx][0];
        in[i].uv[1] = uv[idx][1];
    }
    for (i = 0; i < 4; i++) {
        int next = (i + 1) & 3;
        float d0 = in[i].clip[2] + in[i].clip[3];
        float d1 = in[next].clip[2] + in[next].clip[3];

        if (d0 >= 0.0f) {
            out[outCount++] = in[i];
            if (d0 > 0.0f && d1 < 0.0f) {
                sefRibbonClipLerpNear(&out[outCount++], &in[i], &in[next], d0, d1);
            }
        } else if (d1 > 0.0f) {
            sefRibbonClipLerpNear(&out[outCount++], &in[next], &in[i], d1, d0);
        }
    }
    return outCount;
}

/* Minimum clip w accepted for perspective division and maximum GS screen coordinate accepted before
 * x3_effect_vertex's independent +-1e6 clamp would bend edges across the screen. */
#define SEF_RIBBON_NEAR_MIN_W 1.0e-4f
#define SEF_RIBBON_SCREEN_MAX 65536.0f

/* Whether a projected quad has finite, bounded screen coordinates and overlaps the visible frame. */
static int sefRibbonProjectedVisible(const float (*divided)[3], int count) {
    const float *scale = x3_effect_view_scale();
    const float *offset = x3_effect_view_offset();
    int frameWidth = x3_gRenderStateBlock.frame_width > 0 ? x3_gRenderStateBlock.frame_width : 512;
    int frameHeight = x3_gRenderStateBlock.frame_height > 0 ? x3_gRenderStateBlock.frame_height : 448;
    float left = 2048.0f - (float)(frameWidth / 2);
    float right = left + (float)frameWidth;
    float top = 2048.0f - (float)(frameHeight / 2);
    float bottom = top + (float)frameHeight;
    int allLeft = 1;
    int allRight = 1;
    int allTop = 1;
    int allBottom = 1;
    int i;

    for (i = 0; i < count; i++) {
        float sx = divided[i][0] * scale[0] + offset[0];
        float sy = divided[i][1] * scale[1] + offset[1];

        if (!(sx >= -SEF_RIBBON_SCREEN_MAX && sx <= SEF_RIBBON_SCREEN_MAX && sy >= -SEF_RIBBON_SCREEN_MAX &&
              sy <= SEF_RIBBON_SCREEN_MAX)) {
            return 0;
        }
        if (sx >= left) {
            allLeft = 0;
        }
        if (sx <= right) {
            allRight = 0;
        }
        if (sy >= top) {
            allTop = 0;
        }
        if (sy <= bottom) {
            allBottom = 0;
        }
    }
    return !(allLeft || allRight || allTop || allBottom);
}

/* Projects a validated clip-space corner (w > 0) to a 2D interface vertex and stores its divided
 * NDC coordinates into dividedOut. */
static void sefRibbonProject(Zr2dVertex *out, float dividedOut[3], const SefRibbonDraw *draw, const float point[4],
                             float s, float t) {
    float q;

    q = zgs_console_div(1.0f, point[3]);
    dividedOut[0] = point[0] * q;
    dividedOut[1] = point[1] * q;
    dividedOut[2] = point[2] * q;
    x3_effect_vertex(out, dividedOut, s * draw->stScale[0], t * draw->stScale[1], q, x3_effect_rgba(draw->rgba));
}

/*
 * One quad of a key, as the effect program built it: the key's point plus the emission's position, times the
 * transform's scale, plus its offset, is the centre. The key's width times the size factor, times lane w of the scale,
 * sizes the first two axes of the orientation, and the four corners lie at plus and minus the half width and height
 * along them. The texture offset plus 0 or 1 is the texture position of a corner. Quads straddling the near plane are
 * clipped in homogeneous clip space before dividing by w so depth stays exact.
 */
static void sefRibbonDrawKey(const SefRibbonDraw *draw, const float (*axes)[4], const AlignedVector4 *point,
                             float width) {
    static const float cornerSign[4][2] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {-1.0f, 1.0f}, {1.0f, 1.0f}};
    float clip[4][4];
    float uv[4][2];
    float centre[3];
    float axis[2][3];
    float size;
    int inNear = 0;
    int allFar = 1;
    int corner;
    int lane;

    size = width * draw->sizeFactor;
    for (lane = 0; lane < 3; lane++) {
        float position = (&point->x)[lane] + (&draw->node.x)[lane];

        centre[lane] = position * (&draw->scale.x)[lane] + (&draw->offset.x)[lane];
        axis[0][lane] = axes[0][lane] * size * draw->scale.w;
        axis[1][lane] = axes[1][lane] * size * draw->scale.w;
    }
    for (corner = 0; corner < 4; corner++) {
        float position[3];

        for (lane = 0; lane < 3; lane++) {
            position[lane] = centre[lane] + axis[0][lane] * (cornerSign[corner][0] * draw->half[0]);
            position[lane] = position[lane] + axis[1][lane] * (cornerSign[corner][1] * draw->half[1]);
        }
        for (lane = 0; lane < 4; lane++) {
            clip[corner][lane] = position[0] * draw->clip[0][lane] + position[1] * draw->clip[1][lane];
            clip[corner][lane] = clip[corner][lane] + position[2] * draw->clip[2][lane];
            clip[corner][lane] = clip[corner][lane] + draw->clip[3][lane];
        }
        if (!sefRibbonClipFinite(clip[corner])) {
            return;
        }
        uv[corner][0] = draw->texU + (cornerSign[corner][0] + 1.0f) * 0.5f;
        uv[corner][1] = draw->texV + (cornerSign[corner][1] + 1.0f) * 0.5f;
        if (clip[corner][3] > SEF_RIBBON_NEAR_MIN_W && clip[corner][2] + clip[corner][3] >= 0.0f) {
            inNear++;
        }
        if (!(clip[corner][2] > clip[corner][3])) {
            allFar = 0;
        }
    }
    if (inNear == 0 || allFar) {
        return;
    }
    if (inNear < 4) {
        SefRibbonClipVertex clipped[6];
        float clippedDivided[6][3];
        Zr2dVertex fan[6];
        int clipCount = sefRibbonClipQuadNear(clipped, clip, uv);
        int clippedAllFar = 1;
        int i;

        if (clipCount < 3) {
            return;
        }
        for (i = 0; i < clipCount; i++) {
            if (!sefRibbonClipFinite(clipped[i].clip) || !(clipped[i].clip[3] > SEF_RIBBON_NEAR_MIN_W)) {
                return;
            }
            if (!(clipped[i].clip[2] > clipped[i].clip[3])) {
                clippedAllFar = 0;
            }
            sefRibbonProject(&fan[i], clippedDivided[i], draw, clipped[i].clip, clipped[i].uv[0], clipped[i].uv[1]);
        }
        if (clippedAllFar || !sefRibbonProjectedVisible(clippedDivided, clipCount)) {
            return;
        }
        x3_effect_draw(&draw->state, X3_EFFECT_FAN, fan, clipCount);
        return;
    }
    {
        float divided[4][3];
        Zr2dVertex quad[4];

        for (corner = 0; corner < 4; corner++) {
            sefRibbonProject(&quad[corner], divided[corner], draw, clip[corner], uv[corner][0], uv[corner][1]);
        }
        if (!sefRibbonProjectedVisible(divided, 4)) {
            return;
        }
        x3_effect_draw(&draw->state, X3_EFFECT_STRIP, quad, 4);
    }
}

/* The battle matrix of the request (kind 256) when the request has a source, otherwise 0. */
static const float (*sefRibbonBattleMatrix(void))[4] {
    SefLinkedContext *request = x3_sefGetRequestKeys();

    return request->source != 0 ? (const float (*)[4])request->kind256Matrix : 0;
}

/*
 * Draws the emitter at emitterIndex: binds the image list of its group, then draws one quad per particle record of
 * every emission with records, with the emission's angle, size factor, colour and texture offset.
 * lastResourceType holds the image list last bound and is updated when another one is bound.
 */
void x3_sefRibbonDraw(unsigned int emitterIndex, int *lastResourceType) {
    SefRibbonDraw draw;
    Matrix localMatrix;
    Matrix4 keyMatrix;
    AlignedVector4 point;
    AlignedVector4 scratchVec;
    float rollAngle = 0.0f;
    float sizeFactor = 0.0f;
    SefEffectTransform *transform;
    const float (*pointMatrix)[4];
    int perKeyAngles;
    int slot;
    int k;
    int keyIndex;
    int curveKind;
    SefEmitter *emitter;
    SefEffectGroup *group;
    SefEmission *headNode;
    SefEmission *node;
    float age;
    float lifeFraction;
    float dropOffset;
    float texU;
    float texV;

    emitter = sefEmitterAt((int)emitterIndex);
    if (emitter == 0) {
        return;
    }
    headNode = emitter->head;
    if (headNode == 0) {
        return;
    }
    if (x3_svEffectSceneFlag) {
        if (!sefEmitterInEffectScene(emitter)) {
            return;
        }
    } else if (sefEmitterInEffectScene(emitter)) {
        return;
    }
    group = sefGroupAt((unsigned int)emitter->group);
    if (group == 0) {
        /* B29: an emitter with emissions belongs to a group no longer in use, and the original read the
         * group through a null pointer. The port does not draw it. */
        return;
    }
    slot = group->transform;
    transform = x3_sefGetEffectTransform((unsigned int)slot);
    perKeyAngles = 1;
    if (((const float *)(const void *)emitter->rotationTrack)[-1] == 0.0f) {
        perKeyAngles = 0;
    }
    pointMatrix = 0;
    node = headNode;
    /* The original sent the state before it bound the image list, but the program drew the quads after the list's
     * upload, so the texture word reads the pictures of the list bound here. */
    if (lastResourceType && group->mapper && group->mapper != *lastResourceType &&
        x3_svResourceTypeLists[group->mapper].userCount > 0) {
        x3_svLoadImageList(&x3_svResourceTypeLists[group->mapper]);
        x3_svRefMapperPacket();
        *lastResourceType = group->mapper;
    }
    if (!sefBuildDrawPacket(&draw, emitter, transform, perKeyAngles)) {
        return;
    }
    curveKind = sefCurveKind(emitter);
    if (curveKind == 256) {
        pointMatrix = sefRibbonBattleMatrix();
    }
    if (headNode->cursors[SEF_TRACK_ROTATION] == -1) {
        rollAngle = sefRotationKeys(emitter)[0].value / 180.0f * 3.14159265f;
    }
    if (headNode->cursors[SEF_TRACK_SCALE] == -1) {
        sizeFactor = sefScaleKeys(emitter)[0].value;
    }
    for (; node != 0; node = node->next) {
        if (node->keyCount == 0) {
            continue;
        }
        age = emitter->keyScale - node->scale;
        lifeFraction = zgs_console_div(age, emitter->keyScale);
        /* The fade of the position curve (the float in front of its kind) drops the points with age. */
        dropOffset = age * ((age - 1.0f) * ((const float *)(const void *)emitter->keys)[-2]) * 0.5f;
        if (lifeFraction < 0.0f) {
            lifeFraction = 0.0f;
        } else if (lifeFraction > 1.0f) {
            lifeFraction = 1.0f;
        }
        if (node->cursors[SEF_TRACK_COLOUR] >= 0) {
            x3_sefEvalVectorKeyframeInts(draw.rgba, node);
        } else {
            const float *first = sefColourKeys(emitter)[0].value;

            for (k = 0; k < 4; k++) {
                draw.rgba[k] = sefFloatToInt(first[k]);
            }
        }
        if (transform == 0) {
            /* B29: the group has no claimed transform, and the original read the colour of the
             * transform through a null pointer. The port keeps the colour unscaled. */
        } else if (transform->colour.x != 1.0f || transform->colour.y != 1.0f || transform->colour.z != 1.0f ||
                   transform->colour.w != 1.0f) {
            draw.rgba[0] *= transform->colour.x;
            draw.rgba[1] *= transform->colour.y;
            draw.rgba[2] *= transform->colour.z;
            draw.rgba[3] *= transform->colour.w;
        }
        if (node->cursors[SEF_TRACK_ROTATION] >= 0) {
            x3_sefEvalKeyframeTrack(&rollAngle, node);
            rollAngle = rollAngle / 180.0f * 3.14159265f;
        }
        if (node->cursors[SEF_TRACK_SCALE] >= 0) {
            x3_sefEvalShiftedKeyframeTrack(&sizeFactor, node);
        }
        if (curveKind == 59 || curveKind == 60) {
            x3_vu0QuatToMatrix(&localMatrix, &node->rotation);
            QuadwordCopy(&localMatrix.vectors[3], &node->translation);
            pointMatrix = (const float (*)[4])localMatrix.rows;
        }
        keyIndex = node->firstKey;
        texU = age * emitter->textureParamA;
        texV = age * emitter->textureParamB;
        texU -= (int)texU;
        texV -= (int)texV;
        if (texU < 0.0f) {
            texU += 1.0f;
        }
        draw.sizeFactor = sizeFactor;
        draw.texU = texU;
        draw.texV = texV;
        draw.node = *SEF_EMISSION_OUTPUT(node);
        if (!perKeyAngles) {
            sefRibbonRollMatrix(draw.roll, rollAngle);
        }
        for (k = 0; k < node->keyCount; k++) {
            SefParticleKey *key = &x3_gSefEffectTable.keys[keyIndex];
            const float (*axes)[4] = (const float (*)[4])draw.roll;

            if (perKeyAngles) {
                sefRibbonRollMatrix(keyMatrix, rollAngle + key->rot);
                axes = (const float (*)[4])keyMatrix;
            }
            if (emitter->colourCurve != 0) {
                QuadwordCopy(&scratchVec, &key->colour);
                scratchVec.y -= dropOffset;
                x3_MMathLerpKeyPoint(&point, &key->position, &scratchVec, lifeFraction);
            } else {
                QuadwordCopy(&point, &key->position);
                point.y -= dropOffset;
            }
            if (pointMatrix) {
                sefRibbonRotatePoint(&point, pointMatrix);
            }
            sefRibbonDrawKey(&draw, axes, &point, key->sc);
            keyIndex = (keyIndex + 1) % SEF_RIBBON_KEY_RING;
        }
    }
}

/* One emitter of a sorted group draw: its index and its kind, the sort key. */
typedef struct SefRibbonSortKey {
    int id;
    int key;
} SefRibbonSortKey;

/* Draws the emitters of group groupIndex: in slot order when its order bits are 0, otherwise sorted by emitter kind
 * (an insertion sort of the emitters with emissions) when the order is 0x400, or 0x800 with drawMode 0. */
void x3_sefDrawEffectGroup(int groupIndex, int *lastResourceType, int drawMode) {
    int i;
    int j;
    int count;
    int sortIndex;
    SefEffectGroup *group;
    /* The original kept the list in the scratchpad: 32 emitters and the one being placed. */
    SefRibbonSortKey sortList[SEF_GROUP_EMITTER_COUNT + 1];
    SefRibbonSortKey *sortTail;

    group = sefGroupAt((unsigned int)groupIndex);
    if (group == 0) {
        return;
    }
    if ((group->flags & SEF_GROUP_ORDER_MASK) == 0) {
        for (i = 0; i < SEF_GROUP_EMITTER_COUNT; i++) {
            x3_sefRibbonDraw((unsigned int)group->emitters[i], lastResourceType);
        }
    } else if ((group->flags & SEF_GROUP_ORDER_MASK) == SEF_GROUP_ORDER_SORT ||
               ((group->flags & SEF_GROUP_ORDER_MASK) == SEF_GROUP_ORDER_SORT_DRAW0 && drawMode == 0)) {
        count = 0;
        for (i = 0; i < SEF_GROUP_EMITTER_COUNT; i++) {
            SefEmitter *emitter = sefEmitterAt(group->emitters[i]);

            if (emitter != 0 && emitter->head != 0) {
                sortList[count].id = group->emitters[i];
                sortList[count].key = emitter->kind;
                count++;
            }
        }
        sortTail = &sortList[count];
        for (sortIndex = 1; sortIndex < count; sortIndex++) {
            *sortTail = sortList[sortIndex];
            for (j = sortIndex; j > 0 && sortList[j - 1].key > sortTail->key; j--) {
                sortList[j] = sortList[j - 1];
            }
            sortList[j] = *sortTail;
        }
        for (i = 0; i < count; i++) {
            x3_sefRibbonDraw((unsigned int)sortList[i].id, lastResourceType);
        }
    }
}

/* Draws the groups in use that are visible and whose image list is key. The image list bound last is kept in key
 * itself, as in the original. */
void x3_sefDrawEffectsForKey(int key, int drawMode) {
    int i;

    for (i = 0; i < SEF_GROUP_COUNT; i++) {
        SefEffectGroup *group = sefGroupAt(i);

        if (group != 0 && (group->flags & SEF_GROUP_VISIBLE) != 0 && group->mapper == key) {
            x3_sefDrawEffectGroup(i, &key, drawMode);
        }
    }
}

/* Returns special record specialRecordIndex (below 32) of gSdvSpecialRecords, or 0. An sdv helper that lives in this
 * file. */
SdvSpecialRecord *x3_sdvGetSpecialRecord(unsigned int specialRecordIndex) {
    if (!(specialRecordIndex < 0x20U)) {
        return 0;
    }
    return &x3_gSdvSpecialRecords[specialRecordIndex];
}
