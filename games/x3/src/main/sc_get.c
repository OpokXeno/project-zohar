#include "common.h"
#include "shared.h"
#include <string.h>
#include "engine/zgs_vec.h"
#include "main/sc_get.h"
#include "main/rg_dispmodel.h"
#include "main/sefEffectRuntime.h"
#include "main/sv_get_image_item.h"
#include "main/soundCue.h"

#define SCRIPT_ADDRESS_NONE 0xFFFF /* absent table entry or address */

/* The scheduler entry the spawn returns, as far as this file reads it: the effect's height in the y of its vector at
 * +0x10 and its position at +0x40 (the layout of SefSchedulerEntry of sefEffectRuntime.c). */
typedef struct ScSpawnedEffect {
    unsigned char unmodeled_00[0x10];
    AlignedVector4 heightVector; /* +0x10: the y is the height */
    unsigned char unmodeled_20[0x20];
    AlignedVector4 position; /* +0x40 */
} ScSpawnedEffect;
_Static_assert(offsetof(ScSpawnedEffect, position) == 0x40, "scheduler entry position");

extern const s32 x3_scFootBoneAndCueTable[8];
extern s32 x3_scEffectSpawnCounter;
s32 x3_mapSoundAreaProbe(const Vector4 *position, f32 *distance);
s32 x3_wordTableGet(unsigned int wordIndex);

/* Footstep and ground effect update of one map unit (player, person or cast character): probes the ground under its
 * actor, then spawns the surface effect or plays a sound cue. The kind bits of the unit (1, 2, 4) and its flags (0x100,
 * 0x2000, 0x8000) pick the branch. */
