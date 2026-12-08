#include "common.h"
#include "main/sv_get_image_item.h"

#include "main/assert_fail.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"
#include "main/TiMotionSolver.h"
#include "main/TiDynamicsColl.h"

#include <stddef.h>
#include <string.h>
#include "main/filter.h"

typedef unsigned char u8;

typedef int s32;

/* XST container tags read as one word: "XST ", "CLST" and "ELGT". */
#define XAL_TAG_XST 0x20545358
#define XAL_TAG_CLST 0x54534C43
#define XAL_TAG_ELGT 0x54474C45
/* Light blocks of the bank, and the size of a cluster head (its payload follows it). */
#define XAL_BLOCK_COUNT 33
#define XAL_CLUSTER_HEAD_SIZE 176
#define XAL_STREAM_HEAD_SIZE 96
#define XAL_FIRST_CLUSTER_OFFSET 0x40

/* Header of an XST file: the tag "XST " read as one word (low byte first) and as bytes. */
typedef union XenoActorLightXstHeader {
    s32 tag;
    u8 tagBytes[4];
} XenoActorLightXstHeader;

/* Global state of the light loader, the head of the bank. */
typedef struct XenoActorLightState {
    XenoActorLightXstHeader *xstHeader;       /* 0x00: header of the loaded XST file, 0 when none */
    XenoActorLightXstHeader *secondaryHeader; /* 0x04 */
    s32 flags; /* 0x08: light flags; bit 0 is set by many lights (second ambient, more than three directionals, any
                  point light) and only xenoActorLightApplyFlag reads it as the header-scan switch */
    s32 requestedCount; /* 0x0C */
} XenoActorLightState;

/* One 0x20-byte light record: the flags (bit 0 a point light, bit 1 a shadow direction from position, bit 2 fog) and
 * the position of the light, whose w is the radius of the point light (or the strength of the shadow). The native
 * setPointLight writes the whole record as two quadwords. */
typedef union XenoActorLightRecord {
    struct {
        s32 flags;
        u8 unk_04[0xC];
        DoublewordAlignedVector4 position; /* +0x10 */
    };
    struct {
        s32 state;
        u8 unk_04b[0xC];
        s32 words[4]; /* +0x10 */
    };
    DoublewordVector4 rows[2];
} XenoActorLightRecord;

/* The fog of a light: the distances (near, far, and two more) and the colour, eight floats. */
typedef union XenoActorLightFogPair {
    struct {
        DoublewordAlignedVector4 upper; /* the fog distances */
        DoublewordAlignedVector4 lower; /* the fog colour */
    };
    float value[8];
} XenoActorLightFogPair;

/* The light bank the actors take their light from: the loader state, the global light, one light per slot, then the
 * records and the fogs, each with a default entry first. The original kept it in memory after the loader's header word
 * and reached it by offsets (the slot lights at +0x190, the records at +0x3330, the fogs at +0x3770). */
typedef struct XenoActorLightBank {
    XenoActorLightState state;
    XglLightSet globalLight;
    XglLightSet slotLights[XAL_BLOCK_COUNT];
    XenoActorLightRecord defaultSlotRecord;
    union {
        struct {
            XenoActorLightRecord slotRecords[XAL_BLOCK_COUNT];
            XenoActorLightFogPair defaultFog;
            XenoActorLightFogPair fogs[XAL_BLOCK_COUNT];
        };
        /* The same 0x20-byte entries seen as the 67 slot states that the native slot clear indexes. */
        XenoActorLightRecord states[2 * XAL_BLOCK_COUNT + 1];
    };
} XenoActorLightBank;

/* The original's symbols for parts of the bank: xenoActorLightLoader is its state, gXenoActorLightTable with
 * gXenoActorLightSetupTable its global light (the light table of the events), gXenoActorLightSlotSets the slot lights
 * with the default record, and xenoActorLightSlotStates the records and the fogs. */

_Static_assert(sizeof(XglLightSet) == 0x180, "a light block is 0x180 bytes");
_Static_assert(sizeof(XenoActorLightRecord) == 0x20, "a light record is 0x20 bytes");
_Static_assert(sizeof(XenoActorLightFogPair) == 0x20, "a fog pair is 0x20 bytes");
_Static_assert(sizeof(XglLightSet) == sizeof(((XenoActor *)0)->light), "the actor's light is a light block");

extern XenoActorLightBank x3_xenoActorLightBank;

void x3_xenoActorLightSetDefaults(void *block);
void x3_pxySetFieldMode(s32 enabled);
void x3_xenoActorLightLoadFrame(void);
void x3_xenoActorLightApplyFlag(void);

const char x3_xenoActorLightAssertFunc[16] = "pLocalLight";

const char x3_xenoActorLightSourceFile[32] = "xenoActorLight.euc.c";

const float x3_gXenoActorLightDefaultAxisA[4] = {0.0f, 0.0f, 1.0f, 1.0f};

const float x3_gXenoActorLightDefaultScratchA[4] = {0.0f, 0.0f, 1.0f, 1.0f};

const float x3_gXenoActorLightDefaultAxisB[4] = {0.0f, 0.0f, 1.0f, 1.0f};

const float x3_gXenoActorLightDefaultScratchB[4] = {0.0f, 0.0f, 1.0f, 1.0f};

/* Returns the base of the light table gXenoActorLightSlotSets (no caller in src or include). */
u8 *x3_xenoActorLightScratchGet(void) {
    return (u8 *)x3_xenoActorLightBank.slotLights;
}

/* Resets one light block to its defaults: colors and ambient terms cleared, the fixed (0, 0, 1, 1) directions and point
 * data set. */
