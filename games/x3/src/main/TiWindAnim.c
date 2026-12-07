#include "common.h"
#include "shared.h"

void x3_assertFailed(const char *message, const char *file, int line);
void x3_tiWindDirSetEnabled(u32 windSlot, int enabled);
void x3_tiWindDirSetDirection(u32 windSlot, float x, float y, float z);
void x3_tiWindDirSetPosition(u32 windSlot, const float *position);
void x3_tiWindDirSetSpeed(u32 windSlot, float speed);
void x3_tiWindDirSetRange(u32 windSlot, float phaseMin, float phaseMax);
void x3_tiWindDirSetRadius(u32 windSlot, float radius, int global);
void x3_tiWindPointSetEnabled(u32 windSlot, int enabled);
void x3_tiWindPointSetPosition(u32 windSlot, const float *position);
void x3_tiWindPointSetSpeed(u32 windSlot, float speed);
void x3_tiWindPointSetRange(u32 windSlot, float phaseMin, float phaseMax);
void x3_tiWindPointSetRadius(u32 windSlot, float radius, int global);

#include "main/TiGlobalColl.h"
#include "main/TiMotionSolver.h"

TiGlobalCollSet *x3_tiGlobalCollGetHandle(void);
void x3_xglCurMulRotateX(float angle);
void x3_xglCurMulRotateY(float angle);
void x3_xglCurApplyVector(Vector4 *destination, const Vector4 *vector);
void x3_xglCurSetRotateZ(f32 angle);
void x3_xacReadWindDirCurves(f32 *windFields, u8 **ppJointHeader, f32 curveParam);
void x3_xacReadWindPointCurves(f32 *windFields, u8 **ppJointHeader, f32 curveParam);
extern const char tiWindAnimHeaderAssertText[];
extern const char tiWindAnimSourceFile[];
extern const DoublewordAlignedVector4 tiWindAnimDefaultDirVector;

/* The 12 floats that xacReadWindDirCurves and xacReadWindPointCurves fill from a wind header. */
enum WindAnimField {
    WIND_ANIM_ENABLED = 0,
    WIND_ANIM_POSITION = 1, /* 1..3: x, y, z */
    WIND_ANIM_ROTATE_X = 4,
    WIND_ANIM_ROTATE_Y = 5,
    WIND_ANIM_ROTATE_Z = 6,
    WIND_ANIM_SPEED = 7,
    WIND_ANIM_UPPER = 8,
    WIND_ANIM_LOWER = 9,
    WIND_ANIM_GLOBAL = 10, /* nonzero: no falloff with distance */
    WIND_ANIM_RADIUS = 11,
    WIND_ANIM_FIELD_COUNT = 12
};

/* Directional and point slots per collision set. */
#define WIND_ANIM_SLOT_COUNT 4
/* The radius mode argument of tiWindDirSetRadius and tiWindPointSetRadius: nonzero is global (no falloff). */
#define WIND_RADIUS_GLOBAL 1
#define WIND_RADIUS_FALLOFF 0

void x3_tiWindAnimApplyDir(u32 windSlot, u8 *windHeader, f32 time);
void x3_tiWindAnimApplyPoint(u32 windSlot, u8 *windHeader, f32 time);
/* .rodata: the wind direction the wind curves start from. */
const DoublewordAlignedVector4 x3_gTiWindDefaultDirection = {0.0f, 0.0f, 1.0f, 1.0f};

/* Reads the directional wind curves of one header at time, then sets the slot's enable, position, direction (the header
   rotations applied to the unit Z vector), speed, range and radius. */
void x3_tiWindAnimApplyDir(u32 windSlot, u8 *windHeader, f32 time) {
    DoublewordAlignedVector4 windDirection = x3_gTiWindDefaultDirection;
    f32 windFields[WIND_ANIM_FIELD_COUNT];

    if (windHeader == 0) {
        x3_assertFailed("pHeader", "TiWindAnim.euc.c", 16);
    }
    x3_xacReadWindDirCurves(windFields, &windHeader, time);
    if (windFields[WIND_ANIM_ENABLED] == 0.0f) {
        x3_tiWindDirSetEnabled(windSlot, 0);
        return;
    }
    x3_tiWindDirSetEnabled(windSlot, 1);
    x3_tiWindDirSetPosition(windSlot, &windFields[WIND_ANIM_POSITION]);
    x3_xglCurSetRotateZ(windFields[WIND_ANIM_ROTATE_Z]);
    x3_xglCurMulRotateY(windFields[WIND_ANIM_ROTATE_Y]);
    x3_xglCurMulRotateX(windFields[WIND_ANIM_ROTATE_X]);
    x3_xglCurApplyVector(&windDirection, &windDirection);
    x3_tiWindDirSetDirection(windSlot, windDirection.x, windDirection.y, windDirection.z);
    x3_tiWindDirSetSpeed(windSlot, windFields[WIND_ANIM_SPEED]);
    x3_tiWindDirSetRange(windSlot, windFields[WIND_ANIM_UPPER], windFields[WIND_ANIM_LOWER]);
    if (windFields[WIND_ANIM_GLOBAL] != 0.0f) {
        x3_tiWindDirSetRadius(windSlot, 0.0f, WIND_RADIUS_GLOBAL);
    } else {
        x3_tiWindDirSetRadius(windSlot, windFields[WIND_ANIM_RADIUS], WIND_RADIUS_FALLOFF);
    }
}

