#include "common.h"

#include "shared.h"
#include "main/actorMotionLength.h"
#include "main/fieldAiSlots.h"
#include "main/xenoActor.h"
#include "main/npcBehaviourSetup.h"
#include "main/xeno_actor_motion.h"
#include "main/xzSegmentBox.h"
typedef int s32;

/* Head of section 7 of a slot (its behaviour parameters): the defaults written by slotBehaviourParamsReset. */
typedef struct BehaviourDefaults {
    u8 unk_00[0x28];
    f32 unusedValue;
    f32 giveUpDistance;
    f32 walkSpeed;
    f32 runSpeed;
    f32 sightHalfAngle;
    f32 sightDistance;
    f32 hearingValue;
    s16 firstPause;
    s16 legsPerPause;
    s16 secondPause;
} BehaviourDefaults;

/* Writes the default behaviour parameters (an unused value, give-up distance, walk and run speed, sight half-angle and
   distance, hearing value, first pause, legs per pause, second pause) into section 7 of the slot. */
void x3_slotBehaviourParamsReset(s32 slotNumber) {
    BehaviourDefaults *params;

    params = (void *)x3_slotSectionGet(slotNumber, 0, 7);
    params->unusedValue = 6.0f;
    params->giveUpDistance = 10.0f;
    params->walkSpeed = 0.02f;
    params->runSpeed = 0.11f;
    params->sightHalfAngle = 0.7853982f;
    params->sightDistance = 5.0f;
    params->hearingValue = 8.0f;
    params->firstPause = 30;
    params->legsPerPause = 2;
    params->secondPause = 100;
}

void x3_slotRecordOpen(s32 slotNumber, s32 unused1, s32 unused2, s32 mode);
void x3_slotRecordFlushNoop(void);
void x3_slotRecordOpenAt(s32 slotNumber, s32 unused1, s32 unused2, s32 value);
void x3_slotRecordAppendSubBlock(void *stream20);
void x3_slotRecordPutFloat(f32 value);

typedef struct BehaviourBlock {
    u8 unmodeled_00[4];
    s32 variant;
    u8 unmodeled_08[0x50 - 0x08];
    s16 routePointCount;
} BehaviourBlock;

typedef struct ReactionRulesHead {
    u8 unmodeled_00[0x14];
    s32 zeroPresetWord14;
    u8 unmodeled_18[0x31 - 0x18];
    u8 zeroPresetWord31;
    u8 zeroPresetWord32;
} ReactionRulesHead;

/* Gives the slot its behaviour (enepc.setAlgoType): resets the binding, then for the behaviour types 1 to 14 writes the
   behaviour record (numbers 30 to 40), the default parameters and the territory radius. Flag bit 0 selects 0x02000000
   over 0x01000000 in the binding word and bit 1 sets 0x04000000. Returns 1 for type 0 and for a behaviour that was
   set, 0 otherwise. scalePercent is the territory radius in hundredths. */