void x3_xenoActorLightSetDefaults(void *block) {
    XglLightSet *light = block;

    light->colors[0][0] = light->colors[0][1] = light->colors[0][2] = 0.0f;
    light->colors[1][0] = light->colors[1][1] = light->colors[1][2] = 0.0f;
    light->colors[2][0] = light->colors[2][1] = light->colors[2][2] = 0.0f;
    light->colors[3][0] = light->colors[3][1] = light->colors[3][2] = 0.0f;
    light->colors[4][0] = light->colors[4][1] = light->colors[4][2] = 0.0f;
    light->colors[5][0] = light->colors[5][1] = light->colors[5][2] = 0.0f;
    light->ambientColor.x = 0.0f;
    light->ambientColor.y = 0.0f;
    light->ambientColor.z = 0.0f;
    light->ambientColorLower.x = light->ambientColorLower.y = light->ambientColorLower.z = 0.0f;
    light->directions[3][0] = light->directions[4][0] = light->directions[5][0] = 0.0f;
    light->viewDirection.x = 0.0f;
    light->directions[0][0] = 0.0f;
    light->directions[0][2] = 1.0f;
    light->directions[0][3] = 1.0f;
    light->directions[1][0] = 0.0f;
    light->directions[1][2] = 1.0f;
    light->directions[1][3] = 1.0f;
    light->directions[2][0] = light->directions[2][1] = 0.0f;
    light->directions[2][3] = light->directions[2][2] = 1.0f;
    light->pointPositions[0][0] = light->pointPositions[0][1] = light->pointPositions[0][2] =
        light->pointPositions[0][3] = 0.0f;
    light->pointPositions[1][0] = light->pointPositions[1][1] = light->pointPositions[1][2] =
        light->pointPositions[1][3] = 0.0f;
    light->pointPositions[2][0] = light->pointPositions[2][1] = light->pointPositions[2][2] =
        light->pointPositions[2][3] = 0.0f;
    light->pointColors[0][0] = light->pointColors[0][1] = light->pointColors[0][2] = light->pointColors[0][3] = 0.0f;
    light->pointColors[1][0] = light->pointColors[1][1] = light->pointColors[1][2] = light->pointColors[1][3] = 0.0f;
    light->pointColors[2][1] = light->pointColors[2][2] = light->pointColors[2][3] = 0.0f;
    light->pointColors[2][0] = 0.0f;
}

/* kept: static, the callers in this unit compile against this definition. */
static void *xenoActorLightAdd(void *base, s32 offset) {
    return (u8 *)base + offset;
}

typedef struct XenoActorLightElement {
    unsigned char unmodeled_00[0x10];
    u32 colorScaleCount;
    s32 colorScaleOffset;
    u32 ambientCount;
    s32 ambientOffset;
    u32 directionalCount;
    s32 directionalOffset;
    unsigned char unmodeled_28[0x30 - 0x28];
    u32 pointCount;
    s32 pointOffset;
    u32 shadowCount;
    s32 shadowOffset;
    u32 spotCount;
    s32 spotOffset;
    unsigned char unmodeled_48[0x58 - 0x48];
    u32 fogCount;
    s32 fogOffset;
} XenoActorLightElement;

typedef struct XenoActorLightSlotState {
    s32 flags;
    unsigned char unmodeled_04[0x0C];
    DoublewordVector4 position;
} XenoActorLightSlotState;

typedef union XenoActorLightFogRow {
    float value[8];
} XenoActorLightFogRow;

void x3_tiVu0LoadIdentityMatrix(void);
void x3_xglCurMulRotateZ(float angle);
void x3_xglCurMulRotateY(float angle);
void x3_xglCurMulRotateX(float angle);
void x3_xglCurApplyVector(Vector4 *destination, const Vector4 *vector);
void x3_pxySetColorScale(Vector4 *color);

/* Loads the light record of one element of an XST file into light slot index: color scale, ambient, directional, point,
   shadow, spot and fog blocks, each read at frame. Sets the slot flags and writes the light and shadow rows. */
