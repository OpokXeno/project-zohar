/* Helpers for the screens of the field loop (main/game_pause_disp.c, game_defocus.c,
 * game_bg_draw_type.c, game_radar.c, game_over.c, game_disk_change.c, game_snap_shot.c).
 *
 * These screens built their primitives in the original's drawing space, where the 512 by
 * 448 picture starts at (1792, 1824) and positions have 4 fraction bits. The helpers keep
 * those numbers in the game code and take the origin out when they hand a vertex to the
 * render services, as the font module does. */
#ifndef X1_FIELD_SCREENS_H
#define X1_FIELD_SCREENS_H

#include <stdint.h>

#include "x1_frame.h"
#include "zohar/zr.h"

/* The picture's origin in the drawing space, in sixteenths of a pixel. */
#define X1_SCREEN_ORIGIN_X 0x7000
#define X1_SCREEN_ORIGIN_Y 0x7200

/* The frame being built, or null in a program without a picture (a headless run). */
ZrFrame *x1_screen_frame(void);

/* A depth of the original for the 24-bit depth of the render services. The original's depth
 * buffer had 24 bits and a larger value written to it became the largest one. */
uint32_t x1_screen_depth(uint32_t z);

/* A color with red in the low byte, alpha on the original scale. */
uint32_t x1_screen_rgba(unsigned int red, unsigned int green, unsigned int blue, unsigned int alpha);

/* A vertex at (x, y) of the drawing space (4 fraction bits, origin included). s and t are
 * normalised texture coordinates, q is 1. */
void x1_screen_vertex(Zr2dVertex *vertex, int x, int y, uint32_t z, uint32_t rgba, float s, float t);

/* A vertex given in pixels of the picture with 4 fraction bits (origin already taken out). */
void x1_screen_vertex_local(Zr2dVertex *vertex, int x, int y, uint32_t z, uint32_t rgba, float s, float t);

#endif
