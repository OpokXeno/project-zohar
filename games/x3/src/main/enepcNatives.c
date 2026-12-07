#include "common.h"
#include "main/xenoActor.h"
#include "main/sb_vm.h"
#include "main/actorMotionLength.h"
#include "main/xzSegmentBox.h"

#include "vu0_macro.h"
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

typedef int s32;

typedef float f32;

typedef short s16;

/* Owner record passed to the xenoActor channel helpers: the actor pointer at +4, a 16-bit slot at +0xC. */
struct XenoChannelOwner {
    u8 pad_00[4];
    XenoActor *actor;
    u8 pad_08[4];
    s16 channelSlot;
};

void x3_XenoActorSetBlendFrames(XenoActor *actor, f32 value);
void x3_XenoActorRequestLocalBlend(XenoActor *actor);
void x3_XenoActorSetModeInSlot(XenoActor *actor, u32 index, s32 slot);

/* Sets the channel value to 8, enables the channel and sets mode 0 in slot 0 of the owner's actor. */
void x3_xenoActorActivateChannel(struct XenoChannelOwner *owner) {
    x3_XenoActorSetBlendFrames(owner->actor, 8.0f);
    x3_XenoActorRequestLocalBlend(owner->actor);
    x3_XenoActorSetModeInSlot(owner->actor, 0, 0);
}

typedef struct SlotPose {
    u8 pad_00[0x14];
    f32 height;
    u8 pad_18[0x8];
    DoublewordAlignedVector4 origin;
} SlotPose;

typedef struct SlotBinding {
    u8 pad_00[4];
    SlotPose *pose;
} SlotBinding;

typedef union FloatBits {
    f32 asFloat;
    s32 asInt;
} FloatBits;

typedef struct ScriptMoveRecord {
    u16 talkFlags;
    u8 pad_02[6];
    u16 moveFlags;
    s16 lookAtTarget;
    u16 frameCount;
    u16 framesDone;
    Vector4 lookAtOffset;
    Vector4 moveTarget;
} ScriptMoveRecord;

typedef struct BindingFlagsView {
    union {
        u32 value;
        s32 signedValue;
    } flagBits;
    u8 pad_04[0x8];
    s16 slot;
} BindingFlagsView;

typedef struct ActorGroundBlock {
    u8 pad_00[0x30];
    f32 groundHeight;
} ActorGroundBlock;

typedef struct ActorModeBlock {
    u8 pad_00[0xC];
    u16 kind;
    s16 mode;
} ActorModeBlock;

typedef struct FieldAiWorkBlock {
    DoublewordAlignedVector4 position;
    Vector4 offset;
    u8 pad_20[0x20];
    f32 lengthScale;
    f32 deltaX;
    u8 pad_48[4];
    f32 deltaZ;
    f32 walkLimit;
    u8 pad_54[0x8];
    f32 stepLength;
    u8 pad_60[0x1C];
    ActorGroundBlock *groundBlock;
    ActorModeBlock *actorModeBlock;
    u8 pad_84[0x14];
    u8 *motionTable;
    SlotPose *pose;
    XenoActor *actor;
    Vector4 *direction;
    BindingFlagsView *binding;
    u8 pad_ac[4];
    s32 slotNumber;
    u8 pad_b4[4];
    ScriptMoveRecord *moveRecord;
    s16 slot;
} FieldAiWorkBlock;

struct FieldAiWorkBlock *x3_fieldAiWorkBlockGet(void);
SlotBinding *x3_slotBindingFetch(s32 slotNumber);
void x3_XenoActorSetFocusTarget(XenoActor *actor, struct FieldAiWorkBlock *state);
f32 x3_angleTurnTowardHeading(f32 x, f32 z, f32 angle, f32 extra);

typedef struct RgDispModelHeader {
    u8 pad_00[8];
    s32 flags;
} RgDispModelHeader;

f32 x3_MMathCalcLength(Vector4 *vector);
f32 x3_UnduCheck(Vector4 *position, Vector4 *direction, void *table);
void x3_pathAgentSetGoal(s16 slot, XenoActor *actor, Vector4 *target, u32 flags, f32 scale);
f32 x3_pathAgentRemainingLength(s16 slot);
void x3_pathAgentSetScale(s16 slot, f32 scale);
RgDispModelHeader *x3_RgDispModelFindByActor(XenoActor *actor);

// destination.xyz = minuend.xyz - subtrahend.xyz (VU0 vsub.xyz); destination.w is copied from the minuend.
static inline void actorSubXYZ(Vector4 *resultVector, Vector4 *minuendVector, Vector4 *subtrahendVector) {
    __asm__ __volatile__("lqc2 vf1, 0(%4)\n\tlqc2 vf2, 0(%5)\n\tvsub.xyz vf1, vf1, vf2\n\tsqc2 vf1, 0(%6)"
                         : "=m"(resultVector->x), "=m"(resultVector->y), "=m"(resultVector->z), "=m"(resultVector->w)
                         : "r"(minuendVector), "r"(subtrahendVector), "r"(resultVector));
}

// destination.xyz = source.xyz * scaleFactor (VU0 vmulx.xyz with the scale in vf2.x); w is copied from the source.
static inline void actorScaleXYZ(Vector4 *resultVector, Vector4 *sourceVector, f32 scaleFactor) {
    __asm__ __volatile__(
        "lqc2 vf1, 0(%5)\n\tmfc1 $8, %6\n\tqmtc2 $8, vf2\n\tvmulx.xyz vf1, vf1, vf2x\n\tsqc2 vf1, 0(%4)"
        : "=m"(resultVector->x), "=m"(resultVector->y), "=m"(resultVector->z), "=m"(resultVector->w)
        : "r"(resultVector), "r"(sourceVector), "f"(scaleFactor)
        : "$8");
}

/* Script-control handler of a paused character (override handler of the slot): reads the scripted-move flags of its
   section 8 each frame. Flag 1 computes the look-at point, flags 2, 4 and 8 move the character one step toward the
   move target (straight, along a route, flat), flag 0x20 picks the standing, walking or running motion from the step
   length and flag 0x10 turns the body toward the step. */
