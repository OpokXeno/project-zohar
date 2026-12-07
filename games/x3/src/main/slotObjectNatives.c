#include "common.h"

#include "shared.h"
#include "quadword.h"
#include "vu0_macro.h"
typedef int s32;

typedef float f32;

typedef struct SlotActorHead {
    unsigned char unmodeled_00[4];
    s32 modeActiveFlag;
    unsigned char unmodeled_08[0x8];
    Vector4 vector10; /* 0x10: written by slotModelFlagVectorSet; w at 0x1C is half the XZ length */
} SlotActorHead;

typedef struct SlotModelState {
    unsigned char unk_000[0x18];
    f32 scaledArg; /* 0x168: the vm argument scaled by scriptPlayerSpeedSet */
    unsigned char unmodeled_01C[0x50 - 0x1C];
    s32 vmObjectFlagBits; /* 0x1A0: bits set or cleared by slotModelFlagBitsSet */
    u32 behaviorMode;     /* 0x1A4: written by the mode setter */
    unsigned char unmodeled_1A8[0x8];
    Vector4 flagVector; /* object +0x1B0: stored by slotModelFlagVectorSet, copied to the flag slotActor */
    f32 scaleExtent;
    f32 angleRadians; /* 0x1C4: written by slotModelAngleSet */
    s32 angleFlag;    /* 0x1C8: written by slotModelAngleSet when nonzero */
    s32 valuePairPrimary;
    s32 valuePairSecondary;
} SlotModelState;

typedef struct SlotModel {
    unsigned char unk_000[0x18];
    struct SlotModel *boundObject; /* 0x18: object bound to this one; scriptDoorFlagBitsSet flags it too */
    unsigned char unk_01C[0x24 - 0x1C];
    SlotActorHead *actor; /* 0x24: flag slotActor written by the mode setter */
    unsigned char unk_028[0x40 - 0x28];
    f32 defaultPosX; /* 0x40, 0x44, 0x48: the slot position, the defaults of runtime.setPos (scriptSlotPlace) */
    f32 defaultPosY;
    f32 defaultPosZ;
    unsigned char unk_04C[0x60 - 0x4C];
    f32 defaultRotX; /* 0x60, 0x64, 0x68: the slot rotation (Y is the angle), the defaults of runtime.setPos */
    f32 defaultRotY;
    f32 defaultRotZ;
    unsigned char unk_06C[0x134 - 0x6C];
    f32 objectScale;
    unsigned char unk_138[0x18];
    SlotModelState vmState; /* +0x150 */
    unsigned char unk_1D4[0x850 - 0x1D4];
    f32 colorRed;   /* 0x850: set by scriptMapColorSet */
    f32 colorGreen; /* 0x854 */
    f32 colorBlue;  /* 0x858 */
} SlotModel;

s32 x3_VM_PLUGIN_CNT_GET();
s32 x3_sbSlotJumpRequest();
s32 x3_vmArgGet();
s32 x3_vmArgTagIsZero();
void x3_mapUnitSetPosition(SlotModel *object, Vector4 *vector);
void x3_mapUnitSetRotation(SlotModel *object, Vector4 *vector);
void x3_XenoActorSetSolverPasses(SlotActorHead *actor, s32 timeout);
SlotModel *x3_RgDispModelFindByKey(s32 index);

/* Script native runtime.setPos: places a slot (arg 1 is its key): position x, y, z from args 2-4 in hundredths and the
   Y rotation from arg 5 in hundredths of a degree, each defaulting to the stored value. It sets no scale. */
