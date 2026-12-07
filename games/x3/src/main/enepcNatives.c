#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "main/actorMotionLength.h"
#include "main/fieldAiSlots.h"
#include "main/m_math.h"
#include "main/npcBehaviourSetup.h"
#include "main/poolBlock.h"
#include "main/rg_dispmodel.h"
#include "main/sb_natives.h"
#include "main/sb_vm.h"
#include "main/xc_decode.h"
#include "main/xenoActor.h"
#include "main/xeno_actor_motion.h"
#include "main/xzSegmentBox.h"

const char x3_enepcNameMove[8] = "move";

const char x3_enepcNameLookat[8] = "lookat";

const char x3_enepcNameDefaultMotion[16] = "defaultMotion";

const char x3_enepcNameExMotion[16] = "ExMotion";

const char x3_enepcNameMotion[8] = "motion";

const char x3_enepcNameAction[8] = "action";

const char x3_enepcNamePause[8] = "pause";

const char x3_enepcNameTalkEnd[8] = "talkEnd";

const char x3_enepcNameTalkStart[16] = "talkStart";

const char x3_enepcNameTalkAlgoType[16] = "talkAlgoType";

const char x3_enepcNameSetParams[16] = "setParams";

const char x3_enepcNameSetAlgoType[16] = "setAlgoType";

const char x3_enepcModuleName[16] = "enepc";

/* The kind of a path goal that a scripted walk sets (the high bit 28 marks a goal of a script). */
#define SCRIPTED_GOAL_KIND ((1 << 28) | 0x11)
/* Bits of the state bits of a model: the unit takes part in the behaviour. Bits of the model flags: script control. */
#define MODEL_STATE_BEHAVIOUR_OFF 0x10000
#define MODEL_FLAG_SCRIPT_CONTROL 0x80000
/* Entries of the motion table of a slot (section 2, from +0x18 on the entries of the table): standing, walking, running. */
#define MOTION_TABLE_STAND 24
#define MOTION_TABLE_WALK 25
#define MOTION_TABLE_RUN 26
#define MOTION_TABLE_TALK 27
#define MOTION_TABLE_GREETING 29

f32 x3_xglSin(f32 angle);
f32 x3_xglCos(f32 angle);
s32 x3_xzDotWithinLimit(Vector4 *firstDirection, Vector4 *secondDirection, f32 threshold);
void x3_XenoActorSetFocusTarget(XenoActor *actor, Vector4 *focusPoint);
f32 x3_angleTurnTowardHeading(f32 x, f32 z, f32 angle, f32 extra);
s32 x3_mapUnitFollowGround(RgDispModel *model, f32 height);
void x3_rgDispModelSetTurnToward(s32 isEnabled, s32 targetKey);
XenoActor *x3_rgDispModelGetActorId(s32 key);
RgDispModel *x3_RgDispModelFindByActor(XenoActor *actor);

/* Sets the channel value to 8, enables the channel and sets mode 0 in slot 0 of the actor of the binding. */
void x3_xenoActorActivateChannel(SlotBinding *owner) {
    XenoActor *actor = x3_slotBindingActor(owner);

    x3_XenoActorSetBlendFrames(actor, 8.0f);
    x3_XenoActorRequestLocalBlend(actor);
    x3_XenoActorSetModeInSlot(actor, 0, 0);
}

/* The record of the first section whose bytes the scripted moves write the ground height into. */
typedef struct ActorModeBlock {
    u8 pad_00[0xC];
    u16 kind;
    s16 mode;
    u8 pad_10[0x40];
    f32 savedValue; /* +0x50 */
} ActorModeBlock;

/* The view of the work block that the handlers of this file use. The head names the vectors and floats of the scripted
 * moves, the tail is the work block tail of fieldAiSlots.h. */
typedef struct EnepcWork {
    DoublewordAlignedVector4 position; /* +0x00: the look-at point, then the direction of the turn */
    Vector4 offset;                    /* +0x10: the step of the move */
    u8 pad_20[0x20];
    f32 lengthScale; /* +0x40 */
    f32 deltaX;      /* +0x44 */
    u8 pad_48[4];
    f32 deltaZ;      /* +0x4C */
    f32 walkLimit;   /* +0x50 */
    u8 pad_54[0x4];
    f32 blendValue; /* +0x58 */
    f32 stepLength; /* +0x5C */
    u8 pad_60[0x1C];
    FIELDAI_WORK_TAIL_T(ActorModeBlock, void, void, void, void);
} EnepcWork;
FIELDAI_WORK_VIEW_CHECK(EnepcWork);

/* Writes the distance vector minuend - subtrahend into the xyz lanes of resultVector and keeps w of the minuend. */
static inline void actorSubXYZ(Vector4 *resultVector, const Vector4 *minuendVector, const Vector4 *subtrahendVector) {
    Vu0SubVectorXYZ(resultVector, minuendVector, subtrahendVector);
}

/* Writes the xyz lanes of sourceVector times scaleFactor into resultVector and keeps w of the source. */
static inline void actorScaleXYZ(Vector4 *resultVector, const Vector4 *sourceVector, f32 scaleFactor) {
    Vu0SefScaleVectorXYZ(resultVector, sourceVector, scaleFactor);
}

/* Script-control handler of a paused character (override handler of the slot): reads the scripted-move flags of its
   section 8 each frame. Flag 1 computes the look-at point, flags 2, 4 and 8 move the character one step toward the
   move target (straight, along a route, flat), flag 0x20 picks the standing, walking or running motion from the step
   length and flag 0x10 turns the body toward the step. */
