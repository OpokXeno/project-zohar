/* header_harvest: hand-maintained (the projected rectangle draw of ov02/ksprite). */
#ifndef INCLUDE_OV02_KSPRITE_H
#define INCLUDE_OV02_KSPRITE_H

#include "shared.h"
#include "zohar/zr.h"

/* A textured rectangle in model space: the corners, the part of the picture it shows (origin plus offset and extent in
 * texels of a picture of texWidth by texHeight), the RGBA bytes that modulate it (128 leaves a texel as it is) and the
 * image of the picture. */
typedef struct SpriteRectPrim {
    float left;
    float top;
    float right;
    float bottom;
    s16 offsetX;
    s16 offsetY;
    s16 extentX;
    s16 extentY;
    u8 color[4];
    s32 texOriginX;
    s32 texOriginY;
    s32 texWidth;
    s32 texHeight;
    ZrImage *image;
} SpriteRectPrim;

/* Draws the rectangle through every enabled studio camera, transformed by matrix first (0 for none). */
void x3_spriteRectDraw(const SpriteRectPrim *prim, Matrix4 matrix);

#endif /* INCLUDE_OV02_KSPRITE_H */
