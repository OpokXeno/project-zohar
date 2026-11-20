#include "common.h"
#include "shared.h"
#include "main/sef.h"
#include "main/sef_print.h"
#include "main/sv_scene_flags.h"

/* Converts a direction into pitch (angles->x) and yaw (angles->y). */
void x2_vu0DirectionToAngles(Vector4 *angles, Vector4 *direction, int unusedArg2, int unusedArg3) {
    float negatedY;
    float horizontalLength;
    float pitch;
    float yaw;

    negatedY = -direction->y;
    __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(direction) : "memory");
    __asm__ __volatile__("vmul.xz vf1, vf1, vf1" : : : "memory");
    __asm__ __volatile__("vaddz.x vf1, vf1, vf1z" : : : "memory");
    __asm__ __volatile__("vsqrt Q, vf1x" : : : "memory");
    __asm__ __volatile__("sqc2 vf0, 0(%0)" : : "r"(angles) : "memory");
    __asm__ __volatile__("vwaitq" : : : "memory");
    __asm__ __volatile__("vaddq.x vf1, vf0, Q" : : : "memory");
    __asm__ __volatile__("qmfc2.ni $8, vf1\n\tmtc1 $8, %0" : "=f"(horizontalLength) : : "$8", "memory");
    pitch = x2_srsAtan2(negatedY, horizontalLength);
    angles->x = pitch;
    yaw = x2_srsAtan2(direction->x, direction->z);
    angles->y = yaw;
}

/* Scene flag word: a plain global, not part of the save image. sv_get_image_item.c tests bit 1 (mask 0x2). */
extern u32 x2_svSceneFlags;

u32 x2_svSceneFlagsTest(u32 mask) {
    return x2_svSceneFlags & mask;
}

void x2_svSceneFlagsSet(u32 mask) {
    x2_svSceneFlags |= mask;
}

void x2_svSceneFlagsClear(u32 mask) {
    x2_svSceneFlags &= ~mask;
}

void x2_svSceneFlagsToggle(u32 mask) {
    x2_svSceneFlags ^= mask;
}

/* The light set (XglLightSet, xgl_2.h) as lightSetLogDump walks it: runs of 7, 8, 3, 3 and 3 vectors
 * that cross XglLightSet's field boundaries (the directions run includes viewDirection, the colours
 * run the two ambient colours, the shadow run forward and reserved). */
typedef struct LightSet {
    Vector4 direction[7];     /* +0x000 */
    Vector4 color[8];         /* +0x070 */
    Vector4 shadow[3];        /* +0x0F0 */
    Vector4 pointPosition[3]; /* +0x120 */
    Vector4 pointColor[3];    /* +0x150 */
} LightSet;

/* "sDir", "sCol", "sSha", "sPntP", "sPntC" */
extern const char x2_lightLogDirectionLabel[];
extern const char x2_lightLogColorLabel[];
extern const char x2_lightLogShadowLabel[];
extern const char x2_lightLogPointPositionLabel[];
extern const char x2_lightLogPointColorLabel[];

/* Logs every vector of the light set with its label and index (LOG does nothing in this build). */
void x2_lightSetLogDump(LightSet *lights) {
    int i;

    for (i = 0; i < 7; i++) {
        x2_LOG(&lights->direction[i], x2_lightLogDirectionLabel, i);
    }
    for (i = 0; i < 8; i++) {
        x2_LOG(&lights->color[i], x2_lightLogColorLabel, i);
    }
    for (i = 0; i < 3; i++) {
        x2_LOG(&lights->shadow[i], x2_lightLogShadowLabel, i);
    }
    for (i = 0; i < 3; i++) {
        x2_LOG(&lights->pointPosition[i], x2_lightLogPointPositionLabel, i);
    }
    for (i = 0; i < 3; i++) {
        x2_LOG(&lights->pointColor[i], x2_lightLogPointColorLabel, i);
    }
}