void x3_npcScriptedMoveUpdate(void) {
    EnepcWork *work;
    ScriptMoveRecord *moveRecord;
    Vector4 *lookAtVector;
    RgDispModel *dispModel;
    XenoActor *lookAtActor;
    s32 didStep;
    s32 arrived;
    /* pathValue carries both the step ratio and the ground height, one variable is shared. */
    f32 pathValue;
    f32 slotProgress;

    didStep = 0;
    arrived = 0;
    work = (EnepcWork *)x3_fieldAiWorkBlockGet();
    moveRecord = (ScriptMoveRecord *)work->section8;
    if (moveRecord->moveFlags & 1) {
        lookAtVector = &moveRecord->lookAtOffset;
        if (moveRecord->lookAtTarget == -1) {
            work->position.x = 0.0f;
            work->position.y = 0.0f;
            work->position.z = 0.0f;
        } else if (moveRecord->lookAtTarget == 1000) {
            work->position = work->targetActor->position;
            work->position.y += work->targetActor->extents.y;
        } else {
            lookAtActor = x3_slotBindingActor(x3_slotBindingFetch(moveRecord->lookAtTarget));
            work->position = lookAtActor->position;
            work->position.y += lookAtActor->extents.y;
        }
        work->position.w = 1.0f;
        work->position.x += lookAtVector->x;
        work->position.y += lookAtVector->y;
        work->position.z += lookAtVector->z;
        if (!(work->bindingFlags->bindingBits & 0x2000000)) {
            x3_XenoActorSetFocusTarget(work->actorSlot, &work->position);
        }
    }
    work->stepLength = 0.0f;
    if (moveRecord->moveFlags & 2) {
        Vector4 *moveTarget = &moveRecord->moveTarget;

        if (moveRecord->framesDone < moveRecord->frameCount) {
            if (moveRecord->framesDone == moveRecord->frameCount - 1) {
                actorSubXYZ(&work->offset, moveTarget, &work->actorSlot->position);
                arrived = 1;
            } else {
                pathValue = 1.0f / (f32)(moveRecord->frameCount - moveRecord->framesDone);
                actorSubXYZ(&work->offset, moveTarget, &work->actorSlot->position);
                actorScaleXYZ(&work->offset, &work->offset, pathValue);
                work->stepLength = x3_MMathCalcLength(&work->offset);
            }
            pathValue = x3_UnduCheck(&work->actorSlot->position, &work->offset, work->actorSlot->collision);
            if (pathValue != -1000.0f) {
                /* The scale word of the request record holds the ground height of the scripted move. */
                work->requestRecord->unk_30 = pathValue;
            }
            didStep = 1;
            moveRecord->framesDone++;
        }
    } else if (moveRecord->moveFlags & 4) {
        Vector4 *moveTarget = &moveRecord->moveTarget;

        if (moveRecord->framesDone == 0) {
            x3_pathAgentSetGoal(work->bindingFlags->channelHandle, work->actorSlot, moveTarget, SCRIPTED_GOAL_KIND,
                                0.001f);
            x3_pathAgentSetScale(work->bindingFlags->channelHandle, 0.2f);
            moveRecord->framesDone++;
        } else if (moveRecord->framesDone <= moveRecord->frameCount) {
            slotProgress = x3_pathAgentRemainingLength(work->bindingFlags->channelHandle);
            pathValue = 1.0f / (f32)(moveRecord->frameCount - moveRecord->framesDone + 1);
            if (moveRecord->framesDone == moveRecord->frameCount) {
                actorSubXYZ(&work->offset, moveTarget, &work->actorSlot->position);
            } else {
                f32 stepLength = slotProgress * pathValue;
                work->stepLength = stepLength;
                actorScaleXYZ(&work->offset, &work->subRecord->direction, stepLength);
            }
            pathValue = x3_UnduCheck(&work->actorSlot->position, &work->offset, work->actorSlot->collision);
            if (pathValue != -1000.0f) {
                work->requestRecord->unk_30 = pathValue;
            }
            if (moveRecord->framesDone == moveRecord->frameCount) {
                x3_pathAgentSetGoal(work->bindingFlags->channelHandle, work->actorSlot, 0, 0x1021, 0.0f);
                arrived = 1;
            }
            didStep = 1;
            moveRecord->framesDone++;
        }
    } else if (moveRecord->moveFlags & 8) {
        Vector4 *moveTarget = &moveRecord->moveTarget;

        if (moveRecord->framesDone < moveRecord->frameCount) {
            if (moveRecord->framesDone == moveRecord->frameCount - 1) {
                actorSubXYZ(&work->offset, moveTarget, &work->actorSlot->position);
                arrived = 1;
            } else {
                f32 stepScale = 1.0f / (f32)(moveRecord->frameCount - moveRecord->framesDone);
                actorSubXYZ(&work->offset, moveTarget, &work->actorSlot->position);
                actorScaleXYZ(&work->offset, &work->offset, stepScale);
                work->stepLength = x3_MMathCalcLength(&work->offset);
            }
            Vu0SefAddVectorXYZ(&work->actorSlot->position, &work->actorSlot->position, &work->offset);
            work->offset.y = 0.0f;
            didStep = 1;
            moveRecord->framesDone++;
        }
    } else {
        pathValue = x3_UnduCheck(&work->actorSlot->position, 0, work->actorSlot->collision);
        if (pathValue != -1000.0f) {
            work->requestRecord->unk_30 = pathValue;
        }
    }
    if (moveRecord->moveFlags & 0x20) {
        dispModel = x3_RgDispModelFindByActor(work->actorSlot);
        if (work->bindingFlags->bindingBits & 0x4000000) {
            work->walkLimit = 0.2f;
        } else {
            work->walkLimit = 0.06f;
        }
        if (work->stepLength <= 0.002f) {
            if (dispModel != 0) {
                dispModel->stateBits &= ~MODEL_STATE_BEHAVIOUR_OFF;
            }
            x3_XenoActorSetMotion(work->actorSlot, 10.0f, work->section2[MOTION_TABLE_STAND]);
        } else if ((work->stepLength <= work->walkLimit || (moveRecord->moveFlags & 0x40)) &&
                   !(moveRecord->moveFlags & 0x80)) {
            if (dispModel != 0) {
                dispModel->stateBits |= MODEL_STATE_BEHAVIOUR_OFF;
            }
            x3_XenoActorSetMotion(work->actorSlot, 10.0f, work->section2[MOTION_TABLE_WALK]);
        } else {
            if (dispModel != 0) {
                dispModel->stateBits |= MODEL_STATE_BEHAVIOUR_OFF;
            }
            x3_XenoActorSetMotion(work->actorSlot, 10.0f, work->section2[MOTION_TABLE_RUN]);
        }
        if (arrived) {
            moveRecord->moveFlags &= ~0x20;
        }
    }
    if (moveRecord->moveFlags & 0x10) {
        if (didStep) {
            work->actorSlot->rotation.y =
                x3_angleTurnTowardHeading(work->offset.x, work->offset.z, work->actorSlot->rotation.y, 0.23f);
        }
    }
}

