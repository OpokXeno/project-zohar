/*
 * Primitive, picture buffer and copy helpers of the battle.
 *
 * The original wrote register records for the graphics chip into a work area (the
 * processor's scratchpad) and sent the area with grPacketSend. Here every helper draws into
 * the frame being built at once with the 2D interface of the render services, so a packet
 * only carries the frame, the state and a count (include/ov01/gr_gp_init.h). The original's
 * register helpers grGsRegSet, grGsRegListSet and GS_REG_SET, which put single register
 * writes into a packet, have no counterpart: their callers give a state to grSetState or a
 * blend to grSetBlend.
 */
#include "common.h"
#include "shared.h"
#include "ov01/gr_gp_init.h"
#include "ov01/gr_matrix.h"
#include "x2_draw.h"
#include "x2_frame.h"
#include "x2_symbols.h"
#include "zohar/zr.h"

/* The capture slot a picture is copied into when a copy or a texture reads the picture the
 * frame draws into, used for the duration of one draw. */
#define GR_CAPTURE_WORK X2_FRAME_CAPTURE_WORK
/* The capture slot of the third buffer. */
#define GR_CAPTURE_BACK X2_FRAME_CAPTURE_FLIP

/* End sentinel of the buffer table fb. */
#define GR_FB_TABLE_END 0xFFFFF

/* The bit grRotTransPers sets in a vertex outside the view: the original did not draw the
 * primitive that such a vertex completes. */
#define GR_VERTEX_CLIPPED 0x8000

/* The buffer identities grFBAdrGet hands out, in the order of the original's table. */
static int fb[4] = {GR_BUFFER_SHOWN, GR_BUFFER_DRAWN, GR_BUFFER_BACK, GR_FB_TABLE_END};

/* The whole picture: the template grVramCopyFBtoFB fills with the two buffers. */
static const GrVramCopyParams grVramCopyParams = {0, 0, 0, 0, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT};

/* The text buffer of the target status panel (menu_wep_sp_panel.c), kept in this file's data
 * as in the original. */
_Alignas(16) char x2_menuTgtStatusTextBuffer[128];

void x2_grGpInit(GrPacket *packet) {
    packet->frame = x2_frame_current();
    x2_draw_state(&packet->state);
    x2_draw_depth_write(&packet->state, 0);
    packet->stateSent = 0;
    packet->count = 0;
}

void x2_grSetState(GrPacket *packet, const ZrState *state) {
    packet->state = *state;
    packet->stateSent = 0;
}

void x2_grSetBlend(GrPacket *packet, int a, int b, int c, int d, int fix) {
    x2_draw_blend(&packet->state, a, b, c, d, fix);
    packet->stateSent = 0;
}

/*
 * Makes state sample a buffer. The third buffer is its capture slot. The drawn picture is
 * copied into the work slot as it is at this point of the frame. The port keeps no copy of
 * the finished picture of the frame before: the picture the frame holds at this point stands
 * in for it, which is the same picture as long as the frame has drawn nothing over it.
 */
int x2_grBufferTexture(ZrState *state, int buffer) {
    switch (buffer) {
    case GR_BUFFER_BACK:
        state->texture.kind = ZR_TEXTURE_CAPTURE;
        state->texture.slot = GR_CAPTURE_BACK;
        return 0;
    case GR_BUFFER_SHOWN:
    case GR_BUFFER_DRAWN:
        zr_target_capture(x2_frame_current(), GR_CAPTURE_WORK);
        state->texture.kind = ZR_TEXTURE_CAPTURE;
        state->texture.slot = GR_CAPTURE_WORK;
        return 0;
    default: return -1;
    }
}

int x2_grFBAdrGet(int index) {
    return fb[index];
}

