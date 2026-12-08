#ifndef INCLUDE_MAIN_NPCBEHAVIOURSETUP_H
#define INCLUDE_MAIN_NPCBEHAVIOURSETUP_H

#include "main/TiMRPackage.h"
#include "main/xenoActor.h"
#include "shared.h"

typedef int s32;

/* The six values of one enepc.setParams group (unk_00 to unk_14). */
typedef struct BehaviourParamValues {
    s32 unk_00;
    s32 unk_04;
    s32 unk_08;
    s32 unk_0C;
    s32 unk_10;
    s32 unk_14;
} BehaviourParamValues;

/* enepc.setParams: stores one group of behaviour parameters (kind 1 to 12) in the slot. givenParams says which values
   were given; kind 1 does nothing. */
s32 x3_slotSetBehaviourParams(s32 slotNumber, s32 kind, BehaviourParamValues *setupParams,
                           BehaviourParamValues *givenParams);

/* Returns the number of arguments enepc.setParams needs for each kind (4, 5, 6 or 8); 0 for an unknown kind. */
s32 x3_slotBehaviourParamsArgCount(s32 reserved, s32 kind);

/* enepc.motion: one request to play a motion with its speed in percent, the frames of the range (each one more than the
   frame, 0 for the whole motion) and whether to blend. */
typedef struct MotionRequest {
    s32 motion;
    s32 speedPercent;
    s32 startFramePlusOne;
    s32 endFramePlusOne;
    s32 useBlend;
} MotionRequest;

/* enepc.defaultMotion: the entry of the motion table and the motion that goes in. */
typedef struct MotionTableEdit {
    u32 entry;
    u8 newMotion;
} MotionTableEdit;

/* The arguments of enepc.lookat (kind 0) and enepc.move (kind 1), as the natives collect them. */
typedef struct ScriptMoveSpec {
    s32 kind;
    s32 key;
    s32 unk_08;
    s32 unk_0C;
    union {
        s32 unk_10;
        u16 unk_10Half;
    } tail;
    s32 unk_14;
    s32 unk_18;
    s32 unk_1C;
} ScriptMoveSpec;

/* Section 8 of a slot (and the same block of the player): the talk flags and the scripted look-at and move. It holds no
   pointers. */
typedef struct ScriptMoveRecord {
    u16 talkFlags;   /* +0x00: bit 0 talk motion, 1 turn toward the partner, 2 start, 3 look at the partner, 4 greeting */
    u16 partner;     /* +0x02: the slot number of the partner, 1000 for the player */
    u16 phase;       /* +0x04 */
    s16 countdown;   /* +0x06: frames left of the greeting */
    u16 moveFlags;
    s16 lookAtTarget;
    u16 frameCount;
    u16 framesDone;
    Vector4 lookAtOffset;
    Vector4 moveTarget;
} ScriptMoveRecord;

/* enepc.setAlgoType: gives the slot a behaviour type and a territory radius in percent, emitFlags says whether the model
   is a kind 4 unit (bit 0) and has the flag 0x100 (bit 1). 0 when the type is refused. */
s32 x3_slotSetBehaviour(s32 slotNumber, u32 behaviourType, s32 scalePercent, u32 emitFlags);
void x3_actorApplyMotionRequest(XenoActor *actor, u8 *motionTable, MotionRequest *request);
void x3_actorSetMotionTableEntry(XenoActor *actor, u8 *motionTable, MotionTableEdit *edit);
void x3_npcScriptMoveFromSpec(ScriptMoveRecord *moveBlock, ScriptMoveSpec *spec);

#endif /* INCLUDE_MAIN_NPCBEHAVIOURSETUP_H */