void x3_npcScriptedMoveUpdate(void) {
    struct FieldAiWorkBlock *work;
    ScriptMoveRecord *moveRecord;
    Vector4 *lookAtVector;
    RgDispModelHeader *dispModel;
    s32 didStep;
    s32 arrived;
    s32 motion;
    /* kept: pathValue carries both the step ratio and the ground height; one variable is shared. */
    f32 pathValue;
    f32 slotProgress;

    didStep = 0;
    arrived = 0;
    work = x3_fieldAiWorkBlockGet();
    moveRecord = work->moveRecord;
    if (moveRecord->moveFlags & 1) {
        lookAtVector = &moveRecord->lookAtOffset;
        if (moveRecord->lookAtTarget == -1) {
            work->position.x = 0.0f;
            work->position.y = 0.0f;
            work->position.z = 0.0f;
        } else if (moveRecord->lookAtTarget == 1000) {
            work->position = work->pose->origin;
            work->position.y += work->pose->height;
        } else {
            work->position = x3_slotBindingFetch(moveRecord->lookAtTarget)->pose->origin;
            work->position.y += x3_slotBindingFetch(moveRecord->lookAtTarget)->pose->height;
        }
        work->position.w = 1.0f;
        work->position.x += lookAtVector->x;
        work->position.y += lookAtVector->y;
        work->position.z += lookAtVector->z;
        if (!(work->binding->flagBits.value & 0x2000000)) {
            x3_XenoActorSetFocusTarget(work->actor, work);
        }
    }
    work->stepLength = 0.0f;
    if (moveRecord->moveFlags & 2) {
        Vector4 *moveTarget = &moveRecord->moveTarget;

        if (moveRecord->framesDone < moveRecord->frameCount) {
            if (moveRecord->framesDone == moveRecord->frameCount - 1) {
                actorSubXYZ(&work->offset, moveTarget, &work->actor->position);
                arrived = 1;
            } else {
                pathValue = 1.0f / (f32)(moveRecord->frameCount - moveRecord->framesDone);
                actorSubXYZ(&work->offset, moveTarget, &work->actor->position);
                actorScaleXYZ(&work->offset, &work->offset, pathValue);
                work->stepLength = x3_MMathCalcLength(&work->offset);
            }
            pathValue = x3_UnduCheck(&work->actor->position, &work->offset, work->actor->collision);
            if (pathValue != -1000.0f) {
                work->groundBlock->groundHeight = pathValue;
            }
            didStep = 1;
            moveRecord->framesDone++;
        }
    } else if (moveRecord->moveFlags & 4) {
        Vector4 *moveTarget = &moveRecord->moveTarget;

        if (moveRecord->framesDone == 0) {
            x3_pathAgentSetGoal(work->binding->slot, work->actor, moveTarget, 0x10000011, 0.001f);
            x3_pathAgentSetScale(work->binding->slot, 0.2f);
            moveRecord->framesDone++;
        } else if (moveRecord->framesDone <= moveRecord->frameCount) {
            slotProgress = x3_pathAgentRemainingLength(work->binding->slot);
            pathValue = 1.0f / (f32)(moveRecord->frameCount - moveRecord->framesDone + 1);
            if (moveRecord->framesDone == moveRecord->frameCount) {
                actorSubXYZ(&work->offset, moveTarget, &work->actor->position);
            } else {
                f32 stepLength = slotProgress * pathValue;
                work->stepLength = stepLength;
                actorScaleXYZ(&work->offset, work->direction, stepLength);
            }
            pathValue = x3_UnduCheck(&work->actor->position, &work->offset, work->actor->collision);
            if (pathValue != -1000.0f) {
                work->groundBlock->groundHeight = pathValue;
            }
            if (moveRecord->framesDone == moveRecord->frameCount) {
                x3_pathAgentSetGoal(work->binding->slot, work->actor, 0, 0x1021, 0.0f);
                arrived = 1;
            }
            didStep = 1;
            moveRecord->framesDone++;
        }
    } else if (moveRecord->moveFlags & 8) {
        Vector4 *moveTarget = &moveRecord->moveTarget;

        if (moveRecord->framesDone < moveRecord->frameCount) {
            if (moveRecord->framesDone == moveRecord->frameCount - 1) {
                actorSubXYZ(&work->offset, moveTarget, &work->actor->position);
                arrived = 1;
            } else {
                f32 stepScale = 1.0f / (f32)(moveRecord->frameCount - moveRecord->framesDone);
                actorSubXYZ(&work->offset, moveTarget, &work->actor->position);
                actorScaleXYZ(&work->offset, &work->offset, stepScale);
                work->stepLength = x3_MMathCalcLength(&work->offset);
            }
            Vu0SefAddVectorXYZ(&work->actor->position, &work->actor->position, &work->offset);
            ((FloatBits *)&work->offset.y)->asFloat = 0.0f;
            didStep = 1;
            moveRecord->framesDone++;
        }
    } else {
        pathValue = x3_UnduCheck(&work->actor->position, 0, work->actor->collision);
        if (pathValue != -1000.0f) {
            work->groundBlock->groundHeight = pathValue;
        }
    }
    if (moveRecord->moveFlags & 0x20) {
        dispModel = x3_RgDispModelFindByActor(work->actor);
        if (work->binding->flagBits.value & 0x4000000) {
            work->walkLimit = 0.2f;
        } else {
            work->walkLimit = 0.06f;
        }
        if (work->stepLength <= 0.002f) {
            if (dispModel != 0) {
                dispModel->flags &= ~0x10000;
            }
            motion = work->motionTable[24];
            x3_XenoActorSetMotion(work->actor, 10.0f, motion);
        } else if ((work->stepLength <= work->walkLimit || (moveRecord->moveFlags & 0x40)) &&
                   !(moveRecord->moveFlags & 0x80)) {
            if (dispModel != 0) {
                dispModel->flags |= 0x10000;
            }
            motion = work->motionTable[25];
            x3_XenoActorSetMotion(work->actor, 10.0f, motion);
        } else {
            if (dispModel != 0) {
                dispModel->flags |= 0x10000;
            }
            x3_XenoActorSetMotion(work->actor, 10.0f, work->motionTable[26]);
        }
        if (arrived) {
            moveRecord->moveFlags &= ~0x20;
        }
    }
    if (moveRecord->moveFlags & 0x10) {
        if (didStep) {
            work->actor->rotation.y =
                x3_angleTurnTowardHeading(work->offset.x, work->offset.z, work->actor->rotation.y, 0.23f);
        }
    }
}

void x3_pathAgentRequestReplan(s16 slot);

/* Clears bits 0 and 1 of the actor's resetFlags, sets the channel value to 10 and requests a new path for the owner's
   channel slot (pathAgentRequestReplan). */
void x3_xenoActorClearResetFlags(struct XenoChannelOwner *owner) {
    s32 remainingResetFlags;
    XenoActor *actor;

    actor = owner->actor;
    remainingResetFlags = actor->resetFlags & ~3;
    actor->resetFlags = remainingResetFlags;
    x3_XenoActorSetBlendFrames(actor, 10.0f);
    x3_pathAgentRequestReplan(owner->channelSlot);
}

