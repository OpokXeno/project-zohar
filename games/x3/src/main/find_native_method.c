#include "common.h"
#include "shared.h"
#include "vu0_macro.h"

typedef int s32;

typedef float f32;

typedef struct GameStateScaleParts {
    unsigned char pad_0000[0x830];
    s32 partsSelf;
    f32 partsScaleA;
    f32 partsScaleB;
} GameStateScaleParts;

s32 x3_VM_PLUGIN_CNT_GET();

void x3_sbSlotJumpRequest(s32 thread, s32 key);

s32 x3_vmArgTagIsZero(s32 thread, s32 index);

s32 x3_vmArgGet(s32 thread, s32 index);

typedef struct GameStateParts {
    unsigned char pad_0000[0x830];
    s32 partsSelf;
} GameStateParts;

void *x3_stateBlockGet();

/* Script native cfmap.setGravity: stores two part scales in the game state block (partsScaleA from arg 1, partsScaleB
   from arg 2, both hundredths; a missing tag uses the default). The script name does not describe it. */
s32 x3_sbNativeSetPartScales(s32 thread) {
    GameStateScaleParts *gameState;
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
    gameState->partsScaleB = scaleB;
    gameState->partsScaleA = scaleA;
    return 1;
}

void x3_mapFloorLightSelect(int timeout);

struct GameStateTimeout {
    unsigned char unmodeled_0000[0x9E0];
    int floorLightId;
};

/* Script native cfmap.setFloorLightID: stores the map-probe timeout (arg 1, default -1) in the game state and passes it
   to mapFloorLightSelect. The script name does not describe it. */
int x3_sbNativeSetMapProbeTimeout(int thread) {
    struct GameStateTimeout *gameState;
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
s32 x3_sbNativeReturnZero(void) {
    return 0;
}

typedef struct SetupParams {
    s32 mode;
    f32 fractionB;
    f32 fractionC;
    f32 fractionA;
} SetupParams;

void x3_floorLightRatioStore(void *params);

/* Script native cfmap.setFloorLightRatio2: arg 2 is the mode; args 3-5 are percentages (fractions after *0.01) with
   defaults (0.4, then half of the rest each); calls floorLightRatioStore. */
s32 x3_sbNativeSetPointSlotFractions(s32 thread) {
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

s32 x3_MMathNormalizeVector2(Vector4 *outVector, Vector4 *inputVector);

void *x3_RgDispModelNextByKind(s32 kind, void *previous);

typedef struct GameStateLightParts {
    unsigned char unmodeled_0000[0x830];
    s32 partsSelf;
    f32 partsScaleA;
    f32 partsScaleB;
    f32 partsScaleC;
    f32 partsScaleD;
    unsigned char unmodeled_0844[0x45C];
    unsigned char partsFlags[0x100];
    f32 partsScales[0x100];
} GameStateLightParts;

enum SlotKind {
    SLOT_KIND_NONE,
    SLOT_KIND_WIDTH = 0x7fffffff /* kept: the enum width decides the alias set of the kind field */
};

enum SlotFlags {
    SLOT_FLAGS_NONE,
    SLOT_FLAGS_WIDTH = 0x7fffffff /* kept: the enum width decides the alias set of the flags field */
};

/* The actor block a slot object points to (+0x24): size/extents, angles, rotation and scale vectors. */
typedef struct SlotActor {
    s32 unmodeled_00;
    s32 mode;
    u8 unmodeled_08[8];
    union {
        Vector4 vector;
        s32 words[4];
    } extents;
    Vector4 position;
    Vector4 vector30;
    Vector4 angle;
    Vector4 rot;
    Vector4 vector60;
    Vector4 vector70;
    Vector4 scale;
    s32 flags90;
    u8 unmodeled_98[8];
    s16 halfword9C;
    s16 halfword9E;
    f32 fogDensity;
    u8 unmodeled_A4[0xf8 - 0xa4];
    s32 field0F8;
    u8 unmodeled_FC[0x12c - 0xfc];
    f32 field12C;
    u8 unmodeled_130[0x4ec - 0x130];
    s32 field4EC;
    u8 unmodeled_4F0[0x510 - 0x4f0];
    void *field510;
    u8 unmodeled_514[0x528 - 0x514];
    void *field528;
    u8 unmodeled_52C[0x6cc - 0x52c];
    f32 field6CC;
} SlotActor;

typedef struct SlotState {
    s32 unmodeled_00;
    s32 unmodeled_04;
    union {
        void *pointer;
        s32 handle;
        f32 fraction;
    } value;
    u8 unmodeled_0C[0x20 - 0x0C];
    f32 timer;
    u8 unmodeled_24[0x90 - 0x24];
    s16 slotA;
    s16 slotB;
} SlotState;

/* A slot object allocated by RgDispModelAlloc (stride 0x230). */
typedef struct SlotObject {
    enum SlotFlags flags;
    s32 unmodeled_04;
    s32 statusFlags;
    s32 flags0C;
    enum SlotKind kind;
    s32 unmodeled_14;
    u8 unmodeled_18[4];
    void (*update)();
    void (*release)();
    SlotActor *model;
    s32 slotIndex;
    u8 unmodeled_2C[4];
    s32 childId;
    s32 linkedSlot;
    u8 unmodeled_38[8];
    Vector4 pos;
    Vector4 vector50;
    Vector4 ang;
    Vector4 vector70;
    Vector4 scale;
    u8 unmodeled_90[0xC0 - 0x90];
    f32 vectorC0[3];
    u8 unmodeled_CC[0x128 - 0xCC];
    f32 vectorW;
    s32 field12C;
    void *field130;
    f32 halfScale;
    f32 field138;
    s32 field13C;
    u8 unmodeled_140[4];
    s16 shortA;
    s16 shortB;
    u8 unmodeled_148[0x150 - 0x148];
    SlotState state;
} SlotObject;

/* Zeroes the 16-byte vector at destination with sqc2 of the VU0 zero register vf0. */
static inline void Vector4ZeroSqc2(Vector4 *vector) {
    __asm__ __volatile__("sqc2 $vf0, 0(%0)" : : "r"(vector) : "memory");
}

typedef struct {
    Vector4 dir[7];
    Vector4 col[6];
    Vector4 amb;
    Vector4 x;
    Vector4 fog;
} LightTable;

typedef struct {
    u8 unmodeled_0000[0x860];
    LightTable lights;
    u8 unmodeled_0960[0xc74 - 0x960];
    f32 fogDensity;
} LightStateBlock;

/* kept apart: float-array indexing of the light table decides the emitted addressing */
typedef struct {
    f32 dirComponents[7][4];
    f32 colComponents[6][4];
} LightComponentView;

/* Script native: set directional light 0/1, ambient (2) or fog (3) colour and direction from the arguments. */
int x3_sbNativeSetLight(s32 thread) {
    LightStateBlock *stateBlock;
    Vector4 direction;
    s32 lightId;
    SlotObject *slotObject;
    f32 red;
    f32 green;
    f32 blue;
    LightTable *lights;
    LightComponentView *components;
    stateBlock = x3_stateBlockGet();
    lights = &stateBlock->lights;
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
    Vector4ZeroSqc2(&direction);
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
            stateBlock->fogDensity = red;
        } else {
            red = 0.2f;
            stateBlock->fogDensity = red;
        }
        while ((slotObject = x3_RgDispModelNextByKind(7, slotObject)) != 0) {
            if (slotObject->model != 0) {
                slotObject->model->fogDensity = red;
            }
        }
        break;
    default: return 0;
    }
    return 1;
}

