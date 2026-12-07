#include "common.h"
#include "shared.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "main/xgl_light.h"
#include "main/nml_model_set.h"
#include "main/sv_get_image_item.h"

float x3_xglFRand(void);
int x3_F2I(float scalar);
float x3_I2F(int integer);
void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source);
void x3_xglVectorScale(Vector4 *destination, const Vector4 *source, float scale);
void x3_xglVectorInner(float *destination, const Vector4 *left, const Vector4 *right);
void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackRotX(float angle);
void x3_xglMatrixStackRotY(float angle);
void x3_xglMatrixStackRotZ(float angle);
void x3_xglMatrixStackMulVector(Vector4 *destination, const Vector4 *source);
void x3_xglMatrixStackTrans(const Vector4 *vector);
void x3_xglMatrixStackScale(const Vector4 *vector);
void x3_xglMatrixStackInverse(void);

/* Next VU0 random value as a float: vrnext advances R, and the low 32 bits of vf1 are the result. */
float x3_xglFRand(void) {
    __asm__ __volatile__("vrnext.x vf1x, R\n\tqmfc2 $2, vf1\n\tmtc1 $2, $f0" : : : "$2", "$f0", "memory");
}

typedef int s32;

/* Seeds the VU0 random generator: the float seed goes to vf1 and vrinit loads its bits into R. */
void x3_xglFRandSeed(f32 seed) {
    __asm__ __volatile__("qmtc2.ni %0, vf1" : : "r"(seed) : "memory");
    __asm__ __volatile__("vrinit R, vf1x" : : : "memory");
}

/* Converts a float to an int with the COP1 cvt.w.s instruction; the float arrives as its bits in a general register. */
int x3_F2I(register f32 scalar) {
    register int truncated;

    __asm__ __volatile__("mtc1 %1,$f0\n\t"
                         "cvt.w.s $f0,$f0\n\t"
                         "mfc1 %0,$f0"
                         : "=r"(truncated)
                         : "r"(scalar)
                         : "$f0");
    return truncated;
}

/* Converts an int to a float (the compiler's int-to-float conversion). */
f32 x3_I2F(register int integer) {
    return integer;
}

extern char D_20[];

/* Sine of angle through the VU0 micro-subroutine at D_20 (its address >> 3 goes to vi27 for vcallmsr); the result is
 * left in $f0. */
float x3_xglSin(float angle) {
    u32 angleBits;

    __asm__("mfc1 %0, %1" : "=r"(angleBits) : "f"(angle));
    __asm__ __volatile__("ctc2.i %1, $vi27\n\t"
                         "vnop\n\t"
                         "qmtc2 %0, $vf4\n\t"
                         "vcallmsr $vi27\n\t"
                         "qmfc2.i %0, $vf1\n\t"
                         "mtc1 %0, $f0"
                         : "+r"(angleBits)
                         : "r"((u32)&D_20 >> 3)
                         : "$f0", "memory");
}

extern char D_E8[];

/* Cosine of angle through the VU0 micro-subroutine at D_E8 (its address >> 3 goes to vi27 for vcallmsr); the result is
 * left in $f0. */
float x3_xglCos(float angle) {
    u32 angleBits;

    __asm__("mfc1 %0, %1" : "=r"(angleBits) : "f"(angle));
    __asm__ __volatile__("ctc2.i %1, $vi27\n\t"
                         "vnop\n\t"
                         "qmtc2 %0, $vf4\n\t"
                         "vcallmsr $vi27\n\t"
                         "qmfc2.i %0, $vf1\n\t"
                         "mtc1 %0, $f0"
                         : "+r"(angleBits)
                         : "r"((u32)&D_E8 >> 3)
                         : "$f0", "memory");
}

void x3_xglLightSetDefaults();

/* Calls xglLightSetDefaults; the callers pass a light set in $a0, which this wrapper forwards untouched (the
   unprototyped declaration above passes nothing of its own). */
void x3_xglLightPrepare(void) {
    x3_xglLightSetDefaults();
}

/* X2 xglLightSetClear, inlined: clears the 18 quadwords of a light set. */
#define XglLightSetClear(lightSet)                                                                                     \
    __asm__ __volatile__("sq $0, 0x0(%0)\n"                                                                            \
                         "sq $0, 0x10(%0)\n"                                                                           \
                         "sq $0, 0x20(%0)\n"                                                                           \
                         "sq $0, 0x30(%0)\n"                                                                           \
                         "sq $0, 0x40(%0)\n"                                                                           \
                         "sq $0, 0x50(%0)\n"                                                                           \
                         "sq $0, 0x60(%0)\n"                                                                           \
                         "sq $0, 0x70(%0)\n"                                                                           \
                         "sq $0, 0x80(%0)\n"                                                                           \
                         "sq $0, 0x90(%0)\n"                                                                           \
                         "sq $0, 0xA0(%0)\n"                                                                           \
                         "sq $0, 0xB0(%0)\n"                                                                           \
                         "sq $0, 0xC0(%0)\n"                                                                           \
                         "sq $0, 0xD0(%0)\n"                                                                           \
                         "sq $0, 0xE0(%0)\n"                                                                           \
                         "sq $0, 0xF0(%0)\n"                                                                           \
                         "sq $0, 0x100(%0)\n"                                                                          \
                         "sq $0, 0x110(%0)\n"                                                                          \
                         :                                                                                             \
                         : "r"(lightSet)                                                                               \
                         : "memory")

extern s32 x3_gXglLightDefaultsCached;
static XglLightSet gXglLightDefaultSet;

/* The light set with a 4-aligned view direction: the copy into the cache tests the pointers' alignment at run time,
 * while the copy out of the 16-aligned cache is a plain doubleword loop. */
typedef struct XglLightSetPlain {
    XglFVector directions[6];
    Vector4 viewDirection;
    XglFVector colors[6];
    Vector4 ambientColor;
    Vector4 ambientColorLower;
    Vector4 shadows[3];
    XglFVector pointPositions[3];
    XglFVector pointColors[3];
} XglLightSetPlain;

extern s32 x3_xglLightColorScaleValid;
void x3_cfeDirectionFromAngles(float *direction, const float *angles);

/* Fills the light set with the default lights on the first call (the result is cached in gXglLightDefaultSet) and
 * copies that cache on later calls. */
