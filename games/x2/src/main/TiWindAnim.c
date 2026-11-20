#include "common.h"
#include "shared.h"
#include "main/assert_fail.h"
#include "main/TiWindBase.h"
#include "main/TiGlobalColl.h"
#include "main/xgl_cur_mul.h"
#include "main/xgl_cur_matrix.h"
#include "main/TiXacAnimCurve.h"

extern const char x2_tiWindAnimHeaderAssertText[];
extern const char x2_tiWindAnimSourceFile[];
extern const DoublewordAlignedVector4 x2_tiWindAnimDefaultDirVector;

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

void x2_tiWindAnimApplyDir(u32 index, u8 *pHeader, f32 time) {
    DoublewordAlignedVector4 dir = x2_tiWindAnimDefaultDirVector;
    f32 values[WIND_ANIM_FIELD_COUNT];

    if (pHeader == 0) {
        x2_assertFailed(x2_tiWindAnimHeaderAssertText, x2_tiWindAnimSourceFile, 15);
    }
    x2_xacReadWindDirCurves(values, &pHeader, time);
    if (values[WIND_ANIM_ENABLED] == 0.0f) {
        x2_tiWindDirSetEnabled(index, 0);
        return;
    }
    x2_tiWindDirSetEnabled(index, 1);
    x2_tiWindDirSetPosition(index, &values[WIND_ANIM_POSITION]);
    x2_xglCurSetRotateZ(values[WIND_ANIM_ROTATE_Z]);
    x2_xglCurMulRotateY(values[WIND_ANIM_ROTATE_Y]);
    x2_xglCurMulRotateX(values[WIND_ANIM_ROTATE_X]);
    x2_xglCurApplyVector(&dir, &dir);
    x2_tiWindDirSetDirection(index, dir.x, dir.y, dir.z);
    x2_tiWindDirSetSpeed(index, values[WIND_ANIM_SPEED]);
    x2_tiWindDirSetRange(index, values[WIND_ANIM_UPPER], values[WIND_ANIM_LOWER]);
    if (values[WIND_ANIM_GLOBAL] != 0.0f) {
        x2_tiWindDirSetRadius(index, 0.0f, WIND_RADIUS_GLOBAL);
    } else {
        x2_tiWindDirSetRadius(index, values[WIND_ANIM_RADIUS], WIND_RADIUS_FALLOFF);
    }
}

void x2_tiWindAnimApplyPoint(u32 index, u8 *pHeader, f32 time) {
    f32 values[WIND_ANIM_FIELD_COUNT];

    if (pHeader == 0) {
        x2_assertFailed(x2_tiWindAnimHeaderAssertText, x2_tiWindAnimSourceFile, 49);
    }
    x2_xacReadWindPointCurves(values, &pHeader, time);
    if (values[WIND_ANIM_ENABLED] == 0.0f) {
        x2_tiWindPointSetEnabled(index, 0);
        return;
    }
    x2_tiWindPointSetEnabled(index, 1);
    x2_tiWindPointSetPosition(index, &values[WIND_ANIM_POSITION]);
    x2_tiWindPointSetSpeed(index, values[WIND_ANIM_SPEED]);
    x2_tiWindPointSetRange(index, values[WIND_ANIM_UPPER], values[WIND_ANIM_LOWER]);
    if (values[WIND_ANIM_GLOBAL] != 0.0f) {
        x2_tiWindPointSetRadius(index, 0.0f, WIND_RADIUS_GLOBAL);
    } else {
        x2_tiWindPointSetRadius(index, values[WIND_ANIM_RADIUS], WIND_RADIUS_FALLOFF);
    }
}

/* The offsets are bytes from the handle, so the entries are reached through a byte base. */
void x2_tiWindAnimUpdate(f32 time) {
    TiGlobalCollSet *set;
    int index;

    set = x2_tiGlobalCollGetHandle();
    if (set != 0) {
        for (index = 0; index < WIND_ANIM_SLOT_COUNT; index++) {
            x2_tiWindAnimApplyDir(index, (u8 *)set + set->windDirOffsets[index], time);
        }
        for (index = 0; index < WIND_ANIM_SLOT_COUNT; index++) {
            x2_tiWindAnimApplyPoint(index, (u8 *)set + set->windPointOffsets[index], time);
        }
    }
}

const DoublewordAlignedVector4 x2_tiWindAnimDefaultDirVector = {0.0f, 0.0f, 1.0f, 1.0f};
const char x2_tiWindAnimHeaderAssertText[8] = "pHeader";
const char x2_tiWindAnimSourceFile[24] = "../TiWindAnim.euc.c";
