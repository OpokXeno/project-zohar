/* The 2D draws of the game on the render services (x3_draw.h). */
#include "x3_draw.h"

#include "x3_balloon.h"
#include "x3_frame.h"
#include "x3_picture.h"
#include "x3_symbols.h"
#include "zohar/zlog.h"

#include <string.h>

/* The base of the texture area in blocks, which the places of the uploaded sets count from. The
 * original's render state keeps it in pages of 32 blocks (main/gr_screen.h). */
extern unsigned int x3_draw_texture_base_blocks(void);

#define DRAW_BATCH 96

static int draw_log(void) {
    return zlog_channel("x3.draw");
}

void x3_draw_state(ZrState *state) {
    zr_state_default(state);
}

void x3_draw_blend(ZrState *state, int a, int b, int c, int d, int fix) {
    static int reported;

    state->fixed_alpha = (uint8_t)fix;
    if (a == b) {
        state->blend = d == 0 ? ZR_BLEND_NONE : d == 1 ? ZR_BLEND_KEEP : ZR_BLEND_ZERO;
    } else if (a == 0 && b == 1 && d == 1) {
        state->blend = c == 2 ? ZR_BLEND_FIXED : c == 1 ? ZR_BLEND_BY_DEST_ALPHA : ZR_BLEND_NORMAL;
    } else if (a == 0 && b == 2 && d == 1) {
        state->blend = c == 2 ? ZR_BLEND_FIXED_ADD : c == 1 ? ZR_BLEND_ADD_BY_DEST_ALPHA : ZR_BLEND_ADD;
    } else if (a == 2 && b == 0 && d == 1) {
        state->blend = c == 2 ? ZR_BLEND_FIXED_SUBTRACT : c == 1 ? ZR_BLEND_SUBTRACT_BY_DEST_ALPHA : ZR_BLEND_SUBTRACT;
    } else if (a == 1 && b == 2 && d == 2) {
        state->blend = c == 2 ? ZR_BLEND_DARKEN_FIXED : ZR_BLEND_DARKEN;
    } else if (a == 1 && b == 2 && c == 2 && d == 0) {
        state->blend = ZR_BLEND_DARKEN_FIXED_ADD;
    } else if (a == 0 && b == 1 && c == 0 && d == 2) {
        state->blend = ZR_BLEND_DIFFERENCE;
    } else if (a == 1 && b == 0 && c == 1 && d == 0) {
        state->blend = ZR_BLEND_DEST_ALPHA;
    } else if (a == 0 && b == 2 && c == 0 && d == 2) {
        state->blend = ZR_BLEND_SOURCE_BY_ALPHA;
    } else if (a == 0 && b == 2 && c == 2 && d == 2) {
        /* Cs * FIX / 128: exact for FIX 0 and 0x80 (sdvFlare.c passes FIX 0x80; x3_pageDrawBlend scales vertex colour). */
        state->blend = fix == 0 ? ZR_BLEND_ZERO : ZR_BLEND_NONE;
    } else if (a == 0 && b == 2 && c == 1 && d == 2) {
        /* Cs * Ad (x3_pageDrawBlendMode mode 7): exact when Ad is 1 or destination is black. */
        state->blend = ZR_BLEND_BY_DEST_ALPHA;
    } else {
        if (!reported) {
            reported = 1;
            zlog_write(draw_log(), ZLOG_WARN, "the blend (%d - %d) * %d + %d is drawn with normal blending", a, b, c,
                       d);
        }
        state->blend = ZR_BLEND_NORMAL;
    }
}

