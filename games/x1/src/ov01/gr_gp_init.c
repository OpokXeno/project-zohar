/*
 * OV01 original TU 8: 0x00a24a98..0x00a26018 (30 functions)
 * Primitive, picture buffer and transform helpers of the battle.
 *
 * The original wrote register records for the graphics chip into a work area (the
 * processor's scratchpad) and sent the area with grPacketSend. Here every helper draws into
 * the frame being built at once with the 2D interface of the render services, so a packet
 * only carries the frame, the state and a count (include/ov01/gr_gp_init.h). The original's
 * register helpers grGsRegSet, grGsRegListSet and GS_REG_SET, which put single register
 * writes into a packet, have no counterpart: their callers give a state to grSetState.
 */
#include "common.h"
#include "shared.h"
#include "ov01/gr_gp_init.h"
#include "ov01/obj.h"
#include "x1_frame.h"
#include "zohar/zr.h"

/* One stock face slot of the menu (read by menu.c): its screen x and z. */
typedef struct MenuStockPos {
    int x;
    int z;
} MenuStockPos;

typedef struct FloatVector4 {
    float x;
    float y;
    float z;
    float w;
} FloatVector4;
typedef struct FloatVector3 {
    float x;
    float y;
    float z;
} FloatVector3;

/* The capture slot a picture is copied into when a copy or a texture reads the picture the
 * frame draws into: the work slot of the screen effects, used for the duration of one draw. */
#define GR_CAPTURE_WORK X1_FRAME_CAPTURE_SCREEN_WORK
/* The capture slot of the third buffer. */
#define GR_CAPTURE_BACK X1_FRAME_CAPTURE_FLIP

/* End sentinel of the buffer table fb. */
#define GR_FB_TABLE_END 0xFFFFF

/* The kinds of primitive the openers start: lines, a quad as a strip of four corners, and a
 * rectangle between two corners. */
enum { GR_KIND_LINES, GR_KIND_STRIP, GR_KIND_SPRITE };

extern const GrVramCopyParams x1_grVramCopyParams;
extern const char x1_grGpInitGrVramCopyFBtoFBErrText[];

extern void x1_xglStudioGetCamera(void *camera_out, int camera_index);
extern void x1_xglMatrixUnit(Matrix4 matrix);
extern void x1_xglMatrixTrans(Matrix4 *destination, Matrix4 *source, FloatVector4 *translation);
extern void x1_xglMatrixScale(Matrix4 *destination, Matrix4 *source, FloatVector4 *scale);
extern void x1_xglMatrixMul(Matrix4 *destination, Matrix4 *left, Matrix4 *right);
extern void x1_xglMatrixStackLoad(Matrix4 *source);
extern void x1_xglMatrixStackRotY(float angle);
extern void x1_xglMatrixStackRotX(float angle);
extern void x1_xglMatrixStackRotZ(float angle);
extern void x1_xglMatrixStackSave(float matrix[4][4]);
extern void x1_grRotMatrix(Matrix4 *destination, Matrix4 *source, FloatVector3 *angles);

/* The counts of vertices put since each opener, and the packet each opener was given. */
static int f2Num;
static GrPacket *f2GpSave;
static int f4Num;
static GrPacket *f4GpSave;
static int ft4Num;
static GrPacket *ft4GpSave;
static int ft4STQNum;
static GrPacket *ft4STQGpSave;
static int sprNum;
static GrPacket *sprGpSave;

/* The buffer identities grFBAdrGet hands out, in the order of the original's table. */
static int fb[4] = {GR_BUFFER_SHOWN, GR_BUFFER_DRAWN, GR_BUFFER_BACK, GR_FB_TABLE_END};

/* Starts a packet on the frame being built, with the default state: opaque, no depth test,
 * nothing textured. */
void x1_grGpInit(GrPacket *packet) {
    packet->frame = x1_frame_current();
    zr_state_default(&packet->state);
    packet->stateSent = 0;
    packet->count = 0;
    packet->textureLeft = 0;
    packet->textureTop = 0;
    packet->textureWidth = 0;
    packet->textureHeight = 0;
}

/* The state of the primitives put from now on. Untextured primitives ignore its texture. The
 * state's image is taken as a whole texture window until grSetTextureWindow says otherwise. */
void x1_grSetState(GrPacket *packet, const ZrState *state) {
    packet->state = *state;
    packet->stateSent = 0;
    packet->textureLeft = 0;
    packet->textureTop = 0;
    packet->textureWidth = 0;
    packet->textureHeight = 0;
}

