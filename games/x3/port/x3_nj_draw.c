/* The primitive builder of the nj 2D layer (x3_nj_draw.h). */
#include "x3_nj_draw.h"

#include <string.h>

/* The base block of the menu atlas is the texture base of the render state block. */
#include "main/xgl_render.h"
#include "x3_frame.h"

/* The menu atlas: 1024 texels wide (16 buffer units), 8 bits a texel. */
#define NJB_ATLAS_BUFFER_WIDTH 16
#define NJB_ATLAS_FORMAT 0x13
#define NJB_BLOCKS_PER_BASE 32

void x3_njb_init(X3NjBuilder *builder) {
    memset(builder, 0, sizeof(*builder));
    x3_draw_state(&builder->state);
    x3_draw_depth_write(&builder->state, 1);
    x3_draw_test(&builder->state, 0, 0, 0, 0, 0, 0, 0, 0);
    x3_draw_scissor(&builder->state, 0, 0x1FF, 0, 0x1BF);
}

void x3_njb_blend_word(X3NjBuilder *builder, uint64_t alpha) {
    x3_draw_blend(&builder->state, (int)(alpha & 3), (int)((alpha >> 2) & 3), (int)((alpha >> 4) & 3),
                  (int)((alpha >> 6) & 3), (int)((alpha >> 32) & 0xFF));
}

void x3_njb_test_word(X3NjBuilder *builder, uint32_t test) {
    x3_draw_test_word(&builder->state, test);
}

void x3_njb_scissor(X3NjBuilder *builder, int x0, int x1, int y0, int y1) {
    x3_draw_scissor(&builder->state, x0, x1, y0, y1);
}

void x3_njb_depth_write(X3NjBuilder *builder, int on) {
    x3_draw_depth_write(&builder->state, on);
}

int x3_njb_atlas(X3NjBuilder *builder, unsigned int clut_offset) {
    unsigned int base = (unsigned int)x3_gRenderStateBlock.texture_base * NJB_BLOCKS_PER_BASE;

    return x3_draw_texture(&builder->state, base, NJB_ATLAS_BUFFER_WIDTH, NJB_ATLAS_FORMAT, base + clut_offset, 1, 0,
                           &builder->texture_width, &builder->texture_height);
}

int x3_njb_texture_word(X3NjBuilder *builder, uint64_t tex0) {
    return x3_draw_texture_word(&builder->state, tex0, &builder->texture_width, &builder->texture_height);
}

/* Hands the output list over. */
static void flush_out(X3NjBuilder *builder) {
    if (builder->out_count > 0) {
        x3_frame_layer_begin(ZR_LAYER_INTERFACE);
        x3_draw_primitives(&builder->state, builder->out_kind, builder->out, builder->out_count, builder->texture_width,
                           builder->texture_height);
        x3_frame_layer_end();
    }
    builder->out_count = 0;
}

/* Makes room for count more vertices of the given output kind. */
static X2DrawVertex *reserve(X3NjBuilder *builder, int out_kind, int count) {
    if (builder->out_count > 0 && (builder->out_kind != out_kind || builder->out_count + count > X3_NJB_CAPACITY)) {
        flush_out(builder);
    }
    builder->out_kind = out_kind;
    builder->out_count += count;
    return &builder->out[builder->out_count - count];
}

void x3_njb_begin(X3NjBuilder *builder, int kind, int smooth) {
    builder->kind = kind;
    builder->smooth = smooth;
    builder->held = 0;
}

void x3_njb_color(X3NjBuilder *builder, uint32_t rgba) {
    builder->rgba = rgba;
}

void x3_njb_uv(X3NjBuilder *builder, int u, int v) {
    builder->u = u;
    builder->v = v;
}

/* Adds the vertex to the primitive and draws what it completes when kick is set. */
static void add_vertex(X3NjBuilder *builder, uint32_t x, uint32_t y, uint32_t z, int kick) {
    X2DrawVertex vertex;
    X2DrawVertex *out;

    vertex.x = X3_DRAW_X(x);
    vertex.y = X3_DRAW_Y(y);
    vertex.z = z & 0xFFFFFFu;
    vertex.rgba = builder->rgba;
    vertex.u = builder->u;
    vertex.v = builder->v;
    if (builder->held == 0) {
        builder->first = vertex;
    }
    builder->recent[0] = builder->recent[1];
    builder->recent[1] = builder->recent[2];
    builder->recent[2] = vertex;
    builder->held++;
    if (!kick) {
        return;
    }
    switch (builder->kind) {
    case X3_NJB_POINTS:
        out = reserve(builder, X3_DRAW_POINTS, 1);
        out[0] = vertex;
        break;
    case X3_NJB_LINES:
        if (builder->held >= 2 && (builder->held & 1) == 0) {
            out = reserve(builder, X3_DRAW_LINES, 2);
            out[0] = builder->recent[1];
            out[1] = vertex;
            if (!builder->smooth) {
                out[0].rgba = vertex.rgba;
            }
        }
        break;
    case X3_NJB_LINE_STRIP:
        if (builder->held >= 2) {
            out = reserve(builder, X3_DRAW_LINES, 2);
            out[0] = builder->recent[1];
            out[1] = vertex;
            if (!builder->smooth) {
                out[0].rgba = vertex.rgba;
            }
        }
        break;
    case X3_NJB_TRIANGLES:
        if (builder->held >= 3 && builder->held % 3 == 0) {
            out = reserve(builder, X3_DRAW_TRIANGLES, 3);
            out[0] = builder->recent[0];
            out[1] = builder->recent[1];
            out[2] = vertex;
            if (!builder->smooth) {
                out[0].rgba = out[1].rgba = vertex.rgba;
            }
        }
        break;
    case X3_NJB_TRIANGLE_STRIP:
        if (builder->held >= 3) {
            out = reserve(builder, X3_DRAW_TRIANGLES, 3);
            out[0] = builder->recent[0];
            out[1] = builder->recent[1];
            out[2] = vertex;
            if (!builder->smooth) {
                out[0].rgba = out[1].rgba = vertex.rgba;
            }
        }
        break;
    case X3_NJB_TRIANGLE_FAN:
        if (builder->held >= 3) {
            out = reserve(builder, X3_DRAW_TRIANGLES, 3);
            out[0] = builder->first;
            out[1] = builder->recent[1];
            out[2] = vertex;
            if (!builder->smooth) {
                out[0].rgba = out[1].rgba = vertex.rgba;
            }
        }
        break;
    case X3_NJB_SPRITES:
        if (builder->held >= 2 && (builder->held & 1) == 0) {
            out = reserve(builder, X3_DRAW_SPRITES, 2);
            out[0] = builder->recent[1];
            out[1] = vertex;
        }
        break;
    }
}

void x3_njb_vertex(X3NjBuilder *builder, uint32_t x, uint32_t y, uint32_t z) {
    add_vertex(builder, x, y, z, 1);
}

void x3_njb_vertex_held(X3NjBuilder *builder, uint32_t x, uint32_t y, uint32_t z) {
    add_vertex(builder, x, y, z, 0);
}

void x3_njb_end(X3NjBuilder *builder) {
    flush_out(builder);
}