void x3_scGroundEffectUpdate(RgDispModel *effectObject) {
    XenoActor *effectSource;
    SefSpawnRequest spawnRequest;
    AlignedVector4 actorPosition;
    AlignedVector4 spawnOffset;
    ScSpawnedEffect *spawnedEffect;
    f32 probeDistance;
    s32 probeResult;
    s32 spawnMode;
    s32 spawnCueId;
    s32 objectIndex;
    s32 stateFlags;
    spawnCueId = 0;
    spawnMode = -1;
    probeDistance = 0.0f;
    if (effectObject == 0) {
        return;
    }
    effectSource = effectObject->actor;
    stateFlags = effectObject->spawnKind;
    objectIndex = effectObject->unk_146;
    if (effectSource == 0) {
        return;
    }
    probeResult = x3_mapSoundAreaProbe((Vector4 *)&effectSource->position, &probeDistance);
    if (probeResult >= 77) {
        probeDistance = 0.0f;
    } else if (probeResult < 71) {
        probeDistance = 0.0f;
    }
    if (effectObject->modelFlags & 0x100) {
        if (stateFlags & 1) {
            x3_scEffectSpawnCounter = (x3_scEffectSpawnCounter + 1) & 3;
            if (x3_scEffectSpawnCounter == 0 && effectObject->block.player.inputMagnitude != 0.0f) {
                spawnCueId = x3_scFootBoneAndCueTable[1];
                goto spawnEffect;
            }
        } else if ((stateFlags & 2) == 0) {
            if ((stateFlags & 4) == 0) {
                goto spawnEffect;
            }
            if (effectSource->resetFlags & 0x20000) {
                spawnMode = 1;
            } else if (effectSource->resetFlags & 0x40000) {
                spawnMode = 0;
            }
            if (spawnMode != -1) {
                goto playCues;
            }
            return;
        }
    } else {
        if (effectSource->resetFlags & 0x20000) {
            spawnMode = 1;
        } else if (effectSource->resetFlags & 0x40000) {
            spawnMode = 0;
        }
        if (spawnMode == -1) {
            if (stateFlags & 1) {
                x3_footstepCommand(0, -2, probeResult, 0);
            }
            return;
        }
        spawnCueId = x3_scFootBoneAndCueTable[2 + spawnMode];
    spawnEffect:
        x3_sefRequestInitPlaced(&spawnRequest);
        spawnRequest.sourceActor = effectSource;
        spawnRequest.effectKey = 0;
        if ((spawnRequest.effectKey = x3_wordTableGet(probeResult)) != 0 &&
            x3_XenoActorMulVector(effectSource, spawnCueId, (Vector4 *)&actorPosition, 1) != 0) {
            spawnedEffect = (ScSpawnedEffect *)x3_sefSpawnEffectFromRequest(&spawnRequest);
            if (spawnedEffect != 0) {
                /* the light colours of the actor's light set (offsets 0x1B0 and 0x1C0 of the console's actor) and its
                 * ambient colour (0x210): (ambient * 1.8 + colour A + colour B) * 0.5 with w = 1
                 *   lq/sq through $8, then lqc2 vf1 / mfc1 $8 / qmtc2 $8, vf2 / vmulx.xyz vf1, vf1, vf2x / sqc2 vf1
                 *   for each scale, and lqc2 vf1 / lqc2 vf2 / vadd.xyz vf1, vf1, vf2 / sqc2 vf1 for each sum */
                Vector4 offset = zgs_vec_load(effectSource->light.ambient);
                offset = zgs_vec_scale_xyz(offset, 1.8f);
                offset = zgs_vec_add_xyz(offset, zgs_vec_load(effectSource->light.colors[0]));
                offset = zgs_vec_add_xyz(offset, zgs_vec_load(effectSource->light.colors[1]));
                offset = zgs_vec_scale_xyz(offset, 0.5f);
                zgs_vec_store(&spawnOffset, offset);
                spawnOffset.w = 1.0f;
                zgs_vec_store(&spawnedEffect->position, zgs_vec_load(&spawnOffset));
                if (probeDistance != 0.0f) {
                    spawnedEffect->heightVector.y = probeDistance - actorPosition.y;
                }
            }
        }
    }
playCues:
    if (effectObject->modelFlags & 0x100) {
        if (stateFlags & 1) {
            if ((effectObject->modelFlags & 0x2000) == 0) {
                if (effectObject->stateBits & 0x40000) {
                    x3_footstepCommand(0, 4, probeResult, 0);
                } else if (effectObject->stateBits & 0x80000) {
                    x3_footstepCommand(0, 5, probeResult, 0);
                } else {
                    x3_footstepCommand(0, -2, probeResult, 0);
                }
            }
        } else if (stateFlags & 2) {
            if (effectObject->stateBits & 0x40000) {
                x3_footstepCommand(objectIndex + 1, 4, probeResult, &effectSource->position);
            } else if (effectObject->stateBits & 0x80000) {
                x3_footstepCommand(objectIndex + 1, 5, probeResult, &effectSource->position);
            }
        } else if (stateFlags & 4) {
            if (objectIndex >= 0) {
                x3_footstepCommand(objectIndex + 1, 0, probeResult, &effectSource->position);
            }
        }
    } else {
        if ((effectObject->modelFlags & 0x2000) == 0) {
            if (effectObject->modelFlags & 0x8000) {
                spawnMode |= 2;
            }
            if (stateFlags & 1) {
                x3_footstepCommand(0, x3_scFootBoneAndCueTable[4 + spawnMode], probeResult, 0);
            } else if (stateFlags & 6) {
                if (objectIndex >= 0) {
                    x3_footstepCommand(objectIndex + 1, 0, probeResult, &effectSource->position);
                }
            }
        }
    }
}

/* Issues sound command -3 with zero arguments. */
void x3_scQueueDefaultRequest(void) {
    x3_footstepCommand(0, -3, 0, 0);
}

static s32 scCrossingSampleEnabled;

/* Sets bit 0 of scCrossingSampleEnabled, the switch of the water crossing sampling. */
void x3_scSampleEnableSet(void) {
    s32 *requestFlags = &scCrossingSampleEnabled;

    *requestFlags |= 1;
}

/* Clears bit 0 of scCrossingSampleEnabled, the switch of the water crossing sampling. */
void x3_scSampleEnableClear(void) {
    s32 *requestFlags = &scCrossingSampleEnabled;

    *requestFlags &= ~1;
}

extern s32 x3_scCrossingEffectMode;

typedef struct ScRangePoint {
    f32 x;
    f32 y;
    f32 z;
    f32 w;
} __attribute__((aligned(8))) ScRangePoint;