s32 x3_scriptSlotPlace(s32 thread) {
    SlotModel *modelSlot;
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
    position.x = x3_vmArgTagIsZero(thread, 2) ? modelSlot->defaultPosX : x3_vmArgGet(thread, 2) * 0.01f;
    position.y = x3_vmArgTagIsZero(thread, 3) ? modelSlot->defaultPosY : x3_vmArgGet(thread, 3) * 0.01f;
    position.z = x3_vmArgTagIsZero(thread, 4) ? modelSlot->defaultPosZ : x3_vmArgGet(thread, 4) * 0.01f;
    rotation.x = modelSlot->defaultRotX;
    rotation.y = x3_vmArgTagIsZero(thread, 5) ? modelSlot->defaultRotY : x3_vmArgGet(thread, 5) * 0.01f * 0.0174532924f;
    rotation.z = modelSlot->defaultRotZ;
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
s32 x3_scriptMovingActorCreate(s32 thread) {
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
s32 x3_scriptPlayerSpeedSet(s32 thread) {
    SlotModel *modelSlot;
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
    modelSlot->vmState.scaledArg = scaleArg * 0.01f * 0.033333f;
    return 1;
}

typedef struct SlotActorFogView {
    unsigned char unmodeled_000[0x90];
    s32 overrideFlags; /* 0x90: bit 0 is set on every call */
    unsigned char unmodeled_094[0x2C0 - 0x94];
    Vector4 fogParamsVector; /* 0x2C0: copied from the fogParams vector argument */
    Vector4 fogColorVector;  /* 0x2D0: copied from the fogColor vector argument */
} SlotActorFogView;

typedef struct StateBlockFogView {
    unsigned char unmodeled_0000[0x830];
    SlotActorFogView
        *fogOverrideActor; /* 0x830: the fog slotActor scriptFogOverrideSet hands to slotActorFogOverrideStore */
} StateBlockFogView;

void x3_slotActorFogOverrideStore(SlotActorFogView *slotActor, const Vector4 *fogParams, const Vector4 *fogColor);
SlotModel *x3_RgDispModelNextByKind(s32 mask, SlotModel *previous);
void x3_sefSetFogOverride(Vector4 *fogParams, Vector4 *fogColor);
void *x3_stateBlockGet();

/* Script native runtime.setFog: sets the fog override vectors of the state block (-1), of every slot object (-2 or -1),
   or of one slot object. */
s32 x3_scriptFogOverrideSet(s32 thread) {
    Vector4 fogParams;
    Vector4 fogColor;
    SlotModel *modelSlot;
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
        x3_slotActorFogOverrideStore(((StateBlockFogView *)x3_stateBlockGet())->fogOverrideActor, &fogParams, &fogColor);
        x3_sefSetFogOverride(&fogParams, &fogColor);
        /* fall through */
    case -2:
        modelSlot = 0;
        while ((modelSlot = x3_RgDispModelNextByKind(0xfffff, modelSlot)) != 0) {
            x3_slotActorFogOverrideStore((SlotActorFogView *)modelSlot->actor, &fogParams, &fogColor);
        }
        return 1;
    default: break;
    }
    modelSlot = x3_RgDispModelFindByKey(fogTarget);
    if (modelSlot == 0) {
        return 0;
    }
    x3_slotActorFogOverrideStore((SlotActorFogView *)modelSlot->actor, &fogParams, &fogColor);
    return 1;
}

/* Marks the actor head as overridden and copies the two fog vectors into it. */
void x3_slotActorFogOverrideStore(SlotActorFogView *slotActor, const Vector4 *fogParams, const Vector4 *fogColor) {
    if (slotActor != 0) {
        slotActor->overrideFlags |= 1;
        QuadwordCopy(&slotActor->fogParamsVector, fogParams);
        QuadwordCopy(&slotActor->fogColorVector, fogColor);
    }
}

typedef struct GameLoopRuntime {
    union {
        s32 loopFlags; /* 0x00: bit 0x2000 is set or cleared by scriptMapAlphaInvertSet */
        struct {
            unsigned int lowFlagBits : 6;
            unsigned int scriptParamsActive : 1; /* 0x40: set or cleared by scriptColorFilterSet */
            unsigned int highFlagBits : 25;
        } bits;
    };
    unsigned char unk_04[0x10];
    unsigned char colorBytes[3]; /* 0x14: written by vmSetGlobalColor */
    unsigned char unk_17[0x111];
    s32 activeHandle;  /* 0x128: written by scriptBattleMapSet */
    s32 pendingHandle; /* 0x12C: activeHandle with the 0x06010000 class bits */
    unsigned char unk_130[0x174 - 0x130];
    s32 scriptParamSlots[5]; /* 0x174: vm arguments 2..6 written by scriptColorFilterSet */
} GameLoopRuntime;

extern unsigned char x3_gGameLoopRuntimeStorage[];

#define gGameLoopRuntime (*(GameLoopRuntime *)x3_gGameLoopRuntimeStorage)

/* Script native runtime.setColorFilter: with a nonzero first argument stores five parameters in the game loop block and
   activates them; otherwise deactivates them. */
s32 x3_scriptColorFilterSet(s32 thread) {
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
        gGameLoopRuntime.bits.scriptParamsActive = 1;
        gGameLoopRuntime.scriptParamSlots[0] = scriptParamA;
        gGameLoopRuntime.scriptParamSlots[1] = scriptParamB;
        gGameLoopRuntime.scriptParamSlots[2] = scriptParamC;
        gGameLoopRuntime.scriptParamSlots[3] = scriptParamD;
        gGameLoopRuntime.scriptParamSlots[4] = scriptParamE;
    } else {
        gGameLoopRuntime.bits.scriptParamsActive = 0;
    }
    return 1;
}

