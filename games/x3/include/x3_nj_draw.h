/* The primitive builder of the nj 2D layer.
 *
 * The planes, gauges and window frames of the nj layer drew by writing lists of drawing registers by hand: a primitive
 * type, a colour, texture coordinates and vertices, some of which were written without starting the draw. The builder
 * takes the same values one at a time and turns them into the draws of x3_draw.h. A strip, a fan or a list of
 * triangles is cut into triangles as the original's rasteriser cut it, a vertex that is held (written without a
 * kick) only joins the vertices that the next kicking vertex completes a triangle or a line with.
 *
 * Coordinates are the original's vertex values: sixteenths of a pixel with the drawing origin added (the picture's
 * top left corner lay at 1792, 1824, sixteen times that). Colours have red in the low byte and alpha on the original
 * scale (128 is 1.0). Depth is the original's, of which the low 24 bits count. */
#ifndef X3_NJ_DRAW_H
#define X3_NJ_DRAW_H

#include "x3_draw.h"

#include <stdint.h>

/* The most vertices one builder holds before it hands them over. */
#define X3_NJB_CAPACITY 192

/* The kinds of primitive, by the original's numbers (the low three bits of the primitive word). */
enum {
    X3_NJB_POINTS = 0,
    X3_NJB_LINES = 1,
    X3_NJB_LINE_STRIP = 2,
    X3_NJB_TRIANGLES = 3,
    X3_NJB_TRIANGLE_STRIP = 4,
    X3_NJB_TRIANGLE_FAN = 5,
    X3_NJB_SPRITES = 6
};

typedef struct X3NjBuilder {
    ZrState state;     /* the state the draws are made with: set it before the first vertex */
    int texture_width; /* the size of the texture of the state, 0 without one */
    int texture_height;
    int kind;               /* X3_NJB_ of the primitive being built */
    int smooth;             /* 1: every vertex has its own colour, 0: the kicking vertex's colour is the primitive's */
    uint32_t rgba;          /* the colour the next vertex takes */
    int32_t u, v;           /* the texture coordinates the next vertex takes, in sixteenths of a texel */
    int held;               /* vertices of the primitive so far */
    X2DrawVertex recent[3]; /* the last vertices of the primitive, oldest first */
    X2DrawVertex first;     /* the first vertex of a fan */
    int out_kind;           /* what out holds: X3_DRAW_TRIANGLES, X3_DRAW_LINES or X3_DRAW_SPRITES */
    int out_count;
    X2DrawVertex out[X3_NJB_CAPACITY];
} X3NjBuilder;

/* Starts a builder with a state that draws opaque, without tests, over the whole picture, and no texture. */
void x3_njb_init(X3NjBuilder *builder);
/* The blend from the original's alpha word (the four selectors in the low byte, the constant in bits 32 to 39). */
void x3_njb_blend_word(X3NjBuilder *builder, uint64_t alpha);
/* The tests from the original's test word (x3_draw_test_word). */
void x3_njb_test_word(X3NjBuilder *builder, uint32_t test);
/* The area drawn into, in pixels of the picture, both ends inclusive. */
void x3_njb_scissor(X3NjBuilder *builder, int x0, int x1, int y0, int y1);
/* Whether depth is written. */
void x3_njb_depth_write(X3NjBuilder *builder, int on);
/* The picture of the menu atlas with the palette at clut_offset blocks from the atlas's own palette base. The
 * atlas is the 1024 wide 8 bit picture the menu sprites are cut from. Returns 0 when no uploaded picture is there. */
int x3_njb_atlas(X3NjBuilder *builder, unsigned int clut_offset);
/* The texture of the original's texture word. */
int x3_njb_texture_word(X3NjBuilder *builder, uint64_t tex0);

/* Begins a primitive of the given kind. smooth is the original's Gouraud bit. */
void x3_njb_begin(X3NjBuilder *builder, int kind, int smooth);
/* The colour of the following vertices (red in the low byte, alpha on the original scale). */
void x3_njb_color(X3NjBuilder *builder, uint32_t rgba);
/* The texture coordinates of the following vertices, in sixteenths of a texel. */
void x3_njb_uv(X3NjBuilder *builder, int u, int v);
/* A vertex that draws. x and y are the original's register values (sixteenths, origin added). */
void x3_njb_vertex(X3NjBuilder *builder, uint32_t x, uint32_t y, uint32_t z);
/* A vertex that only joins the primitive without drawing. */
void x3_njb_vertex_held(X3NjBuilder *builder, uint32_t x, uint32_t y, uint32_t z);
/* Draws what the builder holds. */
void x3_njb_end(X3NjBuilder *builder);

/* The original's conversion of a pixel position to a vertex register value: (value + origin) * 16, as an
 * unsigned integer. A negative value gives 0. */
static inline uint64_t x3_njb_fixed(float value) {
    return zgs_console_to_ulong(value);
}

#endif