typedef struct ScCrossingRecord {
    ScRangePoint rangePoints[2]; /* +0x00: the y of both vectors is set to 10000.0f by scWaterCrossingReset */
    XenoActor *actor;            /* +0x20 */
} ScCrossingRecord;

static ScCrossingRecord gScWaterCrossingActors[18];

/* Clears the 18-entry table of water crossing records (gScWaterCrossingActors, one per actor), sets every range y to
 * 10000.0f, stores mode in scCrossingEffectMode and clears bit 0 of the request flags. */
void x3_scWaterCrossingTableReset(s32 mode) {
    s32 recordIndex;
    s32 rangeIndex;
    s32 *requestFlags;

    memset(gScWaterCrossingActors, 0, sizeof gScWaterCrossingActors);
    for (recordIndex = 0; recordIndex < 18; recordIndex++) {
        for (rangeIndex = 0; rangeIndex < 2; rangeIndex++) {
            gScWaterCrossingActors[recordIndex].rangePoints[rangeIndex].y = 10000.0f;
        }
    }
    x3_scCrossingEffectMode = mode;
    requestFlags = &scCrossingSampleEnabled;
    *requestFlags &= ~1;
}

/* Resets the range y values of the crossing record of actor to 10000.0f. */
void x3_scWaterCrossingReset(XenoActor *actor) {
    s32 recordIndex;
    s32 rangeIndex;

    for (recordIndex = 0; recordIndex < 18; recordIndex++) {
        if (actor == gScWaterCrossingActors[recordIndex].actor) {
            for (rangeIndex = 0; rangeIndex < 2; rangeIndex++) {
                gScWaterCrossingActors[recordIndex].rangePoints[rangeIndex].y = 10000.0f;
            }
            return;
        }
    }
}

/* Returns the crossing record of actor. Otherwise claims the last free record for it, or returns 0 when the table is
 * full. */
ScCrossingRecord *x3_scWaterCrossingRecordGet(XenoActor *actor) {
    s32 freeIndex;
    s32 recordIndex;

    freeIndex = -1;
    for (recordIndex = 0; recordIndex < 18; recordIndex++) {
        if (actor == gScWaterCrossingActors[recordIndex].actor) {
            return &gScWaterCrossingActors[recordIndex];
        }
        if (gScWaterCrossingActors[recordIndex].actor == 0) {
            freeIndex = recordIndex;
        }
    }
    if (freeIndex >= 0) {
        gScWaterCrossingActors[freeIndex].actor = actor;
        return &gScWaterCrossingActors[freeIndex];
    }
    return 0;
}

s32 x3_sefReadProbePoint(XenoActor *actor, s32 pose, AlignedVector4 *out, s32 useCameraView);
void x3_sefRequestInitAttached(SefSpawnRequest *request);

/* destination.xyz = left.xyz - right.xyz, destination.w is left.w.
 *   lqc2 vf1, left / lqc2 vf2, right / vsub.xyz vf1, vf1, vf2 / sqc2 vf1, destination */
static inline void scSubXYZ(AlignedVector4 *destination, AlignedVector4 *left, ScRangePoint *right) {
    zgs_vec_store(destination, zgs_vec_sub_xyz(zgs_vec_load(left), zgs_vec_load(right)));
}

/* Samples the two probe points of actor (bones 35 and 36) into its crossing record. In mode 0 or 3 a crossing of the
 * water surface (y = 0) spawns the splash of that mode (0x13601F or 0x136020). */