void x3_draw_test(ZrState *state, int alpha_on, int alpha_method, int alpha_ref, int alpha_fail, int dest_on,
                  int dest_mode, int depth_on, int depth_method) {
    static const uint8_t depth_tests[4] = {ZR_DEPTH_NEVER, ZR_DEPTH_ALWAYS, ZR_DEPTH_GEQUAL, ZR_DEPTH_GREATER};

    state->alpha_test = alpha_on ? (uint8_t)(alpha_method & 7) : ZR_ATEST_ALWAYS;
    state->alpha_ref = (uint8_t)alpha_ref;
    state->alpha_fail = (uint8_t)(alpha_fail & 3);
    state->mask_test = !dest_on ? ZR_MASKTEST_NONE : dest_mode ? ZR_MASKTEST_WHERE_SET : ZR_MASKTEST_WHERE_CLEAR;
    state->depth_test = depth_on ? depth_tests[depth_method & 3] : ZR_DEPTH_ALWAYS;
}

void x3_draw_test_word(ZrState *state, uint32_t test) {
    x3_draw_test(state, (int)(test & 1), (int)((test >> 1) & 7), (int)((test >> 4) & 0xFF), (int)((test >> 12) & 3),
                 (int)((test >> 14) & 1), (int)((test >> 15) & 1), (int)((test >> 16) & 1), (int)((test >> 17) & 3));
}

void x3_draw_depth_write(ZrState *state, int on) {
    state->depth_write = on != 0;
}

void x3_draw_scissor(ZrState *state, int x0, int x1, int y0, int y1) {
    if (x1 < x0 || y1 < y0)
        return;
    state->scissor_enable = 1;
    state->scissor[0] = (int16_t)x0;
    state->scissor[1] = (int16_t)y0;
    state->scissor[2] = (int16_t)(x1 - x0 + 1);
    state->scissor[3] = (int16_t)(y1 - y0 + 1);
}

int x3_draw_texture(ZrState *state, unsigned int base_block, unsigned int buffer_width, unsigned int pixel_format,
                    unsigned int palette_block, int texture_alpha, int texture_function, int *width, int *height) {
    unsigned int area = x3_draw_texture_base_blocks();
    int indexed = pixel_format == ZGS_TEXTURE_FORMAT_INDEX_8 || pixel_format == ZGS_TEXTURE_FORMAT_INDEX_4;
    int w = 0, h = 0;
    ZrImage *image;

    image =
        x3_picture_uploaded_image(base_block - area, buffer_width, pixel_format, indexed, palette_block - area, &w, &h);
    if (!image && indexed)
        image = x3_picture_uploaded_image(base_block - area, buffer_width, pixel_format, 0, 0, &w, &h);
    if (width)
        *width = w;
    if (height)
        *height = h;
    /* 24-bit textures (PSMCT24, format 1) carry no alpha channel on the console; ignore texel alpha. */
    state->texture_alpha = texture_alpha != 0 && pixel_format != 1;
    state->texture_function = (uint8_t)(texture_function & 3);
    if (!image) {
        static unsigned int reported[16];
        static int reported_count;
        int i;

        for (i = 0; i < reported_count; i++)
            if (reported[i] == base_block)
                break;
        if (i == reported_count && reported_count < 16) {
            reported[reported_count++] = base_block;
            zlog_write(draw_log(), ZLOG_WARN,
                       "no uploaded texture set has a picture at block %u of the texture area (width %u, format %u)",
                       base_block - area, buffer_width, pixel_format);
        }
        state->texture.kind = ZR_TEXTURE_NONE;
        state->texture.image = 0;
        return 0;
    }
    state->texture.kind = ZR_TEXTURE_IMAGE;
    state->texture.image = image;
    return 1;
}

int x3_draw_texture_word(ZrState *state, uint64_t tex0, int *width, int *height) {
    return x3_draw_texture(state, (unsigned int)(tex0 & 0x3FFF), (unsigned int)((tex0 >> 14) & 0x3F),
                           (unsigned int)((tex0 >> 20) & 0x3F), (unsigned int)((tex0 >> 37) & 0x3FFF),
                           (int)((tex0 >> 34) & 1), (int)((tex0 >> 35) & 3), width, height);
}

void x3_draw_filter(ZrState *state, int linear) {
    state->filter_linear = linear != 0;
}

