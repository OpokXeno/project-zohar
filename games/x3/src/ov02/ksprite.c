/*
 * Original TU 64 of the battle overlay: 0x00a9ba10..0x00a9d888
 *
 * The projected textured rectangle of the face cut-ins. The original built a list of drawing register writes for it
 * (a packet library with lines, strips and quads that nothing else used) and sent the picture to texture memory with
 * an image transfer before each draw. The port draws the rectangle on the 2D interface and keeps the picture in a
 * runtime image (x3_picture.h).
 */
#include "common.h"
#include "shared.h"
#include "main/cur_matrix_asm.h"
#include "main/nml_model_set.h"
#include "main/xgl_matrix_stack.h"
#include "ov02/ksprite.h"
#include "x3_draw.h"
#include "x3_frame.h"
#include "x3_picture.h"

/* The studios whose cameras the 3D primitives are drawn through. */
#define CAMERA_STUDIO_COUNT 4
/* The corner order of the strip: top left, top right, bottom left, bottom right. */
#define RECT_CORNER_COUNT 4

/* Draws a textured rectangle through every enabled studio camera: the four corners are the rectangle, transformed by
 * matrix (or not, for 0), the camera view and the screen scale of the camera. The texture coordinates come from the
 * texture size and the offsets. A corner that is clipped is left out of the strip, as it was in the original. As in
 * the original, the corners keep the matrix when more than one studio is enabled and the matrix is applied again for
 * each of them. */
void x3_spriteRectDraw(const SpriteRectPrim *prim, Matrix4 matrix) {
    DoublewordVector4 corners[RECT_CORNER_COUNT];
    float texCoord[RECT_CORNER_COUNT][2];
    float texLeft;
    float texRight;
    float texTop;
    float texBottom;
    ZrState state;
    ZrFrame *frame;
    int studioIndex;
    int cornerIndex;

    frame = x3_frame_current();
    if (prim->image == 0 || frame == 0) {
        return;
    }
    texLeft = zgs_console_div((float)(prim->texOriginX + prim->offsetX), (float)prim->texWidth);
    texRight = zgs_console_div((float)(prim->texOriginX + prim->offsetX + prim->extentX), (float)prim->texWidth);
    texTop = zgs_console_div((float)(prim->texOriginY + prim->offsetY), (float)prim->texHeight);
    texBottom = zgs_console_div((float)(prim->texOriginY + prim->offsetY + prim->extentY), (float)prim->texHeight);
    texCoord[0][0] = texLeft;
    texCoord[0][1] = texTop;
    texCoord[1][0] = texRight;
    texCoord[1][1] = texTop;
    texCoord[2][0] = texLeft;
    texCoord[2][1] = texBottom;
    texCoord[3][0] = texRight;
    texCoord[3][1] = texBottom;
    corners[0] = (DoublewordVector4){{prim->left, prim->top, 0.0f, 1.0f}};
    corners[1] = (DoublewordVector4){{prim->right, prim->top, 0.0f, 1.0f}};
    corners[2] = (DoublewordVector4){{prim->left, prim->bottom, 0.0f, 1.0f}};
    corners[3] = (DoublewordVector4){{prim->right, prim->bottom, 0.0f, 1.0f}};

    /* Blend (Cs - Cd) * As + Cd, texture modulated with the vertex colour, no tests and no depth writes, the edge
     * texels held. */
    x3_draw_state(&state);
    x3_draw_blend(&state, 0, 1, 0, 1, 0);
    x3_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 1);
    x3_draw_depth_write(&state, 0);
    x3_draw_filter(&state, 0);
    /* PORT: carry the active wide-picture anchor on the draw state (left/right/centre face cut-ins). */
    state.anchor = (uint8_t)x3_frame_anchor();
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 1;
    state.clamp_u = 1;
    state.clamp_v = 1;
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.slot = 0;
    state.texture.image = prim->image;
    zr_2d_set_state(frame, &state);

    for (studioIndex = 0; studioIndex < CAMERA_STUDIO_COUNT; studioIndex++) {
        Zr2dVertex vertices[RECT_CORNER_COUNT];
        ScreenVector4 screen;
        XglCamera *camera;
        int vertexCount = 0;

        camera = x3_xglStudioSelectGetActiveCamera(studioIndex);
        if (x3_pxyCameraEnabled[studioIndex] == 0 || camera == 0) {
            continue;
        }
        if (matrix != 0) {
            for (cornerIndex = 0; cornerIndex < RECT_CORNER_COUNT; cornerIndex++) {
                x3_xglVectorMulMat(&corners[cornerIndex].vector, matrix, &corners[cornerIndex].vector);
            }
        }
        x3__CurMatrixSet(&camera->volume[0].viewMatrix);
        x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
        for (cornerIndex = 0; cornerIndex < RECT_CORNER_COUNT; cornerIndex++) {
            Zr2dVertex *vertex;

            if (x3__CurRotTransPersClipScreen(&screen, &corners[cornerIndex].vector) != 0) {
                continue;
            }
            vertex = &vertices[vertexCount++];
            vertex->x = X3_DRAW_X(screen.x);
            vertex->y = X3_DRAW_Y(screen.y);
            vertex->z = (uint32_t)screen.z & 0xFFFFFFu;
            vertex->rgba = (uint32_t)prim->color[0] | ((uint32_t)prim->color[1] << 8) |
                           ((uint32_t)prim->color[2] << 16) | ((uint32_t)prim->color[3] << 24);
            vertex->s = texCoord[cornerIndex][0];
            vertex->t = texCoord[cornerIndex][1];
            vertex->q = screen.w;
            vertex->fog = 255;
        }
        if (vertexCount >= 3) {
            zr_2d_strip(frame, vertices, vertexCount);
        }
    }
}