void x3_scWaterCrossingSample(XenoActor *actor) {
    SefSpawnRequest spawnRequest;
    AlignedVector4 targetPosition;
    AlignedVector4 rangeOffset;
    ScRangePoint *rangePoint;
    ScCrossingRecord *crossingRecord;
    s32 crossingFlags;
    s32 effectId;
    s32 rangeIndex;
    f32 horizontalDistance;
    f32 rangeY;
    if (actor != 0 && (scCrossingSampleEnabled & 1)) {
        switch (x3_scCrossingEffectMode) {
        case 0: effectId = 0x13601F; break;
        case 3: effectId = 0x136020; break;
        default: effectId = 0; break;
        }
        if (effectId != 0) {
            x3_sefRequestInitAttached(&spawnRequest);
            spawnRequest.sourceActor = actor;
            spawnRequest.effectKey = 0;
            crossingFlags = 0;
            crossingRecord = x3_scWaterCrossingRecordGet(actor);
            rangePoint = crossingRecord->rangePoints;
            for (rangeIndex = 0; rangeIndex < 2; rangePoint++, rangeIndex++) {
                spawnRequest.effectKey = effectId;
                if (x3_sefReadProbePoint(actor, x3_scFootBoneAndCueTable[rangeIndex], &targetPosition, 1) != 0) {
                    rangeY = 0.0f;
                    scSubXYZ(&rangeOffset, &targetPosition, rangePoint);
                    rangeOffset.y = rangeY;
                    horizontalDistance = __builtin_sqrtf(rangeOffset.x * rangeOffset.x + rangeOffset.z * rangeOffset.z);
                    rangeY = rangePoint->y;
                    if (rangeY != 10000.0f) {
                        if (x3_scCrossingEffectMode == 0) {
                            if ((targetPosition.y <= 0.0f && rangeY > 0.0f) ||
                                (targetPosition.y <= 0.0f && rangeY <= 0.0f && horizontalDistance > 0.5f)) {
                                crossingFlags |= 1;
                            }
                        }
                        if (x3_scCrossingEffectMode == 3) {
                            if ((targetPosition.y > 0.0f && rangeY <= 0.0f) ||
                                (targetPosition.y <= 0.0f && rangeY > 0.0f) ||
                                (targetPosition.y <= 0.0f && rangeY <= 0.0f && horizontalDistance > 0.5f)) {
                                crossingFlags |= 1;
                            }
                        }
                    }
                    zgs_vec_store(rangePoint, zgs_vec_load(&targetPosition));
                }
            }
            if (crossingFlags != 0) {
                x3_sefSpawnEffectFromRequest(&spawnRequest);
            }
        }
    }
}

struct SefEffectRecord;
s32 x3_sefRunEffectRecords(struct SefEffectRecord *effectRecord);

/* Advances the SEF step counter and then calls sefRunEffectRecords(0). */
void x3_sefAdvanceStepCounter(void) {
    x3_gSefExecSteps += 1;
    x3_sefRunEffectRecords(0);
}

/* Returns the address of the halfword offset at immediateTable[immediateIndex], relative to scriptBase. The absent
 * marker (SCRIPT_ADDRESS_NONE or -1) and a zero offset give 0. */
void *x3_scGetImmAdrImmIdx2(const void *scriptBase, unsigned short *immediateTable, int immediateIndex) {
    int halfwordOffset;
    void *address;

    halfwordOffset = immediateTable[immediateIndex];
    if (halfwordOffset == SCRIPT_ADDRESS_NONE || halfwordOffset == -1) {
        halfwordOffset = 0;
    }
    address = 0;
    if (halfwordOffset != 0) {
        address = (unsigned char *)scriptBase + halfwordOffset * 2;
    }
    return address;
}

/* Returns the immediate number stored at immediateTable[immediateIndex]. */
short x3_scGetImmNumIdx(short *immediateTable, int immediateIndex) {
    return immediateTable[immediateIndex];
}

s32 x3_svFindEffectMapperIndex(s32);
s32 x3_srsNormalizeEffectKey(s32);
SvTypeListEntry *x3_svFindEffectEntryByStem(int typeListIndex, int effectId, int *effectTypeKind);
s32 x3_srsGetEffectSlot(s32);

/* Reads one script u16 into DEST, the absent marker (0xFFFF or -1) reads as 0. The caller declares scriptWord. */
#define SC_READ_INDEX(DEST, SRC)                                                                                       \
    {                                                                                                                  \
        s32 entryIndex;                                                                                                \
        scriptWord = *(SRC);                                                                                           \
        entryIndex = scriptWord;                                                                                       \
        if (scriptWord == 0xffff || scriptWord == -1)                                                                  \
            entryIndex = 0;                                                                                            \
        DEST = entryIndex;                                                                                             \
    }

/* Looks up effect key effectKey and returns its script, or 0. Writes the resolved index to *outValue (0 when the kind
 * sets none). sefScriptKind gets the script kind, sefSpecListAddress gets the address of the spec list (a pointer, not
 * a flag) for kinds 0x40, 0x42 and 0x49, sefOwnerGroupDelay gets the delay between targets, in frames. The fourth
 * argument is the out pointer of svFindEffectEntryByStem (the decomp had named it an entry variant and passed a
 * number), it may be 0. */