void *x3_RgDispModelFindByKey(s32 dispModelIndex);
void x3_mapUnitFollowGround(void *model, f32 height);
u8 *x3_playerMotionTableGet(void);

/* The same handler for the player under script control: it reads the player's look and move block and the player's
   motion table (playerMotionTableGet()) and has no slot target in its look-at part. */
void x3_playerScriptedMoveUpdate(void) {
    struct FieldAiWorkBlock *work;
    ScriptMoveRecord *moveRecord;
    Vector4 *lookAtVector;
    RgDispModelHeader *dispModel;
    u8 *sceneBytes;
    s32 didStep;
    s32 arrived;
    s32 motion;
    /* kept: pathValue carries both the step ratio and the ground height; one variable is shared. */
    f32 pathValue;
    f32 ratio;
    f32 slotProgress;

    didStep = 0;
    arrived = 0;
    work = x3_fieldAiWorkBlockGet();
    moveRecord = work->moveRecord;
    if (moveRecord->moveFlags & 1) {
        lookAtVector = &moveRecord->lookAtOffset;
        if (moveRecord->lookAtTarget == -1 || moveRecord->lookAtTarget == 1000) {
            work->position.x = 0.0f;
            work->position.y = 0.0f;
            work->position.z = 0.0f;
        } else {
            work->position = x3_slotBindingFetch(moveRecord->lookAtTarget)->pose->origin;
            work->position.y += x3_slotBindingFetch(moveRecord->lookAtTarget)->pose->height;
        }
        work->position.w = 1.0f;
        work->position.x += lookAtVector->x;
        work->position.y += lookAtVector->y;
        work->position.z += lookAtVector->z;
        x3_XenoActorSetFocusTarget(work->actor, work);
    }
    work->stepLength = 0.0f;
    if (moveRecord->moveFlags & 2) {
        Vector4 *moveTarget = &moveRecord->moveTarget;

        if (moveRecord->framesDone < moveRecord->frameCount) {
            if (moveRecord->framesDone == moveRecord->frameCount - 1) {
                actorSubXYZ(&work->offset, moveTarget, &work->actor->position);
                arrived = 1;
            } else {
                pathValue = 1.0f / (f32)(moveRecord->frameCount - moveRecord->framesDone);
                actorSubXYZ(&work->offset, moveTarget, &work->actor->position);
                actorScaleXYZ(&work->offset, &work->offset, pathValue);
                work->stepLength = x3_MMathCalcLength(&work->offset);
            }
            pathValue = x3_UnduCheck(&work->actor->position, &work->offset, work->actor->collision);
            if (pathValue != -1000.0f) {
                x3_mapUnitFollowGround(x3_RgDispModelFindByKey(0), pathValue);
            }
            didStep = 1;
            moveRecord->framesDone++;
        }
    } else if (moveRecord->moveFlags & 4) {
        Vector4 *moveTarget = &moveRecord->moveTarget;

        if (moveRecord->framesDone == 0) {
            x3_pathAgentSetGoal(work->slot, work->actor, moveTarget, 0x10000011, 0.001f);
            x3_pathAgentSetScale(work->slot, 0.2f);
            moveRecord->framesDone++;
        } else if (moveRecord->framesDone <= moveRecord->frameCount) {
            slotProgress = x3_pathAgentRemainingLength(work->slot);
            ratio = 1.0f / (f32)(moveRecord->frameCount - moveRecord->framesDone + 1);
            if (moveRecord->framesDone == moveRecord->frameCount) {
                actorSubXYZ(&work->offset, moveTarget, &work->actor->position);
            } else {
                f32 stepLength = slotProgress * ratio;
                work->stepLength = stepLength;
                actorScaleXYZ(&work->offset, work->direction, stepLength);
            }
            x3_UnduCheck(&work->actor->position, &work->offset, work->actor->collision);
            if (moveRecord->framesDone == moveRecord->frameCount) {
                x3_pathAgentSetGoal(work->slot, work->actor, 0, 0x1021, 0.0f);
                arrived = 1;
            }
            didStep = 1;
            moveRecord->framesDone++;
        }
    } else if (moveRecord->moveFlags & 8) {
        Vector4 *moveTarget = &moveRecord->moveTarget;

        if (moveRecord->framesDone < moveRecord->frameCount) {
            if (moveRecord->framesDone == moveRecord->frameCount - 1) {
                actorSubXYZ(&work->offset, moveTarget, &work->actor->position);
                arrived = 1;
            } else {
                f32 stepScale = 1.0f / (f32)(moveRecord->frameCount - moveRecord->framesDone);
                actorSubXYZ(&work->offset, moveTarget, &work->actor->position);
                actorScaleXYZ(&work->offset, &work->offset, stepScale);
                work->stepLength = x3_MMathCalcLength(&work->offset);
            }
            Vu0SefAddVectorXYZ(&work->actor->position, &work->actor->position, &work->offset);
            ((FloatBits *)&work->offset.y)->asFloat = 0.0f;
            didStep = 1;
            moveRecord->framesDone++;
        }
    } else {
        x3_UnduCheck(&work->actor->position, 0, work->actor->collision);
    }
    if (moveRecord->moveFlags & 0x20) {
        sceneBytes = x3_playerMotionTableGet();
        dispModel = x3_RgDispModelFindByActor(work->actor);
        if (moveRecord->moveFlags & 0x100) {
            work->walkLimit = 0.2f;
        } else {
            work->walkLimit = 0.07f;
        }
        if (work->stepLength <= 0.002f) {
            if (dispModel != 0) {
                dispModel->flags &= ~0x10000;
            }
            motion = sceneBytes[0];
            x3_XenoActorSetMotion(work->actor, 10.0f, motion);
        } else if ((work->stepLength <= work->walkLimit || (moveRecord->moveFlags & 0x40)) &&
                   !(moveRecord->moveFlags & 0x80)) {
            if (dispModel != 0) {
                dispModel->flags |= 0x10000;
            }
            motion = sceneBytes[1];
            x3_XenoActorSetMotion(work->actor, 10.0f, motion);
        } else {
            if (dispModel != 0) {
                dispModel->flags |= 0x10000;
            }
            x3_XenoActorSetMotion(work->actor, 10.0f, sceneBytes[2]);
        }
        if (arrived) {
            moveRecord->moveFlags &= ~0x20;
        }
    }
    if (moveRecord->moveFlags & 0x10) {
        if (didStep) {
            work->actor->rotation.y =
                x3_angleTurnTowardHeading(work->offset.x, work->offset.z, work->actor->rotation.y, 0.23f);
        }
    }
}

s16 *x3_slotSectionGet(s32 index, s32 kind, s32 slot);