void x3_xenoActorLightLoadElement(s32 lightIndex, void *file, const XenoActorLightElement *elementRecord, s32 frame) {
    XglLightSet *light;
    XenoActorLightRecord *lightSlot;
    XenoActorLightFogPair *fogRow;
    float rotation[9];
    float colorScale[4];
    DoublewordAlignedVector4 scratchVector;
    DoublewordAlignedVector4 axis;
    float ambient[4];
    float directional[4];
    float point[4];
    float shadow[4];
    float spot[4];
    float fog[7];
    u8 *cursor;
    u32 i;

    light = &x3_xenoActorLightBank.slotLights[lightIndex];
    lightSlot = &x3_xenoActorLightBank.slotRecords[lightIndex];
    fogRow = &x3_xenoActorLightBank.fogs[lightIndex];
    if (elementRecord == 0) {
        x3_assertFailed(x3_xenoActorLightAssertFunc, x3_xenoActorLightSourceFile, 210);
    }
    x3_xenoActorLightSetDefaults(light);
    lightSlot->flags = 0;
    if (elementRecord->colorScaleCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->colorScaleOffset);
        x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
        x3_tiMotionReadAnimatedValues(colorScale, &cursor, frame, 4);
        axis.x = colorScale[0];
        axis.y = colorScale[1];
        axis.z = colorScale[2];
        axis.w = 1.0f;
        scratchVector = axis;
        x3_pxySetColorScale(&scratchVector);
    }
    if (elementRecord->ambientCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->ambientOffset);
        i = 0;
        if (i >= elementRecord->ambientCount) {
            goto ambientDone;
        }
    /* kept: the ambient loop is a goto block; the join with the count test decides the emitted order. */
    ambientLoop: {
        if (i != 0) {
            x3_xenoActorLightBank.state.flags |= 1;
        }
        x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
        x3_tiMotionReadAnimatedValues(ambient, &cursor, frame, 4);
        {
            /* The ambient colours follow the six light colours (sCol 6 and 7). */
            Vector4 *ambientColor = i == 0 ? &light->ambientColor : &light->ambientColorLower;

            ambientColor->x = ambient[0] * ambient[3];
            ambientColor->y = ambient[1] * ambient[3];
            ambientColor->z = ambient[2] * ambient[3];
        }
        i++;
    }
        if (i < elementRecord->ambientCount && i < 2) {
            goto ambientLoop;
        }
    ambientDone:;
    }
    if (elementRecord->directionalCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->directionalOffset);
        for (i = 0; i < elementRecord->directionalCount &&
                    ((*(u64 *)&axis.x = *(const u64 *)&x3_gXenoActorLightDefaultAxisA[0],
                            *(u64 *)&axis.z = *(const u64 *)&x3_gXenoActorLightDefaultAxisA[2]),
                     i < 6);
             i++) {
            if (i >= 3) {
                x3_xenoActorLightBank.state.flags |= 1;
            }
            x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
            x3_tiVu0LoadIdentityMatrix();
            if (rotation[5] != 0.0f) {
                x3_xglCurMulRotateZ(rotation[5]);
            }
            if (rotation[4] != 0.0f) {
                x3_xglCurMulRotateY(rotation[4]);
            }
            if (rotation[3] != 0.0f) {
                x3_xglCurMulRotateX(rotation[3]);
            }
            x3_xglCurApplyVector((Vector4 *)light->directions[i], &axis);
            x3_tiMotionReadAnimatedValues(directional, &cursor, frame, 4);
            light->colors[i][0] = directional[0] * directional[3];
            light->colors[i][1] = directional[1] * directional[3];
            light->colors[i][2] = directional[2] * directional[3];
        }
    }
    if (elementRecord->pointCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->pointOffset);
        for (i = 0; i < elementRecord->pointCount; i++) {
            if (i < 3) {
                x3_xenoActorLightBank.state.flags |= 1;
                x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
                x3_tiMotionReadAnimatedValues(point, &cursor, frame, 4);
                lightSlot->flags |= 1;
                light->pointPositions[i][0] = rotation[0];
                light->pointPositions[i][1] = rotation[1];
                light->pointPositions[i][2] = rotation[2];
                light->pointPositions[i][3] = 1.0f;
                light->pointColors[i][0] = point[0] * 128.0f * point[3];
                light->pointColors[i][1] = point[1] * 128.0f * point[3];
                light->pointColors[i][2] = point[2] * 128.0f * point[3];
                light->pointColors[i][3] = 1.0f;
            }
        }
    }
    if (elementRecord->shadowCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->shadowOffset);
        for (i = 0; i < elementRecord->shadowCount; i++) {
            *(u64 *)&scratchVector.x = *(const u64 *)&x3_gXenoActorLightDefaultScratchA[0];
            *(u64 *)&scratchVector.z = *(const u64 *)&x3_gXenoActorLightDefaultScratchA[2];
            if (i < 3) {
                x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
                x3_tiVu0LoadIdentityMatrix();
                if (rotation[5] != 0.0f) {
                    x3_xglCurMulRotateZ(rotation[5]);
                }
                if (rotation[4] != 0.0f) {
                    x3_xglCurMulRotateY(rotation[4]);
                }
                if (rotation[3] != 0.0f) {
                    x3_xglCurMulRotateX(rotation[3]);
                }
                x3_xglCurApplyVector(&light->shadows[i], &scratchVector);
                x3_tiMotionReadAnimatedValues(shadow, &cursor, frame, 4);
                lightSlot->position.w = shadow[3];
            }
        }
    }
    if (elementRecord->spotCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->spotOffset);
        for (i = 0; i < elementRecord->spotCount; i++) {
            if (i < 3) {
                x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
                x3_tiMotionReadAnimatedValues(spot, &cursor, frame, 4);
                lightSlot->flags |= 2;
                lightSlot->position.x = rotation[0];
                lightSlot->position.y = rotation[1];
                lightSlot->position.z = rotation[2];
                lightSlot->position.w = 1.0f;
            }
        }
    }
    if (elementRecord->fogCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->fogOffset);
        for (i = 0; i < elementRecord->fogCount; i++) {
            x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
            x3_tiMotionReadAnimatedValues(fog, &cursor, frame, 7);
            lightSlot->flags |= 4;
            fogRow->value[0] = fog[3];
            fogRow->value[1] = fog[5];
            fogRow->value[2] = fog[4];
            fogRow->value[3] = fog[6];
            fogRow->value[4] = fog[0] * 255.0f;
            fogRow->value[5] = fog[1] * 255.0f;
            fogRow->value[6] = fog[2] * 255.0f;
            fogRow->value[7] = 1.0f;
        }
    }
}

const char x3_xenoActorLightMsgClusterTag[40] = "*** Cluster is not \"CLST\" %c%c%c%c\n";

const char x3_xenoActorLightMsgNotLight[40] = "*** xst is not light file!! ***\n";

const char x3_xenoActorLightMsgElementTag[40] = "*** Element is not \"ELGT\" %c%c%c%c\n";

const char x3_xenoActorLightAssertActor[8] = "pAct";

/* JP: CFライトのIDで%d番が指定されました\n
 * EN: CF light with ID %d was specified\n */
const char x3_xenoActorLightMsgBadIndex[40] = "CF\xa5"
                                              "\xe9"
                                              "\xa5"
                                              "\xa4"
                                              "\xa5"
                                              "\xc8"
                                              "\xa4"
                                              "\xce"
                                              "ID\xa4"
                                              "\xc7"
                                              "%d\xc8"
                                              "\xd6"
                                              "\xa4"
                                              "\xac"
                                              "\xbb"
                                              "\xd8"
                                              "\xc4"
                                              "\xea"
                                              "\xa4"
                                              "\xb5"
                                              "\xa4"
                                              "\xec"
                                              "\xa4"
                                              "\xde"
                                              "\xa4"
                                              "\xb7"
                                              "\xa4"
                                              "\xbf"
                                              "\n";

/* JP: CFライトは%d番までしかありません\n
 * EN: CF light only goes up to %d\n */
