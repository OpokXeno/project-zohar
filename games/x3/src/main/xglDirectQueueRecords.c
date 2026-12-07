#include "common.h"
#include "main/xc_decode.h"
#include "main/xgl_jpeg.h"
#include "gs.h"
#include "main/xgl_direct_queue.h"
#include "main/xgl_2.h"

void x3_xglPacketTextureTrans(void *texture);
void x3_nmlPacketGsInit(void);
void x3_xglDirectQueueSubmitRef(void);

typedef struct GsQueueRecord {
    u64 registerValue;
    u64 registerAddress;
} GsQueueRecord;

extern GsQueueRecord *x3_xglDirectQueueBuffer;
extern int x3_xglDirectQueueCount;

typedef int s32;

extern s32 x3_xglLastTextureTransSet;

/* Queues the texture transfer of textureSet and a TEXFLUSH record, then remembers the set in xglLastTextureTransSet. */
void x3_xglDirectQueueAppendTextureTrans(void *textureSet) {
    GsQueueRecord *writeCursor;
    GsQueueRecord *queueWriteStart;

    x3_xglPacketTextureTrans(textureSet);
    x3_nmlPacketGsInit();
    writeCursor = &x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
    queueWriteStart = writeCursor;
    writeCursor->registerAddress = GS_TEXFLUSH;
    writeCursor->registerValue = 0;
    writeCursor++;
    QUEUE_COUNT = x3_xglDirectQueueCount + (((u32)writeCursor - (u32)queueWriteStart) >> 4);
    x3_xglDirectQueueSubmitRef();
    x3_xglLastTextureTransSet = (s32)textureSet;
}

void x3_xglCdWaitQueueDrain();
s32 x3_poolBlockAlloc();
s32 x3_poolBlockFree(s32 bitstreamBuffer);
void x3_xcBlockClear(void *block);

typedef struct JpegDecodeRequest {
    s32 unk_00;
    s32 decoderSource;
    s32 imageDestination;
    s32 width;
    s32 height;
} JpegDecodeRequest;

/* A JPEG file loader and decoder, no packet work: reads the JPEG bitstream into a pool buffer through the XC load path,
 * then decodes it into imageDestination and frees the buffer. */
void x3_xglJpegLoadDecode(JpegDecodeRequest *jpegRequest) {
    XcLoadCommand jpegDecoder;
    JpegDecodeControl jpegParams;
    s32 bitstreamBuffer;

    bitstreamBuffer = x3_poolBlockAlloc(jpegRequest->width * jpegRequest->height);
    x3_xcBlockClear(&jpegDecoder);
    jpegDecoder.buffer = (void *)bitstreamBuffer;
    jpegDecoder.key = jpegRequest->decoderSource;
    x3_xcLoadFile(&jpegDecoder);
    x3_xglCdWaitQueueDrain(0, 0, 0);
    memset(&jpegParams, 0, sizeof(JpegDecodeControl));
    jpegParams.jpegBytes = (u8 *)bitstreamBuffer;
    jpegParams.decodedBuffer = (u8 *)jpegRequest->imageDestination;
    x3_xglJpegDecode(&jpegParams);
    x3_poolBlockFree(bitstreamBuffer);
}

void *x3_xglPacketGetCurrent(void);
void sceVif1PkRefLoadImage(void *packet, u16 basePointer, int psm, int bufferWidth, const void *data, int quadwordCount,
                           int, int, int, int);

typedef struct ImageUploadRequest {
    s32 unmodeled_00[2];
    const u8 *imageData;
    s32 width;
    s32 height;
} ImageUploadRequest;

/* Uploads the image in two horizontal halves; each half is loaded into the GS with a VIF1 image packet and drawn as a
 * textured sprite with a 512x512 PSMCT24 texture at VRAM base 14336. */
