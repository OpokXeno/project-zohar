/* The face picture of the message windows: the quad strip that draws one face (the portrait that slides in at a corner
 * of the picture while someone talks).
 *
 * The original added one batch of 25 quadwords to the scratch queue for each face: the texture word of the face's
 * 256 by 256 picture at the font base block, nearest sampling, the normal blend, no depth write, and a strip of eight
 * vertices that cuts the 160 by 160 texel face into a 15 texel top band, a middle and a 15 texel bottom band so that
 * the vertical edges fade out (alpha 0 at the outer vertices, the face's own alpha at the inner ones). The port draws
 * the same strip through the 2D interface (x3_ui2d.h). The face stays in the 4:3 units of the original (its corner
 * offsets are 20 and 332 across and 10 and 278 down). */
#include "common.h"
#include "main/xgl_render.h"
#include "x3_ui2d.h"

void x3_xglPacketTextureTrans(void *textureSet);
void x3_facePictureQuadDraw(void *textureSet, s32 originX, s32 originY, f32 intensity, s32 sideParity, s32 colorMode);

/* The face picture is 160 by 160 texels, 256 wide in texture memory (buffer width 4). */
#define FACE_SIZE 160
#define FACE_BAND 15
#define FACE_BUFFER_WIDTH 4
#define FACE_PIXEL_FORMAT 0 /* 32-bit colour */
#define FACE_STRIP_VERTICES 8
/* The drawing origin of the original's vertices in sixteenths (the picture's left edge and top edge). */
#define FACE_ORIGIN_X 0x7000
#define FACE_ORIGIN_Y 0x7200
#define FACE_DEPTH 0xFFFFFF
#define FACE_ALPHA_SCALE 128.0f /* 128 is 1.0 */

/* Draws one face: textureSet is the face's texture set, (originX, originY) the top left corner of the picture in
 * pixels, intensity the fade (0 to 1), sideParity 0 for a face that looks right (drawn as stored) and 1 for the face
 * mirrored across, colorMode 0 for the normal colour and nonzero for the darkened one (half the colour). Does nothing
 * for an intensity of 0.01 or less. */
void x3_facePictureQuadDraw(void *textureSet, s32 originX, s32 originY, f32 intensity, s32 sideParity, s32 colorMode) {
    X3DrawVertex vertices[FACE_STRIP_VERTICES];
    u32 tint;
    u32 faceColor;
    s32 xLeft;
    s32 xRight;
    s32 uRight;
    s32 columnOffset[2];
    s32 rowTop[4];
    s32 rowV[4];
    s32 row;

    if (intensity <= 0.01f) {
        return;
    }
    if (textureSet == 0) {
        return;
    }
    x3_xglPacketTextureTrans(textureSet);

    /* The registers the batch wrote: the depth test always passes without writing depth, the normal blend, and the
     * 256 by 256 face picture at the font base block with nearest sampling and its alpha taking part. */
    x3_ui2d_test(0, 0, 0, 0, 0, 0, 1, 1);
    x3_ui2d_blend(0, 1, 0, 1, 0);
    x3_ui2d_depth_write(0);
    x3_ui2d_texture((unsigned int)x3_gRenderStateBlock.texture_base << 5, FACE_BUFFER_WIDTH, FACE_PIXEL_FORMAT, 0, 1,
                    0);
    x3_ui2d_filter(0);

    tint = (colorMode == 0) ? 0x808080U : 0x404040U;
    faceColor = tint | (zgs_console_to_uint(intensity * FACE_ALPHA_SCALE) << 24);

    /* A mirrored face runs the texels from 159 down to 0 across the strip. */
    if (sideParity == 0) {
        columnOffset[0] = 0;
        columnOffset[1] = FACE_SIZE;
        uRight = FACE_SIZE * 16;
    } else {
        columnOffset[0] = FACE_SIZE;
        columnOffset[1] = 0;
        uRight = FACE_SIZE * 16 - 16;
    }
    xLeft = ((columnOffset[0] + originX) << 4) + FACE_ORIGIN_X;
    xRight = ((columnOffset[1] + originX) << 4) + FACE_ORIGIN_X;

    /* The four rows of the strip: the top edge, the end of the top band, the start of the bottom band and the bottom
     * edge, as vertex y (sixteenths) and texel v (sixteenths). */
    rowTop[0] = (originY << 4) + FACE_ORIGIN_Y;
    rowTop[1] = (originY << 4) + FACE_ORIGIN_Y + FACE_BAND * 16;
    rowTop[2] = (originY << 4) + FACE_ORIGIN_Y + (FACE_SIZE - FACE_BAND) * 16;
    rowTop[3] = (originY << 4) + FACE_ORIGIN_Y + FACE_SIZE * 16;
    rowV[0] = 0;
    rowV[1] = FACE_BAND * 16;
    rowV[2] = (FACE_SIZE - FACE_BAND) * 16;
    rowV[3] = FACE_SIZE * 16;

    for (row = 0; row < 4; row++) {
        X3DrawVertex *left = &vertices[row * 2];
        X3DrawVertex *right = &vertices[row * 2 + 1];
        u32 color = (row == 1 || row == 2) ? faceColor : tint;

        x3_ui2d_vertex(left, (u32)xLeft, (u32)rowTop[row], FACE_DEPTH, 0, rowV[row]);
        x3_ui2d_vertex(right, (u32)xRight, (u32)rowTop[row], FACE_DEPTH, uRight, rowV[row]);
        left->rgba = color;
        right->rgba = color;
    }
    x3_ui2d_draw(X3_DRAW_TRIANGLE_STRIP, X3_UI2D_GOURAUD | X3_UI2D_TEXTURED | X3_UI2D_BLEND, vertices,
                 FACE_STRIP_VERTICES);
}
