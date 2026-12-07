#include "common.h"

#include "shared.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "main/sb_natives.h"
#include "main/rg_dispmodel.h"
#include "main/mapUnitKinds.h"
#include "main/stageState.h"
#include "main/gameLoop.h"
#include "main/xenoActor.h"

#include <stddef.h>

typedef int s32;

typedef float f32;

/* The door natives below work on the door block of a map unit (DoorKindBlock, mapUnitKinds.h): flags, mode, extents,
 * trigger radius, angle, rate and the two voices. A door's actor takes the extents as the size of its body. */

void x3_XenoActorSetSolverPasses(XenoActor *actor, int value);

/* Script native runtime.setPos: places a slot (arg 1 is its key): position x, y, z from args 2-4 in hundredths and the
   Y rotation from arg 5 in hundredths of a degree, each defaulting to the stored value. It sets no scale. */
int x3_scriptSlotPlace(SbThread *thread, int *status) {
    RgDispModel *modelSlot;
    AlignedVector4 position;
    AlignedVector4 rotation;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 4 || x3_VM_PLUGIN_CNT_GET(thread) >= 6) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    modelSlot = x3_RgDispModelFindByKey(x3_vmArgGet(thread, 1));
    if (modelSlot == 0) {
        return 0;
    }
    Vu0SetOrigin(&position);
    Vu0SetOrigin(&rotation);
    position.x = x3_vmArgTagIsZero(thread, 2) ? modelSlot->position.x : x3_vmArgGet(thread, 2) * 0.01f;
    position.y = x3_vmArgTagIsZero(thread, 3) ? modelSlot->position.y : x3_vmArgGet(thread, 3) * 0.01f;
    position.z = x3_vmArgTagIsZero(thread, 4) ? modelSlot->position.z : x3_vmArgGet(thread, 4) * 0.01f;
    rotation.x = modelSlot->rotation.x;
    rotation.y = x3_vmArgTagIsZero(thread, 5) ? modelSlot->rotation.y : x3_vmArgGet(thread, 5) * 0.01f * 0.0174532924f;
    rotation.z = modelSlot->rotation.z;
    x3_mapUnitSetPosition(modelSlot, &position);
    x3_mapUnitSetRotation(modelSlot, &rotation);
    if (modelSlot->actor == 0) {
        return 1;
    }
    x3_XenoActorSetSolverPasses(modelSlot->actor, 30);
    return 1;
}

typedef struct ObjectSetupRequest {
    s32 setupFirstWord;  /* 0x00 */
    s32 setupSecondWord; /* 0x04 */
    unsigned char unk_008[0x10 - 0x08];
    AlignedVector4 primaryVector;   /* 0x10 */
    AlignedVector4 secondaryVector; /* 0x20 */
    f32 scaleFactor;                /* 0x30 */
    f32 angleRadiansA;              /* 0x34 */
    f32 angleRadiansB;              /* 0x38 */
} ObjectSetupRequest;

s32 x3_locatorCreate(ObjectSetupRequest *setupRequest);

/* Script native runtime.setLocator: creates a moving actor: builds a setup request from 8 to 11 arguments (vectors
   scaled by 0.01) and submits it to locatorCreate. */
int x3_scriptMovingActorCreate(SbThread *thread, int *status) {
    ObjectSetupRequest setupRequest;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 8 || x3_VM_PLUGIN_CNT_GET(thread) >= 12) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    Vu0SetOrigin(&setupRequest.primaryVector);
    Vu0SetOrigin(&setupRequest.secondaryVector);
    setupRequest.setupFirstWord = x3_vmArgGet(thread, 1);
    setupRequest.setupSecondWord = x3_vmArgGet(thread, 2);
    setupRequest.primaryVector.x = x3_vmArgGet(thread, 3) * 0.01f;
    setupRequest.primaryVector.y = x3_vmArgGet(thread, 4) * 0.01f;
    setupRequest.primaryVector.z = x3_vmArgGet(thread, 5) * 0.01f;
    setupRequest.secondaryVector.x = x3_vmArgGet(thread, 6) * 0.01f;
    setupRequest.secondaryVector.y = x3_vmArgGet(thread, 7) * 0.01f;
    setupRequest.secondaryVector.z = x3_vmArgGet(thread, 8) * 0.01f;
    setupRequest.scaleFactor = x3_vmArgTagIsZero(thread, 9) ? 1.0f : x3_vmArgGet(thread, 9) * 0.01f;
    setupRequest.angleRadiansA = x3_vmArgTagIsZero(thread, 10) ? 0.0f : x3_vmArgGet(thread, 10) * 0.01f * 0.017453292f;
    setupRequest.angleRadiansB = x3_vmArgTagIsZero(thread, 11) ? 0.0f : x3_vmArgGet(thread, 11) * 0.01f * 0.017453292f;
    return x3_locatorCreate(&setupRequest);
}