/* Reads the point wind curves of one header at time, then sets the slot's enable, position, speed, range and radius. */
void x3_tiWindAnimApplyPoint(u32 windSlot, u8 *windHeader, f32 time) {
    f32 windFields[WIND_ANIM_FIELD_COUNT];

    if (windHeader == 0) {
        x3_assertFailed("pHeader", "TiWindAnim.euc.c", 50);
    }
    x3_xacReadWindPointCurves(windFields, &windHeader, time);
    if (windFields[WIND_ANIM_ENABLED] == 0.0f) {
        x3_tiWindPointSetEnabled(windSlot, 0);
        return;
    }
    x3_tiWindPointSetEnabled(windSlot, 1);
    x3_tiWindPointSetPosition(windSlot, &windFields[WIND_ANIM_POSITION]);
    x3_tiWindPointSetSpeed(windSlot, windFields[WIND_ANIM_SPEED]);
    x3_tiWindPointSetRange(windSlot, windFields[WIND_ANIM_UPPER], windFields[WIND_ANIM_LOWER]);
    if (windFields[WIND_ANIM_GLOBAL] != 0.0f) {
        x3_tiWindPointSetRadius(windSlot, 0.0f, WIND_RADIUS_GLOBAL);
    } else {
        x3_tiWindPointSetRadius(windSlot, windFields[WIND_ANIM_RADIUS], WIND_RADIUS_FALLOFF);
    }
}

/* Applies every directional and point wind slot of the global collision set. The offsets are bytes from the handle,
   so the entries are reached through a byte base. */
void x3_tiWindAnimUpdate(f32 time) {
    TiGlobalCollSet *collisionSet;
    int windSlot;

    collisionSet = x3_tiGlobalCollGetHandle();
    if (collisionSet != 0) {
        for (windSlot = 0; windSlot < WIND_ANIM_SLOT_COUNT; windSlot++) {
            x3_tiWindAnimApplyDir(windSlot, (u8 *)collisionSet + collisionSet->windDirOffsets[windSlot], time);
        }
        for (windSlot = 0; windSlot < WIND_ANIM_SLOT_COUNT; windSlot++) {
            x3_tiWindAnimApplyPoint(windSlot, (u8 *)collisionSet + collisionSet->windPointOffsets[windSlot], time);
        }
    }
}

/* .rodata: the unit vector the asm function tiWindDirReadAndApply reads. */
const AlignedVector4 x3_gTiWindUnitZVector = {0.0f, 0.0f, 1.0f, 1.0f};

/* Wind-curve layout read by tiMotionReadAnimatedValues (tu338): a point reads nine values, a direction reads twelve. */
enum WindCurveField {
    WIND_CURVE_ENABLED = 0,
    WIND_CURVE_SPEED = 1,
    WIND_CURVE_UPPER = 2,
    WIND_CURVE_LOWER = 3,
    WIND_CURVE_GLOBAL = 4,
    WIND_CURVE_RADIUS = 5,
    WIND_CURVE_POSITION = 6, /* 6..8: x, y, z */
    WIND_CURVE_ROTATE_X = 9,
    WIND_CURVE_ROTATE_Y = 10,
    WIND_CURVE_ROTATE_Z = 11,
    WIND_CURVE_POINT_COUNT = 9,
    WIND_CURVE_DIR_COUNT = 12
};

/* Leaf reader in main/tu338: fills count floats from the cursor at *ppCursor; the third argument is a word offset. */