void x3_xglLightSetDefaults(XglLightSet *lightSet) {
    int i;

    if (x3_gXglLightDefaultsCached == 0) {
        XglLightSetClear(lightSet);
        /* kept: the chained stores decide the emitted order. */
        lightSet->colors[0][0] = lightSet->colors[0][1] = lightSet->colors[0][2] = 0.8f;
        lightSet->colors[1][0] = lightSet->colors[1][1] = lightSet->colors[1][2] = 0.5f;
        lightSet->colors[2][0] = lightSet->colors[2][1] = lightSet->colors[2][2] = 0.5f;
        lightSet->ambientColor.x = lightSet->ambientColor.y = lightSet->ambientColor.z = 0.25f;
        lightSet->ambientColorLower.x = lightSet->ambientColorLower.y = lightSet->ambientColorLower.z = 0.25f;
        lightSet->directions[3][0] = lightSet->directions[4][0] = lightSet->directions[5][0] = 1.5707964f;
        lightSet->viewDirection.x = 1.5707964f;
        lightSet->directions[0][0] = -0.69828880f;
        lightSet->directions[0][1] = 0.53120846f;
        lightSet->directions[0][3] = 1.0f;
        lightSet->directions[1][0] = 2.3561945f;
        lightSet->directions[1][1] = 1.2733574f;
        lightSet->directions[1][3] = 1.0f;
        lightSet->directions[2][0] = 0.34906587f;
        lightSet->directions[2][1] = 3.7866313f;
        lightSet->directions[2][3] = 1.0f;
        /* The seven angle vectors (six directions, then the view direction) are converted in place. */
        for (i = 0; i < 7; i++) {
            x3_cfeDirectionFromAngles((float *)((Vector4 *)lightSet + i), (float *)((Vector4 *)lightSet + i));
        }
        lightSet->pointPositions[0][0] = lightSet->pointPositions[0][1] = lightSet->pointPositions[0][2] =
            lightSet->pointPositions[0][3] = 0.0f;
        lightSet->pointPositions[1][0] = lightSet->pointPositions[1][1] = lightSet->pointPositions[1][2] =
            lightSet->pointPositions[1][3] = 0.0f;
        lightSet->pointPositions[2][0] = lightSet->pointPositions[2][1] = lightSet->pointPositions[2][2] =
            lightSet->pointPositions[2][3] = 0.0f;
        lightSet->pointColors[0][0] = lightSet->pointColors[0][1] = lightSet->pointColors[0][2] =
            lightSet->pointColors[0][3] = 0.0f;
        lightSet->pointColors[1][0] = lightSet->pointColors[1][1] = lightSet->pointColors[1][2] =
            lightSet->pointColors[1][3] = 0.0f;
        lightSet->pointColors[2][0] = lightSet->pointColors[2][1] = lightSet->pointColors[2][2] =
            lightSet->pointColors[2][3] = 0.0f;
        *(XglLightSetPlain *)&gXglLightDefaultSet = *(XglLightSetPlain *)lightSet;
        x3_gXglLightDefaultsCached = 1;
    } else {
        *lightSet = gXglLightDefaultSet;
    }
    x3_xglLightColorScaleValid = 0;
}

/* A light pack: the pack a light slot holds is its address. Only the fields the light readers use are named. */
typedef struct XglLightPack {
    union {
        u64 signature; /* 0x00: "lxy" in the low three bytes */
        u8 unmodeled_00[0x10];
    };
    char name[0x20];     /* 0x10: the name xglLightPackBuildByName looks packs up by */
    s32 lightEntryCount; /* 0x30 */
    u8 unmodeled_34[0x8];
    s32 keyOffset; /* 0x3C */
    u8 unmodeled_40[0xB0];
    s32 lightEntryByteOffsets[1]; /* 0xF0 */
} XglLightPack;

/* One of the 16 entries of the light pack table xglLightPackTable: the light pack it holds (0 when free) and its
 * reference count. */
typedef struct XglLightSlot {
    XglLightPack *lightPack;
    s32 refCount;
    u8 unk_08[0x8];
} XglLightSlot;

#define XGL_LIGHT_SLOT_TABLE_COUNT 16

extern XglLightSlot x3_xglLightPackTable[];

/* Clears the 16 entries of the light pack table: each pack pointer and reference count become 0 (free). */
void x3_xglLightPackTableClear(void) {
    s32 lightSlotNumber;
    XglLightSlot *lightSlot;

    lightSlot = x3_xglLightPackTable;
    for (lightSlotNumber = 0; lightSlotNumber < 16; lightSlotNumber++) {
        lightSlot->lightPack = 0;
        lightSlot->refCount = 0;
        lightSlot += 1;
    }
}

#define XGL_LIGHT_PACK_SIGNATURE 0x79786C /* "lxy" */

/* Registers a light pack in the slot table: 2 when it was registered already (one more reference), 1 when a free
 * slot took it, 0 when it is no light pack or no slot is free (X2 xglLightPackRegister). */
int x3_xglLightPackRegister(XglLightPack *pack) {
    int i;

    if (pack != 0 && (pack->signature & 0xFFFFFF) == XGL_LIGHT_PACK_SIGNATURE) {
        for (i = 0; i < 16; i++) {
            if (x3_xglLightPackTable[i].lightPack == pack) {
                x3_xglLightPackTable[i].refCount = x3_xglLightPackTable[i].refCount + 1;
                return 2;
            }
        }
        for (i = 0; i < 16; i++) {
            if (x3_xglLightPackTable[i].lightPack == 0) {
                x3_xglLightPackTable[i].lightPack = pack;
                x3_xglLightPackTable[i].refCount = 1;
                return 1;
            }
        }
    }
    return 0;
}

/* Drops one reference of a registered light pack and frees its slot at the last one: 1 when the slot was freed
 * (X2 xglLightPackRelease). */
int x3_xglLightPackRelease(XglLightPack *pack) {
    int i;

    if (pack != 0 && (pack->signature & 0xFFFFFF) == XGL_LIGHT_PACK_SIGNATURE) {
        for (i = 0; i < 16; i++) {
            if (x3_xglLightPackTable[i].lightPack == pack) {
                x3_xglLightPackTable[i].refCount = x3_xglLightPackTable[i].refCount - 1;
                if (x3_xglLightPackTable[i].refCount <= 0) {
                    x3_xglLightPackTable[i].lightPack = 0;
                    x3_xglLightPackTable[i].refCount = 0;
                    return 1;
                }
                return 0;
            }
        }
    }
    return 0;
}

/* One word of a light entry's key stream: a raw constant value or a curve header word. */
typedef union XglLightStreamWord {
    s32 rawBits;
    f32 floatValue;
} XglLightStreamWord;

/* A curve in a light entry's key stream: a header, then count key rows (time, value). The sample
 * time is held in 24.8 fixed point, clamped to [minimum, maximum]. */
typedef struct XglLightCurve {
    int keyCount;
    int minimum;
    int maximum;
    int unmodeled_0c;
    int sampleTime; /* +0x10: the clamped sample time, 24.8 fixed point */
    u8 unmodeled_14[0x20 - 0x14];
    Vector4 keys[1]; /* +0x20: count key rows (time, value) */
} XglLightCurve;

#define LIGHT_CURVE_FIXED_ONE 256.0f
#define LIGHT_CURVE_KEY_WEIGHT 0.2f

/* Samples the curve at *cursor at time and moves *cursor past it. */
f32 x3_xglLightPackSampleCurve(XglLightStreamWord **cursor, f32 time) {
    float sampledValue;
    XglLightCurve *curve;
    Vector4 *keys;

    curve = (XglLightCurve *)*cursor;
    curve->sampleTime = ((int)time << 8) + (int)((time - (float)(int)time) * LIGHT_CURVE_FIXED_ONE);
    if (curve->sampleTime > (curve->maximum << 8)) {
        curve->sampleTime = curve->maximum << 8;
    }
    if (curve->sampleTime < (curve->minimum << 8)) {
        curve->sampleTime = curve->minimum << 8;
    }
    keys = curve->keys;
    sampledValue =
        x3_pxyInterpolateKeys(curve->keyCount, keys,
                           (float)(curve->sampleTime / 256) + (float)(curve->sampleTime % 256) / LIGHT_CURVE_FIXED_ONE,
                           LIGHT_CURVE_KEY_WEIGHT);
    *cursor = (XglLightStreamWord *)&keys[curve->keyCount];
    return sampledValue;
}

/* One light entry of a pack: its channel types select how each of the 20 values is produced. */
typedef struct XglLightEntry {
    u8 unmodeled_00[0x4];
    s32 entryType; /* 0x04: XGL_LIGHT_* (below XGL_LIGHT_POINT: ambient and global keys) */
    u8 unmodeled_08[0x8];
    u8 channelTypes[20]; /* 0x10 */
    u8 unmodeled_24[0xC];
    XglLightStreamWord stream[1]; /* 0x30 */
} XglLightEntry;

f32 x3_xglLightPackSampleCurve(XglLightStreamWord **cursor, f32 time);

