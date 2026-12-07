/* header_harvest: hand-maintained (tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_XGL_JPEG_H
#define INCLUDE_MAIN_XGL_JPEG_H

/* Types and functions of src/main/xgl_jpeg.c used by other TUs. */

#include "shared.h"

typedef struct JpegImageDimensions {
    short width;
    short height;
} JpegImageDimensions;

/* The 32-byte decode request (xglJpegDecode parses the JPEG at jpegBytes; the scale percentages have no effect). With
 * destination 0 the image is uploaded to the GS frame buffer at frameBufferBase / frameBufferWidth, origin originX /
 * originY; otherwise it is written to destination. */
typedef struct JpegDecodeControl {
    u8 *jpegBytes;
    u8 *decodedBuffer;
    int consumedSize; /* +0x08: bytes of source parsed up to the RST0/EOI marker */
    short frameBufferBase;
    short frameBufferWidth;
    u16 originX;
    u16 originY;
    JpegImageDimensions imageLimits; /* +0x14 */
    u8 luminancePercent; /* +0x18: scale percentages (scaleMode 1 and 2) are stored by the decoder but never applied */
    u8 chrominancePercent;
    u8 scaleMode; /* +0x1a */
    u8 pixelFormat;
    u8 redPercent;
    u8 greenPercent;
    u8 bluePercent;
    u8 unmodeled_1f;
} JpegDecodeControl;

int x3_xglJpegDecode(JpegDecodeControl *decodeControl);

#endif
