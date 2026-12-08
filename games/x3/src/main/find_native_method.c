#include "common.h"
#include "x3_original_defect.h"
#include "shared.h"
#include "vu0_macro.h"
#include "main/find_native_method.h"
#include "main/sb_natives.h"
#include "main/rg_dispmodel.h"
#include "main/mapUnitKinds.h"
#include "main/stageState.h"
#include "main/xenoActor.h"

typedef int s32;

typedef float f32;

/* Script native cfmap.setGravity: stores two part scales in the game state block (partsScaleA from arg 1, partsScaleB
   from arg 2, both hundredths; a missing tag uses the default). The script name does not describe it. */
int x3_sbNativeSetPartScales(SbThread *thread, int *status) {
    GameStateBlock *gameState;
    f32 scaleA;
    f32 scaleB;

    if (x3_VM_PLUGIN_CNT_GET(thread) > 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    if (x3_vmArgTagIsZero(thread, 1) == 0) {
        scaleA = x3_vmArgGet(thread, 1) * -0.01f / 465.0f;
    } else {
        scaleA = -0.0210752692f;
    }
    if (x3_vmArgTagIsZero(thread, 2) == 0) {
        scaleB = x3_vmArgGet(thread, 2) * 0.01f;
    } else {
        scaleB = 0.5f;
    }
    gameState = x3_stateBlockGet();
    gameState->gravityParam = scaleB;
    gameState->gravity = scaleA;
    return 1;
}

void x3_mapFloorLightSelect(int timeout);

/* Script native cfmap.setFloorLightID: stores the map-probe timeout (arg 1, default -1) in the game state and passes it
   to mapFloorLightSelect. The script name does not describe it. */
int x3_sbNativeSetMapProbeTimeout(SbThread *thread, int *status) {
    GameStateBlock *gameState;
    int timeout;

    gameState = x3_stateBlockGet();
    if (x3_VM_PLUGIN_CNT_GET(thread) >= 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    if (x3_vmArgTagIsZero(thread, 1) == 0) {
        timeout = x3_vmArgGet(thread, 1);
    } else {
        timeout = -1;
    }
    gameState->floorLightId = timeout;
    x3_mapFloorLightSelect(timeout);
    return 1;
}

/* Script native cfmap.setFloorLightRatio: does nothing and returns 0. */
int x3_sbNativeReturnZero(SbThread *thread, int *status) {
    return 0;
}

typedef struct SetupParams {
    s32 mode;
    f32 fractionB;
    f32 fractionC;
    f32 fractionA;
} SetupParams;

int x3_floorLightRatioStore(void *params);

/* Script native cfmap.setFloorLightRatio2: arg 2 is the mode; args 3-5 are percentages (fractions after *0.01) with
   defaults (0.4, then half of the rest each); calls floorLightRatioStore. */
int x3_sbNativeSetPointSlotFractions(SbThread *thread, int *status) {
    s32 fractionATagZero;
    s32 mode;
    f32 fractionA;
    f32 halfOfRest;
    f32 fractionB;
    f32 fractionC;
    SetupParams params;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 2 || x3_VM_PLUGIN_CNT_GET(thread) >= 6) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    x3_vmArgGet(thread, 1);
    mode = x3_vmArgGet(thread, 2);
    fractionATagZero = x3_vmArgTagIsZero(thread, 3);
    if (fractionATagZero == 0) {
        fractionA = x3_vmArgGet(thread, 3) * 0.01f;
    } else {
        fractionA = 0.4f;
    }
    halfOfRest = (1.0f - fractionA) * 0.5f;
    if (x3_vmArgTagIsZero(thread, 4) != 0) {
        fractionB = halfOfRest;
    } else {
        fractionB = x3_vmArgGet(thread, 4) * 0.01f;
    }
    if (x3_vmArgTagIsZero(thread, 5) != 0) {
        fractionC = halfOfRest;
    } else {
        fractionC = x3_vmArgGet(thread, 5) * 0.01f;
    }
    params.mode = mode;
    params.fractionB = fractionB;
    params.fractionC = fractionC;
    params.fractionA = fractionA;
    x3_floorLightRatioStore(&params);
    return 1;
}

Vector4 *x3_MMathNormalizeVector2(Vector4 *outVector, const Vector4 *inputVector);


typedef struct {
    Vector4 dir[7];
    Vector4 col[6];
    Vector4 amb;
    Vector4 x;
    Vector4 fog;
} LightTable;

/* The light set of the map (GameStateBlock.light) as directions, colours, the ambient colour and the fog. */
_Static_assert(sizeof(LightTable) <= sizeof(((GameStateBlock *)0)->light), "the light table fits the light set");

/* kept apart: float-array indexing of the light table decides the emitted addressing */
typedef struct {
    f32 dirComponents[7][4];
    f32 colComponents[6][4];
} LightComponentView;

/* Script native: set directional light 0/1, ambient (2) or fog (3) colour and direction from the arguments. */
int x3_sbNativeSetLight(SbThread *thread, int *status) {
    GameStateBlock *stateBlock;
    Vector4 direction;
    s32 lightId;
    RgDispModel *slotObject;
    f32 red;
    f32 green;
    f32 blue;
    LightTable *lights;
    LightComponentView *components;
    stateBlock = x3_stateBlockGet();
    lights = (LightTable *)stateBlock->light;
    components = (LightComponentView *)lights;
    if (x3_VM_PLUGIN_CNT_GET(thread) < 1 || x3_VM_PLUGIN_CNT_GET(thread) > 7) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    lightId = x3_vmArgGet(thread, 1);
    if (!x3_vmArgTagIsZero(thread, 2)) {
        red = x3_vmArgGet(thread, 2) / 255.0f;
    } else {
        red = 0.0f;
    }
    if (!x3_vmArgTagIsZero(thread, 3)) {
        green = x3_vmArgGet(thread, 3) / 255.0f;
    } else {
        green = red;
    }
    if (!x3_vmArgTagIsZero(thread, 4)) {
        blue = x3_vmArgGet(thread, 4) / 255.0f;
    } else {
        blue = red;
    }
    Vu0SetOrigin(&direction);
    direction.x = x3_vmArgTagIsZero(thread, 5) ? lights->dir[0].x : x3_vmArgGet(thread, 5) * 0.01f;
    direction.y = x3_vmArgTagIsZero(thread, 6) ? lights->dir[0].y : x3_vmArgGet(thread, 6) * 0.01f;
    direction.z = x3_vmArgTagIsZero(thread, 7) ? lights->dir[0].z : x3_vmArgGet(thread, 7) * 0.01f;
    x3_MMathNormalizeVector2(&direction, &direction);
    switch (lightId) {
    case 0:
    case 1:
        components->dirComponents[lightId][0] = direction.x;
        components->dirComponents[lightId][1] = direction.y;
        components->dirComponents[lightId][2] = direction.z;
        components->colComponents[lightId][0] = red;
        components->colComponents[lightId][1] = green;
        components->colComponents[lightId][2] = blue;
        break;
    case 2:
        lights->amb.x = red;
        lights->amb.y = green;
        lights->amb.z = blue;
        break;
    case 3:
        lights->fog.x = direction.x;
        lights->fog.y = direction.y;
        lights->fog.z = direction.z;
        lights->fog.w = 1.0f;
        slotObject = 0;
        if (!x3_vmArgTagIsZero(thread, 2)) {
            red = x3_vmArgGet(thread, 2) / 100.0f;
            stateBlock->shadowStrength = red;
        } else {
            red = 0.2f;
            stateBlock->shadowStrength = red;
        }
        while ((slotObject = x3_RgDispModelNextByKind(7, slotObject)) != 0) {
            if (slotObject->actor != 0) {
                slotObject->actor->shadowStrength = red;
            }
        }
        break;
    default: return 0;
    }
    return 1;
}

/* The colour of a point light, then its 0x20-byte light record (flags, then the position and radius words). */
typedef struct DispParamBlock {
    f32 pos[4];
    s32 flag;
    s32 reserved[3];
    f32 scale[4];
} DispParamBlock;
_Static_assert(sizeof(DispParamBlock) - offsetof(DispParamBlock, flag) == 0x20, "the light record is 0x20 bytes");

/* The light record type is defined in main/xenoActorLight.c, which has no header of its own yet. */
union XenoActorLightRecord;
void x3_xenoActorLightSetPointLight(s32 slotIndex, const float *colour, const union XenoActorLightRecord *record);

/* Script native: 8 arguments: object id (arg 1), colour (args 2-4, 0..255), flag 1, four scales (args 5-8, hundredths)
 * passed to xenoActorLightSetPointLight. */
int x3_sbNativeSetPointLight(SbThread *thread, int *status) {
    DispParamBlock block;
    s32 object;
    f32 scaleUnit;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 8) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    object = x3_vmArgGet(thread, 1);
    block.pos[0] = x3_vmArgGet(thread, 2) / 255.0f;
    block.pos[1] = x3_vmArgGet(thread, 3) / 255.0f;
    block.pos[2] = x3_vmArgGet(thread, 4) / 255.0f;
    block.flag = 1;
    scaleUnit = 0.01f;
    block.scale[0] = x3_vmArgGet(thread, 5) * scaleUnit;
    block.scale[1] = x3_vmArgGet(thread, 6) * scaleUnit;
    block.scale[2] = x3_vmArgGet(thread, 7) * scaleUnit;
    block.scale[3] = x3_vmArgGet(thread, 8) * scaleUnit;
    x3_xenoActorLightSetPointLight(object, block.pos, (const union XenoActorLightRecord *)&block.flag);
    return 1;
}