#define XGL_LIGHT_CHANNEL_CURVE 1
#define XGL_LIGHT_CHANNEL_VALUE 2
#define XGL_LIGHT_CHANNEL_ZERO 3
#define XGL_LIGHT_CHANNEL_ONE 4

/* Evaluates the entries of a light pack at curveTime: each of an entry's 20 channels is a stored value (type 2), zero
 * (3), one (4) or a curve sampled from the key stream (type 1, after 16-byte alignment of the cursor), written into the
 * entry's key. */
void x3_xglLightPackEvaluate(XglLightPack *pack, f32 curveTime) {
    s32 *lightEntryByteOffsets;
    XglLightKey *keys;
    XglLightEntry *packEntry;
    XglLightStreamWord *cursor;
    f32 *keyValues;
    s32 lightEntryIndex;
    s32 channel;

    lightEntryByteOffsets = pack->lightEntryByteOffsets;
    keys = (XglLightKey *)((u8 *)pack + pack->keyOffset);
    for (lightEntryIndex = 0; lightEntryIndex < pack->lightEntryCount; lightEntryIndex++) {
        packEntry = (XglLightEntry *)((u8 *)pack + lightEntryByteOffsets[lightEntryIndex]);
        cursor = packEntry->stream;
        keyValues = (f32 *)&keys[lightEntryIndex];
        for (channel = 0; channel < 20; channel++) {
            switch (packEntry->channelTypes[channel]) {
            case XGL_LIGHT_CHANNEL_VALUE: keyValues[channel] = (cursor++)->floatValue; break;
            case XGL_LIGHT_CHANNEL_ZERO: keyValues[channel] = 0.0f; break;
            case XGL_LIGHT_CHANNEL_ONE: keyValues[channel] = 1.0f; break;
            case XGL_LIGHT_CHANNEL_CURVE:
                while (((s32)cursor & 0xf) != 0) {
                    cursor++;
                }
                keyValues[channel] = x3_xglLightPackSampleCurve(&cursor, curveTime);
                break;
            }
        }
    }
}

/* One light direction slot; directions[0].weakest is the index of the weakest colour slot. */
typedef struct XglLightSlotDir {
    float x;
    float y;
    float z;
    int weakest;
} XglLightSlotDir;

/* The six strongest lights at a receiver: colours (w = strength) and directions. */
typedef struct XglLightSlots {
    Vector4 colors[6];
    XglLightSlotDir directions[6];
} XglLightSlots;

#define LIGHT_SLOT_COUNT 6

/* Replaces the weakest of the six slots when color (strength = its largest
 * channel) is stronger, stores its normalised direction (+z when zero) and finds the new weakest slot.
 * The (&array[0])[index] form is the XS2 one: plain lightSlots->colors[index] makes GCC keep &colors[0].w
 * in an extra s-register (73 instead of 70 instructions). */
void x3_xglLightSlotsInsert(XglLightSlots *lightSlots, Vector4 *color, Vector4 *lightDir) {
    float strength;
    int i;
    float weakestStrength;
    Vector4 *replacedSlot;

    strength = color->x;
    if (strength < color->y) {
        strength = color->y;
    }
    if (strength < color->z) {
        strength = color->z;
    }
    if ((&lightSlots->colors[0])[(&lightSlots->directions[0])->weakest].w < strength) {
        weakestStrength = 0;
        replacedSlot = &(&lightSlots->colors[0])[(&lightSlots->directions[0])->weakest];
        QuadwordCopy(replacedSlot, color);
        replacedSlot->w = strength;
        replacedSlot[LIGHT_SLOT_COUNT].x = lightDir->x;
        replacedSlot[LIGHT_SLOT_COUNT].y = lightDir->y;
        replacedSlot[LIGHT_SLOT_COUNT].z = lightDir->z;
        if (replacedSlot[LIGHT_SLOT_COUNT].x == 0.0f && replacedSlot[LIGHT_SLOT_COUNT].y == 0.0f &&
            replacedSlot[LIGHT_SLOT_COUNT].z == 0.0f) {
            replacedSlot[LIGHT_SLOT_COUNT].z = 1.0f;
        }
        x3_xglVectorNormal(&replacedSlot[LIGHT_SLOT_COUNT], &replacedSlot[LIGHT_SLOT_COUNT]);
        weakestStrength = (&lightSlots->colors[0])[0].w;
        (&lightSlots->directions[0])->weakest = 0;
        for (i = 1; i < LIGHT_SLOT_COUNT; i++) {
            if ((&lightSlots->colors[0])[i].w < weakestStrength) {
                weakestStrength = (&lightSlots->colors[0])[i].w;
                (&lightSlots->directions[0])->weakest = i;
            }
        }
    }
}

/* The key's colour at the receiver, faded linearly between extent.x and
 * extent.y; 0 (and a zero colour) when the receiver is at extent.y or farther. */
int x3_xglLightPointColor(Vector4 *color, XglLightKey *key, Vector4 *receiver) {
    Vector4 toLight;
    float distance;

    QuadwordZero(color);
    Vu0SubVectorXYZ(&toLight, &key->position, receiver);
    distance = toLight.x * toLight.x + toLight.y * toLight.y + toLight.z * toLight.z;
    if (key->extent.y * key->extent.y <= distance) {
        return 0;
    }
    distance = __builtin_sqrtf(distance);
    QuadwordCopy(color, &key->color);
    if (distance > key->extent.x) {
        distance = (key->extent.y - distance) / (key->extent.y - key->extent.x);
        x3_xglVectorScale(color, color, distance);
    }
    return 1;
}

/* Light of a spot light at the receiver: the spot axis (rotated by the key) must be within half the cone angle of the
 * direction to the receiver, and the colour fades across the penumbra. Returns 0 outside; on success lightDirection is
 * negated. */
int x3_xglLightSpotColor(Vector4 *color, Vector4 *lightDirection, XglLightKey *key, Vector4 *receiver) {
    DoublewordAlignedVector4 coneAxis = {0.0f, 0.0f, -1.0f, 1.0f};
    float angle;
    float halfCone;

    halfCone = key->coneAngle * 0.5f;
    Vu0SubVector(lightDirection, receiver, &key->position);
    x3_xglVectorNormal(lightDirection, lightDirection);
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotZ(key->rotation.z);
    x3_xglMatrixStackRotY(key->rotation.y);
    x3_xglMatrixStackRotX(key->rotation.x);
    x3_xglMatrixStackMulVector(&coneAxis, &coneAxis);
    x3_xglVectorInner(&angle, &coneAxis, lightDirection);
    angle = acosf(angle);
    if (angle > halfCone) {
        return 0;
    }
    QuadwordCopy(color, &key->color);
    if (halfCone - __builtin_fabsf(key->penumbra) < angle) {
        halfCone = (halfCone - angle) / __builtin_fabsf(key->penumbra);
        x3_xglVectorScale(color, color, halfCone);
    }
    x3_xglVectorScale(lightDirection, lightDirection, -1.0f);
    return 1;
}

/* Light of a box light at the receiver: the receiver is brought into the box's unit frame (translation, rotation,
 * inverse extent); inside the box the colour is faded by the distance to the nearest face. lightDirection gets the box
 * direction; returns 0 outside. */
