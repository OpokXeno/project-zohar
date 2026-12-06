/* The glyph sheets of the loaded font, for the font module (main/xgl_font.c).
 *
 * The game reads a font file itself and takes its metrics from the bytes. The pixels of the
 * file are arranged for the console's texture memory, so the drawing uses the font's twin
 * instead: sheets of plain coverage that the converter decoded offline and stored in the
 * render pack (see engine/include/engine/zgc_font_twin.h for the layout).
 *
 * The twin is found through the font's game path. The render pack holds an entry
 * "twin:<game path>" with the 16 bytes of the content key of that file (XXH3-128 of its
 * bytes), and the twin itself under that key. The path is used and not the loaded bytes
 * because a font may be read asynchronously, so its bytes are not there yet when the font is
 * selected, and because the base offers no hashing to game code. A replacement of a font
 * file must come with its own "twin:" entry and twin. */
#ifndef X1_FONT_H
#define X1_FONT_H

#include "zohar/zr.h"

/* The alpha of an inked pixel, opaque on the original scale. The original palettes gave grey
 * level g of 1 to 3 the color (85 g, 85 g, 85 g) with this alpha, and level 0 alpha 0. */
#define X1_FONT_OPAQUE_ALPHA 0x80

/* Makes the twin of the font file at game_path the current one. Returns Z_OK, or a negative
 * ZError when there is no file system, no twin or a twin this code cannot read. On an error
 * no font is current and nothing is drawn. */
int x1_font_twin_select(const char *game_path);
/* Drops the current twin and its images. */
void x1_font_twin_drop(void);
/* True when a twin is current. */
int x1_font_twin_ready(void);
/* Number of sheets, and the size of each in pixels. Zero without a twin. */
int x1_font_twin_sheets(int *width, int *height);
/* The image of one sheet for the render services of the current session: the coverage in the
 * three colors, alpha opaque on the original scale where the coverage is not zero. Made at
 * the first use. Null without a twin or a session. */
ZrImage *x1_font_twin_image(int sheet);
/* The game path of the current font, or null without a twin. */
const char *x1_font_twin_path(void);
/* The coverage of one sheet, row by row, or null. */
const unsigned char *x1_font_twin_coverage(int sheet);

#endif