const char x3_xenoActorLightMsgMaxIndex[40] = "CF\xa5"
                                              "\xe9"
                                              "\xa5"
                                              "\xa4"
                                              "\xa5"
                                              "\xc8"
                                              "\xa4"
                                              "\xcf"
                                              "%d\xc8"
                                              "\xd6"
                                              "\xa4"
                                              "\xde"
                                              "\xa4"
                                              "\xc7"
                                              "\xa4"
                                              "\xb7"
                                              "\xa4"
                                              "\xab"
                                              "\xa4"
                                              "\xa2"
                                              "\xa4"
                                              "\xea"
                                              "\xa4"
                                              "\xde"
                                              "\xa4"
                                              "\xbb"
                                              "\xa4"
                                              "\xf3"
                                              "\n";

const u8 x3_gDropShadowSubQuadIndices[14][4] = {
    {4, 0, 1, 6},  {1, 6, 7, 2},  {7, 2, 3, 5},   {12, 9, 8, 15}, {8, 15, 14, 11}, {14, 11, 10, 13}, {0, 4, 8, 12},
    {4, 1, 12, 9}, {1, 7, 9, 15}, {7, 3, 15, 11}, {3, 5, 11, 13}, {5, 2, 13, 10},  {2, 6, 10, 14},   {6, 0, 14, 8},
};

const u8 x3_gDropCircleQuadIndices[14][4] = {
    {4, 0, 1, 6},  {1, 6, 7, 2},  {7, 2, 3, 5},   {12, 9, 8, 15}, {8, 15, 14, 11}, {14, 11, 10, 13}, {0, 4, 8, 12},
    {4, 1, 12, 9}, {1, 7, 9, 15}, {7, 3, 15, 11}, {3, 5, 11, 13}, {5, 2, 13, 10},  {2, 6, 10, 14},   {6, 0, 14, 8},
};

typedef struct XenoActorLightFile {
    XenoActorLightXstHeader tag;
    unsigned char unmodeled_04[0x90 - 0x04];
    s32 elementCount;
    s32 elementOffsets[33];
} XenoActorLightFile;

/* Same reader as xenoActorLightLoadElement, for the primary XST file in place: writes the global light, the default
 * record and the default fog of the bank at frame. */
void x3_xenoActorLightLoadPrimaryFrame(XenoActorLightFile *file, s32 frame) {
    const XenoActorLightElement *elementRecord;
    float rotation[9];
    float colorScale[4];
    DoublewordAlignedVector4 scratchVector;
    DoublewordAlignedVector4 axis;
    float ambient[4];
    float directional[4];
    float point[4];
    float shadow[4];
    float spot[4];
    float fog[7];
    u8 *cursor;
    s32 i;

    elementRecord = (const XenoActorLightElement *)file;
    x3_xenoActorLightBank.defaultSlotRecord.flags = 0;
    if (elementRecord->colorScaleCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->colorScaleOffset);
        x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
        x3_tiMotionReadAnimatedValues(colorScale, &cursor, frame, 4);
        axis.x = colorScale[0];
        axis.y = colorScale[1];
        axis.z = colorScale[2];
        axis.w = 1.0f;
        scratchVector = axis;
        x3_pxySetColorScale(&scratchVector);
    }
    if (elementRecord->ambientCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->ambientOffset);
        i = 0;
        if (i < elementRecord->ambientCount) {
            /* kept: the for(;;) with the break test keeps the emitted loop shape. */
            for (;;) {
                if (i > 0) {
                    x3_xenoActorLightBank.state.flags |= 1;
                }
                x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
                x3_tiMotionReadAnimatedValues(ambient, &cursor, frame, 4);
                {
                    /* The ambient colours follow the six light colours (sCol 6 and 7). */
                    Vector4 *ambientColor = i == 0 ? &x3_xenoActorLightBank.globalLight.ambientColor
                                                   : &x3_xenoActorLightBank.globalLight.ambientColorLower;

                    ambientColor->x = ambient[0] * ambient[3];
                    ambientColor->y = ambient[1] * ambient[3];
                    ambientColor->z = ambient[2] * ambient[3];
                }
                i++;
                if (!(i < elementRecord->ambientCount && i < 2)) {
                    break;
                }
            }
        }
    }
    if (elementRecord->directionalCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->directionalOffset);
        /* kept: the (u64 *) copies of the const float table gXenoActorLightDefaultAxisB are the ld/sd pair; the table
         * type is data. */
        for (i = 0; i < elementRecord->directionalCount &&
                    ((*(u64 *)&axis.x = *(const u64 *)&x3_gXenoActorLightDefaultAxisB[0],
                            *(u64 *)&axis.z = *(const u64 *)&x3_gXenoActorLightDefaultAxisB[2]),
                     i < 6);
             i++) {
            if (i >= 3) {
                x3_xenoActorLightBank.state.flags |= 1;
            }
            x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
            x3_tiVu0LoadIdentityMatrix();
            if (rotation[5] != 0.0f) {
                x3_xglCurMulRotateZ(rotation[5]);
            }
            if (rotation[4] != 0.0f) {
                x3_xglCurMulRotateY(rotation[4]);
            }
            if (rotation[3] != 0.0f) {
                x3_xglCurMulRotateX(rotation[3]);
            }
            x3_xglCurApplyVector((Vector4 *)x3_xenoActorLightBank.globalLight.directions[i], &axis);
            x3_tiMotionReadAnimatedValues(directional, &cursor, frame, 4);
            x3_xenoActorLightBank.globalLight.colors[i][0] = directional[0] * directional[3];
            x3_xenoActorLightBank.globalLight.colors[i][1] = directional[1] * directional[3];
            x3_xenoActorLightBank.globalLight.colors[i][2] = directional[2] * directional[3];
        }
    }
    if (elementRecord->pointCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->pointOffset);
        i = 0;
        if (i < elementRecord->pointCount) {
            /* kept: the for(;;) with the break test keeps the emitted loop shape. */
            for (;;) {
                x3_xenoActorLightBank.state.flags |= 1;
                x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
                x3_tiMotionReadAnimatedValues(point, &cursor, frame, 4);
                x3_xenoActorLightBank.defaultSlotRecord.flags |= 1;
                x3_xenoActorLightBank.globalLight.pointPositions[i][0] = rotation[0];
                x3_xenoActorLightBank.globalLight.pointPositions[i][1] = rotation[1];
                x3_xenoActorLightBank.globalLight.pointPositions[i][2] = rotation[2];
                x3_xenoActorLightBank.globalLight.pointPositions[i][3] = 1.0f;
                x3_xenoActorLightBank.globalLight.pointColors[i][0] = point[0] * 128.0f * point[3];
                x3_xenoActorLightBank.globalLight.pointColors[i][1] = point[1] * 128.0f * point[3];
                x3_xenoActorLightBank.globalLight.pointColors[i][2] = point[2] * 128.0f * point[3];
                x3_xenoActorLightBank.globalLight.pointColors[i][3] = 128.0f;
                i++;
                if (!(i < elementRecord->pointCount && i < 3)) {
                    break;
                }
            }
        }
    }
    if (elementRecord->shadowCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->shadowOffset);
        for (i = 0; i < elementRecord->shadowCount; i++) {
            *(u64 *)&scratchVector.x = *(const u64 *)&x3_gXenoActorLightDefaultScratchB[0];
            *(u64 *)&scratchVector.z = *(const u64 *)&x3_gXenoActorLightDefaultScratchB[2];
            if (i < 3) {
                x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
                x3_tiVu0LoadIdentityMatrix();
                if (rotation[5] != 0.0f) {
                    x3_xglCurMulRotateZ(rotation[5]);
                }
                if (rotation[4] != 0.0f) {
                    x3_xglCurMulRotateY(rotation[4]);
                }
                if (rotation[3] != 0.0f) {
                    x3_xglCurMulRotateX(rotation[3]);
                }
                x3_xglCurApplyVector(&x3_xenoActorLightBank.globalLight.shadows[i], &scratchVector);
                x3_tiMotionReadAnimatedValues(shadow, &cursor, frame, 4);
                x3_xenoActorLightBank.defaultSlotRecord.position.w = shadow[3];
            }
        }
    }
    if (elementRecord->spotCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->spotOffset);
        for (i = 0; i < elementRecord->spotCount; i++) {
            if (i < 3) {
                x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
                x3_tiMotionReadAnimatedValues(spot, &cursor, frame, 4);
                x3_xenoActorLightBank.defaultSlotRecord.flags |= 2;
                x3_xenoActorLightBank.defaultSlotRecord.position.x = rotation[0];
                x3_xenoActorLightBank.defaultSlotRecord.position.y = rotation[1];
                x3_xenoActorLightBank.defaultSlotRecord.position.z = rotation[2];
                x3_xenoActorLightBank.defaultSlotRecord.position.w = 1.0f;
            }
        }
    }
    if (elementRecord->fogCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->fogOffset);
        for (i = 0; i < elementRecord->fogCount; i++) {
            x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
            x3_tiMotionReadAnimatedValues(fog, &cursor, frame, 7);
            x3_xenoActorLightBank.defaultSlotRecord.flags |= 4;
            x3_xenoActorLightBank.defaultFog.value[0] = fog[3];
            x3_xenoActorLightBank.defaultFog.value[1] = fog[5];
            x3_xenoActorLightBank.defaultFog.value[2] = fog[4];
            x3_xenoActorLightBank.defaultFog.value[3] = fog[6];
            x3_xenoActorLightBank.defaultFog.value[4] = fog[0] * 255.0f;
            x3_xenoActorLightBank.defaultFog.value[5] = fog[1] * 255.0f;
            x3_xenoActorLightBank.defaultFog.value[6] = fog[2] * 255.0f;
            x3_xenoActorLightBank.defaultFog.value[7] = 1.0f;
        }
    }
}

