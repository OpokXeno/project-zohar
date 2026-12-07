/* The PNG reader of the game's screens (port/x3_png.c), which replaces the PNG and inflate libraries the original
 * linked. */
#ifndef X3_PNG_H
#define X3_PNG_H

#include <stddef.h>
#include <stdint.h>

/* The decoder context. The game sets source (the PNG file, already in memory) and pixels (where the rows go) before the
 * calls. The rest belongs to the reader. The original's context was 0x60 bytes on the caller's stack. */
typedef struct X3PngContext {
    uint8_t *source;
    void *pixels;
    int width;
    int height;
    int channels;
} X3PngContext;

/* Prepares the context. The work area of the original's decompressor is not used. */
void x3_pngContextInit(X3PngContext *context, void *workBuffer);
/* Decodes the file at context->source and writes its rows, unfiltered, to context->pixels, which holds capacity bytes.
 * A picture whose pixels need more than capacity bytes at 4 bytes a pixel (the size x3_pngContextReadImage writes) is
 * refused: nothing is written and width, height and channels stay 0. The original had no limit (its pictures always
 * fit). Only a replacement picture can be too large. */
void x3_pngContextReadInfo(X3PngContext *context, size_t capacity);
/* Turns the rows at context->pixels into the console's picture pixels at pixels, which may be the same buffer and
 * must hold as many bytes as the capacity given to x3_pngContextReadInfo. */
void x3_pngContextReadImage(X3PngContext *context, void *pixels);

#endif