void x3_xenoActorLightSlotClear(s32 index);

/* Script native: clears the light slot given by arg 1. */
int x3_sbNativeLightClear(SbThread *thread, int *status) {
    s32 lightSlot;
    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    lightSlot = x3_vmArgGet(thread, 1);
    x3_xenoActorLightSlotClear(lightSlot);
    return 1;
}

int x3_srsParseEffectFileName(char *fileName);

/* Script native: stores srsParseEffectFileName of the keyed entry (arg 2) at gameState->slotValue[arg 1] (index below
 * 100). */
int x3_sbNativeSetFootEffectSlot(SbThread *thread, int *status) {
    GameStateBlock *gameState;
    unsigned int slotIndex;
    int slotValue;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    slotIndex = x3_vmArgGet(thread, 1);
    slotValue = x3_srsParseEffectFileName(x3_vmStringGet(thread, x3_vmArgGet(thread, 2)));
    if (slotIndex >= FOOT_EFFECT_COUNT) {
        return 0;
    }
    gameState = x3_stateBlockGet();
    gameState->footEffects[slotIndex] = slotValue;
    return 1;
}

/* The parts of the map model (main/xrgObjectParts.c). */
void x3_xrgObjectSetPartsFlags(XenoActor *self, s32 partId, s32 bitsToSet);
void x3_xrgObjectClearPartsFlags(XenoActor *self, s32 partId, s32 bitsToClear);
void x3_xrgObjectResetPartsFlags(XenoActor *self, s32 partId);
void x3_xrgObjectSetPartsTime(XenoActor *self, s32 partId, f32 partsTime);
void x3_xrgObjectSetPartsWeight(XenoActor *self, s32 partId, f32 partsWeight);

/* Script native: set (mode 0), clear (mode 1) or reset (mode 2) the parts flags of partsSelf in the game state block.
 */
int x3_sbNativeSetPartsFlags(SbThread *thread, int *status) {
    GameStateBlock *gameState = x3_stateBlockGet();
    s32 partIndex;
    s32 mode;
    if (gameState == 0) {
        return 0;
    }
    if (x3_VM_PLUGIN_CNT_GET(thread) < 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    partIndex = x3_vmArgGet(thread, 1);
    mode = x3_vmArgGet(thread, 2);
    if (partIndex != 2 && x3_VM_PLUGIN_CNT_GET(thread) < 3) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    switch (mode) {
    case 0: x3_xrgObjectSetPartsFlags(gameState->stageModel, partIndex, x3_vmArgGet(thread, 3)); break;
    case 1: x3_xrgObjectClearPartsFlags(gameState->stageModel, partIndex, x3_vmArgGet(thread, 3)); break;
    case 2: x3_xrgObjectResetPartsFlags(gameState->stageModel, partIndex); break;
    default: return 0;
    }
    return 1;
}


/* Script native: sets the time fraction (arg 2, percent) of part arg 1 of partsSelf. */
int x3_sbNativeSetPartsFirstFraction(SbThread *thread, int *status) {
    GameStateBlock *gameState;
    s32 partNumber;
    s32 percent;

    gameState = x3_stateBlockGet();
    if (gameState != 0) {
        if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
            x3_sbSlotJumpRequest(thread, 2);
            return 0;
        }
        partNumber = x3_vmArgGet(thread, 1);
        percent = x3_vmArgGet(thread, 2);
        x3_xrgObjectSetPartsTime(gameState->stageModel, partNumber, percent / 100.0f);
        return 1;
    }
    return 0;
}


/* Script native: sets the weight fraction (arg 2, percent) of part arg 1 of partsSelf. */
int x3_sbNativeSetPartsSecondFraction(SbThread *thread, int *status) {
    GameStateBlock *gameState;
    s32 partNumber;
    s32 percent;

    gameState = x3_stateBlockGet();
    if (gameState != 0) {
        if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
            x3_sbSlotJumpRequest(thread, 2);
            return 0;
        }
        partNumber = x3_vmArgGet(thread, 1);
        percent = x3_vmArgGet(thread, 2);
        x3_xrgObjectSetPartsWeight(gameState->stageModel, partNumber, percent / 100.0f);
        return 1;
    }
    return 0;
}

/* Visibility words of the map model: 32 parts each. */
#define MAP_PART_VISIBILITY_WORDS 8

/* Script native: arg 1 is a bit index into the visibility words of the map model (+0x2F0); arg 2 nonzero clears the
 * bit, zero sets it. */
int x3_sbNativeSetMapPartVisible(SbThread *thread, int *status) {
    GameStateBlock *gameState;
    s32 bitIndex;
    s32 clearBit;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    bitIndex = x3_vmArgGet(thread, 1);
    clearBit = x3_vmArgGet(thread, 2);
    gameState = x3_stateBlockGet();
    /* B33: the original writes the word of any bit index, outside the visibility words for one past 255
     * or below 0. Such an index changes nothing. */
    if ((unsigned int)(bitIndex >> 5) >= MAP_PART_VISIBILITY_WORDS) {
        X3_ORIGINAL_DEFECT(B33, "a map part visibility number outside the visibility words");
        return 1;
    }
    if (clearBit != 0) {
        gameState->stageModel->visibility[bitIndex >> 5] &= ~(1u << (bitIndex & 31));
    } else {
        gameState->stageModel->visibility[bitIndex >> 5] |= 1u << (bitIndex & 31);
    }
    return 1;
}


/* Script native: index (arg 1, below 0x101) sets partsScales[index] from arg 3 (hundredths, unless its tag is zero) and
 * bit 0 of partsFlags[index] from arg 2. */
int x3_sbNativeSetMapPartTransparency(SbThread *thread, int *status) {
    GameStateBlock *gameState;
    s32 index;
    s32 flagBitValue;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 2 || x3_VM_PLUGIN_CNT_GET(thread) >= 4) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    index = x3_vmArgGet(thread, 1);
    flagBitValue = x3_vmArgGet(thread, 2);
    gameState = x3_stateBlockGet();
    if ((unsigned int)index >= 0x101) {
        return 0;
    }
    /* B33: the original takes index 0x100 too, one past both tables: its flag byte is the first byte of
     * partWeights and its weight the word after the block. That index changes nothing. */
    if (index == 0x100) {
        X3_ORIGINAL_DEFECT(B33, "the map part transparency number 0x100, one past the tables");
        return 1;
    }
    if (x3_vmArgTagIsZero(thread, 3) == 0) {
        gameState->partWeights[index] = x3_vmArgGet(thread, 3) * 0.01f;
    }
    if (flagBitValue != 0) {
        gameState->partFlags[index] |= 1;
    } else {
        gameState->partFlags[index] &= 0xFE;
    }
    return 1;
}