s32 x3_slotSetBehaviour(s32 slotNumber, u32 behaviourType, s32 scalePercent, u32 emitFlags) {
    SlotBinding *binding;
    XenoActor *actor;
    ReactionRulesHead *rulesHead;
    BehaviourBlock *behaviourBlock;
    s32 recordMode;
    s32 behaviourNumber = 0;
    s32 hasBehaviour;
    s32 variant;

    recordMode = 0;
    variant = 0;
    binding = x3_slotBindingFetch(slotNumber);
    x3_slotStateReset(binding);
    x3_slotSectionRecordsReset(binding);
    hasBehaviour = 0;
    if (emitFlags & 1) {
        binding->bindingBits |= 0x02000000;
    } else {
        binding->bindingBits |= 0x01000000;
    }
    if (emitFlags & 2) {
        binding->bindingBits |= 0x04000000;
    }
    switch (behaviourType) {
    case 0: return 1;
    case 1:
        recordMode = 1;
        behaviourNumber = 30;
        hasBehaviour = 1;
        break;
    case 2:
        recordMode = 1;
        behaviourNumber = 32;
        hasBehaviour = 1;
        variant = 1;
        break;
    case 3:
        recordMode = 1;
        behaviourNumber = 32;
        hasBehaviour = 1;
        break;
    case 4:
        recordMode = 1;
        behaviourNumber = 33;
        hasBehaviour = 1;
        break;
    case 5:
        recordMode = 1;
        behaviourNumber = 33;
        hasBehaviour = 1;
        variant = 1;
        break;
    case 6:
        recordMode = 1;
        behaviourNumber = 31;
        hasBehaviour = 1;
        break;
    case 7:
        recordMode = 1;
        behaviourNumber = 34;
        hasBehaviour = 1;
        break;
    case 8:
        recordMode = 1;
        behaviourNumber = 35;
        hasBehaviour = 1;
        break;
    case 9:
        recordMode = 1;
        behaviourNumber = 35;
        hasBehaviour = 1;
        variant = 1;
        break;
    case 10:
        recordMode = 1;
        behaviourNumber = 36;
        hasBehaviour = 1;
        break;
    case 11:
        recordMode = 1;
        behaviourNumber = 37;
        hasBehaviour = 1;
        break;
    case 12:
        recordMode = 1;
        behaviourNumber = 38;
        hasBehaviour = 1;
        break;
    case 13:
        recordMode = 1;
        behaviourNumber = 39;
        hasBehaviour = 1;
        break;
    case 14:
        recordMode = 1;
        behaviourNumber = 40;
        break;
    default: break;
    }
    if (hasBehaviour != 0) {
        actor = x3_slotBindingActor(binding);
        x3_slotRecordOpen(slotNumber, 0, 0, recordMode);
        x3_slotRecordFlushNoop();
        x3_slotRecordOpenAt(slotNumber, 0, 7, behaviourNumber);
        /* The home of the behaviour: the place of the slot's actor and the angle it faces. */
        x3_slotRecordAppendSubBlock(&actor->position);
        x3_slotRecordPutFloat(actor->rotation.y);
        x3_slotRecordPutFloat(scalePercent * 0.01f);
        x3_slotRecordFlushNoop();
        x3_slotBehaviourParamsReset(slotNumber);
        behaviourBlock = (void *)x3_slotSectionGet(slotNumber, 0, 7);
        rulesHead = (void *)x3_slotSectionGet(slotNumber, 0, 6);
        behaviourBlock->routePointCount = -1;
        behaviourBlock->variant = variant;
        rulesHead->zeroPresetWord31 = 0;
        rulesHead->zeroPresetWord32 = 0;
        rulesHead->zeroPresetWord14 = 0;
        binding->stateFlags = binding->stateFlags | 1;
        return 1;
    }
    return 0;
}

typedef union SlotVector {
    f32 f[4];
    s32 w[4];
} SlotVector;

typedef struct SlotVectorPair {
    SlotVector offsetVector;
    SlotVector angleVector;
} SlotVectorPair;

typedef union BehaviourKindData {
    f32 f[6];
    s16 h[12];
    s32 w[6];
} BehaviourKindData;

typedef struct BehaviourParams {
    u8 unmodeled_00[0x28];
    f32 unusedValue;
    f32 giveUpDistance;
    f32 walkSpeed;
    f32 runSpeed;
    f32 sightHalfAngle;
    f32 sightDistance;
    f32 hearingValue;
    s16 firstPause;
    s16 legsPerPause;
    s16 secondPause;
    u8 unmodeled_4A[6];
    BehaviourKindData kindData;
} BehaviourParams;

typedef struct ReactionRules {
    u8 unk_00[0x10];
    f32 unk_10;
    s32 unk_14;
    s16 unk_18[5];
    u8 unk_22[5];
    u8 unk_27[5];
    u8 unk_2C[5];
    u8 usedEntryCount;
} ReactionRules;

XenoActor *x3_rgDispModelGetActorId(s32 key);
s32 x3_slotFindActorBinding(const XenoActor *actor);

#define PI 3.14159265f
#define TWO_PI 6.2831855f

/* enepc.setParams: stores one group of behaviour parameters (kind 1 to 12) in the slot. givenParams says which values
   were given; kind 1 does nothing. */