void x1_grSetTextureWindow(GrPacket *packet, int left, int top, int width, int height) {
    packet->textureLeft = left;
    packet->textureTop = top;
    packet->textureWidth = width;
    packet->textureHeight = height;
}

/*
 * Makes state sample a buffer. The third buffer is its capture slot. The drawn picture is
 * copied into the work slot as it is at this point of the frame. The port keeps no copy of
 * the finished picture of the frame before: the picture the frame holds at this point stands
 * in for it, which is the same picture as long as the frame has drawn nothing over it.
 * Returns 0, or -1 for an unknown buffer.
 */
int x1_grBufferTexture(ZrState *state, int buffer) {
    switch (buffer) {
    case GR_BUFFER_BACK:
        state->texture.kind = ZR_TEXTURE_CAPTURE;
        state->texture.slot = GR_CAPTURE_BACK;
        return 0;
    case GR_BUFFER_SHOWN:
    case GR_BUFFER_DRAWN: {
        ZrFrame *frame = x1_frame_current();

        if (frame != 0) {
            zr_target_capture(frame, GR_CAPTURE_WORK);
        }
        state->texture.kind = ZR_TEXTURE_CAPTURE;
        state->texture.slot = GR_CAPTURE_WORK;
        return 0;
    }
    default: return -1;
    }
}

int x1_grFBAdrGet(int index) {
    return fb[index];
}

/*
 * Returns the index of the first buffer that is neither the shown nor the drawn picture, or
 * -1.
 */
int x1_grBBIdxGet(void) {
    int index = 0;

    if (fb[0] != GR_FB_TABLE_END) {
        while (fb[index] != GR_FB_TABLE_END) {
            if (fb[index] != GR_BUFFER_SHOWN && fb[index] != GR_BUFFER_DRAWN) {
                return index;
            }
            index++;
        }
    }

    return -1;
}

/*
 * Stores the table indices of the buffers the original named the drawing and the current
 * buffer through the pointers. While a frame was built the first one held the last finished
 * picture and the second one received the frame. Returns 1.
 */
int x1_grDBIdxGet(int *drawing_index, int *current_index) {
    int index = 0;

    if (fb[0] != GR_FB_TABLE_END) {
        for (; fb[index] != GR_FB_TABLE_END; index++) {
            if (fb[index] == GR_BUFFER_SHOWN) {
                *drawing_index = index;
            }
            if (fb[index] == GR_BUFFER_DRAWN) {
                *current_index = index;
            }
        }
    }

    return 1;
}

/*
 * Copies the whole picture of the buffer at table index source to table index destination.
 * Invalid or equal indices print an error and do nothing.
 */
void x1_grVramCopyFBtoFB(int source, int destination) {
    GrVramCopyParams params = x1_grVramCopyParams;

    if (source >= GR_BUFFER_COUNT || destination >= GR_BUFFER_COUNT || source == destination) {
        printf(x1_grGpInitGrVramCopyFBtoFBErrText, source, destination);
        return;
    }

    params.source = fb[source];
    params.destination = fb[destination];
    x1_grVramCopy(&params);
}

/* Draws a rectangle of a capture slot at a rectangle of the target, without blending and
 * without touching the depth, keeping the slot's alpha. */
static void grCopyRect(ZrFrame *frame, int slot, int source_x, int source_y, int x, int y, int width, int height) {
    const int anchor = x1_frame_anchor_applied();
    ZrState state;
    ZrFxRect rect;

    zr_state_default(&state);
    state.texture_function = ZR_TFX_DECAL;
    state.texture_alpha = 1;
    rect.x0 = x << 4;
    rect.y0 = y << 4;
    rect.x1 = (x + width) << 4;
    rect.y1 = (y + height) << 4;
    rect.u0 = (float)source_x / ZR_GAME_WIDTH;
    rect.v0 = (float)source_y / ZR_GAME_HEIGHT;
    rect.u1 = (float)(source_x + width) / ZR_GAME_WIDTH;
    rect.v1 = (float)(source_y + height) / ZR_GAME_HEIGHT;
    rect.rgba = 0x80808080u;
    rect.z = 0;
    /* A copy of the picture onto the picture: over the whole width of a wider one. What is drawn
     * after it goes on with the anchor it had. */
    x1_frame_anchor_apply(ZR_ANCHOR_FILL);
    zr_fx_draw_capture_rects(frame, slot, &state, &rect, 1);
    x1_frame_anchor_apply(anchor);
}