/* Writes the low 16 bits of unmaskedValue as the talk flags of the slot (section 8, enepc.talkAlgoType) and returns 1.
 */
s32 x3_npcSetTalkFlags(s32 entryNumber, s32 unmaskedValue) {
    s32 storedHalfword;

    storedHalfword = unmaskedValue & 0xFFFF;
    *x3_slotSectionGet(entryNumber, 0, 8) = storedHalfword;
    return 1;
}

typedef struct TalkBlock {
    u16 talkFlags; /* +0x00 */
    u16 partner;   /* +0x02, 1000 selects the actor's own binding */
    u16 phase;     /* +0x04 */
    s16 countdown; /* +0x06 */
} TalkBlock;

typedef struct SlotMotionState {
    unsigned char unmodeled_00[0xC];
    u16 mode;     /* +0x0C, 32 selects the copy path */
    u16 modeWord; /* +0x0E */
    unsigned char unmodeled_10[0x50 - 0x10];
    union {
        f32 f;
        s32 i;
    } savedValue; /* +0x50 */
} SlotMotionState;

typedef struct TalkMotionBytes {
    unsigned char unmodeled_00[0x18];
    u8 idleMotion; /* +0x18 */
    unsigned char unmodeled_19[0x1B - 0x19];
    u8 talkMotion; /* +0x1B */
    unsigned char unmodeled_1C[0x1D - 0x1C];
    u8 greetingMotion; /* +0x1D */
} TalkMotionBytes;

typedef struct TalkActorView {
    unsigned char unmodeled_00[0x54];
    union {
        f32 f;
        s32 i;
    } posY; /* +0x54 */
} TalkActorView;

typedef struct PartnerPose PartnerPose;

typedef struct TalkWorkBlock {
    f32 posX; /* +0x00 */
    union {
        f32 f;
        s32 i;
    } posY;   /* +0x04 */
    f32 posZ; /* +0x08 */
    unsigned char unmodeled_0C[0x58 - 0x0C];
    f32 blendValue; /* +0x58 */
    unsigned char unmodeled_5C[0x80 - 0x5C];
    SlotMotionState *motionState; /* +0x80 */
    unsigned char unmodeled_84[0x98 - 0x84];
    TalkMotionBytes *motionTable; /* +0x98 */
    PartnerPose *ownPose;         /* +0x9C */
    TalkActorView *actor;         /* +0xA0 */
    unsigned char unmodeled_A4[0xA8 - 0xA4];
    s32 *flagWordPtr; /* +0xA8 */
    unsigned char unmodeled_AC[0xB8 - 0xAC];
    TalkBlock *talkBlock; /* +0xB8 */
} TalkWorkBlock;

typedef struct SlotBindingCell {
    unsigned char unmodeled_00[0x4];
    PartnerPose *pose; /* +0x04 */
} SlotBindingCell;

struct PartnerPose {
    unsigned char unmodeled_00[0x14];
    f32 offsetY; /* +0x14 */
    unsigned char unmodeled_18[0x20 - 0x18];
    DoublewordAlignedVector4 pivot; /* +0x20 */
};

/* Talk handler of a character (override handler of the slot), run each frame from the talk flags of section 8: the
   one-shot start (flag 4), the greeting with its countdown (flag 0x10), the talk or idle motion (flag 1 or 0), turning
   toward the partner (flag 2) and looking at the partner's head (flag 8). */