typedef struct DispParamBlock {
    f32 pos[4];
    s32 flag;
    s32 reserved[3];
    f32 scale[4];
} DispParamBlock;

void x3_xenoActorLightSetPointLight(s32 object, DispParamBlock *block, s32 *flag);

/* Script native: 8 arguments: object id (arg 1), colour (args 2-4, 0..255), flag 1, four scales (args 5-8, hundredths)
 * passed to xenoActorLightSetPointLight. */
s32 x3_sbNativeSetPointLight(s32 thread) {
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
    x3_xenoActorLightSetPointLight(object, &block, &block.flag);
    return 1;
}

void x3_xenoActorLightSlotClear(s32 index);

/* Script native: clears the light slot given by arg 1. */
s32 x3_sbNativeLightClear(s32 thread) {
    s32 lightSlot;
    if (x3_VM_PLUGIN_CNT_GET() != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    lightSlot = x3_vmArgGet(thread, 1);
    x3_xenoActorLightSlotClear(lightSlot);
    return 1;
}

struct GameStateView {
    unsigned char unmodeled_0000[0x9E0];
    int mapProbeTimeout;
    unsigned char unmodeled_09E4[0xAE4 - 0x9E4];
    int slotValue[100];
};

void *x3_vmStringGet(int thread, int key);

int x3_srsParseEffectFileName(void *dest);

/* Script native: stores srsParseEffectFileName of the keyed entry (arg 2) at gameState->slotValue[arg 1] (index below
 * 100). */
int x3_sbNativeSetFootEffectSlot(int thread) {
    struct GameStateView *gameState;
    unsigned int slotIndex;
    int slotValue;

    if (x3_VM_PLUGIN_CNT_GET(thread) != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    slotIndex = x3_vmArgGet(thread, 1);
    slotValue = x3_srsParseEffectFileName(x3_vmStringGet(thread, x3_vmArgGet(thread, 2)));
    if (slotIndex >= 100) {
        return 0;
    }
    gameState = x3_stateBlockGet();
    gameState->slotValue[slotIndex] = slotValue;
    return 1;
}

void x3_xrgObjectSetPartsFlags(s32 object, s32 partIndex, s32 flags);

void x3_xrgObjectClearPartsFlags(s32 object, s32 partIndex, s32 flags);

void x3_xrgObjectResetPartsFlags(s32 object, s32 partIndex);

/* Script native: set (mode 0), clear (mode 1) or reset (mode 2) the parts flags of partsSelf in the game state block.
 */
int x3_sbNativeSetPartsFlags(s32 thread) {
    GameStateParts *gameState = x3_stateBlockGet();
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
    case 0: x3_xrgObjectSetPartsFlags(gameState->partsSelf, partIndex, x3_vmArgGet(thread, 3)); break;
    case 1: x3_xrgObjectClearPartsFlags(gameState->partsSelf, partIndex, x3_vmArgGet(thread, 3)); break;
    case 2: x3_xrgObjectResetPartsFlags(gameState->partsSelf, partIndex); break;
    default: return 0;
    }
    return 1;
}

s32 x3_xrgObjectSetPartsTime(s32 self, s32 partNumber, f32 fraction);

/* Script native: sets the time fraction (arg 2, percent) of part arg 1 of partsSelf. */
s32 x3_sbNativeSetPartsFirstFraction(s32 thread) {
    GameStateParts *gameState;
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
        x3_xrgObjectSetPartsTime(gameState->partsSelf, partNumber, percent / 100.0f);
        return 1;
    }
    return 0;
}

s32 x3_xrgObjectSetPartsWeight(s32 self, s32 partNumber, f32 fraction);

/* Script native: sets the weight fraction (arg 2, percent) of part arg 1 of partsSelf. */
s32 x3_sbNativeSetPartsSecondFraction(s32 thread) {
    GameStateParts *gameState;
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
        x3_xrgObjectSetPartsWeight(gameState->partsSelf, partNumber, percent / 100.0f);
        return 1;
    }
    return 0;
}

/* Sets the mask bits in the word at address (block->partsSelf + offset). */
static inline void setFlagWordBits(GameStateParts *gameState, s32 wordOffset, s32 mask) {
    *(s32 *)((char *)gameState->partsSelf + wordOffset) |= mask;
}