/* Clears bits 0 and 1 of the actor's resetFlags, sets the channel value to 10 and requests a new path for the channel
   of the binding (pathAgentRequestReplan). */
void x3_xenoActorClearResetFlags(SlotBinding *owner) {
    s32 remainingResetFlags;
    XenoActor *actor;

    actor = x3_slotBindingActor(owner);
    remainingResetFlags = actor->resetFlags & ~3;
    actor->resetFlags = remainingResetFlags;
    x3_XenoActorSetBlendFrames(actor, 10.0f);
    x3_pathAgentRequestReplan(owner->channelHandle);
}

/* The same handler for the player under script control: it reads the player's look and move block and the player's
   motion table (playerMotionTableGet()) and has no slot target in its look-at part. */
void x3_playerScriptedMoveUpdate(void) {
    EnepcWork *work;
    ScriptMoveRecord *moveRecord;
    Vector4 *lookAtVector;
    RgDispModel *dispModel;
    XenoActor *lookAtActor;
    u8 *playerMotions;
    s32 didStep;
    s32 arrived;
    /* pathValue carries both the step ratio and the ground height, one variable is shared. */
    f32 pathValue;
    f32 ratio;
    f32 slotProgress;

    didStep = 0;
    arrived = 0;
    work = (EnepcWork *)x3_fieldAiWorkBlockGet();
    moveRecord = (ScriptMoveRecord *)work->section8;
    if (moveRecord->moveFlags & 1) {
        lookAtVector = &moveRecord->lookAtOffset;
        if (moveRecord->lookAtTarget == -1 || moveRecord->lookAtTarget == 1000) {
            work->position.x = 0.0f;
            work->position.y = 0.0f;
            work->position.z = 0.0f;
        } else {
            lookAtActor = x3_slotBindingActor(x3_slotBindingFetch(moveRecord->lookAtTarget));
            work->position = lookAtActor->position;
            work->position.y += lookAtActor->extents.y;
        }
        work->position.w = 1.0f;
        work->position.x += lookAtVector->x;
        work->position.y += lookAtVector->y;
        work->position.z += lookAtVector->z;
        x3_XenoActorSetFocusTarget(work->actorSlot, &work->position);
    }
    work->stepLength = 0.0f;
    if (moveRecord->moveFlags & 2) {
        Vector4 *moveTarget = &moveRecord->moveTarget;

        if (moveRecord->framesDone < moveRecord->frameCount) {
            if (moveRecord->framesDone == moveRecord->frameCount - 1) {
                actorSubXYZ(&work->offset, moveTarget, &work->actorSlot->position);
                arrived = 1;
            } else {
                pathValue = 1.0f / (f32)(moveRecord->frameCount - moveRecord->framesDone);
                actorSubXYZ(&work->offset, moveTarget, &work->actorSlot->position);
                actorScaleXYZ(&work->offset, &work->offset, pathValue);
                work->stepLength = x3_MMathCalcLength(&work->offset);
            }
            pathValue = x3_UnduCheck(&work->actorSlot->position, &work->offset, work->actorSlot->collision);
            if (pathValue != -1000.0f) {
                x3_mapUnitFollowGround(x3_RgDispModelFindByKey(0), pathValue);
            }
            didStep = 1;
            moveRecord->framesDone++;
        }
    } else if (moveRecord->moveFlags & 4) {
        Vector4 *moveTarget = &moveRecord->moveTarget;

        if (moveRecord->framesDone == 0) {
            x3_pathAgentSetGoal(work->subRecordIndex, work->actorSlot, moveTarget, SCRIPTED_GOAL_KIND, 0.001f);
            x3_pathAgentSetScale(work->subRecordIndex, 0.2f);
            moveRecord->framesDone++;
        } else if (moveRecord->framesDone <= moveRecord->frameCount) {
            slotProgress = x3_pathAgentRemainingLength(work->subRecordIndex);
            ratio = 1.0f / (f32)(moveRecord->frameCount - moveRecord->framesDone + 1);
            if (moveRecord->framesDone == moveRecord->frameCount) {
                actorSubXYZ(&work->offset, moveTarget, &work->actorSlot->position);
            } else {
                f32 stepLength = slotProgress * ratio;
                work->stepLength = stepLength;
                actorScaleXYZ(&work->offset, &work->subRecord->direction, stepLength);
            }
            x3_UnduCheck(&work->actorSlot->position, &work->offset, work->actorSlot->collision);
            if (moveRecord->framesDone == moveRecord->frameCount) {
                x3_pathAgentSetGoal(work->subRecordIndex, work->actorSlot, 0, 0x1021, 0.0f);
                arrived = 1;
            }
            didStep = 1;
            moveRecord->framesDone++;
        }
    } else if (moveRecord->moveFlags & 8) {
        Vector4 *moveTarget = &moveRecord->moveTarget;

        if (moveRecord->framesDone < moveRecord->frameCount) {
            if (moveRecord->framesDone == moveRecord->frameCount - 1) {
                actorSubXYZ(&work->offset, moveTarget, &work->actorSlot->position);
                arrived = 1;
            } else {
                f32 stepScale = 1.0f / (f32)(moveRecord->frameCount - moveRecord->framesDone);
                actorSubXYZ(&work->offset, moveTarget, &work->actorSlot->position);
                actorScaleXYZ(&work->offset, &work->offset, stepScale);
                work->stepLength = x3_MMathCalcLength(&work->offset);
            }
            Vu0SefAddVectorXYZ(&work->actorSlot->position, &work->actorSlot->position, &work->offset);
            work->offset.y = 0.0f;
            didStep = 1;
            moveRecord->framesDone++;
        }
    } else {
        x3_UnduCheck(&work->actorSlot->position, 0, work->actorSlot->collision);
    }
    if (moveRecord->moveFlags & 0x20) {
        playerMotions = x3_playerMotionTableGet();
        dispModel = x3_RgDispModelFindByActor(work->actorSlot);
        if (moveRecord->moveFlags & 0x100) {
            work->walkLimit = 0.2f;
        } else {
            work->walkLimit = 0.07f;
        }
        if (work->stepLength <= 0.002f) {
            if (dispModel != 0) {
                dispModel->stateBits &= ~MODEL_STATE_BEHAVIOUR_OFF;
            }
            x3_XenoActorSetMotion(work->actorSlot, 10.0f, playerMotions[0]);
        } else if ((work->stepLength <= work->walkLimit || (moveRecord->moveFlags & 0x40)) &&
                   !(moveRecord->moveFlags & 0x80)) {
            if (dispModel != 0) {
                dispModel->stateBits |= MODEL_STATE_BEHAVIOUR_OFF;
            }
            x3_XenoActorSetMotion(work->actorSlot, 10.0f, playerMotions[1]);
        } else {
            if (dispModel != 0) {
                dispModel->stateBits |= MODEL_STATE_BEHAVIOUR_OFF;
            }
            x3_XenoActorSetMotion(work->actorSlot, 10.0f, playerMotions[2]);
        }
        if (arrived) {
            moveRecord->moveFlags &= ~0x20;
        }
    }
    if (moveRecord->moveFlags & 0x10) {
        if (didStep) {
            work->actorSlot->rotation.y =
                x3_angleTurnTowardHeading(work->offset.x, work->offset.z, work->actorSlot->rotation.y, 0.23f);
        }
    }
}

