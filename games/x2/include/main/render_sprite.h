#ifndef INCLUDE_MAIN_RENDER_SPRITE_H
#define INCLUDE_MAIN_RENDER_SPRITE_H

#include "shared.h"

/* Functions of src/main/render_sprite.c that other files call. */

/* Draws a five-pass triangle strip of fillColour from (x0, y0) to (x1, y1), with transparent outer columns at both
 * ends. */
void x2_renderFadeBand(int x0, int y0, int x1, int y1, u32 fillColour);
void x2_renderSprite(int x, int y, int width, int height, int alpha);
void x2_renderSpriteClut(int x, int y, int width, int height, int clutOffset);
void x2_renderSpriteClutAlpha(int x, int y, int width, int height, int clutOffset, int alpha);

/* The second step of a draw that the original mixed by the destination's alpha, (Cs - Cd) * Ad + Cd, which the render
 * services do not have in that order: the caller copies the picture into the capture slot X2_FRAME_CAPTURE_WORK
 * (zr_target_capture) after the alpha is in place, then draws its sprite without blending and without writing alpha,
 * then calls this with the sprite's rectangle (sixteenths of a pixel, without the drawing origin): the copy is drawn
 * back over it with (Cd - Cs) * Ad + Cs, which leaves the sprite where the alpha is 0x80 and the old picture where it
 * is 0. */
void x2_renderBlendBackByDestAlpha(int x0, int y0, int x1, int y1);

#endif /* INCLUDE_MAIN_RENDER_SPRITE_H */
