#ifndef INCLUDE_MAIN_XGL_LIGHT_H
#define INCLUDE_MAIN_XGL_LIGHT_H

#include "shared.h"

/* Functions of src/main/xgl_light.c that other files call. */

/* A vector kept as a plain float[4] (like sceVu0FVECTOR); its w is element 3. Vector4 here changes the
 * address arithmetic of the w stores, so the casts to Vector4 * at the calls stay. */
typedef float XglFVector[4];

/* Light set built by xglLightPackBuildLightSet, cleared with xglLightSetClear (0x18 quadwords). The labels
 * lightSetLogDump prints are the original's field names: seven sDir (directions and viewDirection), eight sCol
 * (colors and the two ambient colours), three sSha (shadows), three sPntP and three sPntC. */
typedef struct XglLightSet {
    XglFVector directions[6];  /* 0x000: sDir 0-5 */
    Vector4 viewDirection;     /* 0x060: sDir 6 */
    XglFVector colors[6];      /* 0x070: sCol 0-5 */
    Vector4 ambientColor;      /* 0x0D0: sCol 6 */
    Vector4 ambientColorLower; /* 0x0E0: sCol 7 */
    /* 0x0F0: sSha 0-2. One array (was forward + reserved[2]): ov01 sb_natives_unit.c batSetLight
     * indexes it with kind - 5;
     * xglLightPackBuildLightSet builds shadows[0] from light keys 10 and 11. */
    Vector4 shadows[3];
    XglFVector pointPositions[3]; /* 0x120: sPntP */
    XglFVector pointColors[3];    /* 0x150: sPntC */
} XglLightSet;

/* The copies of the light set sef_light_set.c keeps are 16-byte aligned (their copies use ld/sd without an
 * alignment test). */
typedef XglLightSet AlignedXglLightSet __attribute__((aligned(16)));
void x2_xglLightPackCacheInvalidate(void);
void *x2_xglLightPackCacheGet(void);
void x2_xglStudioLightReset(void *light);
void x2_xglLightSetDefault(XglLightSet *lightSet);
void x2_xglLightSetClear(XglLightSet *lightSet);
void x2_xglLightPackTableInit(void);
void x2_xglLightPackTableClear(void);
void x2_xglLightPackEvaluateAll(float time);
void x2_xglLightPackBuildByName(XglLightSet *light, const char *packName, Vector4 *receiver);
void x2_xglLightPackDebugDrawAll(void);

/* PORT, for the debug tools: one light of a registered light pack with the values of its key as the pack's
 * curves last wrote them. The type is the entry's type word (1 ambient, 2 axis, 3 point, 4 and 5 box, 6 spot,
 * 8 and 10 directional, 11 marker, 24 cone, and the variants the debug drawer lists); the extent is the radii
 * of a point, the slopes of a spot or the half sizes of a box by type. */
typedef struct XglLightPackView {
    const char *pack;
    int type;
    float position[3];
    float rotation[3];
    float extent[3];
    float color[3];
    float coneAngle;
    float intensity;
} XglLightPackView;
/* The number of lights of the pack in the table slot (0 to 15), or -1 for a slot without a pack. */
int x2_xglLightPackDebugCount(int slot);
/* Writes the light at index of the pack in slot; returns 0 when there is none. */
int x2_xglLightPackDebugGet(int slot, int index, XglLightPackView *out);

#endif /* INCLUDE_MAIN_XGL_LIGHT_H */