int x3_xglLightBoxColor(Vector4 *color, Vector4 *lightDirection, XglLightKey *key, Vector4 *receiver) {
    DoublewordAlignedVector4 boxAxis = {0};
    float edgeDistance;

    boxAxis.z = 1.0f;
    edgeDistance = 1000000.0f;
    *lightDirection = *receiver;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackTrans(&key->position);
    if (key->rotation.z != 0.0f) {
        x3_xglMatrixStackRotZ(key->rotation.z);
    }
    if (key->rotation.y != 0.0f) {
        x3_xglMatrixStackRotY(key->rotation.y);
    }
    if (key->rotation.x != 0.0f) {
        x3_xglMatrixStackRotX(key->rotation.x);
    }
    x3_xglMatrixStackMulVector(&boxAxis, &boxAxis);
    x3_xglMatrixStackScale(&key->extent);
    x3_xglMatrixStackInverse();
    lightDirection->w = 1.0f;
    x3_xglMatrixStackMulVector(lightDirection, lightDirection);
    if (lightDirection->x < -1.0f || lightDirection->x > 1.0f || lightDirection->y < -1.0f ||
        lightDirection->y > 1.0f || lightDirection->z > 0.0f) {
        return 0;
    }
    QuadwordCopy(color, &key->color);
    if (__builtin_fabsf((-1.0f - lightDirection->x) * key->extent.x) < edgeDistance) {
        edgeDistance = __builtin_fabsf((-1.0f - lightDirection->x) * key->extent.x);
    }
    if (__builtin_fabsf((1.0f - lightDirection->x) * key->extent.x) < edgeDistance) {
        edgeDistance = __builtin_fabsf((1.0f - lightDirection->x) * key->extent.x);
    }
    if (__builtin_fabsf((-1.0f - lightDirection->y) * key->extent.y) < edgeDistance) {
        edgeDistance = __builtin_fabsf((-1.0f - lightDirection->y) * key->extent.y);
    }
    if (__builtin_fabsf((1.0f - lightDirection->y) * key->extent.y) < edgeDistance) {
        edgeDistance = __builtin_fabsf((1.0f - lightDirection->y) * key->extent.y);
    }
    if (edgeDistance < 1.0f) {
        x3_xglVectorScale(color, color, edgeDistance);
    }
    *lightDirection = boxAxis;
    return 1;
}

void x3_xglMatrixStackSave(Matrix4 matrix);
void x3_xglMatrixStackLoad(Matrix4 matrix);
float x3_xglPointLength(Vector4 *from, Vector4 *to);
extern const DoublewordAlignedVector4 x3_xglLightConeEdgeTemplate;

/* Finishes a cone light: rotates the direction back through the saved key matrix, normalises it, negates it and scales
 * the key colour by fade. */
static inline void xglLightConeFinish(Vector4 *color, Vector4 *lightDirection, XglLightKey *key, Matrix4 keyMatrix,
                                      float fade) {
    x3_xglMatrixStackLoad(keyMatrix);
    lightDirection->w = 0.0f;
    x3_xglMatrixStackMulVector(lightDirection, lightDirection);
    x3_xglVectorNormal(lightDirection, lightDirection);
    x3_xglVectorScale(lightDirection, lightDirection, -1.0f);
    QuadwordCopy(color, &key->color);
    x3_xglVectorScale(color, color, fade);
}

/* Light of a cone light at the receiver: the colour fades between the inner and outer slopes of the cone (extent.x and
 * extent.y over extent.z). Returns 0 outside the cone; otherwise 1, with the direction in lightDirection. */
int x3_xglLightConeColor(Vector4 *color, Vector4 *lightDirection, XglLightKey *key, Vector4 *receiver) {
    Matrix4 keyMatrix;
    Vector4 coneScale;
    float innerSlope;
    float outerSlope;
    float fade;
    float coneRatio;
    DoublewordAlignedVector4 edgePoint;

    innerSlope = key->extent.x / key->extent.z;
    outerSlope = key->extent.y / key->extent.z;
    fade = 1.0f;
    coneRatio = 1.0f;
    coneScale.x = key->extent.y;
    coneScale.y = key->extent.z;
    coneScale.z = key->extent.y;
    coneScale.w = 1.0f;

    *lightDirection = *receiver;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackTrans(&key->position);
    if (key->rotation.z != 0.0f) {
        x3_xglMatrixStackRotZ(key->rotation.z);
    }
    if (key->rotation.y != 0.0f) {
        x3_xglMatrixStackRotY(key->rotation.y);
    }
    if (key->rotation.x != 0.0f) {
        x3_xglMatrixStackRotX(key->rotation.x);
    }
    x3_xglMatrixStackSave(keyMatrix);
    x3_xglMatrixStackScale(&coneScale);
    x3_xglMatrixStackInverse();
    lightDirection->w = 1.0f;
    x3_xglMatrixStackMulVector(lightDirection, lightDirection);

    if (lightDirection->y > 1.0f || lightDirection->y < -1.0f) {
        edgePoint = x3_xglLightConeEdgeTemplate;
        if (lightDirection->y < -1.0f) {
            edgePoint.y = -1.0f;
        }
        coneRatio = x3_xglPointLength(lightDirection, &edgePoint) * outerSlope;
        if (coneRatio >= outerSlope) {
            return 0;
        }
        if (coneRatio > innerSlope) {
            fade = 1.0f - (coneRatio - innerSlope) / (outerSlope - innerSlope);
        }
        Vu0SubVectorXYZ(lightDirection, lightDirection, &edgePoint);
        xglLightConeFinish(color, lightDirection, key, keyMatrix, fade);
        return 1;
    } else {
        if (lightDirection->x > -1.0f && lightDirection->x < 1.0f && lightDirection->z > -1.0f &&
            lightDirection->z < 1.0f) {
            coneRatio = __builtin_sqrtf(lightDirection->x * lightDirection->x + lightDirection->z * lightDirection->z) *
                        outerSlope;
            if (coneRatio >= outerSlope) {
                return 0;
            }
            if (coneRatio > innerSlope) {
                fade = 1.0f - (coneRatio - innerSlope) / (outerSlope - innerSlope);
            }
            lightDirection->y = 0.0f;
            xglLightConeFinish(color, lightDirection, key, keyMatrix, fade);
            return 1;
        }
    }
    return 0;
}

/* The global colour scale set by a light key of type XGL_LIGHT_COLOR_SCALE. */
static Vector4 xglLightColorScale;

/* Returns the colour scale (xglLightColorScale) while one is set, otherwise 0. */
Vector4 *x3_xglLightColorScaleGet(void) {
    if (x3_xglLightColorScaleValid != 0) {
        return &xglLightColorScale;
    }
    return 0;
}

/* Marks the colour scale as not set; xglLightColorScaleGet returns 0 until a colour-scale key sets it again. */
void x3_xglLightColorScaleInvalidate(void) {
    x3_xglLightColorScaleValid = 0;
}

/* Light key types of a light pack entry. The first group sets the ambient and global parts of the light
 * set; from XGL_LIGHT_POINT on a key lights the receiver through the six light slots or is one of the
 * three point lights. */
#define XGL_LIGHT_AMBIENT 1
#define XGL_LIGHT_AMBIENT_SKY 2
#define XGL_LIGHT_POINTS 3 /* the entry type 3 of the ambient group, and also the number of point lights of a set */

#define XGL_LIGHT_AMBIENT_BOX 4
#define XGL_LIGHT_AMBIENT_SPOT 6

#define XGL_LIGHT_AMBIENT_CONE 7
#define XGL_LIGHT_DIRECTIONAL 8
#define XGL_LIGHT_COLOR_SCALE 9
#define XGL_LIGHT_SHADOW_DIRECTION 10
#define XGL_LIGHT_SHADOW_POINT 11

#define XGL_LIGHT_POINT 19
#define XGL_LIGHT_SLOT_POINT 20
#define XGL_LIGHT_SLOT_BOX 21
#define XGL_LIGHT_SLOT_SPOT 23
#define XGL_LIGHT_SLOT_CONE 24
#define XGL_LIGHT_SLOT_POINT_ALT 35
/* The light set holds three point lights; their colour is scaled to the GS range. */