void x3_xglImageUploadHalves(ImageUploadRequest *imageRequest) {
    GsQueueRecord *writeCursor;
    GsQueueRecord *queueWriteStart;
    void *imagePacket;
    s32 halfHeight;
    s32 imageWidth;
    s32 halfQuadwordCount;
    s32 texBufferWidth;
    s32 uploadHalf;

    halfHeight = imageRequest->height / 2;
    imageWidth = imageRequest->width;
    halfQuadwordCount = (imageWidth * halfHeight) / 4;
    imagePacket = x3_xglPacketGetCurrent();
    for (uploadHalf = 0; uploadHalf < 2; uploadHalf++) {
        texBufferWidth = imageWidth / 64 + 1;
        sceVif1PkRefLoadImage(imagePacket, 14336, 0, texBufferWidth & 0xffff,
                              imageRequest->imageData + uploadHalf * halfQuadwordCount * 16, halfQuadwordCount, 0, 0,
                              imageWidth, halfHeight);
        x3_nmlPacketGsInit();
        writeCursor = &x3_xglDirectQueueBuffer[QUEUE_COUNT];
        queueWriteStart = writeCursor;
        writeCursor->registerValue = 0;
        writeCursor->registerAddress = GS_TEXFLUSH;
        writeCursor++;
        writeCursor->registerValue = GS_SET_TEX0(14336, texBufferWidth, 1, 9, 9, 1, 0, 0, 0, 0, 0, 0);
        writeCursor->registerAddress = GS_TEX0_1;
        writeCursor++;
        writeCursor->registerValue = GS_SET_SCISSOR(0, 0x1ff, 0, 0x1bf);
        writeCursor->registerAddress = GS_SCISSOR_1;
        writeCursor++;
        writeCursor->registerValue = GS_SET_TEST(0, 0, 0, 1, 1, 0, 1, 2);
        writeCursor->registerAddress = GS_TEST_1;
        writeCursor++;
        writeCursor->registerValue = GS_SET_ALPHA(0, 1, 0, 1, 0x80);
        writeCursor->registerAddress = GS_ALPHA_1;
        writeCursor++;
        writeCursor->registerValue = GS_PRIM_TEXTURED_SPRITE;
        writeCursor->registerAddress = GS_PRIM;
        writeCursor++;
        writeCursor->registerValue = GS_SET_CLAMP(1, 1, 0, 0, 0, 0);
        writeCursor->registerAddress = GS_CLAMP_1;
        writeCursor++;
        writeCursor->registerValue = GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, 0);
        writeCursor->registerAddress = GS_RGBAQ;
        writeCursor++;
        writeCursor->registerValue = GS_SET_UV(0, 0);
        writeCursor->registerAddress = GS_UV;
        writeCursor++;
        writeCursor->registerValue = GS_SET_XYZ(0x7000, ((uploadHalf * halfHeight) << 4) + 0x7200, 1);
        writeCursor->registerAddress = 0x0D;
        writeCursor++;
        writeCursor->registerValue = GS_SET_UV(imageWidth << 4, halfHeight << 4);
        writeCursor->registerAddress = GS_UV;
        writeCursor++;
        writeCursor->registerValue =
            GS_SET_XYZ((imageWidth << 4) + 0x7000, ((uploadHalf * halfHeight + halfHeight) << 4) + 0x7200, 1);
        writeCursor->registerAddress = GS_XYZ2;
        writeCursor++;
        QUEUE_COUNT = QUEUE_COUNT + (((u32)writeCursor - (u32)queueWriteStart) >> 4);
        x3_xglDirectQueueSubmitRef();
    }
}

/* Loads a width x height image of 4-byte texels from imageData into the GS with a VIF1 image packet, then queues a
 * TEXFLUSH record. The buffer width is in 64-texel units (width / 64 + 1); 14336 is the VRAM base of the load. */