s32 x3_slotSetBehaviourParams(s32 slotNumber, s32 setupKind, BehaviourParamValues *setupParams,
                              BehaviourParamValues *givenParams) {
    switch (setupKind) {
    case 1: break;
    case 2: {
        BehaviourParams *params = (void *)x3_slotSectionGet(slotNumber, 0, 7);

        params->unusedValue = setupParams->unk_00 * 0.01f;
        params->giveUpDistance = setupParams->unk_04 * 0.01f;
        params->walkSpeed = setupParams->unk_08 * 0.01f / 30.0f;
        params->runSpeed = setupParams->unk_0C * 0.01f / 30.0f;
        break;
    }
    case 3: {
        BehaviourParams *params = (void *)x3_slotSectionGet(slotNumber, 0, 7);

        params->sightHalfAngle = setupParams->unk_00 * PI * 0.5f / 180.0f;
        params->sightDistance = setupParams->unk_04 * 0.01f;
        params->hearingValue = setupParams->unk_08 * 0.01f;
        break;
    }
    case 4: {
        BehaviourParams *params = (void *)x3_slotSectionGet(slotNumber, 0, 7);

        if (givenParams->unk_00) {
            params->firstPause = setupParams->unk_00;
        } else {
            params->firstPause = -1;
        }
        params->legsPerPause = setupParams->unk_04;
        if (givenParams->unk_08) {
            params->secondPause = setupParams->unk_08;
        } else {
            params->secondPause = -1;
        }
        break;
    }
    case 5: {
        BehaviourParams *params = (void *)x3_slotSectionGet(slotNumber, 0, 7);
        SlotVector *vectorEntry = (void *)x3_slotSectionGet(slotNumber, 0, 9);

        if (setupParams->unk_00 > 0) {
            vectorEntry = &vectorEntry[setupParams->unk_00 - 1];
            vectorEntry->f[0] = setupParams->unk_04 * 0.01f;
            vectorEntry->f[1] = setupParams->unk_08 * 0.01f;
            vectorEntry->f[2] = setupParams->unk_0C * 0.01f;
            if (params->kindData.h[0] < setupParams->unk_00) {
                params->kindData.h[0] = setupParams->unk_00;
            }
        }
        break;
    }
    case 6: {
        BehaviourParams *params = (void *)x3_slotSectionGet(slotNumber, 0, 7);
        SlotVectorPair *vectorPairSlot = (void *)x3_slotSectionGet(slotNumber, 0, 9);

        if (setupParams->unk_00 > 0) {
            vectorPairSlot = &vectorPairSlot[setupParams->unk_00 - 1];
            vectorPairSlot->offsetVector.f[0] = setupParams->unk_04 * 0.01f;
            vectorPairSlot->offsetVector.f[1] = setupParams->unk_08 * 0.01f;
            vectorPairSlot->offsetVector.f[2] = setupParams->unk_0C * 0.01f;
            vectorPairSlot->angleVector.w[0] = 0;
            vectorPairSlot->angleVector.w[1] = 0;
            if (params->kindData.h[0] < setupParams->unk_00) {
                params->kindData.h[0] = setupParams->unk_00;
            }
        }
        break;
    }
    case 7: {
        SlotVectorPair *vectorPairSlot = (void *)x3_slotSectionGet(slotNumber, 0, 9);

        if (setupParams->unk_00 > 0) {
            vectorPairSlot = &vectorPairSlot[setupParams->unk_00 - 1];
            vectorPairSlot->angleVector.w[0] = setupParams->unk_04;
            vectorPairSlot->angleVector.w[1] = setupParams->unk_08;
            vectorPairSlot->angleVector.f[2] = setupParams->unk_0C * 0.01f * PI / 180.0f;
            if (vectorPairSlot->angleVector.f[2] <= -PI) {
                vectorPairSlot->angleVector.f[2] += TWO_PI;
            }
            if (vectorPairSlot->angleVector.f[2] >= PI) {
                vectorPairSlot->angleVector.f[2] -= TWO_PI;
            }
        }
        break;
    }
    case 8: {
        BehaviourParams *params = (void *)x3_slotSectionGet(slotNumber, 0, 7);

        if (setupParams->unk_00 == 0) {
            params->kindData.w[2] = 1000;
        } else {
            s32 actorId = x3_slotFindActorBinding(x3_rgDispModelGetActorId(setupParams->unk_00));

            if (actorId == -1) {
                /* Kept: an unknown actor hangs the game here in an endless loop, as the original does. */
                for (;;) {
                }
            }
            params->kindData.w[2] = actorId;
        }
        params->kindData.f[0] = setupParams->unk_04 * 0.01f;
        params->kindData.f[1] = setupParams->unk_08 * 0.01f;
        break;
    }
    case 9: {
        f32 inner;
        f32 outer;
        BehaviourParams *params = (void *)x3_slotSectionGet(slotNumber, 0, 7);

        params->kindData.f[0] = setupParams->unk_00 * 0.01f;
        params->kindData.f[1] = setupParams->unk_04 * 0.01f;
        inner = setupParams->unk_08 * 0.01f;
        outer = setupParams->unk_0C * 0.01f;
        if (inner == outer) {
            params->kindData.f[2] = inner;
            params->kindData.f[3] = 1.0f;
        } else if (inner <= outer) {
            params->kindData.f[2] = outer;
            params->kindData.f[3] = zgs_console_div(inner, outer);
        } else {
            params->kindData.f[2] = outer;
            params->kindData.f[3] = zgs_console_div((inner - outer + outer), outer);
        }
        params->kindData.f[4] = setupParams->unk_10 * 0.01f * PI / 180.0f;
        params->kindData.w[5] = setupParams->unk_14;
        break;
    }
    case 10: {
        BehaviourParams *params = (void *)x3_slotSectionGet(slotNumber, 0, 7);

        params->kindData.h[6] = (int)(setupParams->unk_00 * 0.1f);
        params->kindData.h[7] = (int)(setupParams->unk_04 * 0.1f);
        params->kindData.h[8] = setupParams->unk_08;
        params->kindData.f[5] = setupParams->unk_0C * 0.01f;
        break;
    }
    case 11: {
        s32 i;
        ReactionRules *rules = (void *)x3_slotSectionGet(slotNumber, 0, 6);

        rules->unk_10 = setupParams->unk_00 * 0.01f;
        rules->unk_14 = setupParams->unk_04;
        rules->usedEntryCount = 0;
        for (i = 0; i < 5; i++) {
            rules->unk_22[i] = 0;
            rules->unk_18[i] = 0;
        }
        break;
    }
    case 12: {
        s32 entryCursor;
        ReactionRules *rules = (void *)x3_slotSectionGet(slotNumber, 0, 6);

        entryCursor = 5;
        if (rules->usedEntryCount < 5) {
            entryCursor = rules->usedEntryCount;
            rules->usedEntryCount = entryCursor + 1;
        }
        rules->unk_2C[entryCursor] = setupParams->unk_00;
        if (givenParams->unk_00) {
            rules->unk_27[entryCursor] = setupParams->unk_04;
        } else {
            rules->unk_27[entryCursor] = -1;
        }
        break;
    }
    }
    return 1;
}