/* Script native: sets partsScaleC (arg 1, hundredths, default 3.0) and partsScaleD (arg 2, hundredths, default
 * 10000.0). */
int x3_sbNativeSetShootScales(SbThread *thread, int *status) {
    GameStateBlock *gameState;
    f32 scaleC;
    f32 scaleD;
    s32 scaleDTagZero;

    gameState = x3_stateBlockGet();
    if (x3_VM_PLUGIN_CNT_GET(thread) > 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    if (x3_vmArgTagIsZero(thread, 1) == 0) {
        scaleC = x3_vmArgGet(thread, 1) * 0.01f;
    } else {
        scaleC = 3.0f;
    }
    scaleDTagZero = x3_vmArgTagIsZero(thread, 2);
    if (scaleDTagZero == 0) {
        scaleD = x3_vmArgGet(thread, 2) * 0.01f;
    } else {
        scaleD = 10000.0f;
    }
    gameState->unitRange = scaleC;
    gameState->unitHeightBand = scaleD;
    return 1;
}

/* Script native deb.put: does nothing and returns 1. */
int x3_sbNativeReturnOne(SbThread *thread, int *status) {
    return 1;
}

float x3_srsAtan2(float x, float y);

/* Script native: returns srsAtan2(arg 1, arg 2) (both hundredths) scaled by 10000, truncated to s32. */
int x3_sbNativeAtan2(SbThread *thread, int *status) {
    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    return (s32)(x3_srsAtan2(x3_vmArgGet(thread, 1) * 0.01f, x3_vmArgGet(thread, 2) * 0.01f) * 10000.0f);
}

/* Script native: cosine of an angle given in hundredths of a degree, scaled by 10000 (the cosine of the vector unit).
 */
int x3_sbNativeCosine(SbThread *thread, int *status) {
    s32 angleDegrees;
    f32 cosine;
    f32 cosineSlot[4]; /* kept: the array store decides the emitted order */

    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    angleDegrees = x3_vmArgGet(thread, 1);
    Vu0Cos(cosine, angleDegrees * 0.01f * 0.017453292f);
    cosineSlot[0] = cosine;
    return (s32)(cosineSlot[0] * 10000.0f);
}

/* Script native: sine of an angle given in hundredths of a degree, scaled by 10000 (the sine of the vector unit). */
int x3_sbNativeSine(SbThread *thread, int *status) {
    s32 angleDegrees;
    f32 sine;
    f32 sineSlot[4]; /* kept: the array store decides the emitted order */

    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    angleDegrees = x3_vmArgGet(thread, 1);
    Vu0Sin(sine, angleDegrees * 0.01f * 0.017453292f);
    sineSlot[0] = sine;
    return (s32)(sineSlot[0] * 10000.0f);
}

u32 x3_MMathMakeRandomInt(void);

/* Script native: random integer from arg 1 up to arg 2 (inclusive). */
int x3_sbNativeRandomRange(SbThread *thread, int *status) {
    s32 spanLength;
    s32 randomLow;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    randomLow = x3_vmArgGet(thread, 1);
    spanLength = x3_vmArgGet(thread, 2) - randomLow;
    return randomLow + ((s32)x3_MMathMakeRandomInt() % (spanLength + 1));
}

float x3_MMathCalcLengthXZ(const Vector4 *vector);

/* Script native: set the size extents of a slot's model; mode 0 uses X/Y, mode 1 derives the radius from the XZ length.
 */
int x3_sbNativeSetModelSize(SbThread *thread, int *status) {
    RgDispModel *slotObject;
    XenoActor *model;
    s32 mode;
    f32 extentX;
    f32 extentY;
    f32 extentZ;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 1 || x3_VM_PLUGIN_CNT_GET(thread) > 5) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    slotObject = x3_RgDispModelFindByKey(x3_vmArgGet(thread, 1));
    if (slotObject == 0) {
        return 0;
    }
    model = slotObject->actor;
    mode = x3_vmArgTagIsZero(thread, 2) ? model->shape : x3_vmArgGet(thread, 2);
    extentX = x3_vmArgTagIsZero(thread, 3) ? model->extents.x : x3_vmArgGet(thread, 3) * 0.01f;
    extentY = x3_vmArgTagIsZero(thread, 4) ? model->extents.y : x3_vmArgGet(thread, 4) * 0.01f;
    extentZ = x3_vmArgTagIsZero(thread, 5) ? model->extents.z : x3_vmArgGet(thread, 5) * 0.01f;
    switch (mode) {
    case 0:
        model->shape = mode;
        model->extents.x = extentX;
        model->extents.y = extentY;
        model->extents.w = extentX;
        model->collision[0].radius = extentX;
        break;
    case 1:
        model->shape = mode;
        model->extents.x = extentX;
        model->extents.y = extentY;
        model->extents.z = extentZ;
        model->collision[0].radius = model->extents.w = x3_MMathCalcLengthXZ(&model->extents) * 0.5f;
        break;
    default: return 0;
    }
    return 1;
}

/* Script native objx.setOffsetPivot: moves a slot's actor by the given offset (hundredths, default the stored vector60)
   and stores the negated offset in vector60, so a call without arguments undoes the last shift. */
int x3_sbNativeSetObjectOffsetPivot(SbThread *thread, int *status) {
    RgDispModel *slotObject;
    XenoActor *actor;
    f32 valueX;
    f32 valueY;
    f32 valueZ;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 1 || x3_VM_PLUGIN_CNT_GET(thread) >= 5) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    slotObject = x3_RgDispModelFindByKey(x3_vmArgGet(thread, 1));
    if (slotObject == 0) {
        return 0;
    }
    actor = slotObject->actor;
    if (actor == 0) {
        return 0;
    }
    if (x3_vmArgTagIsZero(thread, 2)) {
        valueX = actor->vector60.x;
    } else {
        valueX = x3_vmArgGet(thread, 2) * 0.01f;
    }
    if (x3_vmArgTagIsZero(thread, 3)) {
        valueY = actor->vector60.y;
    } else {
        valueY = x3_vmArgGet(thread, 3) * 0.01f;
    }
    if (x3_vmArgTagIsZero(thread, 4)) {
        valueZ = actor->vector60.z;
    } else {
        valueZ = x3_vmArgGet(thread, 4) * 0.01f;
    }
    actor->position.x = actor->position.x + valueX;
    actor->position.y = actor->position.y + valueY;
    actor->position.z = actor->position.z + valueZ;
    actor->vector60.x = -valueX;
    actor->vector60.y = -valueY;
    actor->vector60.z = -valueZ;
    return 1;
}

void x3_XenoActorRequestLocalBlend(XenoActor *actor);

void x3_XenoActorCheckMode(XenoActor *actor, int motionSlot);

/* Script native: set or clear the flag mask on a slot; mask bit 0x400000 also resets the effect state and the actor
 * channel. */
int x3_sbNativeSetObjectFlags(SbThread *thread, int *status) {
    RgDispModel *object;
    PlayerKindBlock *state;
    s32 partIndex;
    u32 mask;
    s32 enable;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 2 || x3_VM_PLUGIN_CNT_GET(thread) >= 4) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    partIndex = x3_vmArgGet(thread, 1);
    mask = x3_vmArgGet(thread, 2);
    enable = x3_vmArgTagIsZero(thread, 3) ? 1 : x3_vmArgGet(thread, 3);
    object = x3_RgDispModelFindByKey(partIndex);
    if (object == 0) {
        return 0;
    }
    object->modelFlags = enable ? (object->modelFlags | mask) : (object->modelFlags & ~mask);
    if (mask & 0x400000) {
        if (object->spawnKind == 1) {
            state = &object->block.player;
            if (enable == 0) {
                if (state->previousMagnitude <= 0.0f) {
                    object->previousStateBits &= ~0x10000;
                } else {
                    object->previousStateBits |= 0x10000;
                }
            }
            state->requestedMode = 0;
            state->appliedMode = 0;
        }
        if (object->actor != 0) {
            x3_XenoActorRequestLocalBlend(object->actor);
            x3_XenoActorCheckMode(object->actor, 0);
        }
    }
    return 1;
}