/* Clears the loader flags word. */
void x3_xenoActorLightFlagsClear(void) {
    x3_xenoActorLightBank.state.flags = 0;
}

/* Clears the loader headers and flags, then the global light and the 33 slot lights of the bank. */
void x3_xenoActorLightStateInit(void) {
    s32 actorBlockIndex;

    x3_xenoActorLightBank.state.xstHeader = 0;
    x3_xenoActorLightBank.state.secondaryHeader = 0;
    x3_xenoActorLightBank.state.flags = 0;
    x3_xenoActorLightSetDefaults(&x3_xenoActorLightBank.globalLight);
    for (actorBlockIndex = 0; actorBlockIndex < XAL_BLOCK_COUNT; actorBlockIndex++) {
        x3_xenoActorLightSetDefaults(&x3_xenoActorLightBank.slotLights[actorBlockIndex]);
    }
}

/* Makes xstHeader the primary XST header; warns when its tag is not "XST ". */
void x3_xenoActorLightSetPrimaryHeader(XenoActorLightXstHeader *xstHeader) {
    if (xstHeader->tag != XAL_TAG_XST) {
        printf("*** not xst file! %c%c%c%c ***\n", xstHeader->tagBytes[0], xstHeader->tagBytes[1],
               xstHeader->tagBytes[2], xstHeader->tagBytes[3]);
    }
    x3_xenoActorLightBank.state.xstHeader = xstHeader;
}

/* Stores the requested frame count of the loader, clamped to zero from below. */
void x3_xenoActorLightSetCounter(s32 requestedCount) {
    s32 clamped;

    clamped = requestedCount;
    if (requestedCount < 0) {
        clamped = 0;
    }
    x3_xenoActorLightBank.state.requestedCount = clamped;
}

typedef struct XenoActorLightEntry {
    unsigned char unmodeled_00[0x2C];
    s32 value; /* +0x2C */
} XenoActorLightEntry;

typedef struct XenoActorLightTable {
    unsigned char unmodeled_00[0x5C];
    s32 dataOffset; /* +0x5C: 0 when the table has no clusterEntry */
} XenoActorLightTable;

/* Returns the light block index of the actor: from its object animation (xstHeader) when it has one, else from the xst
 * entry of its motion package, else -1. */
