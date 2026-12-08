#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/xgl_render.h"
#include "main/xgl_matrix_stack.h"
#include "main/TiWatSim.h"
#include "quadword.h"
#include "engine/zgs_vec.h"
#include "x3_frame.h"
#include "x3_gs_page.h"
#include "zohar/zr.h"

#include <math.h>
#include <string.h>

/* The source of the drops and its place in the item's own space: the original addressed the pair off one symbol (the
 * transformed one at +0x10). */
extern Vector4 x3_tiWatSimSourcePos;
extern Vector4 x3_tiWatSimSourcePosTransformed;

extern XglRenderStateBlock x3_gRenderStateBlock;
extern unsigned char x3_tiWaterSurfaceGridHeader[];
extern unsigned char x3_tiWaterDepthGridHeader[];
void x3_xglMatrixStackMul(Matrix4 matrix);
void x3_xglMatrixStackSave(Matrix4 matrix);
void x3_xglMatrixStackLoad(Matrix4 matrix);
void x3_xglMatrixFromAxes(Matrix4 matrix, const Vector4 *axis0, const Vector4 *axis1, const Vector4 *axis2);

/*
 * The draw of a water surface (Episode II's port of the same code, games/x2/src/main/xgl_packet_unpack.c: the water
 * program of the second vector unit is byte-identical in both games, plan/_work/x3/study-vu.md).
 *
 * The original drew a water surface with a program of its own on the second vector unit: this
 * file sent the program its values (matrices, the screen's scale and offset, the camera, two
 * pairs of factors) and then the surface as strips of grid points, each with the gradient of
 * the water's height at the point. Here the values of a draw are gathered in one record and
 * each strip is drawn with them as that program drew it (tiWaterEmitStrip).
 */

/* The most columns a strip covers, and so the most points of one (two per column step). */
#define TIWATER_STRIP_POINTS_MAX 64

/* What the surface's program got for a draw. The addresses are those of the program's memory. */
typedef struct TiWaterDraw {
    Matrix4 viewObject;    /* 0x3C2: the camera's view matrix times the surface's matrix */
    Matrix4 object;        /* 0x3C6: the surface's matrix */
    Matrix4 oriented;      /* 0x3CA: the matrix of the three axes times the surface's matrix without its place */
    Matrix4 fixed;         /* 0x3CE: tiWaterFixedMatrix */
    Vector4 screenScale;   /* 0x3C0: the camera's screen scale, w 1/512 */
    Vector4 screenOffset;  /* 0x3C1: the camera's screen offset, w 7/16 */
    Vector4 cameraPlace;   /* 0x3D2: the camera's position */
    Vector4 direction;     /* 0x3D6: the unit vector from the camera to the surface's place */
    float brightness[2];   /* 0x3DA: the reflection's brightness pair of the item */
    float bend[2];         /* 0x3DE: the bend pair, (0.7, 0.05) */
    int perPointDirection; /* the program of the second pass takes the direction to each point */
} TiWaterDraw;

static TiWaterDraw tiWaterDraw;

/* The three axis rows that tiWaterSendOrientedMatrix passes to xglMatrixFromAxes. */
Vector4 x3_tiWaterAxes[3] = {
    {.x = -0.5f, .y = -0.1f, .z = 0.0f, .w = 1.0f},
    {.x = 0.5f, .y = 0.1f, .z = 0.5f, .w = 1.0f},
    {.x = 0.0f, .y = 1.0f, .z = 0.0f, .w = 1.0f},
};