/* Script native: set or clear the bit mask in a slot's statusFlags. */
int x3_sbNativeSetObjectStatusBits(SbThread *thread, int *status) {
    s32 modelIndex;
    s32 bitMask;
    s32 setBits;
    RgDispModel *slotObject;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 2 || x3_VM_PLUGIN_CNT_GET(thread) >= 4) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    modelIndex = x3_vmArgGet(thread, 1);
    bitMask = x3_vmArgGet(thread, 2);
    if (!x3_vmArgTagIsZero(thread, 3)) {
        setBits = x3_vmArgGet(thread, 3);
    } else {
        setBits = 1;
    }
    slotObject = x3_RgDispModelFindByKey(modelIndex);
    if (0 == slotObject) {
        return 0;
    }
    slotObject->stateBits = setBits ? (slotObject->stateBits | bitMask) : (slotObject->stateBits & ~bitMask);
    return 1;
}

void x3_mapUnitBindGround(void *request, int arg);

/* Script native: apply mapUnitBindGround with a mode to one slot, or to every slot of kind 0x10017 when the index is
 * negative. */
int x3_sbNativeSetObjectBindMode(SbThread *thread, int *status) {
    s32 partIndex;
    s32 mode;
    RgDispModel *slotObject;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 1 || x3_VM_PLUGIN_CNT_GET(thread) >= 3) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    partIndex = x3_vmArgGet(thread, 1);
    if (x3_vmArgTagIsZero(thread, 2) == 0) {
        mode = x3_vmArgGet(thread, 2);
    } else {
        mode = -1;
    }
    if (partIndex < 0) {
        slotObject = 0;
        for (;;) {
            slotObject = x3_RgDispModelNextByKind(0x10017, slotObject);
            if (slotObject == 0) {
                break;
            }
            x3_mapUnitBindGround(slotObject, mode);
        }
        return 1;
    }
    slotObject = x3_RgDispModelFindByKey(partIndex);
    if (slotObject == 0) {
        return 0;
    }
    x3_mapUnitBindGround(slotObject, mode);
    return 1;
}

/* Script native: store a value in shortA of one slot, or of every kind-7 slot when the index is negative. */
int x3_sbNativeSetObjectShortA(SbThread *thread, int *status) {
    s32 dispModelIndex;
    RgDispModel *slotObject;
    s32 value;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    dispModelIndex = x3_vmArgGet(thread, 1);
    value = x3_vmArgGet(thread, 2);
    if (dispModelIndex < 0) {
        slotObject = 0;
        while ((slotObject = x3_RgDispModelNextByKind(7, slotObject)) != 0) {
            slotObject->footId = value;
        }
        return 1;
    }
    slotObject = x3_RgDispModelFindByKey(dispModelIndex);
    if (slotObject == 0) {
        return 0;
    }
    slotObject->footId = value;
    return 1;
}


void x3_RgDispModelSetOwner(RgDispModel *model, RgDispModel *owner);

/* Script native: link a slot to another slot (RgDispModelSetOwner), or unlink it when the value is negative. */
int x3_sbNativeSetObjectParent(SbThread *thread, int *status) {
    s32 dispModelIndex;
    s32 value;
    RgDispModel *slotObject;
    RgDispModel *targetObject;

    if (x3_VM_PLUGIN_CNT_GET(thread) <= 0 || x3_VM_PLUGIN_CNT_GET(thread) >= 3) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    dispModelIndex = x3_vmArgGet(thread, 1);
    value = x3_vmArgGet(thread, 2);
    slotObject = x3_RgDispModelFindByKey(dispModelIndex);
    if (slotObject == 0) {
        return 0;
    }
    if (value < 0) {
        x3_RgDispModelSetOwner(slotObject, 0);
    } else {
        targetObject = x3_RgDispModelFindByKey(value);
        if (targetObject == 0) {
            return 0;
        }
        x3_RgDispModelSetOwner(slotObject, targetObject);
    }
    return 1;
}

s32 x3_mapUnitCollisionSet(void *slot, s32 useAlternate);

/* Script native: call mapUnitCollisionSet on a slot with a mode. */
int x3_sbNativeSetObjectChildState(SbThread *thread, int *status) {
    RgDispModel *slotObject;
    s32 dispModelIndex;
    s32 mode;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    dispModelIndex = x3_vmArgGet(thread, 1);
    mode = x3_vmArgGet(thread, 2);
    slotObject = x3_RgDispModelFindByKey(dispModelIndex);
    if (slotObject != 0) {
        x3_mapUnitCollisionSet(slotObject, mode);
        return 1;
    }
    return 0;
}

s32 x3_roundScaledToInt(f32 firstFactor, f32 secondFactor);

s32 x3_angleWrapTurns(f32 angle, f32 turns);

/* Natives of the owner cfmap, in table order (14 rows and the end row). The script names do not match what several
   natives do (setGravity, setFloorLightID, setFloorLightRatio); the function names say what the code does. */
SbNativeMethod x3_gSbCfmapNativeTable[15] = {
    {"setGravity", x3_sbNativeSetPartScales, 0},
    {"setFloorLightID", x3_sbNativeSetMapProbeTimeout, 0},
    {"setFloorLightRatio", x3_sbNativeReturnZero, 0},
    {"setFloorLightRatio2", x3_sbNativeSetPointSlotFractions, 2},
    {"setLight", x3_sbNativeSetLight, 1},
    {"setPointLight", x3_sbNativeSetPointLight, 8},
    {"unsetPointLight", x3_sbNativeLightClear, 1},
    {"setFootEffect", x3_sbNativeSetFootEffectSlot, 2},
    {"setAnimFlg", x3_sbNativeSetPartsFlags, 2},
    {"setAnimFrame", x3_sbNativeSetPartsFirstFraction, 2},
    {"setAnimSpeed", x3_sbNativeSetPartsSecondFraction, 2},
    {"visibleMapParts", x3_sbNativeSetMapPartVisible, 2},
    {"transparentMapParts", x3_sbNativeSetMapPartTransparency, 2},
    {"setShootParams", x3_sbNativeSetShootScales, 0},
    {0, 0, 0},
};

SbNativeMethod x3_gSbDebugNativeTable[2] = {
    {"put", x3_sbNativeReturnOne, 1},
    {0, 0, 0},
};

SbNativeMethod x3_gSbMathNativeTable[5] = {
    {"atan", x3_sbNativeAtan2, 2},
    {"cos", x3_sbNativeCosine, 1},
    {"sin", x3_sbNativeSine, 1},
    {"random", x3_sbNativeRandomRange, 2},
    {0, 0, 0},
};

/* Script native: return position, angle or scale component (selected by field 0-8) of a slot object, scaled by 100. */
int x3_sbNativeGetObjectTransform(SbThread *thread, int *status) {
    RgDispModel *slotObject;
    s32 slotKind;
    s32 result;
    s32 field;
    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    slotKind = x3_vmArgGet(thread, 1);
    field = x3_vmArgGet(thread, 2);
    slotObject = x3_RgDispModelFindByKey(slotKind);
    if (slotObject == 0) {
        return 0;
    }
    switch (field) {
    case 0: result = x3_roundScaledToInt(slotObject->position.x, 100.0f); break;
    case 1: result = x3_roundScaledToInt(slotObject->position.y, 100.0f); break;
    case 2: result = x3_roundScaledToInt(slotObject->position.z, 100.0f); break;
    case 3: result = x3_angleWrapTurns(slotObject->rotation.x, 100.0f); break;
    case 4: result = x3_angleWrapTurns(slotObject->rotation.y, 100.0f); break;
    case 5: result = x3_angleWrapTurns(slotObject->rotation.z, 100.0f); break;
    case 6: result = x3_roundScaledToInt(slotObject->scale.x, 100.0f); break;
    case 7: result = x3_roundScaledToInt(slotObject->scale.y, 100.0f); break;
    case 8: result = x3_roundScaledToInt(slotObject->scale.z, 100.0f); break;
    default: return 0;
    }
    return result;
}

/* The setters of the map unit kinds (main/mapUnitHelpers.c, main/terminalObject.c). */
int x3_breakableShakeClassSet(void *slot, int value);

int x3_breakableEffectSet(void *slot, int value);

int x3_breakableVoiceSet(void *slot, int value);