static void draw_vertex(Zr2dVertex *out, const X3DrawVertex *in, int width, int height) {
    memset(out, 0, sizeof(*out));
    out->x = in->x;
    out->y = in->y;
    out->z = in->z & 0xFFFFFFu;
    out->rgba = in->rgba;
    out->q = 1.0f;
    out->fog = 255;
    if (width > 0 && height > 0) {
        out->s = (float)in->u / (16.0f * (float)width);
        out->t = (float)in->v / (16.0f * (float)height);
    }
}

void x3_draw_primitives(const ZrState *state, int kind, const X3DrawVertex *vertices, int count, int width,
                        int height) {
    ZrFrame *frame = x3_frame_current();
    ZrState masked;
    Zr2dVertex batch[DRAW_BATCH];
    int used = 0;
    int i;

    if (!frame || count <= 0)
        return;
    if (x3_balloonWorkRgbOnly()) {
        masked = *state;
        masked.color_mask &= (uint8_t)~ZR_WRITE_A;
        state = &masked;
    }
    zr_2d_set_state(frame, state);
    switch (kind) {
    case X3_DRAW_SPRITES:
        for (i = 0; i + 1 < count; i += 2) {
            Zr2dVertex corners[2];

            draw_vertex(&corners[0], &vertices[i], width, height);
            draw_vertex(&corners[1], &vertices[i + 1], width, height);
            corners[0].rgba = corners[1].rgba;
            corners[0].z = corners[1].z;
            if (x3_symbols_xbox() && state->texture.kind == ZR_TEXTURE_IMAGE) {
                /* A button of the console's set that the Xbox set shows from its copy of the picture. */
                uint32_t rgba = corners[1].rgba;
                ZrImage *copy = x3_symbols_sprite_image(state->texture.image, vertices[i].u >> 4, vertices[i].v >> 4,
                                                        vertices[i + 1].u >> 4, vertices[i + 1].v >> 4, &rgba);
                if (copy) {
                    ZrState shown = *state;
                    shown.texture.image = copy;
                    corners[0].rgba = corners[1].rgba = rgba;
                    zr_2d_set_state(frame, &shown);
                    zr_2d_sprite(frame, corners);
                    zr_2d_set_state(frame, state);
                    continue;
                }
            }
            zr_2d_sprite(frame, corners);
        }
        break;
    case X3_DRAW_POINTS:
        for (i = 0; i < count; i++) {
            Zr2dVertex corners[2];

            draw_vertex(&corners[0], &vertices[i], width, height);
            corners[1] = corners[0];
            corners[1].x += 16;
            corners[1].y += 16;
            zr_2d_sprite(frame, corners);
        }
        break;
    case X3_DRAW_LINES:
    case X3_DRAW_LINE_STRIP:
        for (i = 0; i + 1 < count; i += kind == X3_DRAW_LINES ? 2 : 1) {
            draw_vertex(&batch[0], &vertices[i], width, height);
            draw_vertex(&batch[1], &vertices[i + 1], width, height);
            zr_2d_lines(frame, batch, 2);
        }
        break;
    case X3_DRAW_TRIANGLES:
        for (i = 0; i + 2 < count; i += 3) {
            draw_vertex(&batch[used++], &vertices[i], width, height);
            draw_vertex(&batch[used++], &vertices[i + 1], width, height);
            draw_vertex(&batch[used++], &vertices[i + 2], width, height);
            if (used + 3 > DRAW_BATCH) {
                zr_2d_triangles(frame, batch, used);
                used = 0;
            }
        }
        if (used)
            zr_2d_triangles(frame, batch, used);
        break;
    case X3_DRAW_TRIANGLE_STRIP:
    case X3_DRAW_TRIANGLE_FAN:
        for (i = 0; i + 2 < count; i++) {
            draw_vertex(&batch[used++], &vertices[kind == X3_DRAW_TRIANGLE_FAN ? 0 : i], width, height);
            draw_vertex(&batch[used++], &vertices[i + 1], width, height);
            draw_vertex(&batch[used++], &vertices[i + 2], width, height);
            if (used + 3 > DRAW_BATCH) {
                zr_2d_triangles(frame, batch, used);
                used = 0;
            }
        }
        if (used)
            zr_2d_triangles(frame, batch, used);
        break;
    default: break;
    }
}