#define XGL_LIGHT_POINT_COLOR_SCALE 128.0f
/* The key's rotation (Z, Y, X; zero angles skipped) on a fresh matrix stack. */
#define XGL_LIGHT_KEY_ROTATION(key)                                                                                    \
    {                                                                                                                  \
        x3_xglMatrixStackUnit();                                                                                          \
        if ((key)->rotation.z != 0.0f) {                                                                               \
            x3_xglMatrixStackRotZ((key)->rotation.z);                                                                     \
        }                                                                                                              \
        if ((key)->rotation.y != 0.0f) {                                                                               \
            x3_xglMatrixStackRotY((key)->rotation.y);                                                                     \
        }                                                                                                              \
        if ((key)->rotation.x != 0.0f) {                                                                               \
            x3_xglMatrixStackRotX((key)->rotation.x);                                                                     \
        }                                                                                                              \
    }

/* X2 xglVectorCopy, inlined: one quadword through $2. */
static inline void x3_xglVectorCopy(void *destination, void *source) {
    QuadwordCopy(destination, source);
}

/* The key axis (0, 0, -1, 1) a light set build starts every key from; like xglLightConeEdgeTemplate it is
 * copied from its own .rodata item (the same initialiser in C would be shared with xglLightSpotColor's). */
extern const DoublewordAlignedVector4 x3_xglLightKeyAxisTemplate;
/* .rodata of xgl_light at 0x005412E0 and 0x005412F0, after the spot colour constant (xglLightSpotColorConstant). */
const DoublewordAlignedVector4 x3_xglLightConeEdgeTemplate = {0.0f, 1.0f, 0.0f, 1.0f};
const DoublewordAlignedVector4 x3_xglLightKeyAxisTemplate = {0.0f, 0.0f, -1.0f, 1.0f};
void x3_pxySetColorScale(Vector4 *color);

/* Builds the light set of a receiver from the keys of a light pack. The keys
 * before XGL_LIGHT_POINT set the colour scale, the ambient colours, the view and shadow directions and
 * add point, cone, spot and box light to the ambient colours; the later keys fill the three point lights and
 * the six strongest light slots, which end up as the set's directions and colours. */
void x3_xglLightPackBuildLightSet(XglLightPack *pack, XglLightSet *lightSet, Vector4 *receiver) {
    int i;
    s32 *entryByteOffsets;
    XglLightSlots lightSlots;

    entryByteOffsets = pack->lightEntryByteOffsets;
    memset(&lightSlots, 0, sizeof(lightSlots));
    XglLightSetClear(lightSet);
    for (i = 0; i < pack->lightEntryCount; i++) {
        XglLightEntry *packEntry = (XglLightEntry *)((u8 *)pack + entryByteOffsets[i]);

        if (packEntry->entryType < XGL_LIGHT_POINT) {
            XglLightKey *key = &((XglLightKey *)((u8 *)pack + pack->keyOffset))[i];
            DoublewordAlignedVector4 axisDir = x3_xglLightKeyAxisTemplate;
            Vector4 pointColor;
            Vector4 coneColor;
            Vector4 coneDirection;
            Vector4 spotColor;
            Vector4 spotDirection;
            Vector4 boxColor;
            Vector4 boxDirection;
            Vector4 scaledColor;
            Vector4 *lightColor;
            int lit;

            switch (packEntry->entryType) {
            case XGL_LIGHT_COLOR_SCALE:
                x3_xglVectorScale(&xglLightColorScale, &key->color, key->intensity);
                x3_pxySetColorScale(&xglLightColorScale);
                x3_xglLightColorScaleValid = 1;
                break;
            case XGL_LIGHT_AMBIENT:
                x3_xglVectorScale(&lightSet->ambientColor, &key->color, key->intensity);
                x3_xglVectorScale(&lightSet->ambientColorLower, &key->color, key->intensity);
                break;
            case XGL_LIGHT_AMBIENT_SKY:
                x3_xglVectorScale(&lightSet->ambientColor, &key->color, key->intensity);
                x3_xglVectorScale(&lightSet->ambientColorLower, &key->extent, key->intensity);
                XGL_LIGHT_KEY_ROTATION(key)
                x3_xglMatrixStackMulVector(&axisDir, &axisDir);
                x3_xglVectorCopy(&lightSet->viewDirection, &axisDir);
                break;
            case XGL_LIGHT_POINTS:
                lightColor = &pointColor;
                lit = x3_xglLightPointColor(lightColor, key, receiver);
            /* kept: the cone, spot and box cases jump here because the original has one copy of this tail for
             * all four; written out per case, the inlined asm vector adds are not merged and the tail repeats. */
            addAmbientLight:
                if (!lit) {
                    break;
                }
                x3_xglVectorScale(lightColor, lightColor, key->intensity);
                Vu0AddVectorXYZ(&lightSet->ambientColor, &lightSet->ambientColor, lightColor);
                Vu0AddVectorXYZ(&lightSet->ambientColorLower, &lightSet->ambientColorLower, lightColor);
                break;
            case XGL_LIGHT_AMBIENT_CONE:
                lightColor = &coneColor;
                lit = x3_xglLightConeColor(lightColor, &coneDirection, key, receiver);
                goto addAmbientLight;
            case XGL_LIGHT_AMBIENT_SPOT:
                lightColor = &spotColor;
                lit = x3_xglLightSpotColor(lightColor, &spotDirection, key, receiver);
                goto addAmbientLight;
            case XGL_LIGHT_AMBIENT_BOX:
                lightColor = &boxColor;
                lit = x3_xglLightBoxColor(lightColor, &boxDirection, key, receiver);
                goto addAmbientLight;
            case XGL_LIGHT_DIRECTIONAL:
                axisDir.z = 1.0f;
                XGL_LIGHT_KEY_ROTATION(key)
                x3_xglMatrixStackMulVector(&axisDir, &axisDir);
                x3_xglVectorScale(&scaledColor, &key->color, key->intensity);
                x3_xglLightSlotsInsert(&lightSlots, &scaledColor, &axisDir);
                break;
            case XGL_LIGHT_SHADOW_DIRECTION:
                axisDir.z = 1.0f;
                XGL_LIGHT_KEY_ROTATION(key)
                x3_xglMatrixStackMulVector(&lightSet->shadows[0], &axisDir);
                lightSet->shadows[0].w = 1.0f;
                break;
            case XGL_LIGHT_SHADOW_POINT:
                Vu0SubVectorXYZ(&lightSet->shadows[0], &key->position, receiver);
                x3_xglVectorNormal(&lightSet->shadows[0], &lightSet->shadows[0]);
                lightSet->shadows[0].w = 1.0f;
                break;
            }
        } else {
            break;
        }
    }
    {
        int pointCount;

        pointCount = 0;
        for (i = 0; i < pack->lightEntryCount; i++) {
            XglLightEntry *packEntry = (XglLightEntry *)((u8 *)pack + entryByteOffsets[i]);

            if (packEntry->entryType >= XGL_LIGHT_POINT) {
                XglLightKey *key = &((XglLightKey *)((u8 *)pack + pack->keyOffset))[i];
                Vector4 pointColor;
                Vector4 pointDirection;
                Vector4 coneColor;
                Vector4 coneDirection;
                Vector4 boxColor;
                Vector4 boxDirection;
                Vector4 spotColor;
                Vector4 spotDirection;

                switch (packEntry->entryType) {
                case XGL_LIGHT_POINT:
                    if (pointCount < XGL_LIGHT_POINTS) {
                        x3_xglVectorCopy(lightSet->pointPositions[pointCount], &key->position);
                        x3_xglVectorScale((Vector4 *)lightSet->pointColors[pointCount], &key->color,
                                       key->intensity * XGL_LIGHT_POINT_COLOR_SCALE);
                        lightSet->pointPositions[pointCount][3] = 1.0f;
                        pointCount++;
                    }
                    break;
                case XGL_LIGHT_SLOT_POINT:
                case XGL_LIGHT_SLOT_POINT_ALT:
                    if (!x3_xglLightPointColor(&pointColor, key, receiver)) {
                        break;
                    }
                    Vu0SubVectorXYZ(&pointDirection, &key->position, receiver);
                    x3_xglVectorScale(&pointColor, &pointColor, key->intensity);
                    x3_xglLightSlotsInsert(&lightSlots, &pointColor, &pointDirection);
                    break;
                case XGL_LIGHT_SLOT_CONE:
                    if (!x3_xglLightConeColor(&coneColor, &coneDirection, key, receiver)) {
                        break;
                    }
                    x3_xglVectorScale(&coneColor, &coneColor, key->intensity);
                    x3_xglLightSlotsInsert(&lightSlots, &coneColor, &coneDirection);
                    break;
                case XGL_LIGHT_SLOT_BOX:
                    if (!x3_xglLightBoxColor(&boxColor, &boxDirection, key, receiver)) {
                        break;
                    }
                    x3_xglVectorScale(&boxColor, &boxColor, key->intensity);
                    x3_xglLightSlotsInsert(&lightSlots, &boxColor, &boxDirection);
                    break;
                case XGL_LIGHT_SLOT_SPOT:
                    if (!x3_xglLightSpotColor(&spotColor, &spotDirection, key, receiver)) {
                        break;
                    }
                    x3_xglVectorScale(&spotColor, &spotColor, key->intensity);
                    x3_xglLightSlotsInsert(&lightSlots, &spotColor, &spotDirection);
                    break;
                }
            }
        }
    }
    {
        int lightSlotIndex;

        for (lightSlotIndex = 0; lightSlotIndex < LIGHT_SLOT_COUNT; lightSlotIndex++) {
            x3_xglVectorCopy(lightSet->colors[lightSlotIndex], &lightSlots.colors[lightSlotIndex]);
            x3_xglVectorCopy(lightSet->directions[lightSlotIndex], &lightSlots.directions[lightSlotIndex]);
            lightSet->colors[lightSlotIndex][3] = 0;
        }
    }
}