int x3_terminalScaleSelect(void *owner, s32 useLargeScale);

/* Script native: set the slot property chosen by argument 2 (halfScale, flags, effect scale, handlers, state bits...)
 * from argument 3. */
int x3_sbNativeSetObjectParam(SbThread *thread, int *status) {
    RgDispModel *slotObject;
    XenoActor *actor;
    s32 selector;
    s32 index;
    f32 value;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 3) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    index = x3_vmArgGet(thread, 1);
    selector = x3_vmArgGet(thread, 2);
    slotObject = x3_RgDispModelFindByKey(index);
    if (slotObject == 0) {
        return 0;
    }
    actor = slotObject->actor;
    switch (selector) {
    case 0:
        value = x3_vmArgGet(thread, 3) * 0.01f;
        slotObject->halfScale0 = value;
        break;
    case 1: {
        s32 bits = x3_vmArgGet(thread, 3);
        if ((bits & 0xEEEEEEEE) != 0) {
            return 0;
        }
        slotObject->unk_13C = bits;
    } break;
    case 2:
        if (actor != 0) {
            value = x3_vmArgGet(thread, 3) * 0.01f;
            if (value < 0.0f) {
                value = 0.0f;
            }
            if (value > 1.0f) {
                value = 1.0f;
            }
            slotObject->actor->shadowStrength = value;
        }
        break;
    case 3: x3_breakableShakeClassSet(slotObject, x3_vmArgGet(thread, 3)); break;
    case 4:
        x3_breakableEffectSet(slotObject, x3_srsParseEffectFileName(x3_vmStringGet(thread, x3_vmArgGet(thread, 3))));
        break;
    case 5: x3_breakableVoiceSet(slotObject, x3_vmArgGet(thread, 3)); break;
    case 6:
        if (actor != 0) {
            if (x3_vmArgGet(thread, 3) != 0) {
                actor->drawFlags &= 0x7FFFFFFF;
            } else {
                actor->drawFlags |= 0x80000000;
            }
        }
        break;
    case 7:
        if (actor != 0) {
            if (x3_vmArgGet(thread, 3) != 0) {
                actor->drawFlags |= 0x20000;
            } else {
                actor->drawFlags &= 0xFFFDFFFF;
            }
        }
        break;
    case 8:
        value = x3_vmArgGet(thread, 3) * 0.01f;
        slotObject->halfScale1 = value;
        break;
    case 9: x3_terminalScaleSelect(slotObject, x3_vmArgGet(thread, 3)); break;
    case 10:
        if (slotObject->spawnKind != 4) {
            return 0;
        }
        slotObject->block.castCharacter.playingHandle = x3_vmArgGet(thread, 3);
        break;
    case 11: {
        s32 step = x3_vmArgGet(thread, 3);
        if ((unsigned int)(step + 1) >= 5) {
            return 0;
        }
        slotObject->unk_146 = step;
    } break;
    case 12:
        if (x3_vmArgGet(thread, 3) != 0) {
            slotObject->stateBits &= 0xFFEFFFFF;
        } else {
            slotObject->stateBits |= 0x100000;
        }
        break;
    default: return 0;
    }
    return 1;
}

/* The effect calls of a script effect unit (main/sefLinkedObject.c, main/sefEffectRuntime.c): they take the effect
 * object of the unit. */
void x3_sefHandleSetColour(void *linkedObject, const void *vector);

typedef Vector4 EffectVector;

/* Script native: set the vector of a slot object's effect (kind 0x4000) from three arguments in hundredths. */
int x3_sbNativeSetEffectVector(SbThread *thread, int *status) {
    EffectVector vector;
    RgDispModel *slotObject;
    s32 xArg;
    s32 yArg;
    s32 zArg;
    ScriptEffectKindBlock *state;
    if (x3_VM_PLUGIN_CNT_GET(thread) != 4) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    slotObject = x3_RgDispModelFindByKey(x3_vmArgGet(thread, 1));
    if (slotObject == 0) {
        return 0;
    }
    xArg = x3_vmArgGet(thread, 2);
    yArg = x3_vmArgGet(thread, 3);
    zArg = x3_vmArgGet(thread, 4);
    state = &slotObject->block.scriptEffect;
    if (slotObject->spawnKind != 0x4000) {
        return 0;
    }
    if (state->effectObject == 0) {
        return 0;
    }
    Vu0SetOrigin(&vector);
    vector.x = xArg * 0.01f;
    vector.y = yArg * 0.01f;
    vector.z = zArg * 0.01f;
    vector.w = slotObject->alpha;
    x3_sefHandleSetColour(state->effectObject, &vector);
    return 1;
}

void x3_mapUnitRelease(RgDispModel *model);

void x3_treasureBoxReset(void *spawnSlot);

void x3_pickupResetHandler(void *actor);

/* Script native: free a slot through mapUnitRelease, first resetting its linked object by kind when mode is 1. */
int x3_sbNativeDeleteObject(SbThread *thread, int *status) {
    RgDispModel *slotObject;
    RgDispModel *linkedObject;
    s32 mode;

    if (x3_VM_PLUGIN_CNT_GET(thread) <= 0 || x3_VM_PLUGIN_CNT_GET(thread) >= 3) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    slotObject = x3_RgDispModelFindByKey(x3_vmArgGet(thread, 1));
    if (slotObject == 0) {
        return 0;
    }
    if (x3_vmArgTagIsZero(thread, 2) != 0) {
        mode = 0;
    } else {
        mode = x3_vmArgGet(thread, 2);
    }
    if (mode == 1 && slotObject->spawnKind == 16 && slotObject->linkedKey != 0) {
        linkedObject = x3_RgDispModelFindByKey(slotObject->linkedKey);
        if (linkedObject != 0) {
            switch (linkedObject->spawnKind) {
            case 512: x3_treasureBoxReset(linkedObject); break;
            case 1024: x3_pickupResetHandler(linkedObject); break;
            }
        }
    }
    x3_mapUnitRelease(slotObject);
    return 1;
}

void x3_mapUnitMoveStart(void *object, int frameCount, const Vector4 *target);

/* Script native: build an offset vector from arguments (defaults: the slot position) and pass it to mapUnitMoveStart.
 */
int x3_sbNativeMoveObject(SbThread *thread, int *status) {
    AlignedVector4 offset;
    RgDispModel *slotObject;
    s32 index;
    f32 value;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 2 || x3_VM_PLUGIN_CNT_GET(thread) >= 6) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    Vu0SetOrigin(&offset);
    slotObject = x3_RgDispModelFindByKey(x3_vmArgGet(thread, 1));
    if (slotObject == 0) {
        return 0;
    }
    index = x3_vmArgGet(thread, 2);
    if (x3_vmArgTagIsZero(thread, 3) != 0) {
        value = slotObject->position.x;
    } else {
        value = x3_vmArgGet(thread, 3) * 0.01f;
    }
    offset.x = value;
    if (x3_vmArgTagIsZero(thread, 4) != 0) {
        value = slotObject->position.y;
    } else {
        value = x3_vmArgGet(thread, 4) * 0.01f;
    }
    offset.y = value;
    if (x3_vmArgTagIsZero(thread, 5) != 0) {
        value = slotObject->position.z;
    } else {
        value = x3_vmArgGet(thread, 5) * 0.01f;
    }
    offset.z = value;
    x3_mapUnitMoveStart(slotObject, index, &offset);
    return 1;
}

/* Script native: add the argument offsets to the slot position and pass the result to mapUnitMoveStart. */
int x3_sbNativeMoveObjectOffset(SbThread *thread, int *status) {
    AlignedVector4 offset;
    RgDispModel *slotObject;
    s32 index;
    f32 value;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 2 || x3_VM_PLUGIN_CNT_GET(thread) >= 6) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    Vu0SetOrigin(&offset);
    slotObject = x3_RgDispModelFindByKey(x3_vmArgGet(thread, 1));
    if (slotObject == 0) {
        return 0;
    }
    index = x3_vmArgGet(thread, 2);
    if (x3_vmArgTagIsZero(thread, 3) == 0) {
        value = x3_vmArgGet(thread, 3) * 0.01f;
    } else {
        value = 0.0f;
    }
    offset.x = value;
    if (x3_vmArgTagIsZero(thread, 4) == 0) {
        value = x3_vmArgGet(thread, 4) * 0.01f;
    } else {
        value = 0.0f;
    }
    offset.y = value;
    if (x3_vmArgTagIsZero(thread, 5) == 0) {
        value = x3_vmArgGet(thread, 5) * 0.01f;
    } else {
        value = 0.0f;
    }
    offset.z = value;
    Vu0SefAddVectorXYZ(&offset, &slotObject->position, &offset);
    x3_mapUnitMoveStart(slotObject, index, &offset);
    return 1;
}