/* Directional wind reader for entry kind WIND_ENTRY_DIR: reads the twelve curve values and sets the direction slot. */
void x3_tiWindDirReadAndApply(TiGlobalCollSet *collisionSet, int time, u32 windSlot, u8 *windHeader) {
    AlignedVector4 windDirection = x3_gTiWindUnitZVector;
    f32 windFields[WIND_CURVE_DIR_COUNT];

    x3_tiMotionReadAnimatedValues(windFields, &windHeader, time, WIND_CURVE_DIR_COUNT);
    if (windFields[WIND_CURVE_ENABLED] != 0.0f) {
        x3_tiWindDirSetEnabled(windSlot, 1);
    } else {
        x3_tiWindDirSetEnabled(windSlot, 0);
    }
    x3_tiWindDirSetPosition(windSlot, &windFields[WIND_CURVE_POSITION]);
    x3_xglCurSetRotateZ(windFields[WIND_CURVE_ROTATE_Z]);
    x3_xglCurMulRotateY(windFields[WIND_CURVE_ROTATE_Y]);
    x3_xglCurMulRotateX(windFields[WIND_CURVE_ROTATE_X]);
    x3_xglCurApplyVector(&windDirection, &windDirection);
    x3_tiWindDirSetDirection(windSlot, windDirection.x, windDirection.y, windDirection.z);
    x3_tiWindDirSetSpeed(windSlot, windFields[WIND_CURVE_SPEED]);
    x3_tiWindDirSetRange(windSlot, windFields[WIND_CURVE_UPPER], windFields[WIND_CURVE_LOWER]);
    if (windFields[WIND_CURVE_GLOBAL] != 0.0f) {
        x3_tiWindDirSetRadius(windSlot, 0.0f, WIND_RADIUS_GLOBAL);
    } else {
        x3_tiWindDirSetRadius(windSlot, windFields[WIND_CURVE_RADIUS], WIND_RADIUS_FALLOFF);
    }
}

/* Point wind reader for entry kind WIND_ENTRY_POINT: reads the nine curve values and sets the point slot. */
void x3_tiWindPointReadAndApply(TiGlobalCollSet *collisionSet, int time, u32 windSlot, u8 *windHeader) {
    f32 windFields[WIND_CURVE_POINT_COUNT];

    x3_tiMotionReadAnimatedValues(windFields, &windHeader, time, WIND_CURVE_POINT_COUNT);
    if (windFields[WIND_CURVE_ENABLED] == 0.0f) {
        x3_tiWindPointSetEnabled(windSlot, 0);
        return;
    }
    x3_tiWindPointSetEnabled(windSlot, 1);
    x3_tiWindPointSetPosition(windSlot, &windFields[WIND_CURVE_POSITION]);
    x3_tiWindPointSetSpeed(windSlot, windFields[WIND_CURVE_SPEED]);
    x3_tiWindPointSetRange(windSlot, windFields[WIND_CURVE_UPPER], windFields[WIND_CURVE_LOWER]);
    if (windFields[WIND_CURVE_GLOBAL] != 0.0f) {
        x3_tiWindPointSetRadius(windSlot, 0.0f, WIND_RADIUS_GLOBAL);
    } else {
        x3_tiWindPointSetRadius(windSlot, windFields[WIND_CURVE_RADIUS], WIND_RADIUS_FALLOFF);
    }
}

/* Entry table of a global collision set: the count at +0x0c, eight kind words at +0x10 and eight entry offsets at
 * +0x30. */
enum WindEntryKind { WIND_ENTRY_DIR = 51, WIND_ENTRY_POINT = 52 };

typedef struct TiWindSetEntries {
    u32 unk_00[3];
    u32 windEntryCount;
    u32 kinds[8];
    int windEntryOffsets[8];
} TiWindSetEntries;

void x3_tiWindDisableAll(void);

/* Disables every wind slot, then walks the set's entry table: kind WIND_ENTRY_DIR entries feed tiWindDirReadAndApply
   and WIND_ENTRY_POINT entries feed tiWindPointReadAndApply, stopping once four slots of either kind are filled. */
void x3_tiWindApplySetEntries(TiGlobalCollSet *collisionSet, int time) {
    TiWindSetEntries *windEntries;
    u32 windEntryIndex;
    int dirSlot;
    int pointSlot;

    x3_tiWindDisableAll();
    dirSlot = 0;
    pointSlot = 0;
    if (collisionSet != 0) {
        windEntries = (TiWindSetEntries *)collisionSet;
        for (windEntryIndex = 0; windEntryIndex < windEntries->windEntryCount; windEntryIndex++) {
            switch (windEntries->kinds[windEntryIndex]) {
            case WIND_ENTRY_DIR:
                x3_tiWindDirReadAndApply(collisionSet, time, dirSlot,
                                      (u8 *)collisionSet + windEntries->windEntryOffsets[windEntryIndex]);
                dirSlot++;
                break;
            case WIND_ENTRY_POINT:
                x3_tiWindPointReadAndApply(collisionSet, time, pointSlot,
                                        (u8 *)collisionSet + windEntries->windEntryOffsets[windEntryIndex]);
                pointSlot++;
                break;
            }
            if (dirSlot >= WIND_ANIM_SLOT_COUNT || pointSlot >= WIND_ANIM_SLOT_COUNT) {
                break;
            }
        }
    }
}
