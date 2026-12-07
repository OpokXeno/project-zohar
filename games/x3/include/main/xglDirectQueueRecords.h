#ifndef INCLUDE_MAIN_XGLDIRECTQUEUERECORDS_H
#define INCLUDE_MAIN_XGLDIRECTQUEUERECORDS_H

typedef int s32;

typedef struct JpegDecodeRequest {
    s32 unk_00;
    s32 decoderSource;
    s32 imageDestination;
    s32 width;
    s32 height;
} JpegDecodeRequest;

/* Reads the JPEG bitstream into a buffer through the XC load path, then decodes it into imageDestination. */
void x3_xglJpegLoadDecode(JpegDecodeRequest *jpegRequest);

#endif /* INCLUDE_MAIN_XGLDIRECTQUEUERECORDS_H */