void x3_mapUnitRotateStart(void *object, int frameCount, const Vector4 *target);

/* Script native: build an angle vector (degrees to radians, defaults: the slot ang) and pass it to mapUnitRotateStart.
 */
int x3_sbNativeRotateObject(SbThread *thread, int *status) {
    AlignedVector4 offset;
    RgDispModel *slotObject;
    s32 index;
    f32 value;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 2 || x3_VM_PLUGIN_CNT_GET(thread) >= 6) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    Vu0SetOrigin(&offset);
    slotObject = x3_RgDispModelFindByKey(x3_vmArgGet(thread, 1));
    if (slotObject == 0) {
        return 0;
    }
    index = x3_vmArgGet(thread, 2);
    if (x3_vmArgTagIsZero(thread, 3) != 0) {
        value = slotObject->rotation.x;
    } else {
        value = x3_vmArgGet(thread, 3) * 0.01f * 0.0174532925f;
    }
    offset.x = value;
    if (x3_vmArgTagIsZero(thread, 4) != 0) {
        value = slotObject->rotation.y;
    } else {
        value = x3_vmArgGet(thread, 4) * 0.01f * 0.0174532925f;
    }
    offset.y = value;
    if (x3_vmArgTagIsZero(thread, 5) != 0) {
        value = slotObject->rotation.z;
    } else {
        value = x3_vmArgGet(thread, 5) * 0.01f * 0.0174532925f;
    }
    offset.z = value;
    x3_mapUnitRotateStart(slotObject, index, &offset);
    return 1;
}

void x3_mapUnitScaleStart(void *object, int frameCount, const Vector4 *target);

/* Script native: build a scale vector (w = 1, defaults: the slot scale) and pass it to mapUnitScaleStart. */
int x3_sbNativeScaleObject(SbThread *thread, int *status) {
    AlignedVector4 offset;
    RgDispModel *slotObject;
    s32 index;
    f32 value;
    f32 zValue;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 2 || x3_VM_PLUGIN_CNT_GET(thread) >= 6) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    Vu0SetOrigin(&offset);
    slotObject = x3_RgDispModelFindByKey(x3_vmArgGet(thread, 1));
    if (slotObject == 0) {
        return 0;
    }
    index = x3_vmArgGet(thread, 2);
    if (x3_vmArgTagIsZero(thread, 3) != 0) {
        value = slotObject->scale.x;
    } else {
        value = x3_vmArgGet(thread, 3) * 0.01f;
    }
    offset.x = value;
    if (x3_vmArgTagIsZero(thread, 4) != 0) {
        value = slotObject->scale.y;
    } else {
        value = x3_vmArgGet(thread, 4) * 0.01f;
    }
    offset.y = value;
    if (x3_vmArgTagIsZero(thread, 5) != 0) {
        zValue = slotObject->scale.z;
    } else {
        zValue = x3_vmArgGet(thread, 5) * 0.01f;
    }
    offset.z = zValue;
    offset.w = 1.0f;
    x3_mapUnitScaleStart(slotObject, index, &offset);
    return 1;
}

void x3_mapUnitFadeStart(void *object, int frameCount, float ratio);

/* Script native: call mapUnitFadeStart with a slot, a value and argument 3 scaled by 0.01f. */
int x3_sbNativeTransparentObject(SbThread *thread, int *status) {
    RgDispModel *slotObject;
    s32 value;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 3) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    slotObject = x3_RgDispModelFindByKey(x3_vmArgGet(thread, 1));
    if (slotObject == 0) {
        return 0;
    }
    value = x3_vmArgGet(thread, 2);
    x3_mapUnitFadeStart(slotObject, value, x3_vmArgGet(thread, 3) * 0.01f);
    return 1;
}

void x3_sefRunEffectFrames(struct SefEffectObject *effectObject, f32 frames, f32 frameStep);

/* Script native: call sefRunEffectFrames with x and y on the effect handle of one kind-0x4000 slot, or of all of them
 * when the index is negative. */
int x3_sbNativeProgressEffect(SbThread *thread, int *status) {
    s32 index;
    f32 x;
    f32 y;
    RgDispModel *slotObject;

    if (x3_VM_PLUGIN_CNT_GET(thread) >= 4) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    if (x3_vmArgTagIsZero(thread, 1) == 0) {
        index = x3_vmArgGet(thread, 1);
    } else {
        index = -1;
    }
    x = x3_vmArgGet(thread, 2);
    if (x3_vmArgTagIsZero(thread, 3) == 0) {
        y = x3_vmArgGet(thread, 3);
    } else {
        y = 5.0f;
    }
    if (index < 0) {
        slotObject = 0;
        while ((slotObject = x3_RgDispModelNextByKind(16384, slotObject)) != 0) {
            x3_sefRunEffectFrames(slotObject->block.scriptEffect.effectObject, x, y);
        }
        return 1;
    }
    slotObject = x3_RgDispModelFindByKey(index);
    if (slotObject == 0) {
        return 0;
    }
    if (slotObject->spawnKind != 16384) {
        return 0;
    }
    x3_sefRunEffectFrames(slotObject->block.scriptEffect.effectObject, x, y);
    return 1;
}

void x3_sefHandleSetFrozen(void *linkedObject, s32 linkEnabled);

/* Script native: call sefHandleSetFrozen on the effect handle of a kind-0x4000 slot. */
int x3_sbNativePauseEffect(SbThread *thread, int *status) {
    RgDispModel *slotObject;
    s32 dispModelIndex;
    s32 flag;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    dispModelIndex = x3_vmArgGet(thread, 1);
    flag = x3_vmArgGet(thread, 2) != 0;
    slotObject = x3_RgDispModelFindByKey(dispModelIndex);
    if (slotObject == 0) {
        return 0;
    }
    if (slotObject->spawnKind != 16384) {
        return 0;
    }
    x3_sefHandleSetFrozen(slotObject->block.scriptEffect.effectObject, flag);
    return 1;
}

/* Script native: return 1 when the slot is of kind 2 and its state word, masked with 0x7FFF0000, equals 0x02000000. */
int x3_sbNativeIsModelPc(SbThread *thread, int *status) {
    RgDispModel *slotObject;
    s32 dispModelIndex;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    dispModelIndex = x3_vmArgGet(thread, 1);
    slotObject = x3_RgDispModelFindByKey(dispModelIndex);
    if (slotObject == 0) {
        return 0;
    }
    if (slotObject->spawnKind == 2 && (slotObject->block.person.modelKey & 0x7FFF0000) == 0x02000000) {
        return 1;
    }
    return 0;
}

/* Script native: set the vectorC0 components of a slot from the given arguments (hundredths). */
int x3_sbNativeSetTargetOffset(SbThread *thread, int *status) {
    RgDispModel *slotObject;

    if (x3_VM_PLUGIN_CNT_GET(thread) <= 0 || x3_VM_PLUGIN_CNT_GET(thread) >= 5) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    slotObject = x3_RgDispModelFindByKey(x3_vmArgGet(thread, 1));
    if (slotObject == 0) {
        return 0;
    }
    if (x3_vmArgTagIsZero(thread, 2) == 0) {
        slotObject->effectOffset.x = x3_vmArgGet(thread, 2) * 0.01f;
    }
    if (x3_vmArgTagIsZero(thread, 3) == 0) {
        slotObject->effectOffset.y = x3_vmArgGet(thread, 3) * 0.01f;
    }
    if (x3_vmArgTagIsZero(thread, 4) == 0) {
        slotObject->effectOffset.z = x3_vmArgGet(thread, 4) * 0.01f;
    }
    return 1;
}