/* Script native runtime.setPcSpeed: stores its argument scaled by 0.01 and by 1/30 in the scaled argument of the slot
   of key 0, the player's slot. */
int x3_scriptPlayerSpeedSet(SbThread *thread, int *status) {
    RgDispModel *modelSlot;
    s32 scaleArg;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    modelSlot = x3_RgDispModelFindByKey(0);
    if (modelSlot == 0) {
        return 0;
    }
    scaleArg = x3_vmArgGet(thread, 1);
    modelSlot->block.player.moveSpeed = scaleArg * 0.01f * 0.033333f;
    return 1;
}

void x3_slotActorFogOverrideStore(XenoActor *slotActor, const Vector4 *fogParams, const Vector4 *fogColor);
void x3_sefSetFogOverride(Vector4 *fogParams, Vector4 *fogColor);

/* Script native runtime.setFog: sets the fog override vectors of the state block (-1), of every slot object (-2 or -1),
   or of one slot object. */
int x3_scriptFogOverrideSet(SbThread *thread, int *status) {
    Vector4 fogParams;
    Vector4 fogColor;
    RgDispModel *modelSlot;
    s32 fogTarget;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 8) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    fogTarget = x3_vmArgGet(thread, 1);
    fogParams.x = x3_vmArgGet(thread, 2) * 0.01f;
    fogParams.y = x3_vmArgGet(thread, 3) * 0.01f;
    fogParams.z = x3_vmArgGet(thread, 4) * 0.01f;
    fogParams.w = x3_vmArgGet(thread, 5) * 0.01f;
    fogColor.x = x3_vmArgGet(thread, 6);
    fogColor.y = x3_vmArgGet(thread, 7);
    fogColor.z = x3_vmArgGet(thread, 8);
    fogColor.w = 128.0f;

    switch (fogTarget) {
    case -1:
        x3_slotActorFogOverrideStore(x3_stateBlockGet()->stageModel, &fogParams, &fogColor);
        x3_sefSetFogOverride(&fogParams, &fogColor);
        /* fall through */
    case -2:
        modelSlot = 0;
        while ((modelSlot = x3_RgDispModelNextByKind(0xfffff, modelSlot)) != 0) {
            x3_slotActorFogOverrideStore(modelSlot->actor, &fogParams, &fogColor);
        }
        return 1;
    default: break;
    }
    modelSlot = x3_RgDispModelFindByKey(fogTarget);
    if (modelSlot == 0) {
        return 0;
    }
    x3_slotActorFogOverrideStore(modelSlot->actor, &fogParams, &fogColor);
    return 1;
}

/* The fog colour is stored as a whole vector over colorBlock and the word after it. */
_Static_assert(offsetof(XenoActor, localPosition) - offsetof(XenoActor, colorBlock) == sizeof(Vector4),
               "the fog colour vector fills colorBlock and the word after it");

/* Marks the actor's fog as overridden (bit 0 of drawFlags) and copies the two fog vectors into it. */
void x3_slotActorFogOverrideStore(XenoActor *slotActor, const Vector4 *fogParams, const Vector4 *fogColor) {
    if (slotActor != 0) {
        slotActor->drawFlags |= 1;
        memcpy(slotActor->fogDistances, fogParams, sizeof(Vector4));
        memcpy(slotActor->colorBlock, fogColor, sizeof(Vector4));
    }
}

/* Bit of GameLoopBlock.loopFlags that the native setColorFilter sets while its five parameters apply. */
#define LOOP_FLAG_SCRIPT_COLOR_FILTER 0x40

#define gGameLoopRuntime (*GAME_LOOP_BLOCK)

/* Script native runtime.setColorFilter: with a nonzero first argument stores five parameters in the game loop block and
   activates them; otherwise deactivates them. */