typedef signed char s8;

/* Script native runtime.setMapAlphaInvert: sets loop flag 0x2000 when argument 1 is nonzero, clears it otherwise. */
s32 x3_scriptMapAlphaInvertSet(s32 thread) {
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
s32 x3_scriptMapColorSet(s32 thread) {
    f32 red;
    f32 green;
    f32 blue;
    SlotModel *slotModel;
    if (x3_VM_PLUGIN_CNT_GET() != 3) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    red = x3_vmArgGet(thread, 1);
    green = x3_vmArgGet(thread, 2);
    blue = x3_vmArgGet(thread, 3);
    slotModel = x3_stateBlockGet();
    slotModel->colorBlue = blue / 255.0f;
    slotModel->colorGreen = green / 255.0f;
    slotModel->colorRed = red / 255.0f;
    return 1;
}

/* Script native behind setFadeColor: stores the first two colour arguments masked to 0xFF and the third as it is (the
 * byte store keeps its low 8 bits). */
s32 x3_scriptFadeColorSet(s32 thread) {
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
    gGameLoopRuntime.colorBytes[1] = green;
    gGameLoopRuntime.colorBytes[2] = blue;
    gGameLoopRuntime.colorBytes[0] = red;
    return 1;
}

/* Script native behind setBattleMap: stores the tag argument as the active handle and, as the pending handle, its low
 * 16 bits with the 0x06010000 class bits. */
s32 x3_scriptBattleMapSet(s32 thread) {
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

void x3_slotModelFlagBitsSet(SlotModel *slotModel, s32 mask, s32 setBits);

/* Script native runtime.setDoorAttr: sets or clears flag bits of a slot object and of its bound object. */
s32 x3_scriptDoorFlagBitsSet(s32 thread) {
    SlotModel *modelSlot;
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
    if (modelSlot->boundObject != 0) {
        x3_slotModelFlagBitsSet(modelSlot->boundObject, flagMask, setBitsArg);
    }
    return 1;
}

/* Sets (setBits != 0) or clears the bits of mask in the object flags at vmState +0x50 (0x1A0). */
void x3_slotModelFlagBitsSet(SlotModel *slotModel, s32 mask, s32 setBits) {
    SlotModelState *vmState;

    vmState = &slotModel->vmState;
    if (setBits != 0) {
        vmState->vmObjectFlagBits |= mask;
        return;
    }
    vmState->vmObjectFlagBits &= ~mask;
}

void x3_slotModelBehaviorModeSet(SlotModel *slotModel, s32 behaviorMode);

void x3_slotModelFlagVectorSet(SlotModel *slotModel, f32 x, f32 y, f32 z);

void x3_slotModelAngleSet(SlotModel *slotModel, s32 angleFlagArg, f32 angleInput, s32 negate);
void x3_slotModelScaleSet(SlotModel *slotModel, f32 scale);
void x3_slotModelScaleExtentSet(SlotModel *slotModel, f32 extentOverride);
void x3_slotModelValuePairSet(SlotModel *slotModel, s32 valuePairPrimary, s32 valuePairSecondary);

/* Script native runtime.setDoorParam: sets one property (mode, vector, angle, scale, extent, value pair) of a slot
   object and of its bound object. */
s32 x3_scriptDoorParamSet(s32 thread) {
    SlotModel *modelSlot;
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
        if (modelSlot->boundObject != 0) {
            x3_slotModelBehaviorModeSet(modelSlot->boundObject, propertyKind);
        }
        break;
    case 1:
        x = x3_vmArgGet(thread, 3) * 0.01f;
        y = x3_vmArgGet(thread, 4) * 0.01f;
        z = x3_vmArgTagIsZero(thread, 5) ? 0.0f : x3_vmArgGet(thread, 5) * 0.01f;
        x3_slotModelFlagVectorSet(modelSlot, x, y, z);
        if (modelSlot->boundObject != 0) {
            x3_slotModelFlagVectorSet(modelSlot->boundObject, x, y, z);
        }
        break;
    case 2:
        propertyKind = x3_vmArgTagIsZero(thread, 3) ? 0 : x3_vmArgGet(thread, 3);
        y = x3_vmArgTagIsZero(thread, 4) ? 0.0f : x3_vmArgGet(thread, 4) * 0.01f;
        x3_slotModelAngleSet(modelSlot, propertyKind, y, 0);
        if (modelSlot->boundObject != 0) {
            x3_slotModelAngleSet(modelSlot->boundObject, propertyKind, y, 1);
        }
        break;
    case 3:
        x = x3_vmArgGet(thread, 3) * 0.01f;
        x3_slotModelScaleSet(modelSlot, x);
        if (modelSlot->boundObject != 0) {
            x3_slotModelScaleSet(modelSlot->boundObject, x);
        }
        break;
    case 4:
        x = x3_vmArgGet(thread, 3) * 0.01f;
        x3_slotModelScaleExtentSet(modelSlot, x);
        if (modelSlot->boundObject != 0) {
            x3_slotModelScaleExtentSet(modelSlot->boundObject, x);
        }
        break;
    case 5:
        propertyKind = x3_vmArgTagIsZero(thread, 3) ? 96 : x3_vmArgGet(thread, 3);
        attrPairSecond = x3_vmArgTagIsZero(thread, 4) ? 97 : x3_vmArgGet(thread, 4);
        x3_slotModelValuePairSet(modelSlot, propertyKind, attrPairSecond);
        if (modelSlot->boundObject != 0) {
            x3_slotModelValuePairSet(modelSlot->boundObject, propertyKind, attrPairSecond);
        }
        break;
    default: break;
    }
    return 1;
}

/* Sets the behavior mode and the mode active flag of the actor head (1 for modes 0 and 2, 0 for mode 1). */
void x3_slotModelBehaviorModeSet(SlotModel *slotModel, s32 behaviorMode) {
    SlotActorHead *actor;

    slotModel->vmState.behaviorMode = behaviorMode;
    actor = slotModel->actor;
    switch (behaviorMode) {
    case 0:
    case 2: actor->modeActiveFlag = 1; break;
    case 1: actor->modeActiveFlag = 0; break;
    }
}

f32 x3_MMathCalcLengthXZ(Vector4 *vector);

/* Stores the vector at the object state and the actor head according to the behavior mode (0/2: XYZ and half the XZ
 * length, 1: XY). */
void x3_slotModelFlagVectorSet(SlotModel *slotModel, f32 x, f32 y, f32 z) {
    SlotModelState *vmState;
    SlotActorHead *actor;
    f32 length;
    f32 angle;

    vmState = &slotModel->vmState;
    actor = slotModel->actor;
    switch (vmState->behaviorMode) {
    case 0:
    case 2:
        vmState->flagVector.z = z;
        vmState->flagVector.x = x;
        vmState->flagVector.y = y;
        QuadwordCopyT0(&actor->vector10, &vmState->flagVector);
        length = x3_MMathCalcLengthXZ(&actor->vector10);
        actor->vector10.w = length * 0.5f;
        /* kept: the do/while(0) scope decides the emitted order of the angle store */
        do {
            angle = x;
            if (vmState->behaviorMode != 0) {
                angle = y;
            }
            vmState->angleRadians = angle;
        } while (0);
        break;
    case 1:
        vmState->flagVector.y = y;
        vmState->flagVector.w = x;
        actor->vector10.x = x;
        actor->vector10.y = y;
        break;
    }
}

/* Stores the angle flag, and the angle (degrees to radians in mode 1; negated when negate is set) when nonzero. */
void x3_slotModelAngleSet(SlotModel *slotModel, s32 angleFlagArg, f32 angleInput, s32 negate) {
    SlotModelState *vmState;

    vmState = &slotModel->vmState;
    if (angleFlagArg != 0) {
        vmState->angleFlag = angleFlagArg;
    }
    if (vmState->behaviorMode != 1) {
        if (vmState->behaviorMode != 0 && vmState->behaviorMode != 2) {
            return;
        }
        if (angleInput != 0.0f) {
            vmState->angleRadians = angleInput;
        }
        return;
    }
    if (angleInput != 0.0f) {
        if (negate != 0) {
            vmState->angleRadians = -angleInput * 0.017453292f;
        } else {
            vmState->angleRadians = angleInput * 0.017453292f;
        }
    }
}

/* Sets the object scale and the scale extent of its state, which is three times the scale. */
void x3_slotModelScaleSet(SlotModel *slotModel, f32 scale) {
    slotModel->objectScale = scale;
    slotModel->vmState.scaleExtent = scale * 3.0f;
}

/* Sets the scale extent of the object state directly (the alternate path of scriptDoorParamSet case 4). */
void x3_slotModelScaleExtentSet(SlotModel *slotModel, f32 extentOverride) {
    slotModel->vmState.scaleExtent = extentOverride;
}

/* Stores the two value-pair words of the object state (scriptDoorParamSet case 5). */
void x3_slotModelValuePairSet(SlotModel *slotModel, s32 valuePairPrimary, s32 valuePairSecondary) {
    SlotModelState *vmState;

    vmState = &slotModel->vmState;
    vmState->valuePairPrimary = valuePairPrimary;
    vmState->valuePairSecondary = valuePairSecondary;
}