void x3_breakableCountdownStart(void *slot, s32 value);

/* Script native: for a slot, clear flag 0x800000, set 0x800 and call breakableCountdownStart when argument 2 is zero.
 */
int x3_sbNativeEntrySetFlag(SbThread *thread, int *status) {
    RgDispModel *slotObject;
    s32 dispModelIndex;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    dispModelIndex = x3_vmArgGet(thread, 1);
    slotObject = x3_RgDispModelFindByKey(dispModelIndex);
    if (slotObject != 0) {
        if (x3_vmArgGet(thread, 2) != 0) {
            return 0;
        }
        slotObject->modelFlags = (slotObject->modelFlags & 0xFF7FFFFF) | 0x800;
        x3_breakableCountdownStart(slotObject, 1);
        return 1;
    }
    return 0;
}

int x3_characterStunStart(void *slot, s32 endless);

/* Script native: return characterStunStart(slot, 1) != 0 for a slot. */
int x3_sbNativeTrapEffect(SbThread *thread, int *status) {
    RgDispModel *slotObject;
    s32 dispModelIndex;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    dispModelIndex = x3_vmArgGet(thread, 1);
    slotObject = x3_RgDispModelFindByKey(dispModelIndex);
    if (slotObject != 0) {
        return x3_characterStunStart(slotObject, 1) != 0;
    }
    return 0;
}

void x3_breakableDetachOpenBox(void *dispModel);

/* Script native: link a slot to another slot id (linkedSlot) and copy its vector with mapUnitSetPosition. */
int x3_sbNativeSikomiObject(SbThread *thread, int *status) {
    RgDispModel *slotObject;
    RgDispModel *linkedObject;
    s32 value;
    s32 mode;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 2 || x3_VM_PLUGIN_CNT_GET(thread) >= 4) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    slotObject = x3_RgDispModelFindByKey(x3_vmArgGet(thread, 1));
    if (slotObject == 0) {
        return 0;
    }
    value = x3_vmArgGet(thread, 2);
    if (value == 0) {
        slotObject->linkedKey = 0;
        return 1;
    }
    linkedObject = x3_RgDispModelFindByKey(value);
    if (linkedObject == 0) {
        return 0;
    }
    slotObject->linkedKey = value;
    x3_mapUnitSetPosition(linkedObject, &slotObject->position);
    if (linkedObject->spawnKind == 4) {
        linkedObject->modelFlags |= 8;
        x3_mapUnitCollisionSet(linkedObject, 0);
    }
    if (x3_vmArgTagIsZero(thread, 3) != 0) {
        mode = 0;
    } else {
        mode = x3_vmArgGet(thread, 3);
    }
    if (mode != 0) {
        if (mode != 1) {
            return 0;
        }
        x3_breakableDetachOpenBox(slotObject);
    }
    return 1;
}

s32 x3_slotCreateKindFourByCode(s32 index, s32 value);

s32 x3_slotCreateActorChild(s32 index);

s32 x3_slotCreateDoor(s32 index, s32 value);

s32 x3_slotCreateDisplayRecord(s32 index, s32 value);

s32 x3_slotCreateEmitter(s32 index, s32 value);

s32 x3_slotCreateShape(s32 index, s32 value);

s32 x3_slotCreateChildTable(s32 index, s32 value);

s32 x3_slotCreateEffect(s32 firstNativeArg, char *effectFileName, s32 thirdNativeArg);

s32 x3_slotCreateFromActorScan(s32 index, s32 value, s32 second);

s32 x3_slotCreateFromSpawnDescriptor(s32 index, s32 value, s32 second);

s32 x3_slotCreateMatrixTable(s32 index, s32 value, s32 second);

s32 x3_slotCreateKindFour(s32 index, s32 value);

s32 x3_slotCreateFocus(s32 index, s32 value, s32 second);

s32 x3_rgDispModelLinkPairAt(s32 index);


/* Script native runtime.setNumber: creates the slot number given by arg 1 of the kind chosen by the selector mask of
   arg 2 (emitter, kind four, shape, door, effect, ...), through the nativeInvoke* helpers, with the optional arguments
   3 and 4. Not a setter of a number. */
int x3_slotCreateBySelector(SbThread *thread, int *status) {
    s32 index;
    s32 selector;
    s32 thirdNativeValue;
    char *thirdNativeEntry;
    s32 fourthNativeValue;
    s32 result;

    if (x3_VM_PLUGIN_CNT_GET(thread) < 2 || x3_VM_PLUGIN_CNT_GET(thread) >= 5) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    index = x3_vmArgGet(thread, 1);
    selector = x3_vmArgGet(thread, 2);
    thirdNativeValue = 0;
    thirdNativeEntry = 0;
    fourthNativeValue = -1;
    if (x3_vmArgTagIsZero(thread, 3) == 0) {
        if ((x3_vmArgTagGet(thread, 3) & 0xFF) == 2) {
            thirdNativeEntry = x3_vmStringGet(thread, x3_vmArgGet(thread, 3));
        } else {
            thirdNativeValue = x3_vmArgGet(thread, 3);
        }
    }
    if (x3_vmArgTagIsZero(thread, 4) == 0) {
        if ((x3_vmArgTagGet(thread, 4) & 0xFF) == 2) {
            x3_vmStringGet(thread, x3_vmArgGet(thread, 4));
        } else {
            fourthNativeValue = x3_vmArgGet(thread, 4);
        }
    }
    switch (selector) {
    case 0x2: result = x3_slotCreateEmitter(index, thirdNativeValue); break;
    case 0x4: result = x3_slotCreateKindFour(index, thirdNativeValue); break;
    case 0x8: result = x3_slotCreateKindFourByCode(index, thirdNativeValue); break;
    case 0x10: result = x3_slotCreateDisplayRecord(index, thirdNativeValue); break;
    case 0x40: result = x3_slotCreateShape(index, thirdNativeValue); break;
    case 0x80: result = x3_slotCreateActorChild(index); break;
    case 0x100:
        result = x3_slotCreateDoor(index, thirdNativeValue);
        if (fourthNativeValue >= 0) {
            x3_slotCreateDoor(index + 1, fourthNativeValue);
            result = x3_rgDispModelLinkPairAt(index);
        }
        break;
    case 0x200: result = x3_slotCreateFromSpawnDescriptor(index, thirdNativeValue, fourthNativeValue); break;
    case 0x400: result = x3_slotCreateFromActorScan(index, thirdNativeValue, fourthNativeValue); break;
    case 0x2000: result = x3_slotCreateMatrixTable(index, thirdNativeValue, fourthNativeValue); break;
    case 0x4000: result = x3_slotCreateEffect(index, thirdNativeEntry, fourthNativeValue); break;
    case 0x8000: result = x3_slotCreateFocus(index, thirdNativeValue, fourthNativeValue); break;
    case 0x20000: result = x3_slotCreateChildTable(index, thirdNativeValue); break;
    default: return 0;
    }
    return result;
}

/* Argument block passed by address to the native lookup helpers. */
typedef struct NativeArgPair {
    /* 0x0 */ s32 firstNativeArg;
    /* 0x4 */ s32 secondNativeArg;
} NativeArgPair;

typedef struct NativeArgTriple {
    /* 0x0 */ s32 firstNativeArg;
    /* 0x4 */ s32 secondNativeArg;
    /* 0x8 */ s32 thirdNativeArg;
} NativeArgTriple;

/* Passes the key and value to personCreate. */
s32 x3_slotCreateEmitter(s32 firstNativeArg, s32 secondNativeArg) {
    ModelSlotRequest nativeArgs;

    nativeArgs.key = firstNativeArg;
    nativeArgs.value = secondNativeArg;
    return x3_personCreate(&nativeArgs);
}

/* Passes (key, character) with no encounter code to castCharacterCreate. The original passes a 12-byte block, and the
 * callee writes its result word after it. The port passes the whole request. */
s32 x3_slotCreateKindFour(s32 secondNativeArg, s32 thirdNativeArg) {
    CastCharacterRequest nativeArgs = {0};

    nativeArgs.slotResourceId = secondNativeArg;
    nativeArgs.variantId = thirdNativeArg;
    nativeArgs.sourceId = 0;
    return x3_castCharacterCreate(&nativeArgs);
}