int x3_scriptColorFilterSet(SbThread *thread, int *status) {
    s32 scriptParamA;
    s32 scriptParamB;
    s32 scriptParamC;
    s32 scriptParamD;
    s32 scriptParamE;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 1 && x3_VM_PLUGIN_CNT_GET(thread) != 6) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    if (x3_vmArgGet(thread, 1) != 0) {
        if (x3_VM_PLUGIN_CNT_GET(thread) != 6) {
            x3_sbSlotJumpRequest(thread, 2);
            return 0;
        }
        scriptParamA = x3_vmArgGet(thread, 2);
        scriptParamB = x3_vmArgGet(thread, 3);
        scriptParamC = x3_vmArgGet(thread, 4);
        scriptParamD = x3_vmArgGet(thread, 5);
        scriptParamE = x3_vmArgGet(thread, 6);
        gGameLoopRuntime.loopFlags |= LOOP_FLAG_SCRIPT_COLOR_FILTER;
        gGameLoopRuntime.scriptParamSlots[0] = scriptParamA;
        gGameLoopRuntime.scriptParamSlots[1] = scriptParamB;
        gGameLoopRuntime.scriptParamSlots[2] = scriptParamC;
        gGameLoopRuntime.scriptParamSlots[3] = scriptParamD;
        gGameLoopRuntime.scriptParamSlots[4] = scriptParamE;
    } else {
        gGameLoopRuntime.loopFlags &= ~LOOP_FLAG_SCRIPT_COLOR_FILTER;
    }
    return 1;
}

typedef signed char s8;

/* Script native runtime.setMapAlphaInvert: sets loop flag 0x2000 when argument 1 is nonzero, clears it otherwise. */
int x3_scriptMapAlphaInvertSet(SbThread *thread, int *status) {
    s32 flagsWithBit;
    s32 flagsWithoutBit;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    if (x3_vmArgGet(thread, 1) != 0) {
        flagsWithBit = gGameLoopRuntime.loopFlags | 0x2000;
        gGameLoopRuntime.loopFlags = flagsWithBit;
    } else {
        flagsWithoutBit = gGameLoopRuntime.loopFlags & ~0x2000;
        gGameLoopRuntime.loopFlags = flagsWithoutBit;
    }
    return 1;
}

/* Script native runtime.setMapColor: stores the three colour arguments (0..255) divided by 255 in the colour fields of
   the state block object. */
int x3_scriptMapColorSet(SbThread *thread, int *status) {
    f32 red;
    f32 green;
    f32 blue;
    GameStateBlock *stateBlock;
    if (x3_VM_PLUGIN_CNT_GET(thread) != 3) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    red = x3_vmArgGet(thread, 1);
    green = x3_vmArgGet(thread, 2);
    blue = x3_vmArgGet(thread, 3);
    stateBlock = x3_stateBlockGet();
    stateBlock->vector850.z = blue / 255.0f;
    stateBlock->vector850.y = green / 255.0f;
    stateBlock->vector850.x = red / 255.0f;
    return 1;
}

/* Script native behind setFadeColor: stores the first two colour arguments masked to 0xFF and the third as it is (the
 * byte store keeps its low 8 bits). */
int x3_scriptFadeColorSet(SbThread *thread, int *status) {
    s32 red;
    s32 green;
    s32 blue;
    if (x3_VM_PLUGIN_CNT_GET(thread) != 3) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    red = x3_vmArgGet(thread, 1) & 0xFF;
    green = x3_vmArgGet(thread, 2) & 0xFF;
    blue = x3_vmArgGet(thread, 3);
    gGameLoopRuntime.colorGreen = green;
    gGameLoopRuntime.colorBlue = blue;
    gGameLoopRuntime.colorRed = red;
    return 1;
}

/* Script native behind setBattleMap: stores the tag argument as the active handle and, as the pending handle, its low
 * 16 bits with the 0x06010000 class bits. */
int x3_scriptBattleMapSet(SbThread *thread, int *status) {
    s32 tagArg;
    s32 tag;
    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    tagArg = x3_vmArgGet(thread, 1);
    tag = (tagArg & 0xFFFF) | 0x06010000;
    gGameLoopRuntime.activeHandle = tagArg;
    gGameLoopRuntime.pendingHandle = tag;
    return 1;
}

void x3_slotModelFlagBitsSet(RgDispModel *slotModel, s32 mask, s32 setBits);