/* Writes the low 16 bits of unmaskedValue as the talk flags of the slot (section 8, enepc.talkAlgoType) and returns 1.
 */
s32 x3_npcSetTalkFlags(s32 entryNumber, s32 unmaskedValue) {
    ScriptMoveRecord *record = (ScriptMoveRecord *)x3_slotSectionGet(entryNumber, 0, 8);

    record->talkFlags = unmaskedValue & 0xFFFF;
    return 1;
}

/* Talk handler of a character (override handler of the slot), run each frame from the talk flags of section 8: the
   one-shot start (flag 4), the greeting with its countdown (flag 0x10), the talk or idle motion (flag 1 or 0), turning
   toward the partner (flag 2) and looking at the partner's head (flag 8). */
void x3_npcTalkUpdate(void) {
    EnepcWork *work;
    ScriptMoveRecord *talkBlock;
    XenoActor *partner;
    XenoActor *actor;
    s16 countdown;

    work = (EnepcWork *)x3_fieldAiWorkBlockGet();
    talkBlock = (ScriptMoveRecord *)work->section8;
    if (talkBlock->partner == 1000) {
        partner = work->targetActor;
    } else {
        partner = x3_slotBindingActor(x3_slotBindingFetch(talkBlock->partner));
    }
    actor = work->actorSlot;
    if ((talkBlock->talkFlags & 4) != 0 && talkBlock->phase == 0) {
        if (work->behaviour->kind == 32) {
            work->behaviour->savedValue = actor->rotation.y;
            work->behaviour->mode = 7;
        }
        talkBlock->phase = 1;
    }
    if ((talkBlock->talkFlags & 0x10) != 0) {
        countdown = talkBlock->countdown;
        if (countdown >= 0) {
            if (countdown == 0) {
                talkBlock->countdown = x3_actorMotionLength(actor, work->section2[MOTION_TABLE_GREETING]) - 1;
                x3_XenoActorSetMotion(actor, x3_actorMotionBlendTime(actor, work->section2[MOTION_TABLE_GREETING]),
                                      work->section2[MOTION_TABLE_GREETING]);
            } else {
                talkBlock->countdown--;
                if (talkBlock->countdown <= 0) {
                    talkBlock->countdown = -1;
                }
            }
            return;
        }
    }
    if ((talkBlock->talkFlags & 1) != 0) {
        x3_XenoActorSetMotion(actor, 10.0f, work->section2[MOTION_TABLE_TALK]);
    } else {
        x3_XenoActorSetMotion(actor, 10.0f, work->section2[MOTION_TABLE_STAND]);
    }
    if ((talkBlock->talkFlags & 2) != 0) {
        work->blendValue = 0.1f;
        Vu0SubVectorXYZ12((Vector4 *)&work->position, &partner->position, &actor->position);
        actor->rotation.y = x3_angleTurnTowardHeading(work->position.x, work->position.z, actor->rotation.y,
                                                      work->blendValue);
    }
    if ((talkBlock->talkFlags & 8) != 0) {
        work->position = partner->position;
        work->position.y += partner->extents.y;
        if ((work->bindingFlags->bindingBits & 0x2000000) == 0) {
            x3_XenoActorSetFocusTarget(actor, &work->position);
        }
    }
}

typedef struct ReactionRuleList {
    u8 pad_00[0x10];
    f32 radiusSquared;
    u8 pad_14[0x13];
    u8 motions[5];
    u8 slots[5];
    u8 count;
} ReactionRuleList;