typedef struct NativeMethodEntry {
    /* 0x0 */ short unmodeled_0x0;
    /* 0x2 */ short methodSlot;
} NativeMethodEntry;

const NativeMethodEntry *x3_encounterCodeFind(s32 nativeCode);

void *x3_characterResourceGet(s32 id);

/* Looks up the method entry of secondNativeArg; when it exists, creates a kind-four slot from (second, first, method
 * slot) and, on success, calls characterResourceGet with the method slot. */
s32 x3_slotCreateKindFourByCode(s32 firstNativeArg, s32 secondNativeArg) {
    const NativeMethodEntry *methodEntry;
    CastCharacterRequest nativeArgs = {0};
    s32 invokeResult;

    methodEntry = x3_encounterCodeFind(secondNativeArg);
    if (methodEntry == 0) {
        return 0;
    }
    nativeArgs.sourceId = secondNativeArg;
    nativeArgs.slotResourceId = firstNativeArg;
    nativeArgs.variantId = methodEntry->methodSlot;
    invokeResult = x3_castCharacterCreate(&nativeArgs);
    if (invokeResult != 0) {
        x3_characterResourceGet(methodEntry->methodSlot);
    }
    return invokeResult;
}

s32 x3_breakablePartCreate(void *request);

/* Packs the two arguments into a NativeArgPair and passes its address to breakablePartCreate. */
s32 x3_slotCreateDisplayRecord(s32 firstNativeArg, s32 secondNativeArg) {
    NativeArgPair nativeArgs;

    nativeArgs.firstNativeArg = firstNativeArg;
    nativeArgs.secondNativeArg = secondNativeArg;
    return x3_breakablePartCreate(&nativeArgs.firstNativeArg);
}

/* Passes the key and value to breakableObjectCreate. */
s32 x3_slotCreateShape(s32 firstNativeArg, s32 secondNativeArg) {
    ModelSlotRequest nativeArgs;

    nativeArgs.key = firstNativeArg;
    nativeArgs.value = secondNativeArg;
    return x3_breakableObjectCreate(&nativeArgs);
}

s32 x3_invisibleActorCreate(s32 *argument);

/* Passes the signature by address to invisibleActorCreate and returns its result. */
s32 x3_slotCreateActorChild(s32 signature) {
    s32 argument;

    argument = signature;
    return x3_invisibleActorCreate(&argument);
}

/* Passes the key and the part table row to doorLeafCreate, which does not read the variant. */
s32 x3_slotCreateDoor(s32 firstNativeArg, s32 secondNativeArg) {
    TableSlotRequest nativeArgs = {0};

    nativeArgs.resourceId = firstNativeArg;
    nativeArgs.index = secondNativeArg;
    return x3_doorLeafCreate(&nativeArgs);
}

void x3_RgDispModelLink(RgDispModel *model, RgDispModel *partner);

/* Links the display models at modelIndex and modelIndex + 1 when both exist; returns 1 when they were linked. */
s32 x3_rgDispModelLinkPairAt(s32 modelIndex) {
    RgDispModel *model;
    RgDispModel *partner;

    model = x3_RgDispModelFindByKey(modelIndex);
    partner = x3_RgDispModelFindByKey(modelIndex + 1);
    if (!((model != 0) && (partner != 0))) {
        return 0;
    }
    x3_RgDispModelLink(model, partner);
    return 1;
}

s32 x3_treasureBoxCreate(void *request);

/* Packs (first, third, second) into a NativeArgTriple and passes its address to treasureBoxCreate. */
s32 x3_slotCreateFromSpawnDescriptor(s32 firstNativeArg, s32 secondNativeArg, s32 thirdNativeArg) {
    NativeArgTriple nativeArgs;

    nativeArgs.firstNativeArg = firstNativeArg;
    nativeArgs.secondNativeArg = thirdNativeArg;
    nativeArgs.thirdNativeArg = secondNativeArg;
    return x3_treasureBoxCreate(&nativeArgs.firstNativeArg);
}


/* Passes (first, third, second) as a pickup request to pickupCreate. */
s32 x3_slotCreateFromActorScan(s32 firstNativeArg, s32 secondNativeArg, s32 thirdNativeArg) {
    PickupRequest nativeArgs;

    nativeArgs.scanFromIndex = firstNativeArg;
    nativeArgs.scanMode = thirdNativeArg;
    nativeArgs.itemKey = secondNativeArg;
    return x3_pickupCreate(&nativeArgs);
}

/* Passes the key, the part table row and the variant to elevatorPartCreate. */
s32 x3_slotCreateMatrixTable(s32 firstNativeArg, s32 secondNativeArg, s32 thirdNativeArg) {
    TableSlotRequest nativeArgs;

    nativeArgs.resourceId = firstNativeArg;
    nativeArgs.index = secondNativeArg;
    nativeArgs.variant = thirdNativeArg;
    return x3_elevatorPartCreate(&nativeArgs);
}

/* Passes the key, the source unit and the effect key of the file name to effectSlotCreate. */
s32 x3_slotCreateEffect(s32 firstNativeArg, char *effectFileName, s32 thirdNativeArg) {
    ScriptEffectRequest nativeArgs;

    nativeArgs.id = firstNativeArg;
    nativeArgs.sourceId = thirdNativeArg;
    nativeArgs.variantId = x3_srsParseEffectFileName(effectFileName);
    return x3_effectSlotCreate(&nativeArgs);
}

/* Passes the three arguments to servicePointCreate. */
s32 x3_slotCreateFocus(s32 firstNativeArg, s32 secondNativeArg, s32 thirdNativeArg) {
    PointRequest nativeArgs;

    nativeArgs.id = firstNativeArg;
    nativeArgs.index = secondNativeArg;
    nativeArgs.argument = thirdNativeArg;
    return x3_servicePointCreate(&nativeArgs);
}

s32 x3_childPartCreate(void *request);

/* Packs the two arguments into a NativeArgPair and passes its address to childPartCreate. */
s32 x3_slotCreateChildTable(s32 firstNativeArg, s32 secondNativeArg) {
    NativeArgPair nativeArgs;

    nativeArgs.firstNativeArg = firstNativeArg;
    nativeArgs.secondNativeArg = secondNativeArg;
    return x3_childPartCreate(&nativeArgs.firstNativeArg);
}

/* Natives of the owner objx, in table order (24 rows and the end row). */
SbNativeMethod x3_gSbObjxNativeTable[25] = {
    {"setSize", x3_sbNativeSetModelSize, 1},
    {"setOffsetPivot", x3_sbNativeSetObjectOffsetPivot, 1},
    {"setAttr", x3_sbNativeSetObjectFlags, 2},
    {"setAttr2", x3_sbNativeSetObjectStatusBits, 2},
    {"setUnduID", x3_sbNativeSetObjectBindMode, 1},
    {"setFootID", x3_sbNativeSetObjectShortA, 2},
    {"setParent", x3_sbNativeSetObjectParent, 2},
    {"setCollision", x3_sbNativeSetObjectChildState, 2},
    {"getParam", x3_sbNativeGetObjectTransform, 2},
    {"setParam", x3_sbNativeSetObjectParam, 3},
    {"setRGB", x3_sbNativeSetEffectVector, 4},
    {"delete", x3_sbNativeDeleteObject, 1},
    {"move", x3_sbNativeMoveObject, 2},
    {"moveOffset", x3_sbNativeMoveObjectOffset, 2},
    {"rotate", x3_sbNativeRotateObject, 2},
    {"scale", x3_sbNativeScaleObject, 2},
    {"transparent", x3_sbNativeTransparentObject, 3},
    {"progress", x3_sbNativeProgressEffect, 2},
    {"pause", x3_sbNativePauseEffect, 2},
    {"isModelPC", x3_sbNativeIsModelPc, 1},
    {"setTargetOffset", x3_sbNativeSetTargetOffset, 1},
    {"sendSignal", x3_sbNativeEntrySetFlag, 2},
    {"trapEffect", x3_sbNativeTrapEffect, 1},
    {"sikomi", x3_sbNativeSikomiObject, 2},
    {0, 0, 0},
};
