/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_XGL_LIGHT_H
#define INCLUDE_MAIN_XGL_LIGHT_H

float x3_I2F(int integer);

float x3_xglSin(float angle);

float x3_xglCos(float angle);

void x3_xglFRandSeed(float seed);

/* Types owned by main/tu031 and shared with other TUs (unified 2026-11-20 from the TU-local copies; offsets measured
 * with the compiler). */

#include "shared.h"

/* Light key as this TU reads it: offsets 0x00-0x48 read here, 0x44 is not read. */
typedef struct XglLightKey {
    DoublewordAlignedVector4 position; /* +0x00 */
    Vector4 rotation;                  /* +0x10: x, y, z angles */
    Vector4 extent;                    /* +0x20 */
    Vector4 color;                     /* +0x30 */
    float coneAngle;                   /* +0x40 */
    float penumbra;                    /* +0x44: read through fabs by the cone light test */
    float intensity;                   /* +0x48 */
} XglLightKey;

struct XglLightSet;
/* Sets the light set lightSet to the defaults through xglLightSetDefaults. The original passed the caller's argument on
 * without naming it. */
void x3_xglLightPrepare(struct XglLightSet *lightSet);

#endif