/*
 * Copies a rectangle between two buffers. The original's transfer between two places of the
 * video memory becomes captures and draws:
 *   - into the third buffer from the drawn picture: the whole picture is captured at once;
 *     for a part of it the target is set to the third buffer with the part drawn over it,
 *     captured as the new third buffer and then given back its own picture
 *   - into the drawn picture: the part is drawn from the source's capture
 * The shown picture is not kept (x1_grBufferTexture): as a source the drawn picture stands
 * in for it, as a destination it is reported.
 */
void x1_grVramCopy(GrVramCopyParams *params) {
    ZrFrame *frame = x1_frame_current();
    int whole = params->source_x == 0 && params->source_y == 0 && params->destination_x == 0 &&
                params->destination_y == 0 && params->width >= ZR_GAME_WIDTH && params->height >= ZR_GAME_HEIGHT;

    if (frame == 0) {
        return;
    }
    switch (params->destination) {
    case GR_BUFFER_BACK:
        if (params->source == GR_BUFFER_BACK) {
            return;
        }
        if (whole) {
            zr_target_capture(frame, GR_CAPTURE_BACK);
            return;
        }
        zr_target_capture(frame, GR_CAPTURE_WORK);
        grCopyRect(frame, GR_CAPTURE_BACK, 0, 0, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT);
        grCopyRect(frame, GR_CAPTURE_WORK, params->source_x, params->source_y, params->destination_x,
                   params->destination_y, params->width, params->height);
        zr_target_capture(frame, GR_CAPTURE_BACK);
        grCopyRect(frame, GR_CAPTURE_WORK, 0, 0, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT);
        return;
    case GR_BUFFER_DRAWN:
        if (params->source == GR_BUFFER_BACK) {
            grCopyRect(frame, GR_CAPTURE_BACK, params->source_x, params->source_y, params->destination_x,
                       params->destination_y, params->width, params->height);
        }
        return;
    default: printf(x1_grGpInitGrVramCopyFBtoFBErrText, params->source, params->destination); return;
    }
}

/* Gives the frame the packet's state, without its texture for an untextured primitive. */
static void grSendState(GrPacket *packet, int textured) {
    ZrState state;

    if (packet->frame == 0) {
        return;
    }
    if (textured) {
        if (!packet->stateSent) {
            zr_2d_set_state(packet->frame, &packet->state);
            packet->stateSent = 1;
        }
        return;
    }
    state = packet->state;
    state.texture.kind = ZR_TEXTURE_NONE;
    zr_2d_set_state(packet->frame, &state);
    packet->stateSent = 0;
}

/* The size in texels of the packet's texture. */
static void grTextureSize(const GrPacket *packet, int *width, int *height) {
    *width = ZR_GAME_WIDTH;
    *height = ZR_GAME_HEIGHT;
    if (packet->state.texture.kind == ZR_TEXTURE_IMAGE && packet->state.texture.image != 0) {
        zr_image_size(packet->state.texture.image, width, height);
    }
}

/* The image coordinate of a texel position of the packet's texture window, along one axis:
 * the position less the image's place in the window, over the image's size. */
static float grTexel(float position, int origin, int size) {
    return (position - (float)origin) / (float)size;
}

/* The same for a normalised position of the window. Without a window record the image is
 * the whole window and the position is already the image's. */
static float grTexelNormalised(float position, int windowSize, int origin, int size) {
    if (windowSize == 0) {
        return position;
    }
    return (position * (float)windowSize - (float)origin) / (float)size;
}

static uint32_t grColor(const unsigned char color[4]) {
    return (uint32_t)color[0] | (uint32_t)color[1] << 8 | (uint32_t)color[2] << 16 | (uint32_t)color[3] << 24;
}

/* A vertex at a position of the original's drawing space (sixteenths of a pixel offset by
 * the window offset), at depth z. */
static void grVertex(Zr2dVertex *vertex, int x, int y, int z, uint32_t rgba) {
    memset(vertex, 0, sizeof(*vertex));
    vertex->x = x - GR_WINDOW_OFFSET_X;
    vertex->y = y - GR_WINDOW_OFFSET_Y;
    vertex->z = (uint32_t)z & 0xFFFFFFu;
    vertex->rgba = rgba;
    vertex->q = 1.0f;
    vertex->fog = 255;
}