s32 x3_xenoActorLightLookupIndex(XenoActor *host) {
    XenoActorLightTable *lightTable = host->xstHeader;

    if (lightTable != 0) {
        s32 offset = lightTable->dataOffset;

        if (offset != 0) {
            return ((XenoActorLightEntry *)((u8 *)lightTable + offset))->value;
        }
        return -1;
    }
    if (host->xstEntry == 0) {
        return -1;
    }
    return ((XenoActorLightEntry *)host->xstEntry)->value;
}

/* Returns the global light of the bank, the light table that XenoActorEvent.c passes to xglLightPrepare and
 * pxyModelRenderStateLoadLight. */
u8 *x3_xenoActorLightTableGet(void) {
    return (u8 *)&x3_xenoActorLightBank.globalLight;
}

/* Returns 1 when the loader holds a primary XST header, else 0. */
s32 x3_xenoActorLightHasHeader(void) {
    return x3_xenoActorLightBank.state.xstHeader != 0;
}

typedef struct XenoActorLightCatalog {
    XenoActorLightXstHeader header;
    float ratio;
    s32 clusterCount;
} XenoActorLightCatalog;

typedef struct XenoActorLightXstEntry {
    XenoActorLightXstHeader tag;
    unsigned int startFrame;
    unsigned int endFrame;
    unsigned int stride;
    unsigned char unmodeled_10[0x10];
    s32 kind;
    s32 dataOffset;
} XenoActorLightXstEntry;

/* Finds the cluster whose frame range holds the requested frame in the primary XST file and loads its light file:
   the frame goes to xenoActorLightLoadPrimaryFrame and each element record to xenoActorLightLoadElement. */
void x3_xenoActorLightLoadFrame(void) {
    XenoActorLightCatalog *catalog;
    XenoActorLightXstEntry *clusterEntry;
    XenoActorLightFile *file;
    u32 catalogIndex;
    s32 lightElementIndex;
    u32 requested;
    u32 relative;
    u8 *clusterPayload;

    catalog = (XenoActorLightCatalog *)x3_xenoActorLightBank.state.xstHeader;
    catalogIndex = 0;
    clusterEntry = (XenoActorLightXstEntry *)((u8 *)catalog + XAL_FIRST_CLUSTER_OFFSET);
    if (catalog->clusterCount == 0) {
        return;
    }
    do {
        if (clusterEntry->tag.tag != XAL_TAG_CLST) {
            printf(x3_xenoActorLightMsgClusterTag, clusterEntry->tag.tagBytes[0], clusterEntry->tag.tagBytes[1],
                   clusterEntry->tag.tagBytes[2], clusterEntry->tag.tagBytes[3]);
            return;
        }
        if (clusterEntry->kind != 1) {
            printf(x3_xenoActorLightMsgNotLight);
            return;
        }
        requested = (u32)x3_xenoActorLightBank.state.requestedCount;
        if (requested >= (u32)clusterEntry->startFrame && requested <= (u32)clusterEntry->endFrame) {
            relative = requested - (u32)clusterEntry->startFrame;
            file = (XenoActorLightFile *)((u8 *)x3_xenoActorLightBank.state.xstHeader + clusterEntry->dataOffset);
            if (file->tag.tag != XAL_TAG_ELGT) {
                printf(x3_xenoActorLightMsgElementTag, file->tag.tagBytes[0], file->tag.tagBytes[1],
                       file->tag.tagBytes[2], file->tag.tagBytes[3]);
                return;
            }
            x3_xenoActorLightLoadPrimaryFrame(file, (s32)relative);
            for (lightElementIndex = 0;
                 (u32)lightElementIndex < (u32)file->elementCount && lightElementIndex < XAL_BLOCK_COUNT;
                 lightElementIndex++) {
                x3_xenoActorLightLoadElement(
                    lightElementIndex, file,
                    (const XenoActorLightElement *)((u8 *)file + file->elementOffsets[lightElementIndex]),
                    (s32)relative);
            }
            return;
        }
        clusterPayload = (u8 *)clusterEntry + XAL_CLUSTER_HEAD_SIZE;
        clusterEntry = (XenoActorLightXstEntry *)(clusterPayload + clusterEntry->stride);
        catalogIndex++;
    } while (catalogIndex < (u32)((XenoActorLightCatalog *)x3_xenoActorLightBank.state.xstHeader)->clusterCount);
}

/* shadows[0] of the light = (lightPosition - position) on xyz, normalized, w = 1: the direction of the shadow from the
 * point light toward the actor. */
static void xenoActorLightShadowFrom(XglLightSet *light, const Vector4 *position,
                                     const DoublewordAlignedVector4 *lightPosition) {
    light->shadows[0].x = lightPosition->x - position->x;
    light->shadows[0].y = lightPosition->y - position->y;
    light->shadows[0].z = lightPosition->z - position->z;
    light->shadows[0].w = lightPosition->w;
    x3_xglVectorNormal(&light->shadows[0], &light->shadows[0]);
    light->shadows[0].w = 1.0f;
}

/* The fog of the actor: the distances and the colour. */
static void xenoActorLightSetFog(XenoActor *actor, const XenoActorLightFogPair *fog) {
    memcpy(actor->fogDistances, &fog->upper, sizeof(actor->fogDistances));
    actor->fogColour = fog->lower;
}

/* Binds the light of one actor to its bank entry (the block chosen by xenoActorLightLookupIndex) and sets the shadow
 * direction from position. */
