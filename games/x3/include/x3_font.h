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
#ifndef X3_FONT_H
#define X3_FONT_H

#include "zohar/zr.h"

/* The alpha of an inked pixel, opaque on the original scale. The original palettes gave grey
 * level g of 1 to 3 the color (85 g, 85 g, 85 g) with this alpha, and level 0 alpha 0. */
#define X3_FONT_OPAQUE_ALPHA 0x80

/* Makes the twin of the font file at game_path the current one. Returns Z_OK, or a negative
 * ZError when there is no file system, no twin or a twin this code cannot read. On an error
 * no font is current and nothing is drawn. */
int x3_font_twin_select(const char *game_path);
/* Drops the current twin and its images. */
void x3_font_twin_drop(void);
/* True when a twin is current. */
int x3_font_twin_ready(void);
/* Number of sheets, and the size of each in pixels. Zero without a twin. */
int x3_font_twin_sheets(int *width, int *height);
/* The image of one sheet for the render services of the current session: the coverage in the
 * three colors, alpha opaque on the original scale where the coverage is not zero. Made at
 * the first use. Null without a twin or a session. */
ZrImage *x3_font_twin_image(int sheet);
/* The game path of the current font, or null without a twin. */
const char *x3_font_twin_path(void);
/* The coverage of one sheet, row by row, or null. */
const unsigned char *x3_font_twin_coverage(int sheet);

/* ---- Sheets built from the font file's own bytes ----
 *
 * The Episode III font keeps its glyphs as plain images: 1024 glyphs of 20 x 24 texels at 8 bits
 * (0x1E0 bytes each, row by row) from the start of the file, and the marks (the narrow font of
 * ASCII, digits and signs) as a 1-bit plane of 512 x 32 pixels (0x800 bytes, the high bit
 * first) at +0x78400. A glyph texel holds four 2-bit levels, one per palette: palette p gives
 * texel t the colour colors[(t >> 2p) & 3]. The marks are drawn in palette 0, a set pixel being
 * level 3 (all levels set). No twin is needed: the sheets are built from the bytes the game
 * read, again after a new font or new colours. Colours are words of the original (red in the
 * low byte, alpha on the original scale in the high byte). */

/* Size of a glyph image and of its cell in the sheets (a texel of edge copied on each side, so
 * that a draw clamped to the glyph samples the same texels). */
#define X3_FONT_GLYPH_WIDTH 20
#define X3_FONT_GLYPH_HEIGHT 24
#define X3_FONT_GLYPH_COUNT 1024
#define X3_FONT_CELL_WIDTH (X3_FONT_GLYPH_WIDTH + 2)
#define X3_FONT_CELL_HEIGHT (X3_FONT_GLYPH_HEIGHT + 2)
#define X3_FONT_SHEET_COLUMNS 32

/* The font's bytes as read (glyph images from the start, the mark plane at +0x78400). The
 * pointer is kept: call it again when the bytes change (a font was read). */
void x3_font_bytes_set(const unsigned char *font_bytes);
/* The four colours of the levels. */
void x3_font_colors_set(const unsigned int colors[4]);
/* The bytes and the four colours set, and a count that changes when either does: for the pictures made from them
 * elsewhere (the Xbox symbols of x3_symbols.h). */
const unsigned char *x3_font_bytes(void);
const unsigned int *x3_font_colors(void);
unsigned int x3_font_generation(void);
/* The sheet of every glyph in one palette (0 to 3), its size through width and height. Null
 * without font bytes or a session. */
ZrImage *x3_font_glyph_sheet(int palette, int *width, int *height);
/* The top left texel of glyph index's image in the sheets (inside its cell's edge). */
void x3_font_glyph_origin(int index, int *u, int *v);
/* The 512 x 32 sheet of the marks in palette 0. */
ZrImage *x3_font_mark_sheet(int *width, int *height);

#endif
