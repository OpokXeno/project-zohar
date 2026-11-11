/* The pictures of the picture archives of the shooting game (data\nisimori\*.bxx).
 *
 * A picture archive holds one texture set and a table of named rectangles of it. The
 * original uploaded the set into texture memory and drew sprites that read a rectangle of it
 * as 4-bit or 8-bit indices through a palette that lies in the same texture. The converter
 * decodes every rectangle of the table into a twin of the set (games/x1/convert/
 * x1_texture_twin.h), which the render pack holds under the content key of the set, with an
 * entry "twin:bxx:<16 hexadecimal digits>" that names it by the hash of the set's bytes
 * (x1_bxx_set_hash). The set is found by those bytes and not by the file it came from, so
 * the same set read from the disc, or out of a prepared archive, has the same pictures. */
#ifndef X1_BXX_PICTURES_H
#define X1_BXX_PICTURES_H

#include <stdint.h>

#include "zohar/zr.h"

/* The pixel formats of a window, as in x1_boot.h. */
#define X1_BXX_FORMAT_32 0x00
#define X1_BXX_FORMAT_INDEX_8 0x13
#define X1_BXX_FORMAT_INDEX_4 0x14

/* The hash that names the twin of a texture set (an XTX file): 64 bits over the bytes of the
 * set, as long as the size in its header says, eight at a time with the size mixed in at
 * the start. The converter computes the same. Zero when the bytes are not a texture set. */
uint64_t x1_bxx_set_hash(const void *xtx);

/* The image of one rectangle of a texture set: its window in the texture memory the way
 * the original read it (pixel format, buffer width in units of 64 pixels, the rectangle
 * and the block of its palette counted from the start of the set, X1_BXX_NO_PALETTE for a
 * 32-bit window). Null when the render pack has no twin for the set or the twin has no such
 * window, which is logged once. The image belongs to the set and lives until
 * x1_bxx_pictures_release or until the render context goes away. */
#define X1_BXX_NO_PALETTE 0xFFFFFFFFu
ZrImage *x1_bxx_picture_image(const void *xtx, unsigned int pixel_format, unsigned int buffer_width, unsigned int x,
                              unsigned int y, unsigned int width, unsigned int height, unsigned int palette_block);

/* Destroys every image and closes every twin. */
void x1_bxx_pictures_release(void);

/* The number of sets open now (for tests). */
int x1_bxx_pictures_open_count(void);

#endif
