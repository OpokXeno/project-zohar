/*
 * The textured quad of the shard field of the title and menu backdrop (src/main/shardField.c).
 *
 * The original drew each streak of the field as a quad of the work page (the text the font queue had drawn
 * there) through its direct queue: four projected corners with a colour and a perspective texture coordinate each,
 * additive blending, no depth write. The glue takes the four projected corners as the projection stored them
 * and draws the quad with the work page as its texture.
 */
#ifndef X3_SHARD_H
#define X3_SHARD_H

#include <stdint.h>

/* One projected corner: the fixed-point x, y and z of the projection (the drawing origin added) and the float w,
 * the perspective scale. The same layout as ScreenVector4. */
typedef struct X3ShardCorner {
    int32_t x;
    int32_t y;
    int32_t z;
    float w;
} X3ShardCorner;

/* Draws the quad of four corners as a fan: corners 0 and 1 take colourA, 2 and 3 colourB (red in the low byte, alpha
 * on the original's scale). The texture coordinates are u 0, 0.4, 0.4, 0 and v t0, t0, t1, t1 of the work page
 * (a texture of 512 by 512 texels), correct in perspective. Nothing is drawn without a frame or a work page. */
void x3_shardQuadDraw(const X3ShardCorner corners[4], uint32_t colourA, uint32_t colourB, float t0, float t1);

#endif