void x3_draw_fill(const ZrState *state, int x0, int y0, int x1, int y1, uint32_t z, uint32_t rgba) {
    X3DrawVertex corners[2];

    memset(corners, 0, sizeof(corners));
    corners[0].x = x0 << 4;
    corners[0].y = y0 << 4;
    corners[1].x = x1 << 4;
    corners[1].y = y1 << 4;
    corners[0].z = corners[1].z = z;
    corners[0].rgba = corners[1].rgba = rgba;
    x3_draw_primitives(state, X3_DRAW_SPRITES, corners, 2, 0, 0);
}

/* The runs of one axis of a region sprite: each covers `length` pixels from `at` and shows the
 * texels from `texel` on, or the single texel `texel` when `flat`. */
typedef struct RegionRun {
    int at, length, texel, flat;
} RegionRun;

#define REGION_RUNS 64

static int region_runs(RegionRun *runs, int pixels, int texel, int repeat, int limit) {
    int count = 0, at = 0;

    if (repeat) {
        int tile = limit + 1;

        if (tile <= 0)
            tile = 1;
        while (at < pixels && count < REGION_RUNS) {
            int start = (texel + at) & limit;
            int length = tile - start;

            if (length > pixels - at)
                length = pixels - at;
            runs[count].at = at;
            runs[count].length = length;
            runs[count].texel = start;
            runs[count].flat = 0;
            count++;
            at += length;
        }
    } else {
        int inside = limit + 1 - texel;

        if (inside > pixels)
            inside = pixels;
        if (inside > 0) {
            runs[count].at = 0;
            runs[count].length = inside;
            runs[count].texel = texel;
            runs[count].flat = 0;
            count++;
            at = inside;
        }
        if (at < pixels) {
            runs[count].at = at;
            runs[count].length = pixels - at;
            runs[count].texel = limit;
            runs[count].flat = 1;
            count++;
        }
    }
    return count;
}

void x3_draw_sprite_region(const ZrState *state, int x0, int y0, int x1, int y1, int u, int v, int repeat, int u_limit,
                           int v_limit, uint32_t z, uint32_t rgba, int width, int height) {
    RegionRun across[REGION_RUNS], down[REGION_RUNS];
    int step_x = x1 < x0 ? -1 : 1, step_y = y1 < y0 ? -1 : 1;
    int columns = region_runs(across, (x1 - x0) * step_x, u, repeat, u_limit);
    int rows = region_runs(down, (y1 - y0) * step_y, v, repeat, v_limit);
    int row, column;

    for (row = 0; row < rows; row++) {
        for (column = 0; column < columns; column++) {
            X3DrawVertex corners[2];

            memset(corners, 0, sizeof(corners));
            corners[0].x = (x0 + step_x * across[column].at) << 4;
            corners[1].x = (x0 + step_x * (across[column].at + across[column].length)) << 4;
            corners[0].y = (y0 + step_y * down[row].at) << 4;
            corners[1].y = (y0 + step_y * (down[row].at + down[row].length)) << 4;
            /* A flat run shows the middle of its one texel. */
            corners[0].u = across[column].flat ? (across[column].texel << 4) + 8 : across[column].texel << 4;
            corners[1].u = across[column].flat ? corners[0].u : (across[column].texel + across[column].length) << 4;
            corners[0].v = down[row].flat ? (down[row].texel << 4) + 8 : down[row].texel << 4;
            corners[1].v = down[row].flat ? corners[0].v : (down[row].texel + down[row].length) << 4;
            corners[0].z = corners[1].z = z;
            corners[0].rgba = corners[1].rgba = rgba;
            x3_draw_primitives(state, X3_DRAW_SPRITES, corners, 2, width, height);
        }
    }
}
