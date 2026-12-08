/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_OV04_EDGE_BUFFER_H
#define INCLUDE_OV04_EDGE_BUFFER_H

#include "main/sv_get_image_item.h"
#include "main/xenoActor.h"

/* Integer stores used by the initializer to clear float components. */
typedef struct EdgeVectorBits {
    int x;
    int y;
    int z;
    int w;
} EdgeVectorBits;

/* A light set (0x180 bytes); ScreenModeControl.edgeBuffers has three: the current one, its target and the actors'.
   The actor code passes the first to nmlModelSetLight as an XglLightSet. The third
   stores segment starts in vectors 0..2 and ends in 7..9, over light.colors.
   actorTableUpdate copies the third record into each moving actor's model as its light set (actorLight). */
typedef union HakoxLightSet {
    XglLightSet light;
    XenoLight actorLight; /* the third record: the light set copied into each moving actor's model */
    Vector4 vertices[24];
    /* SDK vectors: traversal includes viewDirection after directions[0..5]. */
    XglFVector lightVectors[24];
    /* Named integer view preserves the initializer's word stores. */
    struct {
        EdgeVectorBits directions[6]; /* 0x000 */
        EdgeVectorBits viewDirection; /* 0x060 */
        u8 unmodeled_070[0x80];
        EdgeVectorBits shadows[3];        /* 0x0F0 */
        EdgeVectorBits pointPositions[3]; /* 0x120 */
        EdgeVectorBits pointColors[3];    /* 0x150 */
    } clearBits;
} HakoxLightSet;

#endif