/* Builds the light set from the registered light pack named packName. */
void x3_xglLightPackBuildByName(XglLightSet *light, const char *packName, Vector4 *receiver) {
    int i;

    x3_xglLightColorScaleValid = 0;
    for (i = 0; i < XGL_LIGHT_SLOT_TABLE_COUNT; i++) {
        if (x3_xglLightPackTable[i].lightPack != 0) {
            if (strcmp(x3_xglLightPackTable[i].lightPack->name, packName) == 0) {
                x3_xglLightPackBuildLightSet(x3_xglLightPackTable[i].lightPack, light, receiver);
                return;
            }
        }
    }
}

/* Initialises the 16 light slots with the same stores as xglLightPackTableClear: pack pointer and refCount become 0. */
void x3_xglLightPackTableInit(void) {
    s32 lightSlotNumber;
    XglLightSlot *lightSlot;

    lightSlot = x3_xglLightPackTable;
    for (lightSlotNumber = 0; lightSlotNumber < 16; lightSlotNumber++) {
        lightSlot->lightPack = 0;
        lightSlot->refCount = 0;
        lightSlot += 1;
    }
}

void x3_xglLightPackEvaluate(XglLightPack *pack, f32 curveTime);

/* Evaluates the pack of every occupied light slot at curveTime (xglLightPackEvaluate). */
void x3_xglLightPackEvaluateAll(f32 curveTime) {
    XglLightPack *lightPack;
    s32 lightSlotNumber;
    XglLightSlot *lightSlot;

    lightSlot = x3_xglLightPackTable;
    for (lightSlotNumber = 0; lightSlotNumber < 16; lightSlotNumber++) {
        lightPack = lightSlot->lightPack;
        lightSlot += 1;
        if (lightPack != 0) {
            x3_xglLightPackEvaluate(lightPack, curveTime);
        }
    }
}

/* .bss, autobss: the uninitialized data of this file, in address order. */
/* .sdata and .bss of xgl_light (0x005511F0.., 0x008BBFD0..), in address order. */
s32 x3_gXglLightDefaultsCached = 0;
s32 x3_xglLightColorScaleValid = 0;
XglLightSlot x3_xglLightPackTable[XGL_LIGHT_SLOT_TABLE_COUNT];
static XglLightSet gXglLightDefaultSet;
static Vector4 xglLightColorScale;

extern const DoublewordVector4 x3_lightDebugBoxPointTable;
extern const DoublewordVector4 x3_lightDebugBoxPointB;
extern const DoublewordVector4 x3_lightDebugBoxPointC;
extern const DoublewordVector4 x3_lightDebugBoxPointD;
extern const DoublewordVector4 x3_lightDebugBoxPointE;
/* .rodata of xgl_light_031 (0x00541380..0x00541460): the debug box and directional points, in address order. */
const DoublewordVector4 x3_lightDebugBoxPointTable = {{1.0f, 1.0f, 0.0f, 1.0f}};
const DoublewordVector4 x3_lightDebugBoxPointB = {{1.0f, -1.0f, 0.0f, 1.0f}};
const DoublewordVector4 x3_lightDebugBoxPointC = {{-1.0f, -1.0f, 0.0f, 1.0f}};
const DoublewordVector4 x3_lightDebugBoxPointD = {{-1.0f, 1.0f, 0.0f, 1.0f}};
const DoublewordVector4 x3_lightDebugBoxPointE = {{0.0f, 0.0f, -1.0f, 1.0f}};
const DoublewordVector4 x3_lightDebugDirectionalPointTable = {{0.0f, 0.0f, 1.0f, 1.0f}};
const DoublewordVector4 x3_gLightDebugDirectionalBackPoint = {{0.0f, 0.0f, -1.0f, 1.0f}};
const DoublewordVector4 x3_gLightDebugDirectionalArrowRightPoint = {{0.100000001f, 0.0f, -0.300000012f, 1.0f}};
const DoublewordVector4 x3_gLightDebugDirectionalArrowLeftPoint = {{-0.100000001f, 0.0f, -0.300000012f, 1.0f}};
const DoublewordVector4 x3_gLightDebugAxisUpPoint = {{0.0f, 1.0f, 0.0f, 1.0f}};
const DoublewordVector4 x3_gLightDebugAxisDownPoint = {{0.0f, -1.0f, 0.0f, 1.0f}};
const DoublewordVector4 x3_gLightDebugAxisBackPoint = {{0.0f, 0.0f, -1.0f, 1.0f}};
const DoublewordVector4 x3_gLightDebugAxisRightPoint = {{0.300000012f, 0.0f, 0.0f, 1.0f}};
const DoublewordVector4 x3_gLightDebugAxisLeftPoint = {{-0.300000012f, 0.0f, 0.0f, 1.0f}};
void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackTrans(const Vector4 *vector);
void x3_xglMatrixStackRotX(float angle);
void x3_xglMatrixStackRotY(float angle);
void x3_xglMatrixStackRotZ(float angle);
void x3_xglMatrixStackScale(const Vector4 *vector);
void x3_xglMatrixStackMulVector(Vector4 *destination, const Vector4 *source);

