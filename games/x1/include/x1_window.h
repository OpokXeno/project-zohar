/* What the window toolkit (main/ew_sprt_set_cursor_uv.c) needs from the port: the picture
 * of the window texture and the clip of the text.
 *
 * The original kept the window texture of the field (data\endou\cfwin.xtx) loaded and
 * uploaded its rectangles into texture memory before each pass of window primitives. The
 * toolkit sampled one window of that memory: 1024 by 512 texels of 8-bit indices with a
 * palette. The port draws from the image of that window in the set's twin. */
#ifndef X1_WINDOW_H
#define X1_WINDOW_H

#include "zohar/zr.h"

/* The font module's draw cursor (main/xgl_font.h). */
struct FontDrawCursor;

/* The window of texture memory that the toolkit samples: the texture base in blocks counted
 * from the address the set was uploaded to, the buffer width in units of 64 texels. */
#define X1_WINDOW_TEXTURE_BASE_BLOCK 0
#define X1_WINDOW_TEXTURE_BUFFER_WIDTH 16

/* The image of the window texture for the current session, with its size in texels. Texel
 * (0, 0) of the image is texel (0, 0) of the window. The set is the one WindowTexLoad read to
 * the window texture buffer. Null before that, when the render pack has no twin of the set
 * or when there is no session, which is logged once. */
ZrImage *x1_window_texture(int *width, int *height);
/* The same window of the window texture read through another of its palettes: palette_block
 * is the palette's base in blocks from where the set was loaded (0x378 is the toolkit's).
 * Null when the twin has no image for it. */
ZrImage *x1_window_texture_palette(unsigned int palette_block, int *width, int *height);
/* Nothing to release: the set belongs to the buffer it was read to. */
void x1_window_texture_close(void);

/*
 * Limits the text that the font module draws from here on to a rectangle of the picture, in
 * pixels. The original set the hardware's clip rectangle from a draw callback in the middle
 * of the text queue, and the glyphs behind it were cut by it. In the port the glyphs are
 * drawn with the font module's own state (main/xgl_font.c), which takes the rectangle as
 * its scissor until the next call or the end of the flush.
 */
void x1_font_clip(struct FontDrawCursor *x1_cursor, int x, int y, int width, int height);

#endif