/* Reaction-rule handler (section 6 rules, action 2): plays the motion of the first rule whose slot is within range,
   looks at that slot and turns toward it. The character never chases, it stops and watches. When no rule matches any
   more, the handler disarms itself. */
void x3_npcReactionRuleUpdate(void) {
    EnepcWork *work;
    ReactionRuleList *ruleList;
    XenoActor *pose;
    s32 i;
    s32 motion;
    s32 slotId;
    s32 ruleCount;

    work = (EnepcWork *)x3_fieldAiWorkBlockGet();
    ruleList = (ReactionRuleList *)x3_slotSectionGet(work->slotNumber, 0, 6);
    ruleCount = ruleList->count;
    for (i = 0; i < ruleCount; i++) {
        slotId = ruleList->slots[i];
        if (slotId == 0) {
            pose = work->targetActor;
        } else {
            pose = x3_slotBindingActor(x3_slotBindingFetch(slotId));
        }
        if (x3_MMathCalcDistSquared(&pose->position, &work->actorSlot->position) < ruleList->radiusSquared) {
            motion = ruleList->motions[i];
            if (motion == 255) {
                x3_XenoActorSetMotion(work->actorSlot, 10.0f, work->section2[MOTION_TABLE_STAND]);
            } else if (motion >= 50) {
                x3_XenoActorSetMotion(work->actorSlot, 10.0f, motion);
            } else {
                x3_XenoActorSetMotion(work->actorSlot, 10.0f, work->section2[motion + 24]);
            }
            work->position = pose->position;
            work->position.y += pose->extents.y;
            if (!(work->bindingFlags->bindingBits & 0x2000000)) {
                x3_XenoActorSetFocusTarget(work->actorSlot, &work->position);
            }
            work->deltaX = pose->position.x - work->actorSlot->position.x;
            work->deltaZ = pose->position.z - work->actorSlot->position.z;
            work->lengthScale = work->deltaX * work->deltaX + work->deltaZ * work->deltaZ;
            work->lengthScale = 1.0f / __builtin_sqrtf(work->lengthScale);
            work->position.x = work->deltaX * work->lengthScale;
            work->position.z = work->deltaZ * work->lengthScale;
            work->offset.x = x3_xglSin(work->actorSlot->rotation.y);
            work->offset.z = x3_xglCos(work->actorSlot->rotation.y);
            if (!x3_xzDotWithinLimit(&work->offset, &work->position,
                                     x3_xglCos(1.0471976f) + 1.0f)) {
                actorSubXYZ(&work->position, &pose->position, &work->actorSlot->position);
                work->actorSlot->rotation.y = x3_angleTurnTowardHeading(work->position.x, work->position.z,
                                                                        work->actorSlot->rotation.y, 0.1f);
            }
            return;
        }
    }
    if (((ScriptMoveRecord *)work->section8)->talkFlags & 4) {
        if (work->behaviour->kind == 32) {
            work->behaviour->mode = 7;
        }
    }
    x3_slotDisarm(work->slotNumber);
}

/* Sets bits 0 and 1 of the actor's resetFlags and sets the channel value to 0. */
void x3_xenoActorSetResetFlags(SlotBinding *owner) {
    s32 combinedResetFlags;
    XenoActor *actor;

    actor = x3_slotBindingActor(owner);
    combinedResetFlags = actor->resetFlags | 3;
    actor->resetFlags = combinedResetFlags;
    x3_XenoActorSetBlendFrames(actor, 0.0f);
}

/* Clears the three-float vector of the slot record that slotSectionGet(slot, 0, 1) returns. */
void x3_slotRecordClearVector(void) {
    FieldAiWorkBlock *work;
    MoveRequest *slotRecord;
    f32 zeroVector;

    work = x3_fieldAiWorkBlockGet();
    slotRecord = (MoveRequest *)x3_slotSectionGet(work->slotNumber, 0, 1);
    work->activeMotionLink = slotRecord;
    zeroVector = 0.0f;
    slotRecord->vec10.vector.z = zeroVector;
    slotRecord->vec10.vector.y = zeroVector;
    slotRecord->vec10.vector.x = zeroVector;
}

/* Clears bits 0 and 1 of the actor's reset flags. */
void x3_sbNativeActorClearResetFlags(SlotBinding *owner) {
    XenoActor *actor;

    actor = x3_slotBindingActor(owner);
    actor->resetFlags &= ~3;
}

/* Script native setAlgoType(modelKey, behaviourType, radiusPercent): gives the character a behaviour type and a
   territory radius, a failed lookup or a refused type sends jump request 2. */
s32 x3_enepcSetAlgoType(SbThread *thread, int *status) {
    s32 modelKey;
    s32 behaviourType;
    s32 radiusPercent;
    XenoActor *actor;
    s32 instanceSlot;
    s32 emitFlags;
    RgDispModel *dispModel;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 3) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    modelKey = x3_vmArgGet(thread, 1);
    behaviourType = x3_vmArgGet(thread, 2);
    radiusPercent = x3_vmArgGet(thread, 3);
    actor = x3_rgDispModelGetActorId(modelKey);
    if (actor != 0) {
        instanceSlot = x3_slotFindActorBinding(actor);
        if (instanceSlot != -1) {
            dispModel = x3_RgDispModelFindByKey(modelKey);
            emitFlags = (dispModel->spawnKind == 4);
            emitFlags = (dispModel->modelFlags & 0x100) ? (emitFlags | 2) : emitFlags;
            if (x3_slotSetBehaviour(instanceSlot, behaviourType, radiusPercent, emitFlags) == 0) {
                x3_sbSlotJumpRequest(thread, 2);
                return 0;
            }
            x3_slotSetValueSelector(instanceSlot, 0);
            x3_slotApplyPendingFlags(instanceSlot);
        } else {
            x3_sbSlotJumpRequest(thread, 2);
            return 0;
        }
    }
    return 1;
}