/* Debug draw of a box light: five marker points (the corners of the unit square in XY and (0, 0, -1)) transformed by
 * the light position, rotation (Z, Y, X) and extent. kept: the unused scaled[3] stays, it changes the stack layout. */
void x3_xglLightPackDebugBox(XglLightKey *key) {
    int scaled[3];
    DoublewordVector4 debugBoxPointA;
    DoublewordVector4 debugBoxPointB;
    DoublewordVector4 debugBoxPointC;
    DoublewordVector4 debugBoxPointD;
    DoublewordVector4 debugBoxPointE;

    debugBoxPointA = x3_lightDebugBoxPointTable;
    debugBoxPointB = x3_lightDebugBoxPointB;
    debugBoxPointC = x3_lightDebugBoxPointC;
    debugBoxPointD = x3_lightDebugBoxPointD;
    debugBoxPointE = x3_lightDebugBoxPointE;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackTrans(&key->position);
    x3_xglMatrixStackRotZ(key->rotation.z);
    x3_xglMatrixStackRotY(key->rotation.y);
    x3_xglMatrixStackRotX(key->rotation.x);
    x3_xglMatrixStackScale(&key->extent);
    x3_xglMatrixStackMulVector(&debugBoxPointA.vector, &debugBoxPointA.vector);
    x3_xglMatrixStackMulVector(&debugBoxPointB.vector, &debugBoxPointB.vector);
    x3_xglMatrixStackMulVector(&debugBoxPointC.vector, &debugBoxPointC.vector);
    x3_xglMatrixStackMulVector(&debugBoxPointD.vector, &debugBoxPointD.vector);
    x3_xglMatrixStackMulVector(&debugBoxPointE.vector, &debugBoxPointE.vector);
}

/* Debug draw of an entry type that has no shape: nothing is drawn. */
void x3_xglLightPackDebugEmpty(XglLightKey *key) {}


/* Debug draw of a spot cone: an apex at the light position and an eight-point rim of radius
 * tan(coneAngle / 2) * height, transformed by the light rotation. kept: scaledColor is never read, but its stores
 * change the emitted code. */
void x3_xglLightPackDebugSpot(XglLightKey *key) {
    union {
        int words[3];
        float floats[3];
    } scaledColor;
    Vector4 coneRing[8];
    DoublewordVector4 apex = {{0}};
    float height;
    float radius;
    Vector4 *rimPoint;
    int i;
    int j;

    height = key->extent.z * 0.44f + 0.867f;
    apex.vector.w = 1.0f;
    radius = tanf(key->coneAngle * 0.5f) * height;
    apex.vector.z = -height * 1.2f;
    scaledColor.words[0] = key->color.x * 128.0f * key->intensity;
    scaledColor.words[1] = key->color.y * 128.0f * key->intensity;
    scaledColor.words[2] = key->color.z * 128.0f * key->intensity;
    for (i = 0, rimPoint = coneRing; i < 8; i++, rimPoint++) {
        rimPoint->x = radius * cosf(2.0f * ((float)i / 8.0f * 3.141592f));
        rimPoint->y = radius * sinf(2.0f * ((float)i / 8.0f * 3.141592f));
        rimPoint->z = -height;
        rimPoint->w = 1.0f;
    }
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackTrans(&key->position);
    x3_xglMatrixStackRotZ(key->rotation.z);
    x3_xglMatrixStackRotY(key->rotation.y);
    x3_xglMatrixStackRotX(key->rotation.x);
    x3_xglMatrixStackMulVector(&apex.vector, &apex.vector);
    for (j = 0; j < 8; j++) {
        x3_xglMatrixStackMulVector(&coneRing[j], &coneRing[j]);
    }
}

/* Debug marker: copies the light position into a local with w set to 0.5 and drops it; this TU draws nothing for it.
 * kept: the unused scaled[3] stays, it changes the stack layout. */
void x3_xglLightPackDebugMarker(XglLightKey *key) {
    int scaled[3];
    DoublewordAlignedVector4 positionCopy;

    positionCopy = key->position;
    positionCopy.w = 0.5f;
}

/* Debug draw of a directional light: four points at
 * lightDebugDirectionalPointTable..gLightDebugDirectionalArrowLeftPoint transformed by the light rotation. kept:
 * scaledColor is never read, but its stores change the emitted code. */
void x3_xglLightPackDebugDirectional(XglLightKey *key) {
    int scaledColor[3];
    DoublewordVector4 directionalPoint0;
    DoublewordVector4 directionalPoint1;
    DoublewordVector4 directionalPoint2;
    DoublewordVector4 directionalPoint3;

    directionalPoint0.words[0] = x3_lightDebugDirectionalPointTable.words[0];
    directionalPoint0.words[1] = x3_lightDebugDirectionalPointTable.words[1];
    directionalPoint1.words[0] = x3_gLightDebugDirectionalBackPoint.words[0];
    directionalPoint1.words[1] = x3_gLightDebugDirectionalBackPoint.words[1];
    directionalPoint2.words[0] = x3_gLightDebugDirectionalArrowRightPoint.words[0];
    directionalPoint2.words[1] = x3_gLightDebugDirectionalArrowRightPoint.words[1];
    directionalPoint3.words[0] = x3_gLightDebugDirectionalArrowLeftPoint.words[0];
    directionalPoint3.words[1] = x3_gLightDebugDirectionalArrowLeftPoint.words[1];
    scaledColor[0] = key->color.x * 128.0f * key->intensity;
    scaledColor[1] = key->color.y * 128.0f * key->intensity;
    scaledColor[2] = key->color.z * 128.0f * key->intensity;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotZ(key->rotation.z);
    x3_xglMatrixStackRotY(key->rotation.y);
    x3_xglMatrixStackRotX(key->rotation.x);
    x3_xglMatrixStackMulVector(&directionalPoint0.vector, &directionalPoint0.vector);
    x3_xglMatrixStackMulVector(&directionalPoint1.vector, &directionalPoint1.vector);
    x3_xglMatrixStackMulVector(&directionalPoint2.vector, &directionalPoint2.vector);
    x3_xglMatrixStackMulVector(&directionalPoint3.vector, &directionalPoint3.vector);
}

/* Debug point: copies the light position into a local, sets w from extent.x and then overwrites it with extent.y; the
 * copy is dropped. kept: the unused scaled[3] stays, it changes the stack layout. */
void x3_xglLightPackDebugPoint(XglLightKey *key) {
    int scaled[3];
    DoublewordAlignedVector4 positionCopy;

    positionCopy = key->position;
    positionCopy.w = key->extent.x;
    positionCopy.w = key->extent.y;
}

/* Debug draw of a spot cone with two base rings: ringA (y = +1) and ringB (y = -1) are the base ring scaled by the
 * extent and transformed; ringC and ringD are a second ring of points at radius 0.707. kept: scaledColor is never read,
 * but its stores change the emitted code. */
