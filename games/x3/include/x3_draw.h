/* The 2D draws of the game on the render services.
 *
 * The original's 2D drawing wrote lists of drawing registers by hand: a blend equation, the
 * tests, a texture named by its place in texture memory, and vertices with the drawing origin
 * added. The functions here take those values as the game's code computes them and turn them
 * into a state and vertices of the render services, so that a place in the game that had such a
 * list has one call here instead.
 *
 * Coordinates: the original's vertices are in sixteenths of a pixel with the drawing origin
 * added (the picture's top left corner lay at 1792, 1824, sixteen times that in a register).
 * X3_DRAW_X and X3_DRAW_Y take the origin away from a register value. Texture coordinates are
 * texels in sixteenths. Depth has 24 bits, larger is nearer. Colours have red in the low byte
 * and alpha on the original's scale (128 is 1.0). */
#ifndef X3_DRAW_H
#define X3_DRAW_H

#include "zohar/zr.h"

#include <stdint.h>

/* The drawing origin, in pixels. */
#define X3_DRAW_ORIGIN_X 1792
#define X3_DRAW_ORIGIN_Y 1824
/* A vertex coordinate of the original (sixteenths, origin added) as one of the picture. */
#define X3_DRAW_X(value) ((int32_t)(value) - (X3_DRAW_ORIGIN_X << 4))
#define X3_DRAW_Y(value) ((int32_t)(value) - (X3_DRAW_ORIGIN_Y << 4))

/* The kinds of primitive, by the original's numbers. */
enum {
    X3_DRAW_POINTS = 0,
    X3_DRAW_LINES = 1,
    X3_DRAW_LINE_STRIP = 2,
    X3_DRAW_TRIANGLES = 3,
    X3_DRAW_TRIANGLE_STRIP = 4,
    X3_DRAW_TRIANGLE_FAN = 5,
    X3_DRAW_SPRITES = 6
};

/* One vertex: x and y in sixteenths of a pixel of the picture (origin taken away), u and v in
 * sixteenths of a texel. */
typedef struct X3DrawVertex {
    int32_t x, y;
    uint32_t z;
    uint32_t rgba;
    int32_t u, v;
} X3DrawVertex;
/* The name the copy from Episode II gave the type, which files of other groups still use. */
typedef X3DrawVertex X2DrawVertex;

/* A state with nothing set: opaque, no tests, no texture, everything written. */
void x3_draw_state(ZrState *state);

/* The blend equation from the original's four selectors and its constant:
 * (A - B) * C + D with A, B, D one of 0 the source colour, 1 the destination, 2 zero, and C one
 * of 0 the source alpha, 1 the destination alpha, 2 the constant. */
void x3_draw_blend(ZrState *state, int a, int b, int c, int d, int fix);

/* The tests, as the original's test word packs them: the alpha test (on, method 0 to 7, the
 * value compared with, what a failing pixel still writes: 0 nothing, 1 colour, 2 depth, 3 red,
 * green and blue), the test of the destination's top alpha bit (on, the bit value that passes)
 * and the depth test (on, method: 0 never, 1 always, 2 greater or equal, 3 greater). */
void x3_draw_test(ZrState *state, int alpha_on, int alpha_method, int alpha_ref, int alpha_fail, int dest_on,
                  int dest_mode, int depth_on, int depth_method);
/* The same from the packed word. */
void x3_draw_test_word(ZrState *state, uint32_t test);

/* Whether depth is written (the original's depth buffer register has a mask bit that stops it). */
void x3_draw_depth_write(ZrState *state, int on);

/* The rectangle draws are limited to, in pixels of the picture: x0, x1, y0, y1 inclusive. */
void x3_draw_scissor(ZrState *state, int x0, int x1, int y0, int y1);

/* The texture at a place of texture memory: its base and its palette's base in blocks (the
 * original's absolute values), the buffer width in units of 64 pixels, the pixel format, whether
 * the texture's alpha takes part, and the texture function (0 modulate, 1 decal, 2 and 3 the
 * highlights). The picture is found among the texture sets uploaded (x3_picture.h). Returns 1
 * and sets the state's texture and width and height (when not null), or 0 when nothing uploaded
 * lies there: the state is then without texture. */
int x3_draw_texture(ZrState *state, unsigned int base_block, unsigned int buffer_width, unsigned int pixel_format,
                    unsigned int palette_block, int texture_alpha, int texture_function, int *width, int *height);
/* The same from the packed texture word of the original. */
int x3_draw_texture_word(ZrState *state, uint64_t tex0, int *width, int *height);
/* Linear (1) or nearest (0) sampling. */
void x3_draw_filter(ZrState *state, int linear);

/* Draws a list of primitives. A sprite takes two vertices (opposite corners; its colour and
 * depth are the second vertex's), a line two, a triangle three; the strips and the fan are
 * drawn as the original assembled them. width and height are the texture's size in texels (0
 * when the state has no texture). */
void x3_draw_primitives(const ZrState *state, int kind, const X3DrawVertex *vertices, int count, int width,
                        int height);

/* One textured sprite that shows one texel a pixel, with the texture coordinates limited as the
 * original's two region modes limited them. Corners in pixels of the picture, x1 and y1
 * exclusive; x1 below x0 mirrors the piece. u and v are the texel at (x0, y0). With repeat
 * the texels wrap by the masks u_limit and v_limit (a tile of mask + 1 texels at the texture's
 * origin); else they stay within u to u_limit and v to v_limit, the edge texel going on. width
 * and height are the texture's size. */
void x3_draw_sprite_region(const ZrState *state, int x0, int y0, int x1, int y1, int u, int v, int repeat,
                           int u_limit, int v_limit, uint32_t z, uint32_t rgba, int width, int height);

/* One sprite without texture: corners in pixels of the picture, x1 and y1 exclusive. */
void x3_draw_fill(const ZrState *state, int x0, int y0, int x1, int y1, uint32_t z, uint32_t rgba);

#endif
