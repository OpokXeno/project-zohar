#include "common.h"
#include "main/sv_get_image_item.h"

#include "main/assert_fail.h"
#include "main/xgl_2.h"
#include "main/TiMotionSolver.h"
#include "main/TiDynamicsColl.h"
typedef unsigned char u8;

typedef int s32;

/* XST container tags read as one word: "XST ", "CLST" and "ELGT". */
#define XAL_TAG_XST 0x20545358
#define XAL_TAG_CLST 0x54534C43
#define XAL_TAG_ELGT 0x54474C45
/* Light blocks in the loader, and the size of a cluster head (its payload follows it). */
#define XAL_BLOCK_COUNT 33
#define XAL_CLUSTER_HEAD_SIZE 176
/* Loader and table layout: light blocks are XAL_BLOCK_SIZE apart (the first at XAL_BLOCK0_OFFSET in the loader),
   each slot record is XAL_SLOT_SIZE bytes, and the table of gXenoActorLightSlotSets holds the 33 slot light sets, the
   slot states and the fog pairs. */
#define XAL_BLOCK_SIZE 0x180
#define XAL_BLOCK0_OFFSET 0x190
#define XAL_SLOT_SIZE 0x20
#define XAL_TABLE_SLOT_OFFSET 0x31A0
#define XAL_TABLE_SHADOW_OFFSET 0x35E0
#define XAL_RECORD_OFFSET 0x3330
#define XAL_POSITION_TABLE_OFFSET 0x3340
#define XAL_STREAM_HEAD_SIZE 96
#define XAL_FIRST_CLUSTER_OFFSET 0x40

/* Header of an XST file: the tag "XST " read as one word (low byte first) and as bytes. */
typedef union XenoActorLightXstHeader {
    s32 tag;
    u8 tagBytes[4];
} XenoActorLightXstHeader;

/* Global state of the light actor loader at xenoActorLightLoader[0]. */
typedef struct XenoActorLightState {
    XenoActorLightXstHeader *xstHeader;       /* 0x00: header of the loaded XST file, 0 when none */
    XenoActorLightXstHeader *secondaryHeader; /* 0x04 */
    s32 flags; /* 0x08: light flags; bit 0 is set by many lights (second ambient, more than three directionals, any
                  point light) and only xenoActorLightApplyFlag reads it as the header-scan switch */
    s32 requestedCount; /* 0x0C */
} XenoActorLightState;

extern unsigned char x3_gXenoActorLightSlotSets[];
extern XenoActorLightState x3_xenoActorLightLoader[];
extern unsigned char x3_gXenoActorLightTable[];

typedef struct XenoActorLightSlot {
    s32 state;
    u8 unk_04[0x1C];
} XenoActorLightSlot;

extern XenoActorLightSlot x3_xenoActorLightSlotStates[];
void x3_xenoActorLightSetDefaults(void *block);
void x3_pxySetFieldMode(s32 mode);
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
    return x3_gXenoActorLightSlotSets;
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
    XenoActorLightSlotState *lightSlot;
    XenoActorLightFogRow *fogRow;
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

    light = (XglLightSet *)x3_gXenoActorLightSlotSets + lightIndex;
    lightSlot = (XenoActorLightSlotState *)(x3_gXenoActorLightSlotSets + XAL_TABLE_SLOT_OFFSET) + lightIndex;
    fogRow = (XenoActorLightFogRow *)(x3_gXenoActorLightSlotSets + XAL_TABLE_SHADOW_OFFSET) + lightIndex;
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
            x3_xenoActorLightLoader[0].flags |= 1;
        }
        x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
        x3_tiMotionReadAnimatedValues(ambient, &cursor, frame, 4);
        light->colors[6 + i][0] = ambient[0] * ambient[3];
        light->colors[6 + i][1] = ambient[1] * ambient[3];
        light->colors[6 + i][2] = ambient[2] * ambient[3];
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
                x3_xenoActorLightLoader[0].flags |= 1;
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
                x3_xenoActorLightLoader[0].flags |= 1;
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
                lightSlot->position.vector.w = shadow[3];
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
                lightSlot->position.vector.x = rotation[0];
                lightSlot->position.vector.y = rotation[1];
                lightSlot->position.vector.z = rotation[2];
                lightSlot->position.vector.w = 1.0f;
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