/* A point of a primitive: in screen pixels without a matrix, projected with one. */
static void grPoint(Zr2dVertex *vertex, const Vector4 *point, const Matrix4 matrix, int *clipFlags, uint32_t rgba,
                    float *q) {
    GrScreenVertex screen;
    float inverse = 1.0f;

    if (matrix == 0) {
        screen.x = (int)point->x * 16 + GR_WINDOW_OFFSET_X;
        screen.y = (int)point->y * 16 + GR_WINDOW_OFFSET_Y;
        screen.z = (int)point->z;
    } else {
        inverse = x1_grRotTransPers(&screen, matrix, point, clipFlags);
    }
    grVertex(vertex, screen.x, screen.y, screen.z, rgba);
    if (q != 0) {
        *q = inverse;
    }
}

/* The openers start a kind of primitive and remember the packet for their closer. */
void x1_grOpenF2(GrPacket *packet) {
    f2Num = 0;
    f2GpSave = packet;
}

void x1_grCloseF2(void) {}

void x1_grOpenF4(GrPacket *packet) {
    f4Num = 0;
    f4GpSave = packet;
}

void x1_grCloseF4(void) {}

void x1_grOpenFT4(GrPacket *packet) {
    ft4Num = 0;
    ft4GpSave = packet;
}

void x1_grCloseFT4(void) {}

void x1_grOpenFT4STQ(GrPacket *packet) {
    ft4STQNum = 0;
    ft4STQGpSave = packet;
}

void x1_grCloseFT4STQ(void) {}

void x1_grOpenSpr(GrPacket *packet) {
    sprNum = 0;
    sprGpSave = packet;
}

void x1_grCloseSpr(void) {}

/* Draws a line in one color. Without a matrix the points are screen pixels. */
void x1_grPutF2(GrPacket *packet, GrF2Vertices *line, const Matrix4 matrix) {
    int clipFlags = 0;
    Zr2dVertex vertices[2];
    int i;

    if (packet->frame == 0) {
        return;
    }
    for (i = 0; i < 2; i++) {
        grPoint(&vertices[i], &line->points[i], matrix, &clipFlags, grColor(line->color), 0);
    }
    if ((clipFlags & GR_VERTEX_OUT_OF_FRUSTUM) != 0) {
        return;
    }
    grSendState(packet, 0);
    zr_2d_lines(packet->frame, vertices, 2);
    packet->count += 2;
    f2Num += 2;
}

/* Draws a quad in one color: the corners in the order of a strip. */
void x1_grPutF4(GrPacket *packet, GrF4Vertices *quad, const Matrix4 matrix) {
    int clipFlags = 0;
    Zr2dVertex vertices[4];
    int i;

    if (packet->frame == 0) {
        return;
    }
    for (i = 0; i < 4; i++) {
        grPoint(&vertices[i], &quad->points[i], matrix, &clipFlags, grColor(quad->color), 0);
    }
    if ((clipFlags & GR_VERTEX_OUT_OF_FRUSTUM) != 0) {
        return;
    }
    grSendState(packet, 0);
    zr_2d_strip(packet->frame, vertices, 4);
    packet->count += 4;
    f4Num += 4;
}

/* Draws a textured quad: grPutF4 with the texel position of each corner. The positions
 * without a matrix keep their fraction here. */
void x1_grPutFT4(GrPacket *packet, GrFT4STQVertices *quad, const Matrix4 matrix) {
    int clipFlags = 0;
    Zr2dVertex vertices[4];
    int width;
    int height;
    int i;

    if (packet->frame == 0) {
        return;
    }
    grTextureSize(packet, &width, &height);
    for (i = 0; i < 4; i++) {
        const Vector4 *point = &quad->points[i];

        if (matrix == 0) {
            grVertex(&vertices[i], (int)(point->x * 16.0f + GR_WINDOW_OFFSET_X),
                     (int)(point->y * 16.0f + GR_WINDOW_OFFSET_Y), (int)point->z, grColor(quad->color));
        } else {
            grPoint(&vertices[i], point, matrix, &clipFlags, grColor(quad->color), 0);
        }
        /* The original sent the texel position in sixteenths, as an unsigned integer. */
        vertices[i].s =
            grTexel((float)(unsigned int)zgs_console_to_uint(quad->s[i] * 16.0f) / 16.0f, packet->textureLeft, width);
        vertices[i].t =
            grTexel((float)(unsigned int)zgs_console_to_uint(quad->t[i] * 16.0f) / 16.0f, packet->textureTop, height);
    }
    if ((clipFlags & GR_VERTEX_OUT_OF_FRUSTUM) != 0) {
        return;
    }
    grSendState(packet, 1);
    zr_2d_strip(packet->frame, vertices, 4);
    packet->count += 4;
    ft4Num += 4;
}