void x3_xenoActorLightBindActor(XenoActor *actor, const Vector4 *position) {
    XglLightSet *light;
    s32 lightIndex;

    if (actor == 0) {
        x3_assertFailed(x3_xenoActorLightAssertActor, x3_xenoActorLightSourceFile, 750);
    }
    if (actor->rsrc[XAct_Rsrc_MDL] == 0) {
        return;
    }
    if ((actor->drawFlags & 0x10) == 0) {
        return;
    }
    light = (XglLightSet *)&actor->light;
    actor->drawFlags |= 8;
    if (x3_xenoActorLightBank.defaultSlotRecord.flags & 4) {
        actor->drawFlags |= 1;
        xenoActorLightSetFog(actor, &x3_xenoActorLightBank.defaultFog);
    }
    if (actor->xstHeader != 0 || actor->xstEntry != 0 || actor->xstEntryKey != 0) {
        lightIndex = x3_xenoActorLightLookupIndex(actor);
        if (lightIndex >= 0) {
            *light = x3_xenoActorLightBank.slotLights[lightIndex];
            if (x3_xenoActorLightBank.slotRecords[lightIndex].flags & 2) {
                xenoActorLightShadowFrom(light, position, &x3_xenoActorLightBank.slotRecords[lightIndex].position);
            }
            if (x3_xenoActorLightBank.slotRecords[lightIndex].flags & 4) {
                actor->drawFlags |= 1;
                xenoActorLightSetFog(actor, &x3_xenoActorLightBank.fogs[lightIndex]);
            }
        } else {
            *light = x3_xenoActorLightBank.globalLight;
            if (x3_xenoActorLightBank.defaultSlotRecord.flags & 2) {
                xenoActorLightShadowFrom(light, position, &x3_xenoActorLightBank.defaultSlotRecord.position);
            }
            if (x3_xenoActorLightBank.defaultSlotRecord.flags & 4) {
                actor->drawFlags |= 1;
                xenoActorLightSetFog(actor, &x3_xenoActorLightBank.defaultFog);
            }
        }
    } else {
        *light = x3_xenoActorLightBank.globalLight;
    }
}

/* Turns the XST header scan on, unless bit 0 of the loader flags is set (no caller). */
void x3_xenoActorLightApplyFlag(void) {
    if (x3_xenoActorLightBank.state.flags & 1) {
        x3_pxySetFieldMode(0);
    } else {
        x3_pxySetFieldMode(1);
    }
}

/* Returns 1 when bit 0 of the loader flags is set. */
s32 x3_xenoActorLightFlagIsSet(void) {
    if ((x3_xenoActorLightBank.state.flags & 1) != 0) {
        return 1;
    }
    return 0;
}

/* Makes xstHeader the secondary XST header; warns when its tag is not "XST ". */
void x3_xenoActorLightSetSecondaryHeader(XenoActorLightXstHeader *xstHeader) {
    if (xstHeader->tag != XAL_TAG_XST) {
        printf("*** not xst file! %c%c%c%c ***\n", xstHeader->tagBytes[0], xstHeader->tagBytes[1],
               xstHeader->tagBytes[2], xstHeader->tagBytes[3]);
    }
    x3_xenoActorLightBank.state.secondaryHeader = xstHeader;
}

typedef struct XenoActorLightCluster {
    XenoActorLightXstHeader tag; /* +0x00: "CLST" */
    u32 firstFrame;              /* +0x04 */
    u32 lastFrame;               /* +0x08 */
    s32 payloadSize;             /* +0x0C: bytes after the 176-byte cluster head */
    unsigned char unmodeled_10[0x30];
    s32 kind;         /* +0x40: 1 for a light cluster */
    s32 streamOffset; /* +0x44: offset of the curve stream from the file head + 96 */
    unsigned char unmodeled_48[0x68];
} XenoActorLightCluster;

typedef struct XenoActorLightXstFile {
    s32 tag;          /* +0x00 */
    float lightScale; /* +0x04 */
    u32 clusterCount; /* +0x08 */
    unsigned char unmodeled_0C[0x34];
    XenoActorLightCluster firstCluster; /* +0x40 */
} XenoActorLightXstFile;

void x3_pxyEnableFlag400000(s32 enable);

/* The secondary XST header of the loader viewed as a file (0 when none is loaded). */
static inline XenoActorLightXstFile *xenoActorLightSecondaryFile(void) {
    return (XenoActorLightXstFile *)x3_xenoActorLightBank.state.secondaryHeader;
}

/* Applies the cluster of the secondary XST file for the requested frame: clip range, GIF timings and flag 0x400000. */
void x3_xenoActorLightApplySecondaryFrame(void) {
    XenoActorLightCluster *cluster;
    u32 i;

    if (xenoActorLightSecondaryFile() == 0) {
        return;
    }
    cluster = &xenoActorLightSecondaryFile()->firstCluster;
    for (i = 0; i < xenoActorLightSecondaryFile()->clusterCount; i++) {
        if (cluster->tag.tag != XAL_TAG_CLST) {
            printf(x3_xenoActorLightMsgClusterTag, cluster->tag.tagBytes[0], cluster->tag.tagBytes[1],
                   cluster->tag.tagBytes[2], cluster->tag.tagBytes[3]);
            return;
        }
        if (cluster->kind != 1) {
            printf(x3_xenoActorLightMsgNotLight);
            return;
        }
        /* kept: the block scopes around the frame and clusterEnd locals stay (the match was written with them). */
        {
            u32 frame = x3_xenoActorLightBank.state.requestedCount;

            if (frame >= cluster->firstFrame && frame <= cluster->lastFrame) {
                u32 frameOffset = frame - cluster->firstFrame;
                XglCamera *camera = x3_xglStudioGetCamera2(0);
                float curveValues[36];
                /* 96: the curve stream starts 96 bytes past the file head (see XenoActorLightCluster). */
                u8 *stream = (u8 *)xenoActorLightSecondaryFile() + cluster->streamOffset + XAL_STREAM_HEAD_SIZE;

                x3_tiMotionReadAnimatedValues(curveValues, &stream, frameOffset, 36);
                camera->screen.clipRange.vector.x = curveValues[0];
                camera->screen.clipRange.vector.y = curveValues[1];
                x3_gifStateSetTimings((s32)curveValues[4], (s32)(curveValues[5] * 128.0f), (s32)curveValues[6]);
                if (xenoActorLightSecondaryFile()->lightScale > 1.0f && curveValues[7] > 0.9999899864f) {
                    x3_pxyEnableFlag400000(1);
                }
                return;
            }
        }
        {
            u8 *clusterEnd = (u8 *)(cluster + 1);

            cluster = (XenoActorLightCluster *)(clusterEnd + cluster->payloadSize);
        }
    }
}