ScScript *x3_scScriptLookup(s32 effectKey, s32 *outValue, s32 selector, s32 *entryKind) {
    s32 typeListIndex = x3_svFindEffectMapperIndex(effectKey);
    SvTypeListEntry *effectEntry;
    ScScript *script;
    s32 resultIndex;
    s32 scriptWord;
    *outValue = 0;
    x3_sefSpecListAddress = 0;
    x3_sefScriptKind = 0;
    if (typeListIndex < 0) {
        return 0;
    }
    effectEntry = x3_svFindEffectEntryByStem(typeListIndex, x3_srsNormalizeEffectKey(effectKey), entryKind);
    if (effectEntry != 0) {
        script = (ScScript *)effectEntry->data;
        if (script != 0) {
            resultIndex = 0;
            x3_sefScriptKind = script->scriptKind;
            if ((u16)(script->scriptKind - 0x3c) < 2) {
                SC_READ_INDEX(resultIndex, &script->scriptWords[0])
            } else if (script->scriptKind == 0x3e || script->scriptKind == 0x41) {
                s32 ownerGroupWord = (s16)script->scriptWords[0];
                if ((ownerGroupWord & 0x4000) == 0) {
                    x3_sefOwnerGroupDelay = ownerGroupWord & 0x3fff;
                } else {
                    x3_sefOwnerGroupDelay = ownerGroupWord;
                }
                SC_READ_INDEX(resultIndex, &script->scriptWords[selector + 1])
            } else if (script->scriptKind == 0x3f) {
                s32 slotIndex = x3_srsGetEffectSlot(effectKey);
                if (slotIndex >= 0 && slotIndex < (s16)script->scriptWords[0]) {
                    SC_READ_INDEX(resultIndex, &script->scriptWords[slotIndex + 1])
                }
            } else if (script->scriptKind == 0x49) {
                x3_sefSpecListAddress = &script->scriptWords[0];
                return script;
            } else if (script->scriptKind == 0x40) {
                SC_READ_INDEX(*outValue, &script->scriptWords[0])
                SC_READ_INDEX(resultIndex, &script->scriptWords[1])
                if (resultIndex != 0) {
                    x3_sefSpecListAddress = (const u8 *)script + resultIndex * 2;
                }
                return script;
            } else if (script->scriptKind == 0x42) {
                s32 ownerGroupWord = (s16)script->scriptWords[0];
                if ((ownerGroupWord & 0x4000) == 0) {
                    x3_sefOwnerGroupDelay = ownerGroupWord & 0x3fff;
                } else {
                    x3_sefOwnerGroupDelay = ownerGroupWord;
                }
                SC_READ_INDEX(*outValue, &script->scriptWords[selector + 1])
                SC_READ_INDEX(resultIndex, &script->scriptWords[3])
                if (resultIndex != 0) {
                    x3_sefSpecListAddress = (const u8 *)script + resultIndex * 2;
                }
                return script;
            }
            if (resultIndex == 0) {
                return 0;
            }
            *outValue = resultIndex;
            return script;
        }
    }
    return 0;
}

/* Returns encodedOffset, with the absent marker (SCRIPT_ADDRESS_NONE or -1) mapped to 0. */
int x3_scOfsToAdr(int encodedOffset) {
    if (encodedOffset == SCRIPT_ADDRESS_NONE || encodedOffset == -1) {
        encodedOffset = 0;
    }
    return encodedOffset;
}

/* Entries 0 to 3 are bone numbers (35, 36, 36, 35) of the feet and entries 4 to 7 are sound cue numbers (2, 3, 0, 1).
 */
const s32 x3_scFootBoneAndCueTable[8] = {35, 36, 36, 35, 2, 3, 0, 1};

s32 x3_scCrossingEffectMode = 0;
s32 x3_scEffectSpawnCounter = 0;
s32 x3_sefScriptKind = 0;
s32 x3_sefOwnerGroupDelay = 0;
u16 x3_gSefExecSteps = 0;
const void *x3_sefSpecListAddress = 0;