/* Returns the number of arguments enepc.setParams needs for each kind (4, 5, 6 or 8); 0 for an unknown kind. */
s32 x3_slotBehaviourParamsArgCount(s32 reserved, s32 setupKind) {
    switch (setupKind) {
    case 1:
    case 11:
    case 12: return 4;
    case 3:
    case 4:
    case 8: return 5;
    case 2:
    case 5:
    case 6:
    case 7:
    case 10: return 6;
    case 9: return 8;
    default: return 0;
    }
}

/* enepc.motion: starts the motion of the request (its blend time is the motion length when useBlend is set), sets the
   play rate from speedPercent, the start and end frames, and the reset flag bits for the blend. */
void x3_actorApplyMotionRequest(XenoActor *actor, u8 *motionTable, MotionRequest *request) {
    TiMRState *stateA = &actor->motionPack.bodyAnimBlend;
    f32 blendTime;
    u32 resetFlags;

    if (request->useBlend != 0) {
        blendTime = x3_actorMotionLength(actor, motionTable[request->motion]);
        if (10.0f < blendTime) {
            blendTime = 10.0f;
        }
    } else {
        blendTime = 0.0f;
    }
    if (request->motion >= 50) {
        x3_XenoActorSetMotion(actor, blendTime, request->motion);
    } else {
        x3_XenoActorSetMotion(actor, blendTime, motionTable[request->motion]);
    }
    stateA->speed = request->speedPercent * 0.01f;
    if (request->startFramePlusOne != 0) {
        stateA->rangeMin = request->startFramePlusOne - 1;
        x3_tiMRStateSetPosition(stateA, request->startFramePlusOne - 1.0f);
        actor->frame = request->startFramePlusOne - 1.0f;
    }
    if (request->endFramePlusOne != 0) {
        stateA->rangeMax = request->endFramePlusOne - 1;
    }
    resetFlags = actor->resetFlags & ~1u;
    actor->resetFlags = resetFlags;
    if (request->useBlend != 0) {
        actor->resetFlags = resetFlags & ~2u;
    } else {
        actor->resetFlags = resetFlags | 2u;
    }
}