/* Script native setParams(modelKey, kind, ...): sets one group of behaviour parameters with the values and tags that
   follow, an argument-count mismatch sends jump request 2. */
s32 x3_enepcSetParams(SbThread *thread, int *status) {
    s32 modelKey;
    s32 kind;
    XenoActor *actor;
    s32 instanceSlot;
    u32 expectedArgCount;
    s32 paramValues[8];
    s32 paramTags[8];
    u32 vmArgNumber;

    if (x3_VM_PLUGIN_CNT_GET(thread) >= 2) {
        modelKey = x3_vmArgGet(thread, 1);
        kind = x3_vmArgGet(thread, 2);
        actor = x3_rgDispModelGetActorId(modelKey);
        if (actor != 0) {
            instanceSlot = x3_slotFindActorBinding(actor);
            if (instanceSlot != -1) {
                expectedArgCount = x3_slotBehaviourParamsArgCount(instanceSlot, kind);
                if (x3_VM_PLUGIN_CNT_GET(thread) == expectedArgCount) {
                    for (vmArgNumber = 3; vmArgNumber <= expectedArgCount; vmArgNumber++) {
                        paramValues[vmArgNumber - 3] = x3_vmArgGet(thread, vmArgNumber);
                        paramTags[vmArgNumber - 3] = x3_vmArgTagGet(thread, vmArgNumber);
                    }
                    if (x3_slotSetBehaviourParams(instanceSlot, kind, (BehaviourParamValues *)paramValues,
                                                  (BehaviourParamValues *)paramTags) != 0) {
                        return 1;
                    }
                }
            }
        } else {
            return 1;
        }
    }
    x3_sbSlotJumpRequest(thread, 2);
    return 0;
}

/* Script native talkAlgoType(modelKey, value): writes the 16-bit talk flags of the character's section 8. */
s32 x3_enepcTalkAlgoType(SbThread *thread, int *status) {
    s32 modelKey;
    u16 halfwordValue;
    XenoActor *actor;
    s32 instanceSlot;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    modelKey = x3_vmArgGet(thread, 1);
    halfwordValue = x3_vmArgGet(thread, 2);
    actor = x3_rgDispModelGetActorId(modelKey);
    if (actor != 0) {
        instanceSlot = x3_slotFindActorBinding(actor);
        if (instanceSlot != -1) {
            x3_npcSetTalkFlags(instanceSlot, halfwordValue);
        } else {
            x3_sbSlotJumpRequest(thread, 2);
            return 0;
        }
    }
    return 1;
}

/* Script native talkStart(modelKey): arms the talk handler of the character and turns the player toward it. */
s32 x3_enepcTalkStart(SbThread *thread, int *status) {
    s32 modelKey;
    XenoActor *actor;
    s32 instanceSlot;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    modelKey = x3_vmArgGet(thread, 1);
    actor = x3_rgDispModelGetActorId(modelKey);
    if (actor != 0) {
        instanceSlot = x3_slotFindActorBinding(actor);
        if (instanceSlot != -1) {
            x3_slotArmTalkHandler(instanceSlot);
            x3_rgDispModelSetTurnToward(1, modelKey);
        } else {
            x3_sbSlotJumpRequest(thread, 2);
            return 0;
        }
    }
    return 1;
}

/* Script native talkEnd(modelKey): disarms the talk handler of the character and ends the player's turn toward it. */
s32 x3_enepcTalkEnd(SbThread *thread, int *status) {
    s32 modelKey;
    XenoActor *actor;
    s32 instanceSlot;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    modelKey = x3_vmArgGet(thread, 1);
    actor = x3_rgDispModelGetActorId(modelKey);
    if (actor != 0) {
        instanceSlot = x3_slotFindActorBinding(actor);
        if (instanceSlot != -1) {
            x3_slotDisarmTalkHandler(instanceSlot);
            x3_rgDispModelSetTurnToward(0, modelKey);
        } else {
            x3_sbSlotJumpRequest(thread, 2);
            return 0;
        }
    }
    return 1;
}

/* Script native pause(modelKey): puts the character under script control, or the player when the key is 0. */
s32 x3_enepcPause(SbThread *thread, int *status) {
    s32 modelKey;
    XenoActor *actor;
    s32 instanceSlot;
    RgDispModel *dispModel;

    if (x3_VM_PLUGIN_CNT_GET(thread) == 1) {
        modelKey = x3_vmArgGet(thread, 1);
        if (modelKey != 0) {
            actor = x3_rgDispModelGetActorId(modelKey);
            if (actor != 0) {
                instanceSlot = x3_slotFindActorBinding(actor);
                if (instanceSlot != -1) {
                    x3_slotBeginScriptControl(instanceSlot);
                    return 1;
                }
            } else {
                return 1;
            }
        } else {
            x3_playerScriptControlBegin();
            dispModel = x3_RgDispModelFindByKey(0);
            dispModel->modelFlags |= MODEL_FLAG_SCRIPT_CONTROL;
            if (dispModel->modelFlags & 0x100) {
                ((ScriptMoveRecord *)x3_playerLookBlockGet())->moveFlags |= 0x100;
            }
            return 1;
        }
    }
    x3_sbSlotJumpRequest(thread, 2);
    return 0;
}

/* Script native action(modelKey): gives the character back to its behaviour (clears the 0x10000 flag of its model),
   key 0 does the same for the player. */