/* Resets the light state when an XST file is loaded. */
void x3_xenoActorLightResetIfLoaded(void) {
    if (x3_xenoActorLightBank.state.xstHeader != 0) {
        x3_xenoActorLightBank.state.flags = 0;
        x3_xenoActorLightSetDefaults(&x3_xenoActorLightBank.globalLight);
        x3_xenoActorLightLoadFrame();
        x3_xenoActorLightApplyFlag();
    }
}

/* Forgets the primary and secondary XST headers. */
void x3_xenoActorLightStateClear(void) {
    x3_xenoActorLightBank.state.xstHeader = 0;
    x3_xenoActorLightBank.state.secondaryHeader = 0;
}

/* Clears the state of one light slot (the native slot clear: the records, then the fogs, by one index). */
void x3_xenoActorLightSlotClear(s32 lightSlotIndex) {
    x3_xenoActorLightBank.states[lightSlotIndex].state = 0;
}

/* Clears the loader header, the global light and every slot light (its first 0x120 bytes) with its record. */
void x3_xenoActorLightResetBlocks(void) {
    s32 i;

    x3_xenoActorLightBank.state.xstHeader = 0;
    x3_xenoActorLightSetDefaults(&x3_xenoActorLightBank.globalLight);
    for (i = 0; i < XAL_BLOCK_COUNT; i++) {
        memset(&x3_xenoActorLightBank.slotLights[i], 0, 0x120);
        x3_xenoActorLightBank.slotRecords[i].state = 0;
        x3_xenoActorLightBank.slotRecords[i].words[0] = 0;
        x3_xenoActorLightBank.slotRecords[i].words[1] = 0;
        x3_xenoActorLightBank.slotRecords[i].words[2] = 0;
        x3_xenoActorLightBank.slotRecords[i].words[3] = 0;
    }
}

/* Stores the colour of light slot slotIndex (colors[2] of its light) and its record. */
void x3_xenoActorLightSetPointLight(s32 slotIndex, const float *position, const XenoActorLightRecord *newSlotRecord) {
    if ((u32)slotIndex >= XAL_BLOCK_COUNT) {
        printf(x3_xenoActorLightMsgBadIndex, slotIndex);
        printf(x3_xenoActorLightMsgMaxIndex, XAL_BLOCK_COUNT);
        return;
    }
    x3_xenoActorLightBank.slotLights[slotIndex].colors[2][0] = position[0];
    x3_xenoActorLightBank.slotLights[slotIndex].colors[2][1] = position[1];
    x3_xenoActorLightBank.slotLights[slotIndex].colors[2][2] = position[2];
    x3_xenoActorLightBank.slotRecords[slotIndex] = *newSlotRecord;
}

XenoActorLightBank x3_xenoActorLightBank;

/* Distance between the owner's position and a light record's position. */
float x3_slotLightDistance(const XenoActor *owner, const XenoActorLightRecord *record) {
    TiVector3 delta;
    TiVector3 displacement;

    displacement.x = record->position.x - owner->position.x;
    displacement.y = record->position.y - owner->position.y;
    displacement.z = record->position.z - owner->position.z;
    delta = displacement;
    return __builtin_sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
}

/* The light output of the nearest point light: a light block of which only the direction (directions[2]) and the
 * colour (colors[2]) are written. */
static XglLightSet sSlotLightOutput;

/* Writes the light output for one slot: a direction from the owner toward the record, and the colour of the slot scaled
 * by a linear falloff over the record radius (the w of its position). The output block is the fixed sSlotLightOutput.
 */
XglLightSet *x3_slotLightOutputCompute(const XenoActor *owner, const XglLightSet *slot,
                                       const XenoActorLightRecord *record) {
    DoublewordAlignedVector4 delta;
    DoublewordAlignedVector4 displacement;
    XglLightSet *output;
    float length;
    float dx;
    float dy;
    float dz;
    float weight;

    dx = record->position.x - owner->position.x;
    dy = record->position.y - owner->position.y;
    dz = record->position.z - owner->position.z;
    displacement.x = dx;
    displacement.y = dy;
    displacement.z = dz;
    displacement.w = 1.0f;
    delta = displacement;
    length = __builtin_sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    weight = 1.0f - zgs_console_div(length, record->position.w);
    output = &sSlotLightOutput;
    /* The first 0x120 bytes (18 quadwords) of the output are zeroed. */
    memset(output, 0, 0x120);
    output->colors[2][0] = slot->colors[2][0] * weight;
    output->colors[2][1] = slot->colors[2][1] * weight;
    output->colors[2][2] = slot->colors[2][2] * weight;
    if (length == 0.0f) {
        length = 1.0e-5f;
    }
    length = 1.0f / length;
    output->directions[2][0] = delta.x * length;
    output->directions[2][1] = delta.y * length;
    output->directions[2][2] = delta.z * length;
    return output;
}

/* Finds the nearest enabled point light of the bank inside its radius and returns its output from the slot table, or 0
 * when none qualifies. */
XglLightSet *x3_slotLightFindNearest(const XenoActor *owner) {
    int bestIndex;
    float bestDistance;
    float distance;
    unsigned int i;

    bestIndex = -1;
    bestDistance = 999999.0f;
    for (i = 0; i < XAL_BLOCK_COUNT; i++) {
        if (!(x3_xenoActorLightBank.slotRecords[i].flags & 1)) {
            continue;
        }
        if (x3_xenoActorLightBank.slotRecords[i].position.w == 0.0f) {
            continue;
        }
        distance = x3_slotLightDistance(owner, &x3_xenoActorLightBank.slotRecords[i]);
        if (x3_xenoActorLightBank.slotRecords[i].position.w < distance) {
            continue;
        }
        if (!(distance < bestDistance)) {
            continue;
        }
        bestDistance = distance;
        bestIndex = i;
    }
    if (bestIndex == -1) {
        return 0;
    }
    return x3_slotLightOutputCompute(owner, &x3_xenoActorLightBank.slotLights[bestIndex],
                                     &x3_xenoActorLightBank.slotRecords[bestIndex]);
}