void x3_xglLightPackDebugCone(XglLightKey *key) {
    int scaledColor[3];
    Vector4 baseRing[8];
    Vector4 ringA[8];
    Vector4 ringB[8];
    Vector4 ringC[8];
    Vector4 ringD[8];
    Vector4 coneScale;
    DoublewordVector4 axisTopPoint;
    DoublewordVector4 axisBottomPoint;
    int i;
    Vector4 *baseRingPtr;
    float radius;
    float *baseRingFloats;
    Vector4 *ringAOut;
    Vector4 *ringBOut;
    Vector4 *baseRingEntry;
    Vector4 *ringCOut;
    Vector4 *ringDOut;

    axisTopPoint = x3_gLightDebugAxisUpPoint;
    axisBottomPoint = x3_gLightDebugAxisDownPoint;
    radius = 1.0f;
    axisTopPoint.vector.y = (1.0f / key->extent.z) * key->extent.y + 1.0f;
    axisBottomPoint.vector.y = -1.0f - (1.0f / key->extent.z) * key->extent.y;
    scaledColor[0] = key->color.x * 128.0f * key->intensity;
    scaledColor[1] = key->color.y * 128.0f * key->intensity;
    scaledColor[2] = key->color.z * 128.0f * key->intensity;
    coneScale.x = key->extent.x;
    coneScale.y = key->extent.z;
    coneScale.z = key->extent.x;
    coneScale.w = 1.0f;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackTrans(&key->position);
    x3_xglMatrixStackRotZ(key->rotation.z);
    x3_xglMatrixStackRotY(key->rotation.y);
    x3_xglMatrixStackRotX(key->rotation.x);
    x3_xglMatrixStackScale(&coneScale);
    x3_xglMatrixStackMulVector(&axisTopPoint.vector, &axisTopPoint.vector);
    x3_xglMatrixStackMulVector(&axisBottomPoint.vector, &axisBottomPoint.vector);
    ringAOut = ringA;
    ringBOut = ringB;
    baseRingPtr = baseRing;
    baseRingFloats = &baseRing[0].y;
    for (i = 0; i < 8; i++) {
        baseRingPtr = baseRing;
        baseRingFloats[i * 4 - 1] = cosf(2.0f * ((float)i / 8.0f * 3.141592f));
        baseRingFloats[i * 4] = 1.0f;
        baseRingFloats[i * 4 + 1] = sinf(2.0f * ((float)i / 8.0f * 3.141592f));
        baseRingFloats[i * 4 + 2] = 1.0f;
        x3_xglMatrixStackMulVector(&ringAOut[i], &baseRingPtr[i]);
        baseRingFloats[i * 4] = -1.0f;
        x3_xglMatrixStackMulVector(&ringBOut[i], &baseRingPtr[i]);
    }
    coneScale.x = key->extent.y;
    coneScale.z = key->extent.y;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackTrans(&key->position);
    x3_xglMatrixStackRotZ(key->rotation.z);
    x3_xglMatrixStackRotY(key->rotation.y);
    x3_xglMatrixStackRotX(key->rotation.x);
    x3_xglMatrixStackScale(&coneScale);
    baseRingEntry = baseRing;
    ringCOut = ringC;
    ringDOut = ringD;
    for (i = 0; i < 8; i++) {
        baseRingEntry->x = radius * cosf(2.0f * ((float)i / 8.0f * 3.141592f));
        baseRingEntry->y = 1.0f;
        baseRingEntry->z = radius * sinf(2.0f * ((float)i / 8.0f * 3.141592f));
        baseRingEntry->w = 1.0f;
        x3_xglMatrixStackMulVector(&ringA[i], baseRingEntry);
        baseRingEntry->y = -1.0f;
        x3_xglMatrixStackMulVector(&ringB[i], baseRingEntry);
        baseRingEntry++;
        ringDOut->x = ringCOut->x = cosf(2.0f * ((float)i / 8.0f * 3.141592f)) * 0.707f;
        ringCOut->y = (0.707f / key->extent.z) * key->extent.y + 1.0f;
        ringDOut->y = -1.0f - (0.707f / key->extent.z) * key->extent.y;
        ringDOut->z = ringCOut->z = sinf(2.0f * ((float)i / 8.0f * 3.141592f)) * 0.707f;
        ringDOut->w = ringCOut->w = 1.0f;
        x3_xglMatrixStackMulVector(ringCOut, ringCOut);
        x3_xglMatrixStackMulVector(ringDOut, ringDOut);
        ringCOut++;
        ringDOut++;
    }
}

/* Debug draw of three table points (gLightDebugAxisBackPoint..gLightDebugAxisLeftPoint) transformed by the light
 * rotation, then axisPoint0 minus the zeroVector vector. */
void x3_xglLightPackDebugAxis(XglLightKey *key) {
    int scaledColor[3];
    DoublewordVector4 zeroVector = {{0}};
    DoublewordVector4 axisPoint0 = x3_gLightDebugAxisBackPoint;
    DoublewordVector4 axisPoint1 = x3_gLightDebugAxisRightPoint;
    DoublewordVector4 axisPoint2 = x3_gLightDebugAxisLeftPoint;

    scaledColor[0] = key->color.x * 128.0f * key->intensity;
    scaledColor[1] = key->color.y * 128.0f * key->intensity;
    scaledColor[2] = key->color.z * 128.0f * key->intensity;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotZ(key->rotation.z);
    x3_xglMatrixStackRotY(key->rotation.y);
    x3_xglMatrixStackRotX(key->rotation.x);
    x3_xglMatrixStackMulVector(&axisPoint0.vector, &axisPoint0.vector);
    x3_xglMatrixStackMulVector(&axisPoint1.vector, &axisPoint1.vector);
    x3_xglMatrixStackMulVector(&axisPoint2.vector, &axisPoint2.vector);
    scaledColor[0] = key->extent.x * 128.0f;
    scaledColor[1] = key->extent.y * 128.0f;
    scaledColor[2] = key->extent.z * 128.0f;
    Vu0SubVectorXYZ(&axisPoint0.vector, &zeroVector.vector, &axisPoint0.vector);
}

void x3_xglLightPackDebugAxis(XglLightKey *key);
void x3_xglLightPackDebugDirectional(XglLightKey *key);
void x3_xglLightPackDebugPoint(XglLightKey *key);
void x3_xglLightPackDebugSpot(XglLightKey *key);
void x3_xglLightPackDebugCone(XglLightKey *key);
void x3_xglLightPackDebugMarker(XglLightKey *key);

/* Walks the 16 light pack slots: for every entry of an occupied pack, the switch on entryType - 1 calls the debug draw
 * of that entry's kind with the pack's light key (the keys run in entry order). */
void x3_xglLightPackDebugDrawAll(void) {
    int lightSlotIndex;
    int lightEntryIndex;
    XglLightKey *key;
    int *lightEntryByteOffsets;
    XglLightEntry *packEntry;

    for (lightSlotIndex = 0; lightSlotIndex < 16; lightSlotIndex++) {
        if (x3_xglLightPackTable[lightSlotIndex].lightPack != 0) {
            key = (XglLightKey *)((u8 *)x3_xglLightPackTable[lightSlotIndex].lightPack +
                                  x3_xglLightPackTable[lightSlotIndex].lightPack->keyOffset);
            lightEntryByteOffsets = x3_xglLightPackTable[lightSlotIndex].lightPack->lightEntryByteOffsets;
            for (lightEntryIndex = 0; lightEntryIndex < x3_xglLightPackTable[lightSlotIndex].lightPack->lightEntryCount;
                 lightEntryIndex++) {
                packEntry = (XglLightEntry *)((u8 *)x3_xglLightPackTable[lightSlotIndex].lightPack +
                                              lightEntryByteOffsets[lightEntryIndex]);
                switch (packEntry->entryType - 1) {
                case 0: x3_xglLightPackDebugEmpty(key); break;
                case 1: x3_xglLightPackDebugAxis(key); break;
                case 7:
                case 9: x3_xglLightPackDebugDirectional(key); break;
                case 3:
                case 4:
                case 20:
                case 21: x3_xglLightPackDebugBox(key); break;
                case 5:
                case 22: x3_xglLightPackDebugSpot(key); break;
                case 23: x3_xglLightPackDebugCone(key); break;
                case 10:
                case 18: x3_xglLightPackDebugMarker(key); break;
                case 2:
                case 19:
                case 34: x3_xglLightPackDebugPoint(key); break;
                }
                key++;
            }
        }
    }
}