/*
 * Draws a textured quad with normalised texture positions, projected with the matrix. The
 * perspective weight of each corner is the reciprocal W that grRotTransPers returns for it.
 */
void x1_grPutFT4STQ(GrPacket *packet, GrFT4STQVertices *quad, const Matrix4 matrix) {
    int clipFlags = 0;
    Zr2dVertex vertices[4];
    int width;
    int height;
    float q;
    int i;

    if (packet->frame == 0) {
        return;
    }
    grTextureSize(packet, &width, &height);
    for (i = 0; i < 4; i++) {
        grPoint(&vertices[i], &quad->points[i], matrix, &clipFlags, grColor(quad->color), &q);
        vertices[i].s = grTexelNormalised(quad->s[i], packet->textureWidth, packet->textureLeft, width);
        vertices[i].t = grTexelNormalised(quad->t[i], packet->textureHeight, packet->textureTop, height);
        vertices[i].q = q;
    }
    if ((clipFlags & GR_VERTEX_OUT_OF_FRUSTUM) != 0) {
        return;
    }
    grSendState(packet, 1);
    zr_2d_strip(packet->frame, vertices, 4);
    packet->count += 4;
    ft4STQNum += 4;
}

/*
 * Draws a textured rectangle between two corners with their texels. flag 0 takes the corners
 * as screen pixels, otherwise as positions of the original's drawing space.
 */
void x1_grPutSpr(GrPacket *packet, GrSpr *prim, int flag) {
    Zr2dVertex corners[2];
    int width;
    int height;
    int i;

    if (packet->frame == 0) {
        return;
    }
    grTextureSize(packet, &width, &height);
    for (i = 0; i < 2; i++) {
        const Vector4 *v = &prim->vertex[i];

        if (flag == 0) {
            /* PORT: align integer-pixel sprites promoted to linear HD filtering to pixel-area
             * boundaries (-0.5 pixel) so texel centres stay aligned without shifting or bleed. */
            const int half = packet->state.filter_linear && packet->state.texture.kind == ZR_TEXTURE_IMAGE &&
                                     packet->state.texture.image != 0 && zr_image_scale(packet->state.texture.image) > 1
                                 ? 8
                                 : 0;
            grVertex(&corners[i], (int)v->x * 16 + GR_WINDOW_OFFSET_X - half,
                     (int)v->y * 16 + GR_WINDOW_OFFSET_Y - half, (int)v->z, grColor(prim->col));
        } else {
            grVertex(&corners[i], (int)v->x, (int)v->y, (int)v->z, grColor(prim->col));
        }
        corners[i].s = grTexel((float)prim->u[i], packet->textureLeft, width);
        corners[i].t = grTexel((float)prim->v[i], packet->textureTop, height);
    }
    grSendState(packet, 1);
    zr_2d_sprite(packet->frame, corners);
    packet->count += 2;
    sprNum += 2;
}

/* The primitives are drawn as they are put, so nothing is left to send. */
void x1_grPacketSend(GrPacket *packet) {
    (void)packet;
}

Matrix4 *x1_grWorldMatGet(void) {
    StudioCamera *camera;

    /* Camera zero's view matrix is the current world matrix. */
    x1_xglStudioGetCamera(&camera, 0);
    return &camera->viewMatrix;
}

/*
 * Builds the matrix for a transform record: position plus offset is applied
 * as a translation, then rotation and scale, and the result is multiplied by
 * the current world matrix into destination.
 */
void x1_grCalcMatrix(ObjectTask *task, Matrix4 *destination) {
    Matrix4 *world;
    Matrix4 local;
    FloatVector4 translation;
    ObjectWorkTransform *state;

    world = x1_grWorldMatGet();
    /* The transform of the object's work slot: position, offset, rotation and scale. */
    state = &((ObjectWork *)task->work)->transform;
    x1_xglMatrixUnit(local);

    translation.x = state->homogeneousVector.x + state->offset.x;
    translation.y = state->homogeneousVector.y + state->offset.y;
    translation.z = state->homogeneousVector.z + state->offset.z;
    translation.w = 1.0f;

    x1_xglMatrixTrans(&local, &local, &translation);
    x1_grRotMatrix(&local, &local, (FloatVector3 *)&state->rotation);
    x1_xglMatrixScale(&local, &local, (FloatVector4 *)&state->scale);
    x1_xglMatrixMul(destination, world, &local);
}