typedef struct XenoActorLightFile {
    XenoActorLightXstHeader tag;
    unsigned char unmodeled_04[0x90 - 0x04];
    s32 elementCount;
    s32 elementOffsets[33];
} XenoActorLightFile;

/* kept: the loader view and the bank view (XenoActorLightBank) cover the same bytes, but merging them renames the
   .L labels of xenoActorLightLoadPrimaryFrame (same code, other label numbers), so the view stays apart. */
typedef struct XenoActorLightBlockView {
    XenoActorLightState loader;
    XglLightSet light;
    unsigned char unmodeled_190[13072 - 0x190];
    XenoActorLightSlotState slot;
    unsigned char unmodeled_3330[14160 - 13072 - sizeof(XenoActorLightSlotState)];
    XenoActorLightFogRow fogRow;
} XenoActorLightBlockView;

#define XAL_VIEW ((XenoActorLightBlockView *)x3_xenoActorLightLoader)

/* Same reader as xenoActorLightLoadElement, for the primary XST file in place: writes the loader view (XAL_VIEW) at
 * frame. */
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
    XAL_VIEW->slot.flags = 0;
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
                    x3_xenoActorLightLoader[0].flags |= 1;
                }
                x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
                x3_tiMotionReadAnimatedValues(ambient, &cursor, frame, 4);
                XAL_VIEW->light.colors[6 + i][0] = ambient[0] * ambient[3];
                XAL_VIEW->light.colors[6 + i][1] = ambient[1] * ambient[3];
                XAL_VIEW->light.colors[6 + i][2] = ambient[2] * ambient[3];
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
                x3_xenoActorLightLoader[0].flags |= 1;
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
            x3_xglCurApplyVector((Vector4 *)XAL_VIEW->light.directions[i], &axis);
            x3_tiMotionReadAnimatedValues(directional, &cursor, frame, 4);
            XAL_VIEW->light.colors[i][0] = directional[0] * directional[3];
            XAL_VIEW->light.colors[i][1] = directional[1] * directional[3];
            XAL_VIEW->light.colors[i][2] = directional[2] * directional[3];
        }
    }
    if (elementRecord->pointCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->pointOffset);
        i = 0;
        if (i < elementRecord->pointCount) {
            /* kept: the for(;;) with the break test keeps the emitted loop shape. */
            for (;;) {
                x3_xenoActorLightLoader[0].flags |= 1;
                x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
                x3_tiMotionReadAnimatedValues(point, &cursor, frame, 4);
                XAL_VIEW->slot.flags |= 1;
                XAL_VIEW->light.pointPositions[i][0] = rotation[0];
                XAL_VIEW->light.pointPositions[i][1] = rotation[1];
                XAL_VIEW->light.pointPositions[i][2] = rotation[2];
                XAL_VIEW->light.pointPositions[i][3] = 1.0f;
                XAL_VIEW->light.pointColors[i][0] = point[0] * 128.0f * point[3];
                XAL_VIEW->light.pointColors[i][1] = point[1] * 128.0f * point[3];
                XAL_VIEW->light.pointColors[i][2] = point[2] * 128.0f * point[3];
                XAL_VIEW->light.pointColors[i][3] = 128.0f;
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
                x3_xglCurApplyVector(&XAL_VIEW->light.shadows[i], &scratchVector);
                x3_tiMotionReadAnimatedValues(shadow, &cursor, frame, 4);
                XAL_VIEW->slot.position.vector.w = shadow[3];
            }
        }
    }
    if (elementRecord->spotCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->spotOffset);
        for (i = 0; i < elementRecord->spotCount; i++) {
            if (i < 3) {
                x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
                x3_tiMotionReadAnimatedValues(spot, &cursor, frame, 4);
                XAL_VIEW->slot.flags |= 2;
                XAL_VIEW->slot.position.vector.x = rotation[0];
                XAL_VIEW->slot.position.vector.y = rotation[1];
                XAL_VIEW->slot.position.vector.z = rotation[2];
                XAL_VIEW->slot.position.vector.w = 1.0f;
            }
        }
    }
    if (elementRecord->fogCount != 0) {
        cursor = xenoActorLightAdd(file, elementRecord->fogOffset);
        for (i = 0; i < elementRecord->fogCount; i++) {
            x3_tiMotionReadAnimatedValues(rotation, &cursor, frame, 9);
            x3_tiMotionReadAnimatedValues(fog, &cursor, frame, 7);
            XAL_VIEW->slot.flags |= 4;
            XAL_VIEW->fogRow.value[0] = fog[3];
            XAL_VIEW->fogRow.value[1] = fog[5];
            XAL_VIEW->fogRow.value[2] = fog[4];
            XAL_VIEW->fogRow.value[3] = fog[6];
            XAL_VIEW->fogRow.value[4] = fog[0] * 255.0f;
            XAL_VIEW->fogRow.value[5] = fog[1] * 255.0f;
            XAL_VIEW->fogRow.value[6] = fog[2] * 255.0f;
            XAL_VIEW->fogRow.value[7] = 1.0f;
        }
    }
}