/* Script native runtime.setDoorAttr: sets or clears flag bits of a slot object and of its bound object. */
int x3_scriptDoorFlagBitsSet(SbThread *thread, int *status) {
    RgDispModel *modelSlot;
    s32 slotKindSelector;
    s32 flagMask;
    s32 setBitsArg;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 3) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    slotKindSelector = x3_vmArgGet(thread, 1);
    flagMask = x3_vmArgGet(thread, 2);
    setBitsArg = x3_vmArgGet(thread, 3);
    modelSlot = x3_RgDispModelFindByKey(slotKindSelector);
    if (modelSlot == 0) {
        return 0;
    }
    x3_slotModelFlagBitsSet(modelSlot, flagMask, setBitsArg);
    if (modelSlot->partnerModel != 0) {
        x3_slotModelFlagBitsSet(modelSlot->partnerModel, flagMask, setBitsArg);
    }
    return 1;
}

/* Sets (setBits != 0) or clears the bits of mask in the door flags (+0x1A0). */
void x3_slotModelFlagBitsSet(RgDispModel *slotModel, s32 mask, s32 setBits) {
    DoorKindBlock *vmState;

    vmState = &slotModel->block.door;
    if (setBits != 0) {
        vmState->flags |= mask;
        return;
    }
    vmState->flags &= ~mask;
}

void x3_slotModelBehaviorModeSet(RgDispModel *slotModel, s32 behaviorMode);

void x3_slotModelFlagVectorSet(RgDispModel *slotModel, f32 x, f32 y, f32 z);

void x3_slotModelAngleSet(RgDispModel *slotModel, s32 angleFlagArg, f32 angleInput, s32 negate);
void x3_slotModelScaleSet(RgDispModel *slotModel, f32 scale);
void x3_slotModelScaleExtentSet(RgDispModel *slotModel, f32 extentOverride);
void x3_slotModelValuePairSet(RgDispModel *slotModel, s32 valuePairPrimary, s32 valuePairSecondary);

/* Script native runtime.setDoorParam: sets one property (mode, vector, angle, scale, extent, value pair) of a slot
   object and of its bound object. */
int x3_scriptDoorParamSet(SbThread *thread, int *status) {
    RgDispModel *modelSlot;
    s32 slotKindSelector;
    s32 propertyKind;
    s32 attrPairSecond;
    f32 x;
    f32 y;
    f32 z;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    slotKindSelector = x3_vmArgGet(thread, 1);
    propertyKind = x3_vmArgGet(thread, 2);
    modelSlot = x3_RgDispModelFindByKey(slotKindSelector);
    if (modelSlot == 0) {
        return 0;
    }
    switch (propertyKind) {
    case 0:
        propertyKind = x3_vmArgGet(thread, 3);
        x3_slotModelBehaviorModeSet(modelSlot, propertyKind);
        if (modelSlot->partnerModel != 0) {
            x3_slotModelBehaviorModeSet(modelSlot->partnerModel, propertyKind);
        }
        break;
    case 1:
        x = x3_vmArgGet(thread, 3) * 0.01f;
        y = x3_vmArgGet(thread, 4) * 0.01f;
        z = x3_vmArgTagIsZero(thread, 5) ? 0.0f : x3_vmArgGet(thread, 5) * 0.01f;
        x3_slotModelFlagVectorSet(modelSlot, x, y, z);
        if (modelSlot->partnerModel != 0) {
            x3_slotModelFlagVectorSet(modelSlot->partnerModel, x, y, z);
        }
        break;
    case 2:
        propertyKind = x3_vmArgTagIsZero(thread, 3) ? 0 : x3_vmArgGet(thread, 3);
        y = x3_vmArgTagIsZero(thread, 4) ? 0.0f : x3_vmArgGet(thread, 4) * 0.01f;
        x3_slotModelAngleSet(modelSlot, propertyKind, y, 0);
        if (modelSlot->partnerModel != 0) {
            x3_slotModelAngleSet(modelSlot->partnerModel, propertyKind, y, 1);
        }
        break;
    case 3:
        x = x3_vmArgGet(thread, 3) * 0.01f;
        x3_slotModelScaleSet(modelSlot, x);
        if (modelSlot->partnerModel != 0) {
            x3_slotModelScaleSet(modelSlot->partnerModel, x);
        }
        break;
    case 4:
        x = x3_vmArgGet(thread, 3) * 0.01f;
        x3_slotModelScaleExtentSet(modelSlot, x);
        if (modelSlot->partnerModel != 0) {
            x3_slotModelScaleExtentSet(modelSlot->partnerModel, x);
        }
        break;
    case 5:
        propertyKind = x3_vmArgTagIsZero(thread, 3) ? 96 : x3_vmArgGet(thread, 3);
        attrPairSecond = x3_vmArgTagIsZero(thread, 4) ? 97 : x3_vmArgGet(thread, 4);
        x3_slotModelValuePairSet(modelSlot, propertyKind, attrPairSecond);
        if (modelSlot->partnerModel != 0) {
            x3_slotModelValuePairSet(modelSlot->partnerModel, propertyKind, attrPairSecond);
        }
        break;
    default: break;
    }
    return 1;
}

