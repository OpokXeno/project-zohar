/* Decoded pictures on the render services.
 *
 * The original moved a decoded picture to the hardware with an image transfer, either into
 * a picture buffer (the pixels became part of the frame) or into texture memory (a later
 * sprite showed them). The port keeps such a picture in a runtime image of the render
 * services and draws it into the frame being built.
 *
 * It also answers the opposite transfer, the read of a rectangle of picture memory that the
 * JPEG encoder used for snapshots and save thumbnails. */
#ifndef X1_PICTURE_H
#define X1_PICTURE_H

#include "zohar/zr.h"

typedef struct ZgsTextureSet X1TextureSet; /* x1_boot.h */

/* The image tied to a decode destination. owner_key names the destination: any address that
 * stays the same for as long as the picture is in use, for example the buffer the original
 * decoded into or an object of the screen that shows it. The first call creates the image,
 * later calls return it, and a call with another size replaces it. Null when there is no
 * session or no room. Fill it with zr_image_update: RGBA, 4 bytes per pixel, alpha on the
 * original scale. */
ZrImage *x1_picture_image(const void *owner_key, int width, int height);
/* Destroys the image of a destination. */
void x1_picture_release(const void *owner_key);

/* The state of a plain image transfer into the picture buffer: the texels replace color and
 * alpha, nearest sampling, no blending, no tests, no depth write. The mask follows the top
 * alpha bit of the texels, as it did when the transfer stored them. */
void x1_picture_transfer_state(ZrState *state);

/* Draws the image as one sprite into the frame being built. x, y, width and height are in
 * pixels of the original drawing space. depth uses 24 bits, larger is nearer. state gives
 * the states the original draw used and its texture reference is replaced by the image. A
 * null state stands for x1_picture_transfer_state. */
void x1_picture_draw(ZrImage *image, int x, int y, int width, int height, uint32_t depth, const ZrState *state);

/* An area of picture memory outside the picture buffers, which the original filled with a
 * draw and then read back (the reduced copy of the screen for a save thumbnail). base is
 * the base value the original gave to the read, in its units. The pixels are RGBA and stay
 * the caller's: they must remain valid until the area is removed with a null pointer. */
void x1_picture_area_set(int base, const void *rgba, int width, int height);

/* Reads a rectangle of picture memory as RGBA, 4 bytes per pixel, rows of width pixels.
 * base selects a registered area. Any other base is one of the picture buffers and reads
 * the game target of the last finished frame. Positions outside the source repeat its
 * nearest edge pixel. Returns 0, or -1 when nothing could be read. */
int x1_picture_read(int base, int x, int y, int width, int height, void *rgba_out);

/* ---- Texture sets read to a buffer of the game ----
 *
 * The original read a texture set file (the window and menu textures) into a buffer and
 * uploaded rectangles of it into texture memory before drawing. The port keeps the twin of
 * the set (x1_boot.h) with the buffer the game read the file to, so that the drawing code
 * that knows the buffer finds the pictures. A buffer holds one set at a time. */

/* Opens the twin of the set at game_path for buffer, in place of the set the buffer had.
 * Returns the number of images of the set, or -1 when the render pack has no twin of it
 * (logged), and the buffer then has no set. */
int x1_picture_set_load(const void *buffer, const char *game_path);
/* The set of buffer, or null. */
X1TextureSet *x1_picture_set(const void *buffer);
/* The game path of the set of buffer, or null. */
const char *x1_picture_set_path(const void *buffer);
/* Closes the set of buffer. */
void x1_picture_set_release(const void *buffer);
/* Closes the sets of every buffer from start to start + size, memory whose use ends. */
void x1_picture_set_release_range(const void *start, size_t size);
/* The number of sets open now (for tests). */
int x1_picture_set_count(void);

#endif