s32 x3_enepcAction(SbThread *thread, int *status) {
    s32 modelKey;
    XenoActor *actor;
    s32 instanceSlot;
    RgDispModel *dispModel;

    if (x3_VM_PLUGIN_CNT_GET(thread) == 1) {
        modelKey = x3_vmArgGet(thread, 1);
        if (modelKey == 0) {
            XenoActor *playerActor;

            dispModel = x3_RgDispModelFindByKey(0);
            playerActor = x3_playerActorGet();
            if (dispModel != 0) {
                dispModel->stateBits &= ~MODEL_STATE_BEHAVIOUR_OFF;
                dispModel->modelFlags &= ~MODEL_FLAG_SCRIPT_CONTROL;
            }
            if (playerActor != 0) {
                playerActor->resetFlags &= ~2;
                x3_tiMRStateSetPosition(&playerActor->motionPack.bodyAnimBlend, 0.0f);
                playerActor->motionPack.bodyAnimBlend.speed = 1.0f;
            }
            x3_playerScriptControlEnd();
            return 1;
        }
        dispModel = x3_RgDispModelFindByKey(modelKey);
        actor = x3_rgDispModelGetActorId(modelKey);
        if (actor != 0) {
            instanceSlot = x3_slotFindActorBinding(actor);
            if (instanceSlot != -1) {
                x3_slotEndScriptControl(instanceSlot);
                if (dispModel != 0) {
                    dispModel->stateBits &= ~MODEL_STATE_BEHAVIOUR_OFF;
                }
                return 1;
            }
        } else {
            return 1;
        }
    }
    x3_sbSlotJumpRequest(thread, 2);
    return 0;
}

/* Script native motion(modelKey, ...): six arguments, plays a motion on the character or the player and clears 0x20 of
   the scripted-move flags of section 8. */
s32 x3_enepcMotion(SbThread *thread, int *status) {
    MotionRequest request;
    s32 modelKey;
    RgDispModel *dispModel;
    s32 instanceSlot;
    ScriptMoveRecord *moveBlock;

    if (x3_VM_PLUGIN_CNT_GET(thread) == 6) {
        modelKey = x3_vmArgGet(thread, 1);
        dispModel = x3_RgDispModelFindByKey(modelKey);
        if (dispModel != 0 && (dispModel->actor != 0 || modelKey == 0)) {
            instanceSlot = x3_slotFindActorBinding(dispModel->actor);
            if (instanceSlot == -1 && modelKey != 0) {
                return 1;
            }
            request.motion = x3_vmArgGet(thread, 2);
            if (x3_vmArgTagGet(thread, 3) != 0) {
                request.speedPercent = x3_vmArgGet(thread, 3);
            } else {
                request.speedPercent = 100;
            }
            if (x3_vmArgTagGet(thread, 4) != 0) {
                request.startFramePlusOne = x3_vmArgGet(thread, 4) + 1;
            } else {
                request.startFramePlusOne = 0;
            }
            if (x3_vmArgTagGet(thread, 5) != 0) {
                request.endFramePlusOne = x3_vmArgGet(thread, 5) + 1;
            } else {
                request.endFramePlusOne = 0;
            }
            request.useBlend = x3_vmArgGet(thread, 6);
            if (modelKey == 0) {
                x3_actorApplyMotionRequest(x3_playerActorGet(), x3_playerMotionTableGet(), &request);
                moveBlock = (ScriptMoveRecord *)x3_playerLookBlockGet();
            } else {
                x3_actorApplyMotionRequest(x3_slotBindingActor(x3_slotBindingFetch(instanceSlot)),
                                           (u8 *)x3_slotSectionGet(instanceSlot, 0, 2) + 24, &request);
                moveBlock = (ScriptMoveRecord *)x3_slotSectionGet(instanceSlot, 0, 8);
            }
            moveBlock->moveFlags &= 0xffdf;
            return 1;
        }
    }
    x3_sbSlotJumpRequest(thread, 2);
    return 0;
}

/* Script native lookat(modelKey, ...): five arguments, writes the look-at target and offset into section 8 of the
   character or of the player. */
s32 x3_enepcLookAt(SbThread *thread, int *status) {
    ScriptMoveSpec spec;
    s32 modelKey;
    XenoActor *actor;
    s32 instanceSlot;
    ScriptMoveRecord *moveBlock;

    if (x3_VM_PLUGIN_CNT_GET(thread) == 5) {
        modelKey = x3_vmArgGet(thread, 1);
        actor = x3_rgDispModelGetActorId(modelKey);
        if (actor == 0) {
            return 1;
        }
        instanceSlot = x3_slotFindActorBinding(actor);
        if (instanceSlot != -1 || modelKey == 0) {
            memset(&spec, 0, sizeof(spec));
            spec.kind = 0;
            if (x3_vmArgTagGet(thread, 2) != 0) {
                spec.key = x3_vmArgGet(thread, 2);
            } else {
                spec.key = -1;
            }
            spec.unk_08 = x3_vmArgGet(thread, 3);
            spec.unk_0C = x3_vmArgGet(thread, 4);
            spec.tail.unk_10 = x3_vmArgGet(thread, 5);
            if (modelKey == 0) {
                moveBlock = (ScriptMoveRecord *)x3_playerLookBlockGet();
            } else {
                moveBlock = (ScriptMoveRecord *)x3_slotSectionGet(instanceSlot, 0, 8);
            }
            x3_npcScriptMoveFromSpec(moveBlock, &spec);
            return 1;
        }
    }
    x3_sbSlotJumpRequest(thread, 2);
    return 0;
}

/* Script native move(modelKey, ...): eight arguments, writes the move target and frame count into section 8 of the
   character or of the player. The first three values default to the current position times 100. */