/* enepc.defaultMotion: stores newMotion in entry `entry` (below 32) of the motion table. When the actor plays the old
   motion of that entry, switches to the new one at once (XenoActorSetMotion with 0.0f). */
void x3_actorSetMotionTableEntry(XenoActor *actor, u8 *motionTable, MotionTableEdit *edit) {
    u8 oldValue;

    if (edit->entry < 32) {
        oldValue = motionTable[edit->entry];
        motionTable[edit->entry] = edit->newMotion;
        if (x3_XenoActorIsMotion(actor, oldValue)) {
            /* kept: the do/while(0) decides the emitted order. */
            do {
                x3_XenoActorSetMotion(actor, 0.0f, motionTable[edit->entry]);
            } while (0);
        }
    }
}

/* Fills the look-at and scripted-move block (section 8) from a spec: kind 0 (enepc.lookat) stores the look-at target
   and offset, kind 1 (enepc.move) stores the move target, the frame count and the move flags. */
void x3_npcScriptMoveFromSpec(ScriptMoveRecord *moveBlock, ScriptMoveSpec *spec) {
    s32 specKind;
    s32 key;

    specKind = spec->kind;
    switch (specKind) {
    case 0: {
        Vector4 *vec = &moveBlock->lookAtOffset;

        moveBlock->moveFlags |= 1;
        key = spec->key;
        if (key == -1) {
            moveBlock->lookAtTarget = key;
        } else if (key == 0) {
            moveBlock->lookAtTarget = 1000;
        } else {
            moveBlock->lookAtTarget = x3_slotFindActorBinding(x3_rgDispModelGetActorId(key));
        }
        vec->x = spec->unk_08 * 0.01f;
        vec->y = spec->unk_0C * 0.01f;
        vec->z = spec->tail.unk_10 * 0.01f;
        break;
    }
    case 1: {
        Vector4 *vec = &moveBlock->moveTarget;

        vec->x = spec->key * 0.01f;
        vec->y = spec->unk_08 * 0.01f;
        vec->z = spec->unk_0C * 0.01f;
        moveBlock->framesDone = 0;
        moveBlock->frameCount = spec->tail.unk_10;
        moveBlock->moveFlags = 0;
        if (specKind == spec->unk_14) {
            moveBlock->moveFlags = 0x10;
        }
        if (spec->unk_18 == 0) {
            moveBlock->moveFlags = moveBlock->moveFlags | 2;
        } else if (specKind == spec->unk_18) {
            moveBlock->moveFlags = moveBlock->moveFlags | 4;
        } else if (spec->unk_18 == 2) {
            moveBlock->moveFlags = moveBlock->moveFlags | 8;
        }
        if (spec->unk_1C == 1) {
            moveBlock->moveFlags = moveBlock->moveFlags | 0x20;
        } else if (spec->unk_1C == 2) {
            moveBlock->moveFlags = moveBlock->moveFlags | 0x60;
        } else if (spec->unk_1C == 3) {
            moveBlock->moveFlags = moveBlock->moveFlags | 0xa0;
        }
        break;
    }
    }
}
