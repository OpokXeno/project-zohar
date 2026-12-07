#ifndef INCLUDE_MAIN_XGLDIRECTQUEUERECORDS_H
#define INCLUDE_MAIN_XGLDIRECTQUEUERECORDS_H

#include "shared.h"
#include "main/njPlane.h"

/* The request of xglJpegLoadDecode: the file of the picture, its key, the destination of the pixels and the size of
 * the read (width x height bytes). */
typedef struct JpegDecodeRequest {
    const char *fileName;
    s32 decoderSource;
    void *imageDestination;
    s32 width;
    s32 height;
} JpegDecodeRequest;

/* A picture to show with xglImageUploadHalves: its 4-byte pixels and size. */
typedef struct ImageUploadRequest {
    s32 unmodeled_00[2];
    const u8 *imageData;
    s32 width;
    s32 height;
} ImageUploadRequest;

/* A point and the colour of a screen line: the types of njPlane.h (pixels of the drawing space, and whole numbers kept
 * as floats: red, green and blue 0 to 255, alpha 0 to 128). */
typedef NjLinePoint FloatPoint;
typedef NjLineColour FloatColor;

/* The texture set last sent by xglDirectQueueAppendTextureTrans. */
extern void *x3_xglLastTextureTransSet;

/* Reads the JPEG bitstream into a buffer through the XC load path, then decodes it into imageDestination. */
void x3_xglJpegLoadDecode(JpegDecodeRequest *jpegRequest);
/* Sends the texture set and remembers it in xglLastTextureTransSet. */
void x3_xglDirectQueueAppendTextureTrans(void *textureSet);
/* Shows a decoded picture at the top left of the screen. */
void x3_xglImageUploadHalves(ImageUploadRequest *imageRequest);
/* Loads a picture of 4-byte texels into texture memory at block 14336 for a later picture draw. */
void x3_xglDirectQueueLoadImage(const void *imageData, s32 imageWidth, s32 imageHeight);
/* Screen lines: the colour alpha scaled by xglFontScaleAlpha, or a flat colour word. */
void x3_xglDirectQueueLineFlat(FloatPoint startPoint, FloatPoint endPoint, u64 color);

#endif /* INCLUDE_MAIN_XGLDIRECTQUEUERECORDS_H */