/* Sets the behavior mode and the mode active flag of the actor head (1 for modes 0 and 2, 0 for mode 1). */
void x3_slotModelBehaviorModeSet(RgDispModel *slotModel, s32 behaviorMode) {
    XenoActor *actor;

    slotModel->block.door.mode = behaviorMode;
    actor = slotModel->actor;
    switch (behaviorMode) {
    case 0:
    case 2: actor->shape = 1; break;
    case 1: actor->shape = 0; break;
    }
}

float x3_MMathCalcLengthXZ(const Vector4 *vector);

/* Stores the vector at the object state and the actor head according to the behavior mode (0/2: XYZ and half the XZ
 * length, 1: XY). */
void x3_slotModelFlagVectorSet(RgDispModel *slotModel, f32 x, f32 y, f32 z) {
    DoorKindBlock *vmState;
    XenoActor *actor;
    f32 length;
    f32 angle;

    vmState = &slotModel->block.door;
    actor = slotModel->actor;
    switch (vmState->mode) {
    case 0:
    case 2:
        vmState->extents.z = z;
        vmState->extents.x = x;
        vmState->extents.y = y;
        QuadwordCopyT0(&actor->extents, &vmState->extents);
        length = x3_MMathCalcLengthXZ(&actor->extents);
        actor->extents.w = length * 0.5f;
        /* kept: the do/while(0) scope decides the emitted order of the angle store */
        do {
            angle = x;
            if (vmState->mode != 0) {
                angle = y;
            }
            vmState->angle = angle;
        } while (0);
        break;
    case 1:
        vmState->extents.y = y;
        vmState->extents.w = x;
        actor->extents.x = x;
        actor->extents.y = y;
        break;
    }
}

/* Stores the angle flag, and the angle (degrees to radians in mode 1; negated when negate is set) when nonzero. */
void x3_slotModelAngleSet(RgDispModel *slotModel, s32 angleFlagArg, f32 angleInput, s32 negate) {
    DoorKindBlock *vmState;

    vmState = &slotModel->block.door;
    if (angleFlagArg != 0) {
        vmState->rate = angleFlagArg;
    }
    if (vmState->mode != 1) {
        if (vmState->mode != 0 && vmState->mode != 2) {
            return;
        }
        if (angleInput != 0.0f) {
            vmState->angle = angleInput;
        }
        return;
    }
    if (angleInput != 0.0f) {
        if (negate != 0) {
            vmState->angle = -angleInput * 0.017453292f;
        } else {
            vmState->angle = angleInput * 0.017453292f;
        }
    }
}

/* Sets the object scale and the scale extent of its state, which is three times the scale. */
void x3_slotModelScaleSet(RgDispModel *slotModel, f32 scale) {
    slotModel->halfScale0 = scale;
    slotModel->block.door.triggerRadius = scale * 3.0f;
}

/* Sets the scale extent of the object state directly (the alternate path of scriptDoorParamSet case 4). */
void x3_slotModelScaleExtentSet(RgDispModel *slotModel, f32 extentOverride) {
    slotModel->block.door.triggerRadius = extentOverride;
}

/* Stores the two value-pair words of the object state (scriptDoorParamSet case 5). */
void x3_slotModelValuePairSet(RgDispModel *slotModel, s32 valuePairPrimary, s32 valuePairSecondary) {
    DoorKindBlock *vmState;

    vmState = &slotModel->block.door;
    vmState->voiceA = valuePairPrimary;
    vmState->voiceB = valuePairSecondary;
}