/* The four rows of the fixed matrix. */
Matrix4 x3_tiWaterFixedMatrix = {
    {0.0f, 0.0f, 0.0f, 1.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
    {128.0f, 128.0f, 128.0f, 1.0f},
};

/* Column step of the grid: the strip width in columns. */
int x3_tiWaterStripColumns = 29;

/* The capture of the picture that the surface pass samples (TiWater.c takes it where the original halved the picture
 * into its work page). */
#define TIWATER_CAPTURE_SLOT X3_FRAME_CAPTURE_WORK
/* The surface pass's blend: (Cs - Cd) * FIX + Cd with FIX 0x4F (the original's ALPHA_1 of the pass). */
#define TIWATER_SURFACE_FIX 0x4F
/* The second pass's blend: Cs * FIX + Cd with FIX 0x40 (the original's ALPHA_1 of the pass). */
#define TIWATER_REFLECTION_FIX 0x40
/* The original picture's width over which the pass's texture position runs from 0 to 1 (its halved copy filled a
 * 512 x 512 page from the middle on). */
#define TIWATER_PICTURE_UNITS 512.0f

/* One point of a strip on the screen: the 2D vertex and whether it lies outside the clip volume. */
static int tiWaterProject(const TiWaterDraw *draw, const float position[4], float screen[3]) {
    float point[4];
    float q;
    float w;
    int lane;

    for (lane = 0; lane < 4; lane++) {
        point[lane] = position[0] * draw->viewObject[0][lane] + position[1] * draw->viewObject[1][lane];
        point[lane] = point[lane] + position[2] * draw->viewObject[2][lane];
        point[lane] = point[lane] + position[3] * draw->viewObject[3][lane];
    }
    w = fabsf(point[3]);
    q = zgs_console_div(1.0f, point[3]);
    /* The point relative to the screen's centre: through the scale, without the offset. */
    screen[0] = point[0] * q * draw->screenScale.x;
    screen[1] = point[1] * q * draw->screenScale.y;
    screen[2] = point[2] * q * draw->screenScale.z;
    return point[0] > w || point[0] < -w || point[1] > w || point[1] < -w || point[2] > w || point[2] < -w;
}

/*
 * The colour of a point of the second pass: the brightness x + y * (1 - |d|)^4 of the item's pair in red, green and
 * blue, d the product of the gradient with the unit direction from the camera (to the point in the world, or the one of
 * the sheet), |d| at most 1, and the brightness at least 0, taken to a whole level as the program's conversion did. The
 * register took the low eight bits of each. The alpha is that of the point, 0 (see tiWaterEmitStrip).
 */
static uint32_t tiWaterReflectionColour(const TiWaterDraw *draw, const float position[4], const float gradient[4]) {
    float direction[3];
    float shade;
    float d;
    unsigned int level;
    int lane;

    if (draw->perPointDirection) {
        float length;
        float scale;

        for (lane = 0; lane < 3; lane++) {
            float world = position[0] * draw->object[0][lane] + position[1] * draw->object[1][lane];

            world = world + position[2] * draw->object[2][lane];
            world = world + position[3] * draw->object[3][lane];
            direction[lane] = world - (&draw->cameraPlace.x)[lane];
        }
        length = direction[0] * direction[0] + direction[1] * direction[1] + direction[2] * direction[2];
        scale = zgs_console_div(1.0f, zgs_console_sqrt(length));
        for (lane = 0; lane < 3; lane++) {
            direction[lane] = direction[lane] * scale;
        }
    } else {
        direction[0] = draw->direction.x;
        direction[1] = draw->direction.y;
        direction[2] = draw->direction.z;
    }
    d = gradient[0] * direction[0] + gradient[1] * direction[1] + gradient[2] * direction[2];
    d = fabsf(d);
    if (d > 1.0f) {
        d = 1.0f;
    }
    shade = 1.0f - d;
    shade = shade * shade;
    shade = shade * shade;
    shade = shade * draw->brightness[1] + draw->brightness[0];
    level = shade > 0.0f ? zgs_console_to_uint(shade) & 0xFFu : 0u;
    return level | level << 8 | level << 16;
}

/*
 * Draws one strip of the surface, for the pass whose header is given.
 *
 * The original sent the program the header (the primitive tag of the pass: a triangle strip of count points with the
 * texture and blend that TiWater.c set before), count positions (x, 0, z, 1 in the surface's own space, two per column:
 * the point of the row and the point of the next row) and count gradients of the water's height at the same points.
 * The program took each point through viewObject and the screen's scale and offset (the waves never move a point);
 * a point outside the clip volume drew no triangle with it (the triangles it closes are left out). Both passes set the
 * top bit of the alpha of the pixels they draw (FBA_1) and test the depth "greater or equal" and write it.
 *
 * The surface pass (tiWaterSurfaceGridHeader) shows the picture behind the water bent by the waves: each point's
 * texture position is its own place on the screen, measured from the centre over 512 units, plus 0.05 times x and z of
 * the gradient, on the halved copy of the picture the original drew into its work page. Its colour is 128 (the last row
 * of tiWaterFixedMatrix), so the texel is drawn as it is, blended (Cs - Cd) * 0x4F / 128 + Cd over the picture. Here
 * the picture is the capture TiWater.c took at the same place, at its full size: the texture position is the point's
 * place in the picture moved by 0.05 * 512 pixels times the gradient, which is where the halved copy took its texel
 * from.
 *
 * The second pass (tiWaterDepthGridHeader) adds the reflection over it: the picture of the model library's reflection
 * pass (draw mode 1), which the original drew halved into the corner of its work page, at the point's place moved by
 * 0.7 times the gradient the other way (0.7 * 512 pixels here, on the full picture that the port keeps in the work
 * page), added as Cs * 0x40 / 128 + Cd. Its colour is the brightness x + y * (1 - |d|)^4 of the item's pair, d the
 * product of the gradient with the unit direction from the camera: to the point in the world with the program that
 * takes one per point (tiWaterPerVertexDirection), or to the surface's place for the whole sheet. The texel's alpha
 * goes out multiplied by the alpha of the point, which the program left from the w of a gradient (0 here).
 */
static void tiWaterEmitStrip(const TiWaterDraw *draw, const void *header, const float (*positions)[4],
                             const float (*gradients)[4], int count) {
    ZrFrame *frame = x3_frame_current();
    int surface = header == (const void *)x3_tiWaterSurfaceGridHeader;
    float width = (float)x3_frame_picture_width();
    float originX = 2048.0f - (float)(x3_gRenderStateBlock.frame_width / 2);
    float originY = 2048.0f - (float)(x3_gRenderStateBlock.frame_height / 2);
    float bend;
    Zr2dVertex vertices[TIWATER_STRIP_POINTS_MAX];
    Zr2dVertex triangles[3 * TIWATER_STRIP_POINTS_MAX];
    unsigned char outside[TIWATER_STRIP_POINTS_MAX];
    ZrState state;
    int slot;
    int used = 0;
    int i;

    if (frame == 0 || (!surface && header != (const void *)x3_tiWaterDepthGridHeader) ||
        count > TIWATER_STRIP_POINTS_MAX) {
        return;
    }
    zr_state_default(&state);
    if (surface) {
        slot = TIWATER_CAPTURE_SLOT;
        bend = draw->bend[1] * TIWATER_PICTURE_UNITS;
        state.blend = ZR_BLEND_FIXED;
        state.fixed_alpha = TIWATER_SURFACE_FIX;
        state.texture_alpha = 0;
    } else {
        slot = x3_gsPageTexture(X3_GS_PAGE_WORK);
        if (slot < 0) {
            return;
        }
        bend = -draw->bend[0] * TIWATER_PICTURE_UNITS;
        state.blend = ZR_BLEND_FIXED_ADD;
        state.fixed_alpha = TIWATER_REFLECTION_FIX;
        state.texture_alpha = 1;
    }
    state.depth_test = ZR_DEPTH_GEQUAL;
    state.depth_write = 1;
    state.mask_write = ZR_MASK_SET;
    state.texture.kind = ZR_TEXTURE_CAPTURE;
    state.texture.slot = (uint8_t)slot;
    state.texture_function = ZR_TFX_MODULATE;
    state.filter_linear = 1;
    state.clamp_u = 1;
    state.clamp_v = 1;
    state.anchor = ZR_ANCHOR_PICTURE;
    for (i = 0; i < count; i++) {
        float screen[3];
        float x;
        float y;
        float z;

        outside[i] = (unsigned char)tiWaterProject(draw, positions[i], screen);
        x = (screen[0] + draw->screenOffset.x - originX) * 16.0f;
        y = (screen[1] + draw->screenOffset.y - originY) * 16.0f;
        z = screen[2] + draw->screenOffset.z;
        vertices[i].x = zgs_console_to_int(x);
        vertices[i].y = zgs_console_to_int(y);
        vertices[i].z = z <= 0.0f ? 0u : z >= 16777215.0f ? 0xFFFFFFu : zgs_console_to_uint(z);
        vertices[i].rgba = surface ? 0x01808080u : tiWaterReflectionColour(draw, positions[i], gradients[i]);
        /* The point's place in the picture, moved by the gradient. */
        vertices[i].s = zgs_console_div(screen[0] + draw->screenOffset.x - originX + bend * gradients[i][0], width);
        vertices[i].t = (screen[1] + draw->screenOffset.y - originY + bend * gradients[i][2]) / (float)ZR_GAME_HEIGHT;
        vertices[i].q = 1.0f;
        vertices[i].fog = 255;
        if (i >= 2 && !outside[i] && !outside[i - 1] && !outside[i - 2]) {
            triangles[used++] = vertices[i - 2];
            triangles[used++] = vertices[i - 1];
            triangles[used++] = vertices[i];
        }
    }
    if (used > 0) {
        zr_2d_set_state(frame, &state);
        zr_2d_triangles(frame, triangles, used);
    }
}

/* Fills the four rows of matrix from row0..row3 (matrix[r][i] = row r [i]). */
void x3_xglMatrixFromRows(float matrix[4][4], const float *row0, const float *row1, const float *row2,
                          const float *row3) {
    unsigned int i;

    for (i = 0; i < 4; i++) {
        matrix[0][i] = row0[i];
        matrix[1][i] = row1[i];
        matrix[2][i] = row2[i];
        matrix[3][i] = row3[i];
    }
}

/* Takes the values of one water draw for the camera: the view matrix times data, the matrices, the screen's scale and
 * offset with their constants 1/512 and 7/16, and the bend pair (0.7, 0.05). */
void x3_tiWaterSendFrame(XglCamera *camera, Matrix4 data) {
    Matrix4 local;
    Matrix4 stack;

    x3_xglMatrixStackLoad(camera->volume[0].viewMatrix);
    x3_xglMatrixStackMul(data);
    x3_xglMatrixStackSave(tiWaterDraw.viewObject);

    QuadwordCopyMatrix(tiWaterDraw.object, data);

    x3_xglMatrixFromAxes(stack, &x3_tiWaterAxes[0], &x3_tiWaterAxes[1], &x3_tiWaterAxes[2]);
    QuadwordCopyMatrix(local, data);
    local[3][0] = local[3][1] = local[3][2] = 0.0f;
    x3_xglMatrixStackLoad(stack);
    x3_xglMatrixStackMul(local);
    x3_xglMatrixStackSave(tiWaterDraw.oriented);

    x3_xglMatrixFromRows(tiWaterDraw.fixed, x3_tiWaterFixedMatrix[0], x3_tiWaterFixedMatrix[1],
                         x3_tiWaterFixedMatrix[2], x3_tiWaterFixedMatrix[3]);

    camera->screen.screenScale.w = 0.001953125f;
    camera->screen.screenOffset.w = 0.4375f;
    tiWaterDraw.screenScale = camera->screen.screenScale;
    tiWaterDraw.screenOffset = camera->screen.screenOffset;

    tiWaterDraw.bend[0] = 0.7f;
    tiWaterDraw.bend[1] = 0.05f;
}

/* Takes the camera's position and the direction from it to the translation row (row 3) of transform. */
void x3_tiWaterSendDirection(XglCamera *camera, Matrix4 transform) {
    Vector4 dir;

    tiWaterDraw.cameraPlace = camera->travel.position;
    dir.x = transform[3][0] - camera->travel.position.x;
    dir.y = transform[3][1] - camera->travel.position.y;
    dir.z = transform[3][2] - camera->travel.position.z;
    dir.w = 1.0f;
    x3_xglVectorNormal(&dir, &dir);
    tiWaterDraw.direction = dir;
}

/* Takes the program that draws the grid sent next: the second pass with one direction per point or one per sheet. */
void x3_tiWaterSendProgram(int perPointDirection) {
    tiWaterDraw.perPointDirection = perPointDirection;
}

/* Takes the reflection brightness pair (x, y) of the item. */
void x3_tiWaterSendItemPair(f32 x, f32 y) {
    tiWaterDraw.brightness[0] = x;
    tiWaterDraw.brightness[1] = y;
}

/* Hands on the strip of columns first..last between grid rows row and row + 1. */
static void tiWaterSendStrip(int first, unsigned int last, int row, const TiWatSimItem *item, const void *header) {
    float positions[TIWATER_STRIP_POINTS_MAX][4];
    float gradients[TIWATER_STRIP_POINTS_MAX][4];
    const Vector4 *gridGradients = (const Vector4 *)(TI_WAT_BLOCK(item) + item->normals_offset);
    unsigned int rowStart = (unsigned int)row * (unsigned int)item->cols;
    unsigned int gridColumn;
    int count = 0;
    float cellX = (float)first * item->cell_spacing + item->grid_origin_x;
    float cellZ = (float)row * -item->cell_spacing + item->grid_origin_z;

    for (gridColumn = (unsigned int)first; gridColumn <= last && count + 2 <= TIWATER_STRIP_POINTS_MAX; gridColumn++) {
        const Vector4 *near_gradient = &gridGradients[rowStart + gridColumn];
        const Vector4 *far_gradient = &gridGradients[rowStart + (unsigned int)item->cols + gridColumn];

        positions[count][0] = cellX;
        positions[count][1] = 0.0f;
        positions[count][2] = cellZ;
        positions[count][3] = 1.0f;
        gradients[count][0] = near_gradient->x;
        gradients[count][1] = near_gradient->y;
        gradients[count][2] = near_gradient->z;
        gradients[count][3] = 0.0f;
        count++;
        positions[count][0] = cellX;
        positions[count][1] = 0.0f;
        positions[count][2] = cellZ - item->cell_spacing;
        positions[count][3] = 1.0f;
        gradients[count][0] = far_gradient->x;
        gradients[count][1] = far_gradient->y;
        gradients[count][2] = far_gradient->z;
        gradients[count][3] = 0.0f;
        count++;
        cellX += item->cell_spacing;
    }
    tiWaterEmitStrip(&tiWaterDraw, header, positions, gradients, count);
}

/* Hands on the item's grid for the pass of header: the source of the drops is taken into the item's own space
 * (tiWatSimSourcePosTransformed), then one strip goes out per row pair and column group. */
void x3_tiWaterSendGrid(TiWatSimItem *item, void *header) {
    unsigned int strips;
    unsigned int row;
    unsigned int strip;
    int first;
    int column;

    strips = (unsigned int)(item->cols - 1) / (unsigned int)x3_tiWaterStripColumns;
    if (item->cols >= 2 && item->rows >= 2) {
        x3_xglVectorMulMat(&x3_tiWatSimSourcePosTransformed, item->matrix.rows, &x3_tiWatSimSourcePos);
        for (row = 0; row < (unsigned int)item->rows - 1; row++) {
            first = 0;
            column = 0;
            for (strip = 0; strip < strips; strip++) {
                column += x3_tiWaterStripColumns;
                tiWaterSendStrip(first, (unsigned int)column, (int)row, item, header);
                first = column;
            }
            column = column + (item->cols - x3_tiWaterStripColumns * (int)strips) - 1;
            if (first < column) {
                tiWaterSendStrip(first, (unsigned int)column, (int)row, item, header);
            }
        }
    }
}