void x3_xglDirectQueueLoadImage(const void *imageData, s32 imageWidth, s32 imageHeight) {
    GsQueueRecord *writeCursor;
    GsQueueRecord *queueWriteStart;
    int quadwordCount;

    quadwordCount = (imageWidth * imageHeight) >> 2;
    sceVif1PkRefLoadImage(x3_xglPacketGetCurrent(), 14336, 0, (imageWidth / 64 + 1) & 0xffff, imageData, quadwordCount, 0,
                          0, imageWidth, imageHeight);
    x3_nmlPacketGsInit();
    writeCursor = &x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
    queueWriteStart = writeCursor;
    writeCursor->registerAddress = GS_TEXFLUSH;
    writeCursor->registerValue = 0;
    writeCursor++;
    QUEUE_COUNT = x3_xglDirectQueueCount + (((u32)writeCursor - (u32)queueWriteStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

typedef struct FloatPoint {
    float x;
    float y;
} FloatPoint;

u64 __fixunssfdi(float value);

/* Packs a point as GS XYZ2 with the 16x fixed-point offsets 1792/1824 (0x700/0x720) and stores it with its address. */
static inline void queuePointRecord(GsQueueRecord *queueRecord, const FloatPoint *point, u64 gsRegister, u64 mask) {
    u64 packedX;
    u64 packedY;

    packedX = __fixunssfdi((point->x + 1792.0f) * 16.0f);
    packedY = __fixunssfdi((point->y + 1824.0f) * 16.0f);
    queueRecord->registerValue = packedX | (packedY << 16) | mask;
    queueRecord->registerAddress = gsRegister;
}

typedef struct FloatColor {
    float red;
    float green;
    float blue;
    float alpha;
} FloatColor;

s32 x3_xglFontScaleAlpha(s32 alpha);

/* Queues a plain two-point screen line (not font text) with the colour alpha scaled by xglFontScaleAlpha: PRIM, ALPHA,
 * RGBAQ, then both points. */
void x3_xglDirectQueueLineScaled(FloatPoint startPoint, FloatPoint endPoint, FloatColor color) {
    GsQueueRecord *writeCursor;
    GsQueueRecord *queueWriteStart;
    int queueStartIndex;
    s32 scaledAlpha;

    x3_nmlPacketGsInit();
    queueStartIndex = x3_xglDirectQueueCount;
    writeCursor = &x3_xglDirectQueueBuffer[queueStartIndex];
    queueWriteStart = writeCursor;
    writeCursor->registerValue = 0x141;
    writeCursor->registerAddress = GS_PRIM;
    writeCursor++;
    writeCursor->registerValue = 0x8000000044ULL;
    writeCursor->registerAddress = GS_ALPHA_1;
    writeCursor++;
    scaledAlpha = x3_xglFontScaleAlpha((u32)color.alpha & 0xff);
    writeCursor->registerValue = GS_SET_RGBAQ((s32)color.red, (s32)color.green, (s32)color.blue, scaledAlpha & 0xff, 1);
    writeCursor->registerAddress = GS_RGBAQ;
    writeCursor++;
    queuePointRecord(writeCursor, &startPoint, GS_XYZ2, 0xffff0000000000ULL);
    writeCursor++;
    queuePointRecord(writeCursor, &endPoint, GS_XYZ2, 0xffff0000000000ULL);
    writeCursor++;
    QUEUE_COUNT = x3_xglDirectQueueCount + (((u32)writeCursor - (u32)queueWriteStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

/* Same as xglDirectQueueLineScaled (a screen line, despite the font prefix) with a flat colour word (no alpha scaling,
 * RGBAQ written as the low 32 bits). */
void x3_xglDirectQueueLineFlat(FloatPoint startPoint, FloatPoint endPoint, u64 color) {
    GsQueueRecord *writeCursor;
    GsQueueRecord *queueWriteStart;
    int queueStartIndex;

    x3_nmlPacketGsInit();
    queueStartIndex = x3_xglDirectQueueCount;
    writeCursor = &x3_xglDirectQueueBuffer[queueStartIndex];
    queueWriteStart = writeCursor;
    writeCursor->registerValue = 0x141;
    writeCursor->registerAddress = GS_PRIM;
    writeCursor++;
    writeCursor->registerValue = 0x8000000044ULL;
    writeCursor->registerAddress = GS_ALPHA_1;
    writeCursor++;
    writeCursor->registerValue = (u32)(s32)color;
    writeCursor->registerAddress = GS_RGBAQ;
    writeCursor++;
    queuePointRecord(writeCursor, &startPoint, GS_XYZ2, 0xffff0000000000ULL);
    writeCursor++;
    queuePointRecord(writeCursor, &endPoint, GS_XYZ2, 0xffff0000000000ULL);
    writeCursor++;
    QUEUE_COUNT = queueStartIndex + (((u32)writeCursor - (u32)queueWriteStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

XglCamera *x3_xglStudioGetActiveCamera(void);
void x3__CurMatrixSet(Matrix4 *matrix);
void x3__CurSetViewScaleTrans(Vector4 *scale, Vector4 *translation);
int x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point);

/* Projects the two world points through the active camera and queues them as a line with the colour, unless either
 * point is clipped. */
void x3_xglDirectQueueAppendWorldLine(DoublewordAlignedVector4 startVector, DoublewordAlignedVector4 endVector,
                                   FloatColor color) {
    XglCamera *camera;
    ScreenVector4 screenPoints[2];
    GsQueueRecord *writeCursor;
    GsQueueRecord *queueWriteStart;
    int queueStartIndex;

    camera = x3_xglStudioGetActiveCamera();
    x3__CurMatrixSet(&camera->volume[0].viewMatrix);
    x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
    if (x3__CurRotTransPersClipScreen(&screenPoints[0], &startVector) != 0) {
        return;
    }
    if (x3__CurRotTransPersClipScreen(&screenPoints[1], &endVector) != 0) {
        return;
    }
    x3_nmlPacketGsInit();
    queueStartIndex = x3_xglDirectQueueCount;
    writeCursor = &x3_xglDirectQueueBuffer[queueStartIndex];
    queueWriteStart = writeCursor;
    writeCursor->registerValue = 0x141;
    writeCursor->registerAddress = GS_PRIM;
    writeCursor++;
    writeCursor->registerValue = 0x8000000044ULL;
    writeCursor->registerAddress = GS_ALPHA_1;
    writeCursor++;
    writeCursor->registerValue = GS_SET_RGBAQ((s32)color.red, (s32)color.green, (s32)color.blue, (s32)color.alpha, 1);
    writeCursor->registerAddress = GS_RGBAQ;
    writeCursor++;
    /* XYZF2 with the fog bit (0x100000000000000) set. */
    writeCursor->registerValue =
        GS_SET_XYZ(screenPoints[0].x, screenPoints[0].y, screenPoints[0].z) | 0x100000000000000ULL;
    writeCursor->registerAddress = GS_XYZF2;
    writeCursor++;
    writeCursor->registerValue =
        GS_SET_XYZ(screenPoints[1].x, screenPoints[1].y, screenPoints[1].z) | 0x100000000000000ULL;
    writeCursor->registerAddress = GS_XYZF2;
    writeCursor++;
    QUEUE_COUNT = queueStartIndex + (((u32)writeCursor - (u32)queueWriteStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

s32 x3_xglLastTextureTransSet = 0;