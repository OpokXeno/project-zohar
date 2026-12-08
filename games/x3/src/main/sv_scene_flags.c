#include "common.h"
#include "shared.h"

void x3_LOG(const void *data, const char *format, ...);
void x3_svSceneFlagsSet(unsigned int mask);
void x3_svSceneFlagsClear(unsigned int mask);

/* Scene flag word of the sv layer: mask 0x1 draws the effect records in depth order in the 2D scene pass, mask 0x2
   shows the lines and points that carry the hidden flag. The drawing code of sv_get_image_item.c tests it. */
extern u32 x3_svSceneFlags;

/* The light set (XglLightSet, xgl_2.h) as lightSetLogDump walks it: runs of 7, 8, 3, 3 and 3 vectors
 * that cross XglLightSet's field boundaries (the directions run includes viewDirection, the colours
 * run the two ambient colours, the shadow run forward and reserved). The field names are the log labels of the
 * runs, not the fields of XglLightSet they start in. */
typedef struct LightSet {
    Vector4 dirRun[7];        /* +0x000, log label "sDir" */
    Vector4 colorRun[8];      /* +0x070, "sCol" */
    Vector4 shadowRun[3];     /* +0x0F0, "sSha" */
    Vector4 pointPosRun[3];   /* +0x120, "sPntP" */
    Vector4 pointColorRun[3]; /* +0x150, "sPntC" */
} LightSet;

/* "sDir", "sCol", "sSha", "sPntP", "sPntC" */

/* Sets the scene flag bits in mask. */
void x3_svSceneFlagsSet(u32 mask) {
    x3_svSceneFlags |= mask;
}

/* Clears the scene flag bits in mask. */
void x3_svSceneFlagsClear(u32 mask) {
    x3_svSceneFlags &= ~mask;
}

/* Flips the scene flag bits in mask. */
void x3_svSceneFlagsToggle(u32 mask) {
    x3_svSceneFlags ^= mask;
}

/* Logs every vector of the light set with its label and index (LOG does nothing in this build). */
void x3_lightSetLogDump(LightSet *lights) {
    int i;

    for (i = 0; i < 7; i++) {
        x3_LOG(&lights->dirRun[i], "sDir", i);
    }
    for (i = 0; i < 8; i++) {
        x3_LOG(&lights->colorRun[i], "sCol", i);
    }
    for (i = 0; i < 3; i++) {
        x3_LOG(&lights->shadowRun[i], "sSha", i);
    }
    for (i = 0; i < 3; i++) {
        x3_LOG(&lights->pointPosRun[i], "sPntP", i);
    }
    for (i = 0; i < 3; i++) {
        x3_LOG(&lights->pointColorRun[i], "sPntC", i);
    }
}

u32 x3_svSceneFlags = 0;
int x3_svEffectSceneFlag = 0;
