#include <math.h>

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
    /* The length of the direction in the xz plane: sqrt(x * x + z * z). */
    horizontalLength = sqrtf(direction->x * direction->x + direction->z * direction->z);
    /* The angles start as (0, 0, 0, 1), stored before the angles are computed as the original does. */
    angles->x = 0.0f;
    angles->y = 0.0f;
    angles->z = 0.0f;
    angles->w = 1.0f;
    pitch = x2_srsAtan2(negatedY, horizontalLength);
    angles->x = pitch;
    yaw = x2_srsAtan2(direction->x, direction->z);
    angles->y = yaw;
}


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
extern const char x2_lightLogDirectionLabel[8];
extern const char x2_lightLogColorLabel[8];
extern const char x2_lightLogShadowLabel[8];
extern const char x2_lightLogPointPositionLabel[8];
extern const char x2_lightLogPointColorLabel[8];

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