/* Clears the loader flags word. */
void x3_xenoActorLightFlagsClear(void) {
    x3_xenoActorLightLoader[0].flags = 0;
}

/* Clears the loader headers and flags, then the light blocks: one at +0x10, then one per 0x180 bytes from +0x190. */
void x3_xenoActorLightStateInit(void) {
    s32 actorBlockIndex;

    x3_xenoActorLightLoader[0].xstHeader = 0;
    x3_xenoActorLightLoader[0].secondaryHeader = 0;
    x3_xenoActorLightLoader[0].flags = 0;
    x3_xenoActorLightSetDefaults(&XAL_VIEW->light);
    for (actorBlockIndex = 0; actorBlockIndex < XAL_BLOCK_COUNT; actorBlockIndex++) {
        x3_xenoActorLightSetDefaults((u8 *)x3_xenoActorLightLoader + XAL_BLOCK0_OFFSET + actorBlockIndex * XAL_BLOCK_SIZE);
    }
}

/* Makes xstHeader the primary XST header; warns when its tag is not "XST ". */
void x3_xenoActorLightSetPrimaryHeader(XenoActorLightXstHeader *xstHeader) {
    if (xstHeader->tag != XAL_TAG_XST) {
        printf("*** not xst file! %c%c%c%c ***\n", xstHeader->tagBytes[0], xstHeader->tagBytes[1],
               xstHeader->tagBytes[2], xstHeader->tagBytes[3]);
    }
    x3_xenoActorLightLoader[0].xstHeader = xstHeader;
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

/* Stores the requested frame count of the loader, clamped to zero from below. */
void x3_xenoActorLightSetCounter(s32 requestedCount) {
    s32 clamped;

    clamped = requestedCount;
    if (requestedCount < 0) {
        clamped = 0;
    }
    x3_xenoActorLightLoader[0].requestedCount = clamped;
}

typedef struct XenoActorLightEntry {
    unsigned char unmodeled_00[0x2C];
    s32 value; /* +0x2C */
} XenoActorLightEntry;

typedef struct XenoActorLightTable {
    unsigned char unmodeled_00[0x5C];
    s32 dataOffset; /* +0x5C: 0 when the table has no clusterEntry */
} XenoActorLightTable;

typedef struct XenoActorLightHostView {
    unsigned char unmodeled_000[0x90];
    union {
        s32 word;
        u8 bytes[4];
    } flags; /* +0x90 */
    unsigned char unmodeled_094[0x140 - 0x94];
    XglLightSet light;                     /* +0x140 */
    DoublewordAlignedVector4 fogDistances; /* +0x2C0 */
    DoublewordAlignedVector4 fogColour;    /* +0x2D0 */
    unsigned char unmodeled_2E0[0x504 - 0x2E0];
    s32 modelPack; /* +0x504: rsrc[0], the model pack; 0 when the actor has no model */
    unsigned char unmodeled_508[0x53C - 0x508];
    XenoActorLightTable *table; /* +0x53C */
    unsigned char unmodeled_540[0x640 - 0x540];
    XenoActorLightEntry *fallback; /* +0x640 */
    s32 fallbackKey;               /* +0x644: a word of the motion package */
} XenoActorLightHostView;

/* Returns the light block index of the host: from its table entry when it has one, else from its fallback entry, else
 * -1. */
s32 x3_xenoActorLightLookupIndex(XenoActorLightHostView *host) {
    XenoActorLightTable *lightTable = host->table;

    if (lightTable != 0) {
        s32 offset = lightTable->dataOffset;

        if (offset != 0) {
            return ((XenoActorLightEntry *)((u8 *)lightTable + offset))->value;
        }
        return -1;
    }
    if (host->fallback == 0) {
        return -1;
    }
    return host->fallback->value;
}

/* Returns gXenoActorLightTable, the 240-byte light table that XenoActorEvent.c passes to xglLightPrepare and
 * pxyModelRenderStateLoadLight. */
u8 *x3_xenoActorLightTableGet(void) {
    return x3_gXenoActorLightTable;
}

/* Returns 1 when the loader holds a primary XST header, else 0. */
s32 x3_xenoActorLightHasHeader(void) {
    return x3_xenoActorLightLoader[0].xstHeader != 0;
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

    catalog = (XenoActorLightCatalog *)x3_xenoActorLightLoader[0].xstHeader;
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
        requested = (u32)x3_xenoActorLightLoader[0].requestedCount;
        if (requested >= (u32)clusterEntry->startFrame && requested <= (u32)clusterEntry->endFrame) {
            relative = requested - (u32)clusterEntry->startFrame;
            file = (XenoActorLightFile *)((u8 *)x3_xenoActorLightLoader[0].xstHeader + clusterEntry->dataOffset);
            if (file->tag.tag != XAL_TAG_ELGT) {
                printf(x3_xenoActorLightMsgElementTag, file->tag.tagBytes[0], file->tag.tagBytes[1], file->tag.tagBytes[2],
                       file->tag.tagBytes[3]);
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
    } while (catalogIndex < (u32)((XenoActorLightCatalog *)x3_xenoActorLightLoader[0].xstHeader)->clusterCount);
}

void x3_xglVectorNormal(Vector4 *destination, Vector4 *source);

typedef struct XenoActorLightSlotRecord {
    s32 flags; /* bit 1: shadow direction, bit 2: ambient colours */
    unsigned char unmodeled_04[0xC];
    AlignedVector4 position; /* +0x10 */
} XenoActorLightSlotRecord;

typedef struct XenoActorLightFogPair {
    DoublewordAlignedVector4 upper;
    DoublewordAlignedVector4 lower;
} XenoActorLightFogPair;

typedef struct XenoActorLightBank {
    unsigned char unmodeled_00[0x10];
    XglLightSet globalLight;
    XglLightSet slotLights[33];
    XenoActorLightSlotRecord defaultSlotRecord;
    XenoActorLightSlotRecord slotRecords[33];
    XenoActorLightFogPair defaultFog;
    XenoActorLightFogPair ambient[33];
} XenoActorLightBank;

typedef struct XenoActorLightBytes {
    u8 bytes[0x180];
} XenoActorLightBytes;

/* The loader memory viewed as the light bank (XenoActorLightBank layout). */
static inline XenoActorLightBank *xenoActorLightBankGet(void) {
    return (XenoActorLightBank *)x3_xenoActorLightLoader;
}

/* Binds the light of one actor to its bank entry (the block chosen by xenoActorLightLookupIndex) and sets the shadow
 * direction from position. */
void x3_xenoActorLightBindActor(XenoActorLightHostView *actor, const Vector4 *position) {
    s32 lightIndex;
    s32 lightBlockOffset;

    if (actor == 0) {
        x3_assertFailed(x3_xenoActorLightAssertActor, x3_xenoActorLightSourceFile, 750);
    }
    if (actor->modelPack == 0) {
        return;
    }
    if ((actor->flags.word & 0x10) == 0) {
        return;
    }
    actor->flags.word |= 8;
    if (xenoActorLightBankGet()->defaultSlotRecord.flags & 4) {
        actor->flags.word |= 1;
        actor->fogDistances = xenoActorLightBankGet()->defaultFog.upper;
        actor->fogColour = xenoActorLightBankGet()->defaultFog.lower;
    }
    if (actor->table != 0 || actor->fallback != 0 || actor->fallbackKey != 0) {
        lightIndex = x3_xenoActorLightLookupIndex(actor);
        if (lightIndex >= 0) {
            lightBlockOffset = lightIndex * XAL_BLOCK_SIZE + XAL_BLOCK0_OFFSET;
            /* kept: the 0x180-byte block copy as bytes; an XglLightSet struct copy compiles to other code. */
            *(XenoActorLightBytes *)&actor->light =
                *(XenoActorLightBytes *)((u8 *)xenoActorLightBankGet() + lightBlockOffset);
            if (xenoActorLightBankGet()->slotRecords[lightIndex].flags & 2) {
                /* XAL_POSITION_TABLE_OFFSET: position of slot record 0 (the records are XAL_SLOT_SIZE apart, see
                 * XenoActorLightBank). */
                u8 *positionTable = (u8 *)xenoActorLightBankGet() + XAL_POSITION_TABLE_OFFSET;

                __asm__ __volatile__("lqc2 vf3,0(%1)\n\tlqc2 vf2,0(%2)\n\tvsub.xyz vf2,vf2,vf3\n\tsqc2 vf2,0(%3)"
                                     : "=m"(actor->light.shadows[0])
                                     : "r"(position),
                                       "r"((AlignedVector4 *)(positionTable + lightIndex * XAL_SLOT_SIZE)),
                                       "r"(&actor->light.shadows[0])
                                     : "memory");
                x3_xglVectorNormal(&actor->light.shadows[0], &actor->light.shadows[0]);
                actor->light.shadows[0].w = 1.0f;
            }
            if (xenoActorLightBankGet()->slotRecords[lightIndex].flags & 4) {
                actor->flags.word |= 1;
                actor->fogDistances = xenoActorLightBankGet()->ambient[lightIndex].upper;
                actor->fogColour = xenoActorLightBankGet()->ambient[lightIndex].lower;
            }
        } else {
            actor->light = xenoActorLightBankGet()->globalLight;
            if (xenoActorLightBankGet()->defaultSlotRecord.flags & 2) {
                __asm__ __volatile__("lqc2 vf3,0(%1)\n\tlqc2 vf2,0(%3)\n\tvsub.xyz vf2,vf2,vf3\n\tsqc2 vf2,0(%2)"
                                     : "=m"(actor->light.shadows[0])
                                     : "r"(position), "r"(&actor->light.shadows[0]),
                                       "r"(&xenoActorLightBankGet()->defaultSlotRecord.position)
                                     : "memory");
                x3_xglVectorNormal(&actor->light.shadows[0], &actor->light.shadows[0]);
                actor->light.shadows[0].w = 1.0f;
            }
            if (xenoActorLightBankGet()->defaultSlotRecord.flags & 4) {
                actor->flags.word |= 1;
                actor->fogDistances = xenoActorLightBankGet()->defaultFog.upper;
                actor->fogColour = xenoActorLightBankGet()->defaultFog.lower;
            }
        }
    } else {
        actor->light = xenoActorLightBankGet()->globalLight;
    }
}

/* Turns the XST header scan on, unless bit 0 of the loader flags is set (no caller). */
void x3_xenoActorLightApplyFlag(void) {
    if (x3_xenoActorLightLoader[0].flags & 1) {
        x3_pxySetFieldMode(0);
    } else {
        x3_pxySetFieldMode(1);
    }
}

/* Returns 1 when bit 0 of the loader flags is set. */
s32 x3_xenoActorLightFlagIsSet(void) {
    if ((x3_xenoActorLightLoader[0].flags & 1) != 0) {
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
    x3_xenoActorLightLoader[0].secondaryHeader = xstHeader;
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

void x3_gifStateSetTimings(s32 a, s32 b, s32 c);
void x3_pxyEnableFlag400000(s32 enable);

/* The secondary XST header of the loader viewed as a file (0 when none is loaded). */
static inline XenoActorLightXstFile *xenoActorLightSecondaryFile(void) {
    return (XenoActorLightXstFile *)x3_xenoActorLightLoader[0].secondaryHeader;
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
            u32 frame = x3_xenoActorLightLoader[0].requestedCount;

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
    if (x3_xenoActorLightLoader[0].xstHeader != 0) {
        x3_xenoActorLightLoader[0].flags = 0;
        x3_xenoActorLightSetDefaults(&XAL_VIEW->light);
        x3_xenoActorLightLoadFrame();
        x3_xenoActorLightApplyFlag();
    }
}

/* Forgets the primary and secondary XST headers. */
void x3_xenoActorLightStateClear(void) {
    x3_xenoActorLightLoader[0].xstHeader = 0;
    x3_xenoActorLightLoader[0].secondaryHeader = 0;
}

/* Clears the state of one light slot. */
void x3_xenoActorLightSlotClear(s32 lightSlotIndex) {
    x3_xenoActorLightSlotStates[lightSlotIndex].state = 0;
}

typedef struct XenoActorLightSlotView {
    s32 state;
    u8 unk_04[0xC];
    s32 unk_10;
    s32 unk_14;
    s32 unk_18;
    s32 unk_1C;
} XenoActorLightSlotView;

/* Zeroes one light block: 18 quadwords, 0x120 bytes of its 0x180. */
static inline void xenoActorLightBlockClear(u8 *lightBlock) {
    __asm__ __volatile__("sq $0, 0(%0)\n"
                         "sq $0, 16(%0)\n"
                         "sq $0, 32(%0)\n"
                         "sq $0, 48(%0)\n"
                         "sq $0, 64(%0)\n"
                         "sq $0, 80(%0)\n"
                         "sq $0, 96(%0)\n"
                         "sq $0, 112(%0)\n"
                         "sq $0, 128(%0)\n"
                         "sq $0, 144(%0)\n"
                         "sq $0, 160(%0)\n"
                         "sq $0, 176(%0)\n"
                         "sq $0, 192(%0)\n"
                         "sq $0, 208(%0)\n"
                         "sq $0, 224(%0)\n"
                         "sq $0, 240(%0)\n"
                         "sq $0, 256(%0)\n"
                         "sq $0, 272(%0)\n"
                         :
                         : "r"(lightBlock)
                         : "memory");
}

/* Clears the loader header, the first light block and every light block with its slot record. */
void x3_xenoActorLightResetBlocks(void) {
    s32 i;
    u8 *loaderBase;
    u8 *block;
    XenoActorLightSlotView *slotRecordViews;

    loaderBase = (u8 *)x3_xenoActorLightLoader;
    x3_xenoActorLightLoader[0].xstHeader = 0;
    x3_xenoActorLightSetDefaults(loaderBase + 0x10);
    block = loaderBase + XAL_BLOCK0_OFFSET;
    slotRecordViews = (XenoActorLightSlotView *)(loaderBase + XAL_RECORD_OFFSET);
    for (i = 0; i < XAL_BLOCK_COUNT; i++) {
        xenoActorLightBlockClear(block);
        block += XAL_BLOCK_SIZE;
        slotRecordViews[i].state = 0;
        slotRecordViews[i].unk_10 = 0;
        slotRecordViews[i].unk_14 = 0;
        slotRecordViews[i].unk_18 = 0;
        slotRecordViews[i].unk_1C = 0;
    }
}

typedef struct XenoActorLightRecord {
    DoublewordAlignedVector4 unk_00;
    DoublewordAlignedVector4 unk_10;
} XenoActorLightRecord;

/* Address of the float at fieldOffset in the light block blockIndex (0x180 bytes each). */
static inline float *xenoActorLightBlockFloat(u8 *loaderBase, s32 blockIndex, s32 fieldOffset) {
    s32 floatByteOffset = blockIndex * 0x180 + fieldOffset;

    return (float *)(loaderBase + floatByteOffset);
}

/* Stores the position of light slot slotIndex and its record. */
void x3_xenoActorLightSetPointLight(s32 slotIndex, const float *position, const XenoActorLightRecord *newSlotRecord) {
    u8 *loaderBase;
    s32 recordAddress;

    if ((u32)slotIndex >= XAL_BLOCK_COUNT) {
        printf(x3_xenoActorLightMsgBadIndex, slotIndex);
        printf(x3_xenoActorLightMsgMaxIndex, XAL_BLOCK_COUNT);
        return;
    }
    loaderBase = (u8 *)x3_xenoActorLightLoader;
    recordAddress = slotIndex * XAL_SLOT_SIZE + XAL_RECORD_OFFSET;
    /* 0x220..0x228: the light position fields of the block at slotIndex (layout of XenoActorLightBank). */
    *xenoActorLightBlockFloat(loaderBase, slotIndex, 0x220) = position[0];
    *xenoActorLightBlockFloat(loaderBase, slotIndex, 0x224) = position[1];
    *xenoActorLightBlockFloat(loaderBase, slotIndex, 0x228) = position[2];
    *(XenoActorLightRecord *)(loaderBase + recordAddress) = *newSlotRecord;
}

XenoActorLightState x3_xenoActorLightLoader[1] = {0};

unsigned char x3_gXenoActorLightTable[240] = {0};

unsigned char x3_gXenoActorLightSetupTable[144] = {0};

unsigned char x3_gXenoActorLightSlotSets[12704] = {0};

XenoActorLightSlot x3_xenoActorLightSlotStates[67] = {0};

/* One 0x20-byte light record: flags at +0x00, the light position at +0x10 and its radius at +0x1C (the same record as
   the slot records of xenoActorLight.c, read here as a position plus a radius). */
typedef struct SlotLightRecord {
    int flags;
    unsigned char unmodeled_04[0xC];
    TiVector3 position; /* +0x10 */
    float radius;       /* +0x1C */
} SlotLightRecord;

typedef struct SlotLightOwner {
    unsigned char unmodeled_00[0x20];
    TiVector3 position;
} SlotLightOwner;

/* Distance between the owner's position and a light record's position. */
float x3_slotLightDistance(const SlotLightOwner *owner, const SlotLightRecord *record) {
    TiVector3 delta;
    TiVector3 displacement;

    displacement.x = record->position.x - owner->position.x;
    displacement.y = record->position.y - owner->position.y;
    displacement.z = record->position.z - owner->position.z;
    /* kept: the copy into delta decides the emitted order. */
    delta = displacement;
    return __builtin_sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
}

typedef struct SlotLightSlot {
    unsigned char unmodeled_00[0x90];
    TiVector3 vector;
    unsigned char unmodeled_9C[0xE4];
} SlotLightSlot;

typedef struct SlotLightOutput {
    unsigned char unmodeled_00[0x20];
    TiVector3 direction;
    unsigned char unmodeled_2C[0x64];
    TiVector3 scaled;
    unsigned char unmodeled_9C[0xE4];
} SlotLightOutput;

static SlotLightOutput sSlotLightOutput;

/* Zeroes the first 288 bytes (18 quadwords) of an output block with sq stores. */
static inline void SlotOutputClear(SlotLightOutput *output) {
    __asm__ __volatile__("sq $0, 0(%0)\n"
                         "sq $0, 16(%0)\n"
                         "sq $0, 32(%0)\n"
                         "sq $0, 48(%0)\n"
                         "sq $0, 64(%0)\n"
                         "sq $0, 80(%0)\n"
                         "sq $0, 96(%0)\n"
                         "sq $0, 112(%0)\n"
                         "sq $0, 128(%0)\n"
                         "sq $0, 144(%0)\n"
                         "sq $0, 160(%0)\n"
                         "sq $0, 176(%0)\n"
                         "sq $0, 192(%0)\n"
                         "sq $0, 208(%0)\n"
                         "sq $0, 224(%0)\n"
                         "sq $0, 240(%0)\n"
                         "sq $0, 256(%0)\n"
                         "sq $0, 272(%0)\n"
                         :
                         : "r"(output)
                         : "memory");
}

/* Writes the light output for one slot: a direction from the owner toward the record, and the slot vector scaled by a
   linear falloff over the record radius. The output block is the fixed sSlotLightOutput. */
SlotLightOutput *x3_slotLightOutputCompute(const SlotLightOwner *owner, const SlotLightSlot *slot,
                                        const SlotLightRecord *record) {
    DoublewordAlignedVector4 delta;
    DoublewordAlignedVector4 displacement;
    SlotLightOutput *output;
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
    /* kept: the copy into delta decides the emitted order. */
    delta = displacement;
    length = __builtin_sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    weight = 1.0f - length / record->radius;
    output = &sSlotLightOutput;
    SlotOutputClear(output);
    output->scaled.x = slot->vector.x * weight;
    output->scaled.y = slot->vector.y * weight;
    output->scaled.z = slot->vector.z * weight;
    if (length == 0.0f) {
        length = 1.0e-5f;
    }
    length = 1.0f / length;
    output->direction.x = delta.x * length;
    output->direction.y = delta.y * length;
    output->direction.z = delta.z * length;
    return output;
}

/* kept: the table of gXenoActorLightSlotSets (slots at 0, records at 0x31A0) and the loader view below (slots at 0x190,
   records at 0x3330) are two objects with different layouts; each keeps its own type. */
typedef struct SlotLightTables {
    SlotLightSlot slots[33];
    unsigned char unmodeled_3180[0x20];
    SlotLightRecord records[33];
} SlotLightTables;

typedef struct SlotLightLoaderTables {
    unsigned char unmodeled_0000[0x190];
    SlotLightSlot slots[33];
    unsigned char unmodeled_3310[0x20];
    SlotLightRecord records[33];
} SlotLightLoaderTables;

/* Finds the nearest enabled light record inside its radius and returns its output, or 0 when none qualifies. */
SlotLightOutput *x3_slotLightFindNearest(const SlotLightOwner *owner) {
    int bestIndex;
    float bestDistance;
    float distance;
    unsigned int i;

    bestIndex = -1;
    bestDistance = 999999.0f;
    for (i = 0; i < 33; i++) {
        if (!(((const SlotLightLoaderTables *)x3_xenoActorLightLoader)->records[i].flags & 1)) {
            continue;
        }
        if (((const SlotLightLoaderTables *)x3_xenoActorLightLoader)->records[i].radius == 0.0f) {
            continue;
        }
        distance = x3_slotLightDistance(owner, &((const SlotLightLoaderTables *)x3_xenoActorLightLoader)->records[i]);
        if (((const SlotLightLoaderTables *)x3_xenoActorLightLoader)->records[i].radius < distance) {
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
    return x3_slotLightOutputCompute(owner, &((SlotLightTables *)x3_gXenoActorLightSlotSets)->slots[bestIndex],
                                  &((SlotLightTables *)x3_gXenoActorLightSlotSets)->records[bestIndex]);
}

/* .bss, autobss: the uninitialized data of this file, in address order. */
static SlotLightOutput sSlotLightOutput;