void x3_npcTalkUpdate(s32 actorHandle) {
    TalkWorkBlock *actorState;
    TalkBlock *talkBlock;
    PartnerPose *partnerPose;
    TalkActorView *actor;
    s16 countdown;

    actorState = (TalkWorkBlock *)x3_fieldAiWorkBlockGet();
    talkBlock = actorState->talkBlock;
    if (talkBlock->partner == 1000) {
        partnerPose = actorState->ownPose;
    } else {
        partnerPose = ((SlotBindingCell *)x3_slotBindingFetch(talkBlock->partner))->pose;
    }
    if ((talkBlock->talkFlags & 4) != 0 && talkBlock->phase == 0) {
        if (actorState->motionState->mode == 32) {
            actorState->motionState->savedValue.f = actorState->actor->posY.f;
            actorState->motionState->modeWord = 7;
        }
        talkBlock->phase = 1;
    }
    if ((talkBlock->talkFlags & 0x10) != 0) {
        countdown = talkBlock->countdown;
        if (countdown >= 0) {
            if (countdown == 0) {
                talkBlock->countdown = x3_actorMotionLength((struct ActorMotionView *)actorState->actor,
                                                         actorState->motionTable->greetingMotion) -
                                       1;
                x3_XenoActorSetMotion(actorState->actor,
                                   x3_actorMotionBlendTime((struct ActorMotionView *)actorState->actor,
                                                        actorState->motionTable->greetingMotion),
                                   actorState->motionTable->greetingMotion);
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
        x3_XenoActorSetMotion(actorState->actor, 10.0f, actorState->motionTable->talkMotion);
    } else {
        x3_XenoActorSetMotion(actorState->actor, 10.0f, actorState->motionTable->idleMotion);
    }
    if ((talkBlock->talkFlags & 2) != 0) {
        actorState->blendValue = 0.1f;
        actor = actorState->actor;
        Vu0SubVectorXYZ12(actorState, &partnerPose->pivot, (u8 *)actor + 32);
        actorState->actor->posY.f =
            x3_angleTurnTowardHeading(actorState->posX, actorState->posZ, actor->posY.f, actorState->blendValue);
    }
    if ((talkBlock->talkFlags & 8) != 0) {
        *(DoublewordAlignedVector4 *)actorState = partnerPose->pivot;
        actorState->posY.f += partnerPose->offsetY;
        if ((*actorState->flagWordPtr & 0x2000000) == 0) {
            x3_XenoActorSetFocusTarget(actorState->actor, actorState);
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

float x3_MMathCalcDistSquared(const Vector4 *fromPoint, const Vector4 *toPoint);
f32 x3_xglSin(f32 angle);
f32 x3_xglCos(f32 angle);
s32 x3_xzDotWithinLimit(Vector4 *firstDirection, Vector4 *secondDirection, f32 walkLimit);
void x3_slotDisarm(s32 slotNumber);

/* Reaction-rule handler (section 6 rules, action 2): plays the motion of the first rule whose slot is within range,
   looks at that slot and turns toward it. The character never chases; it stops and watches. When no rule matches any
   more, the handler disarms itself. */
void x3_npcReactionRuleUpdate(void) {
    struct FieldAiWorkBlock *work;
    ReactionRuleList *ruleList;
    SlotPose *pose;
    s32 i;
    s32 motion;
    s32 slotId;
    s32 ruleCount;

    work = x3_fieldAiWorkBlockGet();
    ruleList = (ReactionRuleList *)x3_slotSectionGet(work->slotNumber, 0, 6);
    ruleCount = ruleList->count;
    for (i = 0; i < ruleCount; i++) {
        slotId = ruleList->slots[i];
        if (slotId == 0) {
            pose = work->pose;
        } else {
            pose = x3_slotBindingFetch(slotId)->pose;
        }
        if (x3_MMathCalcDistSquared(&pose->origin, &work->actor->position) < ruleList->radiusSquared) {
            motion = ruleList->motions[i];
            if (motion == 255) {
                motion = work->motionTable[24];
                x3_XenoActorSetMotion(work->actor, 10.0f, motion);
            } else if (motion >= 50) {
                x3_XenoActorSetMotion(work->actor, 10.0f, motion);
            } else {
                s32 sceneIndex = motion + 24;

                x3_XenoActorSetMotion(work->actor, 10.0f, work->motionTable[sceneIndex]);
            }
            work->position = pose->origin;
            work->position.y += pose->height;
            if (!(work->binding->flagBits.value & 0x2000000)) {
                x3_XenoActorSetFocusTarget(work->actor, work);
            }
            work->deltaX = pose->origin.x - work->actor->position.x;
            work->deltaZ = pose->origin.z - work->actor->position.z;
            work->lengthScale = work->deltaX * work->deltaX + work->deltaZ * work->deltaZ;
            work->lengthScale = 1.0f / __builtin_sqrtf(work->lengthScale);
            work->position.x = work->deltaX * work->lengthScale;
            work->position.z = work->deltaZ * work->lengthScale;
            work->offset.x = x3_xglSin(work->actor->rotation.y);
            work->offset.z = x3_xglCos(work->actor->rotation.y);
            if (!x3_xzDotWithinLimit(&work->offset, &work->position, x3_xglCos(1.0471976f) + 1.0f)) {
                actorSubXYZ(&work->position, &pose->origin, &work->actor->position);
                work->actor->rotation.y =
                    x3_angleTurnTowardHeading(work->position.x, work->position.z, work->actor->rotation.y, 0.1f);
            }
            return;
        }
    }
    if (work->moveRecord->talkFlags & 4) {
        if (work->actorModeBlock->kind == 32) {
            work->actorModeBlock->mode = 7;
        }
    }
    x3_slotDisarm(work->slotNumber);
    /* kept: the trailing i = ruleCount decides the emitted order; removing it is NOTSTRICT. */
    i = ruleCount;
}

/* Sets bits 0 and 1 of the actor's resetFlags and sets the channel value to 0. */
void x3_xenoActorSetResetFlags(struct XenoChannelOwner *owner) {
    s32 combinedResetFlags;
    XenoActor *actor;

    actor = owner->actor;
    combinedResetFlags = actor->resetFlags | 3;
    actor->resetFlags = combinedResetFlags;
    x3_XenoActorSetBlendFrames(actor, 0.0f);
}

typedef struct ActorSlotState {
    unsigned char unmodeled_00[0x90];
    void *slotRecord; /* +0x90 */
    unsigned char unmodeled_94[0xB0 - 0x94];
    s32 slotNumber; /* +0xB0 */
} ActorSlotState;

typedef struct SlotRecordVector {
    unsigned char unmodeled_00[0x10];
    f32 vector[3]; /* +0x10 */
} SlotRecordVector;

/* Clears the three-float vector of the slot record that slotSectionGet(slot, 0, 1) returns. */
void x3_slotRecordClearVector(void) {
    ActorSlotState *actorSlotState;
    SlotRecordVector *slotVector;
    f32 zeroVector;

    actorSlotState = (ActorSlotState *)x3_fieldAiWorkBlockGet();
    actorSlotState->slotRecord = x3_slotSectionGet(actorSlotState->slotNumber, 0, 1);
    slotVector = actorSlotState->slotRecord;
    zeroVector = 0.0f;
    slotVector->vector[2] = zeroVector;
    slotVector->vector[1] = zeroVector;
    slotVector->vector[0] = zeroVector;
}

/* View of an actor: the reset flags word at +0x4EC. */
typedef struct ActorFlagsView {
    unsigned char unk_0000[0x4EC];
    s32 resetFlags;
} ActorFlagsView;

/* Object whose word at +0x04 is the actor pointer. */
typedef struct EnepcObject {
    unsigned char unk_00[0x4];
    struct ActorFlagsView *actor;
} EnepcObject;

/* Clears bits 0 and 1 of the actor's reset flags. */
void x3_sbNativeActorClearResetFlags(EnepcObject *enepcObject) {
    ActorFlagsView *actor;

    actor = enepcObject->actor;
    actor->resetFlags &= ~3;
}

s32 x3_VM_PLUGIN_CNT_GET(s32 index);
s32 x3_vmArgGet(s32 vm, s32 argIndex);
s32 x3_rgDispModelGetActorId(s32 argument);
s32 x3_slotFindActorBinding(s32 actorId);
void x3_sbSlotJumpRequest(s32 index, s32 mode);

typedef struct DispModelView {
    s32 modelFlags; /* +0x00 */
    unsigned char unmodeled_04[0x08 - 0x04];
    u16 sceneFlags; /* +0x08 */
    unsigned char unmodeled_0A[0x10 - 0x0A];
    s32 modelKind; /* +0x10 */
} DispModelView;

s32 x3_slotSetBehaviour(s32 slotNumber, s32 first, s32 second, s32 mode);
void x3_slotSetValueSelector(s32 value, s32 which);
void x3_slotApplyPendingFlags(s32 stream);

/* Script native setAlgoType(modelKey, behaviourType, radiusPercent): gives the character a behaviour type and a
   territory radius; a failed lookup or a refused type sends jump request 2. */
s32 x3_enepcSetAlgoType(s32 vm) {
    s32 modelKey;
    s32 behaviourType;
    s32 radiusPercent;
    s32 actorId;
    s32 instanceSlot;
    s32 emitFlags;
    DispModelView *dispModel;

    if (x3_VM_PLUGIN_CNT_GET(vm) != 3) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    modelKey = x3_vmArgGet(vm, 1);
    behaviourType = x3_vmArgGet(vm, 2);
    radiusPercent = x3_vmArgGet(vm, 3);
    actorId = x3_rgDispModelGetActorId(modelKey);
    if (actorId != 0) {
        instanceSlot = x3_slotFindActorBinding(actorId);
        if (instanceSlot != -1) {
            dispModel = (DispModelView *)x3_RgDispModelFindByKey(modelKey);
            emitFlags = (dispModel->modelKind == 4);
            emitFlags = (dispModel->modelFlags & 0x100) ? (emitFlags | 2) : emitFlags;
            if (x3_slotSetBehaviour(instanceSlot, behaviourType, radiusPercent, emitFlags) == 0) {
                x3_sbSlotJumpRequest(vm, 2);
                return 0;
            }
            x3_slotSetValueSelector(instanceSlot, 0);
            x3_slotApplyPendingFlags(instanceSlot);
        } else {
            x3_sbSlotJumpRequest(vm, 2);
            return 0;
        }
    }
    return 1;
}

s32 x3_vmArgTagGet(s32 vm, s32 index);

/* Script native setParams(modelKey, kind, ...): sets one group of behaviour parameters with the values and tags that
   follow; an argument-count mismatch sends jump request 2. */
s32 x3_enepcSetParams(s32 vm) {
    s32 modelKey;
    s32 kind;
    s32 actorId;
    s32 instanceSlot;
    u32 expectedArgCount;
    s32 paramValues[8];
    s32 paramTags[8];
    u32 vmArgNumber;
    u32 setupArgByteOffset;

    if (x3_VM_PLUGIN_CNT_GET(vm) >= 2) {
        modelKey = x3_vmArgGet(vm, 1);
        kind = x3_vmArgGet(vm, 2);
        actorId = x3_rgDispModelGetActorId(modelKey);
        if (actorId != 0) {
            instanceSlot = x3_slotFindActorBinding(actorId);
            if (instanceSlot != -1) {
                expectedArgCount = x3_slotBehaviourParamsArgCount(instanceSlot, kind);
                if (x3_VM_PLUGIN_CNT_GET(vm) == expectedArgCount) {
                    vmArgNumber = 3;
                    if (expectedArgCount >= vmArgNumber) {
                        setupArgByteOffset = 0;
                        for (; vmArgNumber <= expectedArgCount; vmArgNumber++) {
                            *(s32 *)((u8 *)paramValues + setupArgByteOffset) = x3_vmArgGet(vm, vmArgNumber);
                            *(s32 *)((u8 *)paramTags + setupArgByteOffset) = x3_vmArgTagGet(vm, vmArgNumber);
                            setupArgByteOffset += 4;
                        }
                    }
                    if (x3_slotSetBehaviourParams(instanceSlot, kind, paramValues, paramTags) != 0) {
                        return 1;
                    }
                }
            }
        } else {
            return 1;
        }
    }
    x3_sbSlotJumpRequest(vm, 2);
    return 0;
}

/* Script native talkAlgoType(modelKey, value): writes the 16-bit talk flags of the character's section 8. */
s32 x3_enepcTalkAlgoType(s32 vm) {
    s32 modelKey;
    u16 halfwordValue;
    s32 actorId;
    s32 instanceSlot;

    if (x3_VM_PLUGIN_CNT_GET(vm) != 2) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    modelKey = x3_vmArgGet(vm, 1);
    halfwordValue = x3_vmArgGet(vm, 2);
    actorId = x3_rgDispModelGetActorId(modelKey);
    if (actorId != 0) {
        instanceSlot = x3_slotFindActorBinding(actorId);
        if (instanceSlot != -1) {
            x3_npcSetTalkFlags(instanceSlot, halfwordValue);
        } else {
            x3_sbSlotJumpRequest(vm, 2);
            return 0;
        }
    }
    return 1;
}

void x3_slotArmTalkHandler(s32 turnTarget);
void x3_rgDispModelSetTurnToward(s32 turnFlag, s32 argument);

/* Script native talkStart(modelKey): arms the talk handler of the character and turns the player toward it. */
s32 x3_enepcTalkStart(s32 vm) {
    s32 jumpCode;
    s32 modelKey;
    s32 actorId;
    s32 instanceSlot;

    if (x3_VM_PLUGIN_CNT_GET(vm) != 1) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    modelKey = x3_vmArgGet(vm, 1);
    actorId = x3_rgDispModelGetActorId(modelKey);
    if (actorId != 0) {
        instanceSlot = x3_slotFindActorBinding(actorId);
        jumpCode = 2;
        if (instanceSlot != -1) {
            x3_slotArmTalkHandler(instanceSlot);
            x3_rgDispModelSetTurnToward(1, modelKey);
        } else {
            x3_sbSlotJumpRequest(vm, jumpCode);
            return 0;
        }
    }
    return 1;
}

void x3_slotDisarmTalkHandler(s32 slotNumber);

/* Script native talkEnd(modelKey): disarms the talk handler of the character and ends the player's turn toward it. */
s32 x3_enepcTalkEnd(s32 vm) {
    s32 modelKey;
    s32 actorId;
    s32 instanceSlot;

    if (x3_VM_PLUGIN_CNT_GET(vm) != 1) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    modelKey = x3_vmArgGet(vm, 1);
    actorId = x3_rgDispModelGetActorId(modelKey);
    if (actorId != 0) {
        instanceSlot = x3_slotFindActorBinding(actorId);
        if (instanceSlot != -1) {
            x3_slotDisarmTalkHandler(instanceSlot);
            x3_rgDispModelSetTurnToward(0, modelKey);
        } else {
            x3_sbSlotJumpRequest(vm, 2);
            return 0;
        }
    }
    return 1;
}

typedef struct RgDispModelRecord {
    s32 modelFlags;                        /* +0x00 */
    unsigned char unmodeled_04[0x8 - 0x4]; /* +0x04 */
    unsigned short stateHalf;              /* +0x08 */
} RgDispModelRecord;

void x3_slotBeginScriptControl(s32 actorSlot);
void x3_playerScriptControlBegin(void);
RgDispModelRecord *x3_playerLookBlockGet(void);

/* Script native pause(thread, modelKey): puts the character under script control, or the player when the key is 0. */
s32 x3_enepcPause(SbThread *thread) {
    s32 modelKey;
    s32 actorId;
    s32 instanceSlot;
    RgDispModelRecord *dispModel;
    if (x3_VM_PLUGIN_CNT_GET(thread) == 1) {
        modelKey = x3_vmArgGet(thread, 1);
        if (modelKey != 0) {
            actorId = x3_rgDispModelGetActorId(modelKey);
            if (actorId != 0) {
                instanceSlot = x3_slotFindActorBinding(actorId);
                if (instanceSlot != -1) {
                    x3_slotBeginScriptControl(instanceSlot);
                    return 1;
                }
            } else {
                return 1;
            }
        } else {
            goto motionTable;
        }
    }
    x3_sbSlotJumpRequest(thread, 2);
    return 0;
motionTable:
    x3_playerScriptControlBegin();
    dispModel = (RgDispModelRecord *)x3_RgDispModelFindByKey(0);
    dispModel->modelFlags |= 0x80000;
    if (dispModel->modelFlags & 0x100) {
        ((RgDispModelRecord *)x3_playerLookBlockGet())->stateHalf |= 0x100;
    }
    return 1;
}

void x3_slotEndScriptControl(s32 instanceSlot);
s32 x3_playerActorGet(void);
void x3_tiMRStateSetPosition(void *motionState, float position);
void x3_playerScriptControlEnd(void);

/* Script native action(vm, modelKey): gives the character back to its behaviour (clears the 0x10000 flag of its model);
   key 0 does the same for the player. */
s32 x3_enepcAction(s32 vm) {
    s32 modelKey;
    s32 actorId;
    s32 instanceSlot;
    s32 *dispModelWords;

    if (x3_VM_PLUGIN_CNT_GET(vm) == 1) {
        modelKey = x3_vmArgGet(vm, 1);
        if (modelKey == 0) {
            goto no_model;
        }
        dispModelWords = x3_RgDispModelFindByKey(modelKey);
        actorId = x3_rgDispModelGetActorId(modelKey);
        if (actorId != 0) {
            instanceSlot = x3_slotFindActorBinding(actorId);
            if (instanceSlot != -1) {
                x3_slotEndScriptControl(instanceSlot);
                if (dispModelWords != 0) {
                    dispModelWords[2] &= 0xfffeffff;
                }
                return 1;
            }
        } else {
            return 1;
        }
    }
    x3_sbSlotJumpRequest(vm, 2);
    return 0;
no_model: {
    s32 *defaultModelWords;
    s32 sceneWord;

    defaultModelWords = x3_RgDispModelFindByKey(0);
    sceneWord = x3_playerActorGet();
    if (defaultModelWords != 0) {
        defaultModelWords[2] &= 0xfffeffff;
        defaultModelWords[0] &= 0xfff7ffff;
    }
    if (sceneWord != 0) {
        *(s32 *)(sceneWord + 1260) &= 0xfffffffd;
        x3_tiMRStateSetPosition((void *)(sceneWord + 1392), 0.0f);
        *(float *)(sceneWord + 1396) = 1.0f;
    }
    x3_playerScriptControlEnd();
    return 1;
}
}

void x3_actorApplyMotionRequest(s32 record, s32 instance, s32 *spec);

/* Script native motion(vm, ...): six arguments; plays a motion on the character or the player and clears 0x20 of the
   scripted-move flags at +8 of section 8. */
s32 x3_enepcMotion(s32 vm) {
    s32 spec[5];
    s32 modelKey;
    s32 *dispModelWords;
    s32 instanceSlot;
    s32 *binding;
    s16 *moveBlock;

    if (x3_VM_PLUGIN_CNT_GET(vm) == 6) {
        modelKey = x3_vmArgGet(vm, 1);
        dispModelWords = x3_RgDispModelFindByKey(modelKey);
        if (dispModelWords[9] != 0 || modelKey == 0) {
            instanceSlot = x3_slotFindActorBinding(dispModelWords[9]);
            if (instanceSlot == -1 && modelKey != 0) {
                return 1;
            }
            spec[0] = x3_vmArgGet(vm, 2);
            if (x3_vmArgTagGet(vm, 3) != 0) {
                spec[1] = x3_vmArgGet(vm, 3);
            } else {
                spec[1] = 100;
            }
            if (x3_vmArgTagGet(vm, 4) != 0) {
                spec[2] = x3_vmArgGet(vm, 4) + 1;
            } else {
                spec[2] = 0;
            }
            if (x3_vmArgTagGet(vm, 5) != 0) {
                spec[3] = x3_vmArgGet(vm, 5) + 1;
            } else {
                spec[3] = 0;
            }
            spec[4] = x3_vmArgGet(vm, 6);
            if (modelKey == 0) {
                x3_actorApplyMotionRequest(x3_playerActorGet(), x3_playerMotionTableGet(), spec);
                moveBlock = (s16 *)x3_playerLookBlockGet();
            } else {
                binding = (s32 *)x3_slotBindingFetch(instanceSlot);
                x3_actorApplyMotionRequest(binding[1], (s32)x3_slotSectionGet(instanceSlot, 0, 2) + 24, spec);
                moveBlock = x3_slotSectionGet(instanceSlot, 0, 8);
            }
            *(u16 *)((u8 *)moveBlock + 8) &= 0xffdf;
            goto request_done;
        }
    }
    x3_sbSlotJumpRequest(vm, 2);
    return 0;
request_done:
    return 1;
}

void x3_npcScriptMoveFromSpec(s32 drawState, s32 *spec);

/* Script native lookat(vm, ...): five arguments; writes the look-at target and offset into section 8 of the character
   or of the player. */
s32 x3_enepcLookAt(s32 vm) {
    s32 spec[5];
    s32 modelKey;
    s32 actorId;
    s32 instanceSlot;
    s32 moveBlock;

    if (x3_VM_PLUGIN_CNT_GET(vm) == 5) {
        modelKey = x3_vmArgGet(vm, 1);
        actorId = x3_rgDispModelGetActorId(modelKey);
        if (actorId == 0) {
            goto request_granted;
        }
        instanceSlot = x3_slotFindActorBinding(actorId);
        if (instanceSlot != -1 || modelKey == 0) {
            spec[0] = 0;
            if (x3_vmArgTagGet(vm, 2) != 0) {
                spec[1] = x3_vmArgGet(vm, 2);
            } else {
                spec[1] = -1;
            }
            spec[2] = x3_vmArgGet(vm, 3);
            spec[3] = x3_vmArgGet(vm, 4);
            spec[4] = x3_vmArgGet(vm, 5);
            if (modelKey == 0) {
                moveBlock = x3_playerLookBlockGet();
            } else {
                moveBlock = (s32)x3_slotSectionGet(instanceSlot, 0, 8);
            }
            x3_npcScriptMoveFromSpec(moveBlock, spec);
            return 1;
        }
    }
    x3_sbSlotJumpRequest(vm, 2);
    return 0;
request_granted:
    return 1;
}

union FloatWordView {
    float f;
    s32 w;
};

/* Script native move(vm, ...): eight arguments; writes the move target and frame count into section 8 of the character
   or of the player; the first three floats default to the current vector at +0, +4 and +8, scaled by 100. */
s32 x3_enepcMove(s32 vm) {
    s32 spec[8];
    s32 modelKey;
    s32 actorId;
    s32 instanceSlot;
    s32 vectorAddress;
    s32 moveBlock;

    if (x3_VM_PLUGIN_CNT_GET(vm) == 8) {
        modelKey = x3_vmArgGet(vm, 1);
        actorId = x3_rgDispModelGetActorId(modelKey);
        if (actorId == 0) {
            goto request_done;
        }
        instanceSlot = x3_slotFindActorBinding(actorId);
        if (instanceSlot != -1 || modelKey == 0) {
            if (modelKey == 0) {
                vectorAddress = x3_playerActorGet() + 32;
            } else {
                vectorAddress = actorId + 32;
            }
            spec[0] = 1;
            if (x3_vmArgTagGet(vm, 2) != 0) {
                spec[1] = x3_vmArgGet(vm, 2);
            } else {
                spec[1] = (s32)(((union FloatWordView *)(vectorAddress + 0))->f * 100.0f);
            }
            if (x3_vmArgTagGet(vm, 3) != 0) {
                spec[2] = x3_vmArgGet(vm, 3);
            } else {
                spec[2] = (s32)(((union FloatWordView *)(vectorAddress + 4))->f * 100.0f);
            }
            if (x3_vmArgTagGet(vm, 4) != 0) {
                spec[3] = x3_vmArgGet(vm, 4);
            } else {
                spec[3] = (s32)(((union FloatWordView *)(vectorAddress + 8))->f * 100.0f);
            }
            spec[4] = x3_vmArgGet(vm, 5);
            spec[5] = x3_vmArgGet(vm, 6);
            spec[6] = x3_vmArgGet(vm, 7);
            spec[7] = x3_vmArgGet(vm, 8);
            if (modelKey == 0) {
                moveBlock = x3_playerLookBlockGet();
            } else {
                moveBlock = (s32)x3_slotSectionGet(instanceSlot, 0, 8);
            }
            x3_npcScriptMoveFromSpec(moveBlock, spec);
            goto request_done;
        }
    }
    x3_sbSlotJumpRequest(vm, 2);
    return 0;
request_done:
    return 1;
}

typedef struct ActorPayloadWords {
    s32 baseOffset;    /* +0x00 */
    s32 sectionOffset; /* +0x04 */
} ActorPayloadWords;

s32 x3_poolBlockFindByTag(s32 unit, s32 channel, s32 command, s32 timeout);
s32 x3_xcLocatePayload(ActorPayloadWords **out, s32 handle);

/* Script native ExMotion(thread, modelKey, payloadKey): stores the address of the first section of a loaded resource as
   the extra motion set of the actor (word +0x518). */
s32 x3_enepcExMotion(SbThread *thread) {
    ActorPayloadWords *payloadRoot;
    ActorPayloadWords *sectionView;
    s32 modelKey;
    s32 payloadKey;
    s32 actorId;
    s32 instanceSlot;
    s32 payloadId;
    s32 storedValue;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        goto tail;
    }
    modelKey = x3_vmArgGet(thread, 1);
    payloadKey = x3_vmArgGet(thread, 2);
    actorId = x3_rgDispModelGetActorId(modelKey);
    if (actorId != 0) {
        instanceSlot = x3_slotFindActorBinding(actorId);
        if (instanceSlot == -1 && modelKey != 0) {
            goto tail;
        }
        payloadId = x3_poolBlockFindByTag(0, 0, payloadKey, -1);
        if (payloadId == 0) {
            goto ret;
        }
        x3_xcLocatePayload(&payloadRoot, payloadId);
        sectionView = payloadRoot;
        if (modelKey == 0) {
            actorId = x3_playerActorGet();
        }
        storedValue = sectionView->sectionOffset != 0 ? (s32)payloadRoot + sectionView->baseOffset : 0;
        *(s32 *)(actorId + 1304) = storedValue;
        goto ret;
    } else {
        return 1;
    }
tail:
    x3_sbSlotJumpRequest(thread, 2);
    return 0;
ret:
    return 1;
}

struct VmSlotWordPair {
    s32 recordSlotNo;
    s32 updatedValue;
};

void x3_actorSetMotionTableEntry(s32 playback, u8 *slotBytes, struct VmSlotWordPair *indexedByte);

/* Script native defaultMotion(vm, modelKey, entry, motion): changes one entry of the motion table of the character or
   of the player. */
s32 x3_enepcDefaultMotion(s32 vm) {
    struct VmSlotWordPair editArgs;
    s16 *instanceWords;
    s32 modelKey;
    s32 actorId;
    s32 instanceSlot;
    s32 sceneWord;
    s32 sceneFlags;
    if (x3_VM_PLUGIN_CNT_GET(vm) == 3) {
        modelKey = x3_vmArgGet(vm, 1);
        actorId = x3_rgDispModelGetActorId(modelKey);
        if (actorId != 0) {
            instanceSlot = x3_slotFindActorBinding(actorId);
            if (instanceSlot != -1 || modelKey == 0) {
                editArgs.recordSlotNo = x3_vmArgGet(vm, 2);
                editArgs.updatedValue = x3_vmArgGet(vm, 3);
                if (modelKey == 0) {
                    sceneWord = x3_playerActorGet();
                    sceneFlags = x3_playerMotionTableGet();
                    x3_actorSetMotionTableEntry(sceneWord, (u8 *)sceneFlags, &editArgs);
                } else {
                    instanceWords = x3_slotSectionGet(instanceSlot, 0, 2);
                    x3_actorSetMotionTableEntry(actorId, (u8 *)instanceWords + 0x18, &editArgs);
                }
                return 1;
            }
        } else {
            return 1;
        }
    }
    x3_sbSlotJumpRequest(vm, 2);
    return 0;
}

extern struct SbNativeMethod x3_enepcNativeTable[];

/* Registers the enepc native table under the module name enepc. */
void x3_enepcRegisterNatives(void) {
    x3_sbNativeOwnerAdd(x3_enepcModuleName, x3_enepcNativeTable);
}

struct SbNativeMethod x3_enepcNativeTable[13] = {
    {x3_enepcNameSetAlgoType, x3_enepcSetAlgoType},
    {x3_enepcNameSetParams, x3_enepcSetParams},
    {x3_enepcNameTalkAlgoType, x3_enepcTalkAlgoType},
    {x3_enepcNameTalkStart, x3_enepcTalkStart},
    {x3_enepcNameTalkEnd, x3_enepcTalkEnd},
    {x3_enepcNamePause, x3_enepcPause},
    {x3_enepcNameAction, x3_enepcAction},
    {x3_enepcNameMotion, x3_enepcMotion},
    {x3_enepcNameExMotion, x3_enepcExMotion},
    {x3_enepcNameDefaultMotion, x3_enepcDefaultMotion},
    {x3_enepcNameLookat, x3_enepcLookAt},
    {x3_enepcNameMove, x3_enepcMove},
    {0, 0},
};