/* The index of the first buffer that is neither the shown nor the drawn picture, or -1. */
int x2_grBBIdxGet(void) {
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
 * buffer through the pointers: the last finished picture and the one the frame draws into.
 * Returns 1.
 */
int x2_grDBIdxGet(int *drawing_index, int *current_index) {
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

/* Copies the whole picture of the buffer at table index source to table index destination.
 * As in the original the indices are not checked. */
void x2_grVramCopyFBtoFB(int source, int destination) {
    GrVramCopyParams params = grVramCopyParams;

    params.source = fb[source];
    params.destination = fb[destination];
    x2_grVramCopy(&params);
}

/* Draws a rectangle of a capture slot at a rectangle of the target, without blending and
 * without touching the depth, keeping the slot's alpha. */
static void grCopyRect(ZrFrame *frame, int slot, int source_x, int source_y, int x, int y, int width, int height) {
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
    /* A copy of the picture onto the picture: over the whole width of a wider one. */
    x2_frame_anchor_apply(ZR_ANCHOR_FILL);
    zr_fx_draw_capture_rects(frame, slot, &state, &rect, 1);
    x2_frame_anchor_apply(x2_frame_anchor());
}

/*
 * Copies a rectangle between two buffers. The original's transfer between two places of the
 * video memory becomes captures and draws:
 *   - into the third buffer from the drawn picture: the whole picture is captured at once;
 *     for a part of it the target is set to the third buffer with the part drawn over it,
 *     captured as the new third buffer and then given back its own picture
 *   - into the drawn picture: the part is drawn from the source's capture
 * The shown picture is not kept (x2_grBufferTexture): as a source the drawn picture stands in
 * for it, a copy into it is left out.
 */
void x2_grVramCopy(GrVramCopyParams *params) {
    ZrFrame *frame = x2_frame_current();
    int whole = params->source_x == 0 && params->source_y == 0 && params->destination_x == 0 &&
                params->destination_y == 0 && params->width >= ZR_GAME_WIDTH && params->height >= ZR_GAME_HEIGHT;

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
    default: return;
    }
}

/* Gives the frame the packet's state, without its texture for an untextured primitive. */
static void grSendState(GrPacket *packet, int textured) {
    ZrState state;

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

/* Whether the packet's state has a texture to draw textured primitives with. The original
 * sampled whatever lay in texture memory; a texture that no uploaded set holds (x2_draw_texture
 * reported it) is not drawn. */
static int grHasTexture(const GrPacket *packet) {
    return packet->frame != 0 && packet->state.texture.kind != ZR_TEXTURE_NONE;
}

/* The size in texels of the packet's texture. */
static void grTextureSize(const GrPacket *packet, int *width, int *height) {
    *width = ZR_GAME_WIDTH;
    *height = ZR_GAME_HEIGHT;
    if (packet->state.texture.kind == ZR_TEXTURE_IMAGE && packet->state.texture.image != 0) {
        zr_image_size(packet->state.texture.image, width, height);
    }
    if (*width <= 0) {
        *width = 1;
    }
    if (*height <= 0) {
        *height = 1;
    }
}

static uint32_t grColor(const unsigned char color[4]) {
    return (uint32_t)color[0] | (uint32_t)color[1] << 8 | (uint32_t)color[2] << 16 | (uint32_t)color[3] << 24;
}

/* A vertex at a position of the original's drawing space (sixteenths of a pixel with the
 * drawing origin added), at depth z. */
static void grVertex(Zr2dVertex *vertex, int x, int y, int z, uint32_t rgba) {
    memset(vertex, 0, sizeof(*vertex));
    vertex->x = X2_DRAW_X(x);
    vertex->y = X2_DRAW_Y(y);
    vertex->z = (uint32_t)z & 0xFFFFFFu;
    vertex->rgba = rgba;
    vertex->q = 1.0f;
    vertex->fog = 255;
}

/* A point of a primitive: in screen pixels without a matrix, projected with one. Returns
 * whether the point lies outside the view. */
static int grPoint(Zr2dVertex *vertex, const Vector4 *point, Matrix4 matrix, uint32_t rgba, float *q) {
    GrScreenVertex screen;
    int clipFlags = 0;
    float inverse = 1.0f;

    if (matrix == 0) {
        screen.x = (int)point->x * 16 + (X2_DRAW_ORIGIN_X << 4);
        screen.y = (int)point->y * 16 + (X2_DRAW_ORIGIN_Y << 4);
        screen.z = (int)point->z;
        screen.flags = 0;
    } else {
        inverse = x2_grRotTransPers(&screen, matrix, point, &clipFlags);
    }
    grVertex(vertex, screen.x, screen.y, screen.z, rgba);
    if (q != 0) {
        *q = inverse;
    }
    return (screen.flags & GR_VERTEX_CLIPPED) != 0;
}

/* Draws the two triangles of a strip of four corners, leaving out each triangle whose last
 * corner is outside the view, as the original's mark on that corner did. */
static void grStrip4(GrPacket *packet, const Zr2dVertex corners[4], const int clipped[4]) {
    Zr2dVertex triangles[6];
    int count = 0;
    int i;

    for (i = 2; i < 4; i++) {
        if (clipped[i]) {
            continue;
        }
        triangles[count++] = corners[i - 2];
        triangles[count++] = corners[i - 1];
        triangles[count++] = corners[i];
    }
    if (count != 0) {
        zr_2d_triangles(packet->frame, triangles, count);
    }
}

/* The openers and closers framed a group of primitives in the original's records. The
 * primitives are drawn as they are put, so there is nothing to open or close. */
void x2_grOpenF2(GrPacket *packet) {
    (void)packet;
}

void x2_grCloseF2(void) {}

void x2_grOpenF4(GrPacket *packet) {
    (void)packet;
}

void x2_grCloseF4(void) {}

void x2_grOpenFT4(GrPacket *packet) {
    (void)packet;
}

void x2_grCloseFT4(void) {}

void x2_grOpenFT4STQ(GrPacket *packet) {
    (void)packet;
}

void x2_grCloseFT4STQ(void) {}

void x2_grOpenSpr(GrPacket *packet) {
    (void)packet;
}

void x2_grCloseSpr(void) {}

/* Draws a line in one colour, with the packet's blend. Without a matrix the points are screen
 * pixels. */
void x2_grPutF2(GrPacket *packet, GrF2Vertices *line, Matrix4 matrix) {
    Zr2dVertex vertices[2];
    int clipped = 0;
    int i;

    for (i = 0; i < 2; i++) {
        clipped = grPoint(&vertices[i], &line->points[i], matrix, grColor(line->color), 0);
    }
    packet->count += 2;
    if (packet->frame == 0 || clipped) {
        return;
    }
    grSendState(packet, 0);
    zr_2d_lines(packet->frame, vertices, 2);
}

/* Draws a quad in one colour: the corners in the order of a strip. */
void x2_grPutF4(GrPacket *packet, GrF4Vertices *quad, Matrix4 matrix) {
    Zr2dVertex vertices[4];
    int clipped[4];
    int i;

    for (i = 0; i < 4; i++) {
        clipped[i] = grPoint(&vertices[i], &quad->points[i], matrix, grColor(quad->color), 0);
    }
    packet->count += 4;
    if (packet->frame == 0) {
        return;
    }
    grSendState(packet, 0);
    grStrip4(packet, vertices, clipped);
}

/* Draws a textured quad: grPutF4 with the texel position of each corner. The positions
 * without a matrix keep their fraction here. */
void x2_grPutFT4(GrPacket *packet, GrFT4STQVertices *quad, Matrix4 matrix) {
    Zr2dVertex vertices[4];
    int clipped[4];
    int width;
    int height;
    int i;

    packet->count += 4;
    if (!grHasTexture(packet)) {
        return;
    }
    grTextureSize(packet, &width, &height);
    for (i = 0; i < 4; i++) {
        const Vector4 *point = &quad->points[i];

        if (matrix == 0) {
            grVertex(&vertices[i], (int)(point->x * 16.0f + (X2_DRAW_ORIGIN_X << 4)),
                     (int)(point->y * 16.0f + (X2_DRAW_ORIGIN_Y << 4)), (int)point->z, grColor(quad->color));
            clipped[i] = 0;
        } else {
            clipped[i] = grPoint(&vertices[i], point, matrix, grColor(quad->color), 0);
        }
        /* The original sent the texel position in sixteenths, as an unsigned integer. */
        vertices[i].s = (float)(unsigned int)zgs_console_to_uint(quad->s[i] * 16.0f) / (16.0f * (float)width);
        vertices[i].t = (float)(unsigned int)zgs_console_to_uint(quad->t[i] * 16.0f) / (16.0f * (float)height);
    }
    grSendState(packet, 1);
    grStrip4(packet, vertices, clipped);
}

/*
 * Draws a textured quad with normalised texture positions, projected with the matrix. The
 * perspective weight of each corner is the reciprocal W that grRotTransPers returns for it.
 * The original drew this kind without blending.
 */
void x2_grPutFT4STQ(GrPacket *packet, GrFT4STQVertices *quad, Matrix4 matrix) {
    Zr2dVertex vertices[4];
    int clipped[4];
    ZrState state;
    float q;
    int i;

    packet->count += 4;
    if (!grHasTexture(packet)) {
        return;
    }
    for (i = 0; i < 4; i++) {
        clipped[i] = grPoint(&vertices[i], &quad->points[i], matrix, grColor(quad->color), &q);
        vertices[i].s = quad->s[i];
        vertices[i].t = quad->t[i];
        vertices[i].q = q;
    }
    state = packet->state;
    state.blend = ZR_BLEND_NONE;
    zr_2d_set_state(packet->frame, &state);
    packet->stateSent = 0;
    grStrip4(packet, vertices, clipped);
}

/*
 * Draws a textured rectangle between two corners with their texels, in the colour of the
 * sprite and the packet's state. flag 0 takes the corners as screen pixels, otherwise as
 * positions of the original's drawing space.
 */
void x2_grPutSpr(GrPacket *packet, GrSpr *prim, int flag) {
    Zr2dVertex corners[2];
    unsigned char color[4];
    int width;
    int height;
    int i;

    packet->count += 2;
    if (!grHasTexture(packet)) {
        return;
    }
    grTextureSize(packet, &width, &height);
    color[0] = prim->col.rgba.r;
    color[1] = prim->col.rgba.g;
    color[2] = prim->col.rgba.b;
    color[3] = prim->col.rgba.a;
    for (i = 0; i < 2; i++) {
        const Vector4 *v = &prim->vertex[i];

        if (flag == 0) {
            grVertex(&corners[i], (int)v->x * 16 + (X2_DRAW_ORIGIN_X << 4), (int)v->y * 16 + (X2_DRAW_ORIGIN_Y << 4),
                     (int)v->z, grColor(color));
        } else {
            grVertex(&corners[i], (int)v->x, (int)v->y, (int)v->z, grColor(color));
        }
        corners[i].s = (float)prim->u[i] / (float)width;
        corners[i].t = (float)prim->v[i] / (float)height;
    }
    grSendState(packet, 1);
    if (x2_symbols_xbox() && packet->state.texture.kind == ZR_TEXTURE_IMAGE) {
        /* A button of the console's set that the Xbox set shows from its copy of the picture. */
        uint32_t rgba = corners[1].rgba;
        ZrImage *copy = x2_symbols_sprite_image(packet->state.texture.image, prim->u[0], prim->v[0], prim->u[1],
                                                prim->v[1], &rgba);
        if (copy) {
            ZrState shown = packet->state;
            shown.texture.image = copy;
            corners[0].rgba = corners[1].rgba = rgba;
            zr_2d_set_state(packet->frame, &shown);
            zr_2d_sprite(packet->frame, corners);
            zr_2d_set_state(packet->frame, &packet->state);
            return;
        }
    }
    zr_2d_sprite(packet->frame, corners);
}

/* The primitives are drawn as they are put, so nothing is left to send. */
void x2_grPacketSend(GrPacket *packet) {
    (void)packet;
}