void x1_grRotMatrix(Matrix4 *destination, Matrix4 *source, FloatVector3 *angles) {
    /* The matrix stack applies Y, then X, then Z in this wrapper. */
    x1_xglMatrixStackLoad(source);
    x1_xglMatrixStackRotY(angles->y);
    x1_xglMatrixStackRotX(angles->x);
    x1_xglMatrixStackRotZ(angles->z);
    x1_xglMatrixStackSave((float (*)[4])destination);
}

extern void x1_xglVectorMulMat(Vector4 *destination, const Matrix4 matrix, const Vector4 *vector);
extern void x1_xglVectorMulAdd(Vector4 *destination, const Vector4 *left, const Vector4 *right, const Vector4 *addend);

/*
 * Transforms point by matrix, perspective-divides by the result's W and
 * tests the divided X/Y/Z against the [-1, 1] clip volume. In bounds, the
 * point is mapped to screen space by the current camera's screen scale and
 * offset; out of bounds, *clipFlags gets the GR_VERTEX_OUT_OF_FRUSTUM bit set and the
 * point is written back in clip space instead. Either way vertex->flags picks up
 * that bit of *clipFlags, and the reciprocal of W is returned (grPutXxx
 * uses it to scale billboard extents by depth).
 */
float x1_grRotTransPers(GrScreenVertex *vertex, const Matrix4 matrix, const Vector4 *point, int *clipFlags) {
    Vector4 local;
    StudioCamera *camera;
    float invW;
    int outOfBounds;

    x1_xglVectorMulMat(&local, matrix, point);

    outOfBounds = 0;
    invW = zgs_console_div(1.0f, local.w);
    local.w = 1.0f;
    local.x *= invW;
    local.y *= invW;
    local.z *= invW;
    if (local.x > 1.0f || local.x < -1.0f) {
        outOfBounds = 1;
    }
    if (local.y > 1.0f || local.y < -1.0f) {
        outOfBounds += 1;
    }
    if (local.z > 1.0f || local.z < -1.0f) {
        outOfBounds += 1;
    }

    if (outOfBounds == 0) {
        x1_xglStudioGetCamera(&camera, 0);
        x1_xglVectorMulAdd(&local, &local, &camera->screenScale, &camera->screenOffset);
    } else {
        *clipFlags |= GR_VERTEX_OUT_OF_FRUSTUM;
    }

    vertex->z = (int)local.z;
    vertex->y = (int)(local.y * 16.0f);
    vertex->x = (int)(local.x * 16.0f);
    vertex->flags = *clipFlags & GR_VERTEX_OUT_OF_FRUSTUM;
    return invW;
}

/*
 * Computes the screen position of an object's origin. Returns 0 when
 * the origin is outside the frustum, otherwise 1.
 */
int x1_grBBCalc(ObjectTask *task, int *screen_x, int *screen_y) {
    Vector4 origin;
    Matrix4 matrix;
    GrScreenVertex vertex;
    int clip_flags = 0;

    x1_grCalcMatrix(task, &matrix);
    origin.w = 1.0f;
    origin.x = 0.0f;
    origin.y = 0.0f;
    origin.z = 0.0f;
    x1_grRotTransPers(&vertex, (const float (*)[4])matrix, &origin, &clip_flags);
    if (clip_flags & GR_VERTEX_OUT_OF_FRUSTUM) {
        return 0;
    }

    *screen_x = (vertex.x - GR_WINDOW_OFFSET_X) / 16;
    *screen_y = (vertex.y - GR_WINDOW_OFFSET_Y) / 16;
    return 1;
}

/* The whole picture: the template grVramCopyFBtoFB fills with the two buffers. */
const GrVramCopyParams x1_grVramCopyParams = {
    0, 0, 0, 0, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT,
};

const char x1_grGpInitGrVramCopyFBtoFBErrText[40] = "** grVramCopyFBtoFB: err %d %d\n";

MenuStockPos x1_stockPosTbl[5] = {
    {.x = 16, .z = 60}, {.x = 41, .z = 60}, {.x = 66, .z = 60}, {.x = 91, .z = 60}, {.x = -76, .z = 70}};