s32 x3_enepcMove(SbThread *thread, int *status) {
    ScriptMoveSpec spec;
    s32 modelKey;
    XenoActor *actor;
    XenoActor *positionActor;
    s32 instanceSlot;
    ScriptMoveRecord *moveBlock;

    if (x3_VM_PLUGIN_CNT_GET(thread) == 8) {
        modelKey = x3_vmArgGet(thread, 1);
        actor = x3_rgDispModelGetActorId(modelKey);
        if (actor == 0) {
            return 1;
        }
        instanceSlot = x3_slotFindActorBinding(actor);
        if (instanceSlot != -1 || modelKey == 0) {
            if (modelKey == 0) {
                positionActor = x3_playerActorGet();
            } else {
                positionActor = actor;
            }
            spec.kind = 1;
            if (x3_vmArgTagGet(thread, 2) != 0) {
                spec.key = x3_vmArgGet(thread, 2);
            } else {
                spec.key = (s32)(positionActor->position.x * 100.0f);
            }
            if (x3_vmArgTagGet(thread, 3) != 0) {
                spec.unk_08 = x3_vmArgGet(thread, 3);
            } else {
                spec.unk_08 = (s32)(positionActor->position.y * 100.0f);
            }
            if (x3_vmArgTagGet(thread, 4) != 0) {
                spec.unk_0C = x3_vmArgGet(thread, 4);
            } else {
                spec.unk_0C = (s32)(positionActor->position.z * 100.0f);
            }
            spec.tail.unk_10 = x3_vmArgGet(thread, 5);
            spec.unk_14 = x3_vmArgGet(thread, 6);
            spec.unk_18 = x3_vmArgGet(thread, 7);
            spec.unk_1C = x3_vmArgGet(thread, 8);
            if (modelKey == 0) {
                moveBlock = (ScriptMoveRecord *)x3_playerLookBlockGet();
            } else {
                moveBlock = (ScriptMoveRecord *)x3_slotSectionGet(instanceSlot, 0, 8);
            }
            x3_npcScriptMoveFromSpec(moveBlock, &spec);
            return 1;
        }
    }
    x3_sbSlotJumpRequest(thread, 2);
    return 0;
}

/* The two first words of a loaded resource: the offset of the first section and a flag word for it. */
typedef struct ActorPayloadWords {
    s32 baseOffset;    /* +0x00 */
    s32 sectionOffset; /* +0x04 */
} ActorPayloadWords;

/* Script native ExMotion(modelKey, payloadKey): stores the address of the first section of a loaded resource as the
   extra motion set of the actor (resource slot 5). */
s32 x3_enepcExMotion(SbThread *thread, int *status) {
    ActorPayloadWords *payloadRoot;
    s32 modelKey;
    s32 payloadKey;
    XenoActor *actor;
    s32 instanceSlot;
    void *payloadBlock;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    modelKey = x3_vmArgGet(thread, 1);
    payloadKey = x3_vmArgGet(thread, 2);
    actor = x3_rgDispModelGetActorId(modelKey);
    if (actor != 0) {
        instanceSlot = x3_slotFindActorBinding(actor);
        if (instanceSlot == -1 && modelKey != 0) {
            x3_sbSlotJumpRequest(thread, 2);
            return 0;
        }
        payloadBlock = x3_poolBlockFindByTag(0, 0, payloadKey, -1);
        if (payloadBlock == 0) {
            return 1;
        }
        x3_xcLocatePayload(&payloadRoot, payloadBlock);
        if (modelKey == 0) {
            actor = x3_playerActorGet();
        }
        actor->rsrc[XAct_Rsrc_5] = payloadRoot->sectionOffset != 0 ? (u8 *)payloadRoot + payloadRoot->baseOffset : 0;
        return 1;
    }
    return 1;
}

/* Script native defaultMotion(modelKey, entry, motion): changes one entry of the motion table of the character or of
   the player. */
s32 x3_enepcDefaultMotion(SbThread *thread, int *status) {
    MotionTableEdit edit;
    s32 modelKey;
    XenoActor *actor;
    s32 instanceSlot;

    if (x3_VM_PLUGIN_CNT_GET(thread) == 3) {
        modelKey = x3_vmArgGet(thread, 1);
        actor = x3_rgDispModelGetActorId(modelKey);
        if (actor != 0) {
            instanceSlot = x3_slotFindActorBinding(actor);
            if (instanceSlot != -1 || modelKey == 0) {
                edit.entry = x3_vmArgGet(thread, 2);
                edit.newMotion = x3_vmArgGet(thread, 3);
                if (modelKey == 0) {
                    x3_actorSetMotionTableEntry(x3_playerActorGet(), x3_playerMotionTableGet(), &edit);
                } else {
                    x3_actorSetMotionTableEntry(actor, (u8 *)x3_slotSectionGet(instanceSlot, 0, 2) + 0x18, &edit);
                }
                return 1;
            }
        } else {
            return 1;
        }
    }
    x3_sbSlotJumpRequest(thread, 2);
    return 0;
}

extern SbNativeMethod x3_enepcNativeTable[];

/* Registers the enepc native table under the module name enepc. */
void x3_enepcRegisterNatives(void) {
    x3_sbNativeOwnerAdd(x3_enepcModuleName, x3_enepcNativeTable);
}

SbNativeMethod x3_enepcNativeTable[13] = {
    {x3_enepcNameSetAlgoType, x3_enepcSetAlgoType, 3},
    {x3_enepcNameSetParams, x3_enepcSetParams, 2},
    {x3_enepcNameTalkAlgoType, x3_enepcTalkAlgoType, 2},
    {x3_enepcNameTalkStart, x3_enepcTalkStart, 1},
    {x3_enepcNameTalkEnd, x3_enepcTalkEnd, 1},
    {x3_enepcNamePause, x3_enepcPause, 1},
    {x3_enepcNameAction, x3_enepcAction, 1},
    {x3_enepcNameMotion, x3_enepcMotion, 6},
    {x3_enepcNameExMotion, x3_enepcExMotion, 2},
    {x3_enepcNameDefaultMotion, x3_enepcDefaultMotion, 3},
    {x3_enepcNameLookat, x3_enepcLookAt, 5},
    {x3_enepcNameMove, x3_enepcMove, 8},
    {0, 0, 0},
};
