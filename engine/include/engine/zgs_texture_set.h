/* The pictures of a texture set at run time, shared by the games.
 *
 * A texture set file holds uploads for the console's texture memory. The converter decodes
 * the pictures that the drawing code takes from them into the set's twin (see
 * engine/zgc_texture_twin.h for the layout), which the render pack holds under the content
 * key of the file, with an entry "twin:<game path>" that gives the key. */
#ifndef ZOHAR_ZGS_TEXTURE_SET_H
#define ZOHAR_ZGS_TEXTURE_SET_H

#include "zohar/zfs.h"
#include "zohar/zr.h"

#include <stddef.h>

typedef struct ZgsTextureSet ZgsTextureSet;

/* The pixel formats of a window of the original texture memory. */
#define ZGS_TEXTURE_FORMAT_32 0x00
#define ZGS_TEXTURE_FORMAT_INDEX_8 0x13
#define ZGS_TEXTURE_FORMAT_INDEX_4 0x14
/* The palette block of a window without a palette. */
#define ZGS_TEXTURE_NO_PALETTE 0xFFFFFFFFu

/* Opens the twin of the set at game_path. Null when the render pack has none or it cannot
 * be read, which is logged. */
ZgsTextureSet *zgs_texture_set_open(ZfsSystem *files, const char *game_path);
/* Number of images of the set. */
int zgs_texture_set_count(const ZgsTextureSet *set);
/* The image that the original sampled with these values: the texture base in blocks
 * counted from the address the set was loaded to, the buffer width in units of 64 pixels
 * and the pixel format. With match_palette the palette's base in blocks, counted like
 * base_block, is a key too: an indexed window that the original read through several
 * palettes has one image per palette. Without it the first image of the window is taken.
 * width and height receive the size when they are not null. The image is created in context
 * at the first use and belongs to the set. Null when the set has no such image or context
 * is null. */
ZrImage *zgs_texture_set_image(ZgsTextureSet *set, ZrContext *context, unsigned int base_block,
                               unsigned int buffer_width, unsigned int pixel_format, int match_palette,
                               unsigned int palette_block, int *width, int *height);
/* A copy of the pixels of the image that zgs_texture_set_image finds for the same values, in
 * rows of RGBA as the twin holds them, read from the twin. index, width and height receive the
 * image's place in the set and its size when they are not null. The caller frees the copy. Null
 * when the set has no such image or it cannot be read (logged). */
unsigned char *zgs_texture_set_pixels(ZgsTextureSet *set, unsigned int base_block, unsigned int buffer_width,
                                      unsigned int pixel_format, int match_palette, unsigned int palette_block,
                                      int *index, int *width, int *height);
/* The game path the set was opened with, or null. */
const char *zgs_texture_set_path(const ZgsTextureSet *set);
/* Destroys the images that belong to context and releases the twin. Images of another
 * context went with it. Null does nothing. */
void zgs_texture_set_close(ZgsTextureSet *set, ZrContext *context);

/* ---- Texture sets read to a buffer of the game ----
 *
 * The original read a texture set file into a buffer and uploaded rectangles of it into
 * texture memory before drawing. The port keeps the twin of the set with the buffer the game
 * read the file to, so that the drawing code that knows the buffer finds the pictures. A
 * buffer holds one set at a time. */

/* Opens the twin of the set at game_path for buffer, in place of the set the buffer had.
 * Returns the number of images of the set, or -1 when the render pack has no twin of it
 * (logged), and the buffer then has no set. */
int zgs_texture_buffer_load(ZfsSystem *files, ZrContext *context, const void *buffer, const char *game_path);
/* The set of buffer, or null. */
ZgsTextureSet *zgs_texture_buffer_set(const void *buffer);
/* The game path of the set of buffer, or null. */
const char *zgs_texture_buffer_path(const void *buffer);
/* Closes the set of buffer. */
void zgs_texture_buffer_release(ZrContext *context, const void *buffer);
/* Closes the sets of every buffer from start to start + size, memory whose use ends. */
void zgs_texture_buffer_release_range(ZrContext *context, const void *start, size_t size);
/* The number of sets open now (for tests). */
int zgs_texture_buffer_count(void);

#endif