/* Clears the mask bits in the word at address (block->partsSelf + offset). */
static inline void clearFlagWordBits(GameStateParts *gameState, s32 wordOffset, s32 mask) {
    *(s32 *)((char *)gameState->partsSelf + wordOffset) &= ~mask;
}

/* Script native: arg 1 is a bit index into the 32-bit flag words at partsSelf + 0x2F0; arg 2 nonzero clears the bit,
 * zero sets it. */
s32 x3_sbNativeSetMapPartVisible(s32 thread) {
    GameStateParts *gameState;
    s32 bitIndex;
    s32 clearBit;

    if (x3_VM_PLUGIN_CNT_GET() != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    bitIndex = x3_vmArgGet(thread, 1);
    clearBit = x3_vmArgGet(thread, 2);
    gameState = x3_stateBlockGet();
    if (clearBit != 0) {
        clearFlagWordBits(gameState, (bitIndex >> 5) * 4 + 0x2F0, 1 << (bitIndex & 31));
    } else {
        setFlagWordBits(gameState, (bitIndex >> 5) * 4 + 0x2F0, 1 << (bitIndex & 31));
    }
    return 1;
}

typedef struct GameStatePartsTable {
    unsigned char pad_0000[0x830];
    s32 partsSelf;
    f32 partsScaleA;
    f32 partsScaleB;
    f32 partsScaleC;
    f32 partsScaleD;
    unsigned char unmodeled_0844[0x45C];
    unsigned char partsFlags[0x100];
    f32 partsScales[0x100];
} GameStatePartsTable;

/* Script native: index (arg 1, below 0x101) sets partsScales[index] from arg 3 (hundredths, unless its tag is zero) and
 * bit 0 of partsFlags[index] from arg 2. */
s32 x3_sbNativeSetMapPartTransparency(s32 thread) {
    GameStatePartsTable *gameState;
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
    if (x3_vmArgTagIsZero(thread, 3) == 0) {
        gameState->partsScales[index] = x3_vmArgGet(thread, 3) * 0.01f;
    }
    if (flagBitValue != 0) {
        gameState->partsFlags[index] |= 1;
    } else {
        gameState->partsFlags[index] &= 0xFE;
    }
    return 1;
}

/* Script native: sets partsScaleC (arg 1, hundredths, default 3.0) and partsScaleD (arg 2, hundredths, default
 * 10000.0). */
s32 x3_sbNativeSetShootScales(s32 thread) {
    GameStatePartsTable *gameState;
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
    gameState->partsScaleC = scaleC;
    gameState->partsScaleD = scaleD;
    return 1;
}

/* Script native deb.put: does nothing and returns 1. */
s32 x3_sbNativeReturnOne(void) {
    return 1;
}

float x3_srsAtan2(float x, float y);

/* Script native: returns srsAtan2(arg 1, arg 2) (both hundredths) scaled by 10000, truncated to s32. */
s32 x3_sbNativeAtan2(s32 thread) {
    if (x3_VM_PLUGIN_CNT_GET() != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    return (s32)(x3_srsAtan2(x3_vmArgGet(thread, 1) * 0.01f, x3_vmArgGet(thread, 2) * 0.01f) * 10000.0f);
}

/* Cosine of an angle in radians through the VU0 microprogram at 0xE8 (argument in vf4, result in vf1). */
static inline f32 VuCosine(f32 angle) {
    f32 result;

    __asm__ __volatile__("mfc1 $8, %1\n\t"
                         "qmtc2.ni $8, $vf4\n\t"
                         "vcallms 0xE8\n\t"
                         "qmfc2.i $8, $vf1\n\t"
                         "mtc1 $8, %0"
                         : "=f"(result)
                         : "f"(angle)
                         : "$8");
    return result;
}

/* Script native: cosine of an angle given in hundredths of a degree, scaled by 10000 (VU0 microprogram 0xE8). */
s32 x3_sbNativeCosine(s32 thread) {
    s32 angleDegrees;
    f32 cosine;
    f32 cosineSlot[4]; /* kept: the array store decides the emitted order */

    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    angleDegrees = x3_vmArgGet(thread, 1);
    cosine = VuCosine(angleDegrees * 0.01f * 0.017453292f);
    cosineSlot[0] = cosine;
    return (s32)(cosineSlot[0] * 10000.0f);
}

/* Sine of an angle in radians through the VU0 microprogram at 0x20 (argument in vf4, result in vf1). */
static inline f32 VuSine(f32 angle) {
    f32 result;

    __asm__ __volatile__("mfc1 $8, %1\n\t"
                         "qmtc2.ni $8, $vf4\n\t"
                         "vcallms 0x20\n\t"
                         "qmfc2.i $8, $vf1\n\t"
                         "mtc1 $8, %0"
                         : "=f"(result)
                         : "f"(angle)
                         : "$8");
    return result;
}

/* Script native: sine of an angle given in hundredths of a degree, scaled by 10000 (VU0 microprogram 0x20). */
s32 x3_sbNativeSine(s32 thread) {
    s32 angleDegrees;
    f32 sine;
    f32 sineSlot[4]; /* kept: the array store decides the emitted order */

    if (x3_VM_PLUGIN_CNT_GET(thread) != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    angleDegrees = x3_vmArgGet(thread, 1);
    sine = VuSine(angleDegrees * 0.01f * 0.017453292f);
    sineSlot[0] = sine;
    return (s32)(sineSlot[0] * 10000.0f);
}

s32 x3_MMathMakeRandomInt();

/* Script native: random integer from arg 1 up to arg 2 (inclusive). */
s32 x3_sbNativeRandomRange(s32 thread) {
    s32 spanLength;
    s32 randomLow;

    if (x3_VM_PLUGIN_CNT_GET() != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    randomLow = x3_vmArgGet(thread, 1);
    spanLength = x3_vmArgGet(thread, 2) - randomLow;
    return randomLow + (x3_MMathMakeRandomInt() % (spanLength + 1));
}

float x3_MMathCalcLengthXZ(const Vector4 *vector);

void *x3_RgDispModelFindByKey(s32 dispModelIndex);

/* Script native: set the size extents of a slot's model; mode 0 uses X/Y, mode 1 derives the radius from the XZ length.
 */
int x3_sbNativeSetModelSize(s32 thread) {
    SlotObject *slotObject;
    SlotActor *model;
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
    model = slotObject->model;
    mode = x3_vmArgTagIsZero(thread, 2) ? model->mode : x3_vmArgGet(thread, 2);
    extentX = x3_vmArgTagIsZero(thread, 3) ? model->extents.vector.x : x3_vmArgGet(thread, 3) * 0.01f;
    extentY = x3_vmArgTagIsZero(thread, 4) ? model->extents.vector.y : x3_vmArgGet(thread, 4) * 0.01f;
    extentZ = x3_vmArgTagIsZero(thread, 5) ? model->extents.vector.z : x3_vmArgGet(thread, 5) * 0.01f;
    switch (mode) {
    case 0:
        model->mode = mode;
        model->extents.vector.x = extentX;
        model->extents.vector.y = extentY;
        model->extents.vector.w = extentX;
        model->field6CC = extentX;
        break;
    case 1:
        model->mode = mode;
        model->extents.vector.x = extentX;
        model->extents.vector.y = extentY;
        model->extents.vector.z = extentZ;
        model->field6CC = model->extents.vector.w = x3_MMathCalcLengthXZ((Vector4 *)&model->extents) * 0.5f;
        break;
    default: return 0;
    }
    return 1;
}

/* Script native objx.setOffsetPivot: moves a slot's actor by the given offset (hundredths, default the stored vector60)
   and stores the negated offset in vector60, so a call without arguments undoes the last shift. */
s32 x3_sbNativeSetObjectOffsetPivot(s32 thread) {
    SlotObject *slotObject;
    SlotActor *actor;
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
    actor = slotObject->model;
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

void x3_XenoActorRequestLocalBlend(void *actor);

void x3_XenoActorCheckMode(void *actor, s32 mode);

/* Script native: set or clear the flag mask on a slot; mask bit 0x400000 also resets the effect state and the actor
 * channel. */
s32 x3_sbNativeSetObjectFlags(s32 thread) {
    SlotObject *object;
    SlotState *state;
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
    object->flags = enable ? (object->flags | mask) : (object->flags & ~mask);
    if (mask & 0x400000) {
        if (object->kind == 1) {
            state = &object->state;
            if (enable == 0) {
                if (state->timer <= 0.0f) {
                    object->flags0C &= ~0x10000;
                } else {
                    object->flags0C |= 0x10000;
                }
            }
            state->slotA = 0;
            state->slotB = 0;
        }
        if (object->model != 0) {
            x3_XenoActorRequestLocalBlend(object->model);
            x3_XenoActorCheckMode(object->model, 0);
        }
    }
    return 1;
}

/* Script native: set or clear the bit mask in a slot's statusFlags. */
s32 x3_sbNativeSetObjectStatusBits(s32 thread) {
    s32 modelIndex;
    s32 bitMask;
    s32 setBits;
    SlotObject *slotObject;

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
    slotObject->statusFlags = setBits ? (slotObject->statusFlags | bitMask) : (slotObject->statusFlags & ~bitMask);
    return 1;
}

void x3_mapUnitBindGround(SlotObject *slotObject, s32 mode);

/* Script native: apply mapUnitBindGround with a mode to one slot, or to every slot of kind 0x10017 when the index is
 * negative. */
s32 x3_sbNativeSetObjectBindMode(s32 thread) {
    s32 partIndex;
    s32 mode;
    SlotObject *slotObject;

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
s32 x3_sbNativeSetObjectShortA(s32 thread) {
    s32 dispModelIndex;
    SlotObject *slotObject;
    s32 value;

    if (x3_VM_PLUGIN_CNT_GET() != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    dispModelIndex = x3_vmArgGet(thread, 1);
    value = x3_vmArgGet(thread, 2);
    if (dispModelIndex < 0) {
        slotObject = 0;
        while ((slotObject = x3_RgDispModelNextByKind(7, slotObject)) != 0) {
            slotObject->shortA = value;
        }
        return 1;
    }
    slotObject = x3_RgDispModelFindByKey(dispModelIndex);
    if (slotObject == 0) {
        return 0;
    }
    slotObject->shortA = value;
    return 1;
}

void x3_RgDispModelSetOwner(SlotObject *slotObject, SlotObject *targetObject);

/* Script native: link a slot to another slot (RgDispModelSetOwner), or unlink it when the value is negative. */
s32 x3_sbNativeSetObjectParent(s32 thread) {
    s32 dispModelIndex;
    s32 value;
    SlotObject *slotObject;
    SlotObject *targetObject;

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

void x3_mapUnitCollisionSet(SlotObject *slotObject, s32 mode);

/* Script native: call mapUnitCollisionSet on a slot with a mode. */
s32 x3_sbNativeSetObjectChildState(s32 thread) {
    SlotObject *slotObject;
    s32 dispModelIndex;
    s32 mode;

    if (x3_VM_PLUGIN_CNT_GET() != 2) {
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

s32 x3_roundScaledToInt(f32 value, f32 scale);

s32 x3_angleWrapTurns(f32 angle, f32 scale);

/* A native method row: the script name, the native and the minimum argument count (the record that include/main/sb_vm.h
   declares as SbNativeMethod with 4 bytes of minimum count); a table ends with a null name. */
typedef struct SbNativeMethod {
    const char *name;
    int (*func)();
    s32 argCount;
} SbNativeMethod;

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
int x3_sbNativeGetObjectTransform(s32 thread) {
    SlotObject *slotObject;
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
    case 0: result = x3_roundScaledToInt(slotObject->pos.x, 100.0f); break;
    case 1: result = x3_roundScaledToInt(slotObject->pos.y, 100.0f); break;
    case 2: result = x3_roundScaledToInt(slotObject->pos.z, 100.0f); break;
    case 3: result = x3_angleWrapTurns(slotObject->ang.x, 100.0f); break;
    case 4: result = x3_angleWrapTurns(slotObject->ang.y, 100.0f); break;
    case 5: result = x3_angleWrapTurns(slotObject->ang.z, 100.0f); break;
    case 6: result = x3_roundScaledToInt(slotObject->scale.x, 100.0f); break;
    case 7: result = x3_roundScaledToInt(slotObject->scale.y, 100.0f); break;
    case 8: result = x3_roundScaledToInt(slotObject->scale.z, 100.0f); break;
    default: return 0;
    }
    return result;
}

void x3_breakableShakeClassSet(SlotObject *slotObject, s32 value);

void x3_breakableEffectSet(SlotObject *slotObject, s32 value);

void x3_breakableVoiceSet(SlotObject *slotObject, s32 value);

void x3_terminalScaleSelect(SlotObject *slotObject, s32 value);

/* Script native: set the slot property chosen by argument 2 (halfScale, flags, effect scale, handlers, state bits...)
 * from argument 3. */
s32 x3_sbNativeSetObjectParam(s32 thread) {
    SlotObject *slotObject;
    SlotActor *actor;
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
    actor = slotObject->model;
    switch (selector) {
    case 0:
        value = x3_vmArgGet(thread, 3) * 0.01f;
        slotObject->halfScale = value;
        break;
    case 1: {
        s32 bits = x3_vmArgGet(thread, 3);
        if ((bits & 0xEEEEEEEE) != 0) {
            return 0;
        }
        slotObject->field13C = bits;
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
            slotObject->model->fogDensity = value;
        }
        break;
    case 3: x3_breakableShakeClassSet(slotObject, x3_vmArgGet(thread, 3)); break;
    case 4: x3_breakableEffectSet(slotObject, x3_srsParseEffectFileName(x3_vmStringGet(thread, x3_vmArgGet(thread, 3)))); break;
    case 5: x3_breakableVoiceSet(slotObject, x3_vmArgGet(thread, 3)); break;
    case 6:
        if (actor != 0) {
            if (x3_vmArgGet(thread, 3) != 0) {
                actor->flags90 &= 0x7FFFFFFF;
            } else {
                actor->flags90 |= 0x80000000;
            }
        }
        break;
    case 7:
        if (actor != 0) {
            if (x3_vmArgGet(thread, 3) != 0) {
                actor->flags90 |= 0x20000;
            } else {
                actor->flags90 &= 0xFFFDFFFF;
            }
        }
        break;
    case 8:
        value = x3_vmArgGet(thread, 3) * 0.01f;
        slotObject->field138 = value;
        break;
    case 9: x3_terminalScaleSelect(slotObject, x3_vmArgGet(thread, 3)); break;
    case 10:
        if (slotObject->kind != 4) {
            return 0;
        }
        slotObject->state.value.handle = x3_vmArgGet(thread, 3);
        break;
    case 11: {
        s32 step = x3_vmArgGet(thread, 3);
        if ((unsigned int)(step + 1) >= 5) {
            return 0;
        }
        slotObject->shortB = step;
    } break;
    case 12:
        if (x3_vmArgGet(thread, 3) != 0) {
            slotObject->statusFlags &= 0xFFEFFFFF;
        } else {
            slotObject->statusFlags |= 0x100000;
        }
        break;
    default: return 0;
    }
    return 1;
}

void x3_sefHandleSetColour(void *target, AlignedVector4 *vector);

typedef Vector4 EffectVector;

/* Kept as its own helper: merging it with Vector4ZeroSqc2 renumbers the compiler's labels. */
static inline void EffectVectorZeroSqc2(Vector4 *vector) {
    __asm__ __volatile__("sqc2 $vf0, 0(%0)" : : "r"(vector) : "memory");
}

/* Script native: set the vector of a slot object's effect (kind 0x4000) from three arguments in hundredths. */
int x3_sbNativeSetEffectVector(s32 thread) {
    EffectVector vector;
    SlotObject *slotObject;
    s32 xArg;
    s32 yArg;
    s32 zArg;
    SlotState *state;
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
    state = &slotObject->state;
    if (slotObject->kind != 0x4000) {
        return 0;
    }
    if (state->value.pointer == 0) {
        return 0;
    }
    EffectVectorZeroSqc2(&vector);
    vector.x = xArg * 0.01f;
    vector.y = yArg * 0.01f;
    vector.z = zArg * 0.01f;
    vector.w = slotObject->vectorW;
    x3_sefHandleSetColour(state->value.pointer, &vector);
    return 1;
}

void x3_mapUnitRelease(SlotObject *slotObject);

void x3_treasureBoxReset(SlotObject *object);

void x3_pickupResetHandler(SlotObject *actor);

/* Script native: free a slot through mapUnitRelease, first resetting its linked object by kind when mode is 1. */
s32 x3_sbNativeDeleteObject(s32 thread) {
    SlotObject *slotObject;
    SlotObject *linkedObject;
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
    if (mode == 1 && slotObject->kind == 16 && slotObject->linkedSlot != 0) {
        linkedObject = x3_RgDispModelFindByKey(slotObject->linkedSlot);
        if (linkedObject != 0) {
            switch (linkedObject->kind) {
            case 512: x3_treasureBoxReset(linkedObject); break;
            case 1024: x3_pickupResetHandler(linkedObject); break;
            }
        }
    }
    x3_mapUnitRelease(slotObject);
    return 1;
}

void x3_mapUnitMoveStart(SlotObject *slotObject, s32 index, Vector4 *offset);

/* Script native: build an offset vector from arguments (defaults: the slot position) and pass it to mapUnitMoveStart.
 */
s32 x3_sbNativeMoveObject(s32 thread) {
    AlignedVector4 offset;
    SlotObject *slotObject;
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
        value = slotObject->pos.x;
    } else {
        value = x3_vmArgGet(thread, 3) * 0.01f;
    }
    offset.x = value;
    if (x3_vmArgTagIsZero(thread, 4) != 0) {
        value = slotObject->pos.y;
    } else {
        value = x3_vmArgGet(thread, 4) * 0.01f;
    }
    offset.y = value;
    if (x3_vmArgTagIsZero(thread, 5) != 0) {
        value = slotObject->pos.z;
    } else {
        value = x3_vmArgGet(thread, 5) * 0.01f;
    }
    offset.z = value;
    x3_mapUnitMoveStart(slotObject, index, &offset);
    return 1;
}

/* Script native: add the argument offsets to the slot position and pass the result to mapUnitMoveStart. */
s32 x3_sbNativeMoveObjectOffset(s32 thread) {
    AlignedVector4 offset;
    SlotObject *slotObject;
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
    Vu0SefAddVectorXYZ(&offset, &slotObject->pos, &offset);
    x3_mapUnitMoveStart(slotObject, index, &offset);
    return 1;
}

void x3_mapUnitRotateStart(SlotObject *slotObject, s32 index, Vector4 *offset);

/* Script native: build an angle vector (degrees to radians, defaults: the slot ang) and pass it to mapUnitRotateStart.
 */
s32 x3_sbNativeRotateObject(s32 thread) {
    AlignedVector4 offset;
    SlotObject *slotObject;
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
        value = slotObject->ang.x;
    } else {
        value = x3_vmArgGet(thread, 3) * 0.01f * 0.0174532925f;
    }
    offset.x = value;
    if (x3_vmArgTagIsZero(thread, 4) != 0) {
        value = slotObject->ang.y;
    } else {
        value = x3_vmArgGet(thread, 4) * 0.01f * 0.0174532925f;
    }
    offset.y = value;
    if (x3_vmArgTagIsZero(thread, 5) != 0) {
        value = slotObject->ang.z;
    } else {
        value = x3_vmArgGet(thread, 5) * 0.01f * 0.0174532925f;
    }
    offset.z = value;
    x3_mapUnitRotateStart(slotObject, index, &offset);
    return 1;
}

void x3_mapUnitScaleStart(SlotObject *slotObject, s32 index, Vector4 *offset);

/* Script native: build a scale vector (w = 1, defaults: the slot scale) and pass it to mapUnitScaleStart. */
s32 x3_sbNativeScaleObject(s32 thread) {
    AlignedVector4 offset;
    SlotObject *slotObject;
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

void x3_mapUnitFadeStart(SlotObject *slotObject, s32 value, float scale);

/* Script native: call mapUnitFadeStart with a slot, a value and argument 3 scaled by 0.01f. */
s32 x3_sbNativeTransparentObject(s32 thread) {
    SlotObject *slotObject;
    s32 value;

    if (x3_VM_PLUGIN_CNT_GET() != 3) {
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

void x3_sefRunEffectFrames(s32 value, f32 x, f32 y);

/* Script native: call sefRunEffectFrames with x and y on the effect handle of one kind-0x4000 slot, or of all of them
 * when the index is negative. */
s32 x3_sbNativeProgressEffect(s32 thread) {
    s32 index;
    f32 x;
    f32 y;
    SlotObject *slotObject;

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
            x3_sefRunEffectFrames(slotObject->state.value.handle, x, y);
        }
        return 1;
    }
    slotObject = x3_RgDispModelFindByKey(index);
    if (slotObject == 0) {
        return 0;
    }
    if (slotObject->kind != 16384) {
        return 0;
    }
    x3_sefRunEffectFrames(slotObject->state.value.handle, x, y);
    return 1;
}

void x3_sefHandleSetFrozen(s32 object, s32 flag);

/* Script native: call sefHandleSetFrozen on the effect handle of a kind-0x4000 slot. */
s32 x3_sbNativePauseEffect(s32 thread) {
    SlotObject *slotObject;
    s32 dispModelIndex;
    s32 flag;

    if (x3_VM_PLUGIN_CNT_GET() != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    dispModelIndex = x3_vmArgGet(thread, 1);
    flag = x3_vmArgGet(thread, 2) != 0;
    slotObject = x3_RgDispModelFindByKey(dispModelIndex);
    if (slotObject == 0) {
        return 0;
    }
    if (slotObject->kind != 16384) {
        return 0;
    }
    x3_sefHandleSetFrozen(slotObject->state.value.handle, flag);
    return 1;
}

/* Script native: return 1 when the slot is of kind 2 and its state word, masked with 0x7FFF0000, equals 0x02000000. */
s32 x3_sbNativeIsModelPc(s32 thread) {
    SlotObject *slotObject;
    s32 dispModelIndex;

    if (x3_VM_PLUGIN_CNT_GET() != 1) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    dispModelIndex = x3_vmArgGet(thread, 1);
    slotObject = x3_RgDispModelFindByKey(dispModelIndex);
    if (slotObject == 0) {
        return 0;
    }
    if (slotObject->kind == 2 && (slotObject->state.unmodeled_00 & 0x7FFF0000) == 0x02000000) {
        return 1;
    }
    return 0;
}

/* Script native: set the vectorC0 components of a slot from the given arguments (hundredths). */
s32 x3_sbNativeSetTargetOffset(s32 thread) {
    SlotObject *slotObject;

    if (x3_VM_PLUGIN_CNT_GET(thread) <= 0 || x3_VM_PLUGIN_CNT_GET(thread) >= 5) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    slotObject = x3_RgDispModelFindByKey(x3_vmArgGet(thread, 1));
    if (slotObject == 0) {
        return 0;
    }
    if (x3_vmArgTagIsZero(thread, 2) == 0) {
        slotObject->vectorC0[0] = x3_vmArgGet(thread, 2) * 0.01f;
    }
    if (x3_vmArgTagIsZero(thread, 3) == 0) {
        slotObject->vectorC0[1] = x3_vmArgGet(thread, 3) * 0.01f;
    }
    if (x3_vmArgTagIsZero(thread, 4) == 0) {
        slotObject->vectorC0[2] = x3_vmArgGet(thread, 4) * 0.01f;
    }
    return 1;
}

s32 x3_breakableCountdownStart(SlotObject *slotObject, s32 mode);

/* Script native: for a slot, clear flag 0x800000, set 0x800 and call breakableCountdownStart when argument 2 is zero.
 */
s32 x3_sbNativeEntrySetFlag(s32 thread) {
    SlotObject *slotObject;
    s32 dispModelIndex;

    if (x3_VM_PLUGIN_CNT_GET() != 2) {
        x3_sbSlotJumpRequest(thread, 2);
        return 0;
    }
    dispModelIndex = x3_vmArgGet(thread, 1);
    slotObject = x3_RgDispModelFindByKey(dispModelIndex);
    if (slotObject != 0) {
        if (x3_vmArgGet(thread, 2) != 0) {
            return 0;
        }
        slotObject->flags = (slotObject->flags & 0xFF7FFFFF) | 0x800;
        x3_breakableCountdownStart(slotObject, 1);
        return 1;
    }
    return 0;
}

s32 x3_characterStunStart(SlotObject *slotObject, s32 mode);

/* Script native: return characterStunStart(slot, 1) != 0 for a slot. */
s32 x3_sbNativeTrapEffect(s32 thread) {
    SlotObject *slotObject;
    s32 dispModelIndex;

    if (x3_VM_PLUGIN_CNT_GET() != 1) {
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

void x3_mapUnitSetPosition(SlotObject *linkedObject, Vector4 *dest);

void x3_breakableDetachOpenBox(SlotObject *slotObject);

/* Script native: link a slot to another slot id (linkedSlot) and copy its vector with mapUnitSetPosition. */
s32 x3_sbNativeSikomiObject(s32 thread) {
    SlotObject *slotObject;
    SlotObject *linkedObject;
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
        slotObject->linkedSlot = 0;
        return 1;
    }
    linkedObject = x3_RgDispModelFindByKey(value);
    if (linkedObject == 0) {
        return 0;
    }
    slotObject->linkedSlot = value;
    x3_mapUnitSetPosition(linkedObject, &slotObject->pos);
    if (linkedObject->kind == 4) {
        linkedObject->flags |= 8;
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

s32 x3_slotCreateKindFourByCode(s32 thread, s32 value);

s32 x3_slotCreateActorChild(s32 thread);

s32 x3_slotCreateDoor(s32 thread, s32 value);

s32 x3_slotCreateDisplayRecord(s32 thread, s32 value);

s32 x3_slotCreateEmitter(s32 thread, s32 value);

s32 x3_slotCreateShape(s32 thread, s32 value);

s32 x3_slotCreateChildTable(s32 thread, s32 value);

s32 x3_slotCreateEffect(s32 firstNativeArg, s32 secondNativeArg, s32 thirdNativeArg);

s32 x3_slotCreateFromActorScan(s32 thread, s32 value, s32 second);

s32 x3_slotCreateFromSpawnDescriptor(s32 thread, s32 value, s32 second);

s32 x3_slotCreateMatrixTable(s32 thread, s32 value, s32 second);

s32 x3_slotCreateKindFour(s32 thread, s32 value);

s32 x3_slotCreateFocus(s32 thread, s32 value, s32 second);

s32 x3_rgDispModelLinkPairAt(s32 index);

s32 x3_vmArgTagGet(s32 thread, s32 index);

/* Script native runtime.setNumber: creates the slot number given by arg 1 of the kind chosen by the selector mask of
   arg 2 (emitter, kind four, shape, door, effect, ...), through the nativeInvoke* helpers, with the optional arguments
   3 and 4. Not a setter of a number. */
s32 x3_slotCreateBySelector(s32 thread) {
    s32 index;
    s32 selector;
    s32 thirdNativeValue;
    void *thirdNativeEntry;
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
    case 0x4000: result = x3_slotCreateEffect(index, (s32)thirdNativeEntry, fourthNativeValue); break;
    case 0x8000: result = x3_slotCreateFocus(index, thirdNativeValue, fourthNativeValue); break;
    case 0x20000: result = x3_slotCreateChildTable(index, thirdNativeValue); break;
    default: return 0;
    }
    return result;
}

typedef struct RgDispModel RgDispModel;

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

s32 x3_personCreate();

/* Packs the two arguments into a NativeArgPair and passes its address to personCreate. */
s32 x3_slotCreateEmitter(s32 firstNativeArg, s32 secondNativeArg) {
    NativeArgPair nativeArgs;

    nativeArgs.firstNativeArg = firstNativeArg;
    nativeArgs.secondNativeArg = secondNativeArg;
    return x3_personCreate(&nativeArgs.firstNativeArg);
}

s32 x3_castCharacterCreate();

/* Packs (second, third) with a zero first word into a NativeArgTriple and passes it to castCharacterCreate. */
s32 x3_slotCreateKindFour(s32 secondNativeArg, s32 thirdNativeArg) {
    NativeArgTriple nativeArgs;

    nativeArgs.secondNativeArg = secondNativeArg;
    nativeArgs.thirdNativeArg = thirdNativeArg;
    nativeArgs.firstNativeArg = 0;
    return x3_castCharacterCreate(&nativeArgs.firstNativeArg);
}

typedef struct NativeMethodEntry {
    /* 0x0 */ short unmodeled_0x0;
    /* 0x2 */ short methodSlot;
} NativeMethodEntry;

NativeMethodEntry *x3_encounterCodeFind(s32 index);

void x3_characterResourceGet(short methodSlot);

/* Looks up the method entry of secondNativeArg; when it exists, creates a kind-four slot from (second, first, method
 * slot) and, on success, calls characterResourceGet with the method slot. */
s32 x3_slotCreateKindFourByCode(s32 firstNativeArg, s32 secondNativeArg) {
    NativeMethodEntry *methodEntry;
    NativeArgTriple nativeArgs;
    s32 invokeResult;

    methodEntry = x3_encounterCodeFind(secondNativeArg);
    if (methodEntry == 0) {
        return 0;
    }
    nativeArgs.firstNativeArg = secondNativeArg;
    nativeArgs.secondNativeArg = firstNativeArg;
    nativeArgs.thirdNativeArg = methodEntry->methodSlot;
    invokeResult = x3_castCharacterCreate(&nativeArgs.firstNativeArg);
    if (invokeResult != 0) {
        x3_characterResourceGet(methodEntry->methodSlot);
    }
    return invokeResult;
}

s32 x3_breakablePartCreate();

/* Packs the two arguments into a NativeArgPair and passes its address to breakablePartCreate. */
s32 x3_slotCreateDisplayRecord(s32 firstNativeArg, s32 secondNativeArg) {
    NativeArgPair nativeArgs;

    nativeArgs.firstNativeArg = firstNativeArg;
    nativeArgs.secondNativeArg = secondNativeArg;
    return x3_breakablePartCreate(&nativeArgs.firstNativeArg);
}

s32 x3_breakableObjectCreate();

/* Packs the two arguments into a NativeArgPair and passes its address to breakableObjectCreate. */
s32 x3_slotCreateShape(s32 firstNativeArg, s32 secondNativeArg) {
    NativeArgPair nativeArgs;

    nativeArgs.firstNativeArg = firstNativeArg;
    nativeArgs.secondNativeArg = secondNativeArg;
    return x3_breakableObjectCreate(&nativeArgs.firstNativeArg);
}

s32 x3_invisibleActorCreate(s32 *argument);

/* Passes the signature by address to invisibleActorCreate and returns its result. */
s32 x3_slotCreateActorChild(s32 signature) {
    s32 argument;

    argument = signature;
    return x3_invisibleActorCreate(&argument);
}

s32 x3_doorLeafCreate();

/* Packs the two arguments into a NativeArgPair and passes its address to doorLeafCreate. */
s32 x3_slotCreateDoor(s32 firstNativeArg, s32 secondNativeArg) {
    NativeArgPair nativeArgs;

    nativeArgs.firstNativeArg = firstNativeArg;
    nativeArgs.secondNativeArg = secondNativeArg;
    return x3_doorLeafCreate(&nativeArgs.firstNativeArg);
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

s32 x3_treasureBoxCreate();

/* Packs (first, third, second) into a NativeArgTriple and passes its address to treasureBoxCreate. */
s32 x3_slotCreateFromSpawnDescriptor(s32 firstNativeArg, s32 secondNativeArg, s32 thirdNativeArg) {
    NativeArgTriple nativeArgs;

    nativeArgs.firstNativeArg = firstNativeArg;
    nativeArgs.secondNativeArg = thirdNativeArg;
    nativeArgs.thirdNativeArg = secondNativeArg;
    return x3_treasureBoxCreate(&nativeArgs.firstNativeArg);
}

s32 x3_pickupCreate();

/* Packs (first, third, second) into a NativeArgTriple and passes its address to pickupCreate. */
s32 x3_slotCreateFromActorScan(s32 firstNativeArg, s32 secondNativeArg, s32 thirdNativeArg) {
    NativeArgTriple nativeArgs;

    nativeArgs.firstNativeArg = firstNativeArg;
    nativeArgs.secondNativeArg = thirdNativeArg;
    nativeArgs.thirdNativeArg = secondNativeArg;
    return x3_pickupCreate(&nativeArgs.firstNativeArg);
}

s32 x3_elevatorPartCreate();

/* Packs the three arguments into a NativeArgTriple and passes its address to elevatorPartCreate. */
s32 x3_slotCreateMatrixTable(s32 firstNativeArg, s32 secondNativeArg, s32 thirdNativeArg) {
    NativeArgTriple nativeArgs;

    nativeArgs.firstNativeArg = firstNativeArg;
    nativeArgs.secondNativeArg = secondNativeArg;
    nativeArgs.thirdNativeArg = thirdNativeArg;
    return x3_elevatorPartCreate(&nativeArgs.firstNativeArg);
}

s32 x3_effectSlotCreate();

s32 x3_srsParseEffectFileName();

/* Packs (first, third, srsParseEffectFileName(second)) into a NativeArgTriple and passes its address to
 * effectSlotCreate. */
s32 x3_slotCreateEffect(s32 firstNativeArg, s32 secondNativeArg, s32 thirdNativeArg) {
    NativeArgTriple nativeArgs;

    nativeArgs.firstNativeArg = firstNativeArg;
    nativeArgs.secondNativeArg = thirdNativeArg;
    nativeArgs.thirdNativeArg = x3_srsParseEffectFileName(secondNativeArg);
    return x3_effectSlotCreate(&nativeArgs.firstNativeArg);
}

s32 x3_servicePointCreate();

/* Packs the three arguments into a NativeArgTriple and passes its address to servicePointCreate. */
s32 x3_slotCreateFocus(s32 firstNativeArg, s32 secondNativeArg, s32 thirdNativeArg) {
    NativeArgTriple nativeArgs;

    nativeArgs.firstNativeArg = firstNativeArg;
    nativeArgs.secondNativeArg = secondNativeArg;
    nativeArgs.thirdNativeArg = thirdNativeArg;
    return x3_servicePointCreate(&nativeArgs.firstNativeArg);
}

s32 x3_childPartCreate();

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
