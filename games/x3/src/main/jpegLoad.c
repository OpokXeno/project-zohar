#include "common.h"

#include "main/xglCdReadQueue.h"
typedef int s32;

void *x3_memPoolAlloc(s32);
void x3_memPoolFree(void *);

/* Picture size at gJpegImageSizeStorage: width, then height. */
typedef struct JpegImageSize {
    s32 width;
    s32 height;
} JpegImageSize;

extern JpegImageSize x3_gJpegImageSizeStorage;
static unsigned char gJpegDecodeStateStorage[8];

/* Decode state at gJpegDecodeStateStorage: the two picture buffers, the decode stage and the last poll result. */
typedef struct JpegDecodeState {
    void *wideBuffer;  /* 4 bytes per pixel */
    void *pixelBuffer; /* 1 byte per pixel */
    s32 decodeStage;   /* 2 once decoded */
    s32 pollResult;
} JpegDecodeState;

#define gJpegImageSize x3_gJpegImageSizeStorage
#define gJpegDecodeState (*(JpegDecodeState *)gJpegDecodeStateStorage)

/* Allocates the two decode buffers for the image size, each rounded up to 0x800 bytes. */
void x3_jpegBuffersAlloc(void) {
    JpegImageSize *imageSize = &gJpegImageSize;
    JpegDecodeState *decodeState = &gJpegDecodeState;
    s32 pixelCount;
    s32 wideBufferBytes;
    s32 height;
    s32 biased;
    s32 rounded;

    pixelCount = imageSize->width * imageSize->height;
    biased = pixelCount + 0x7FF;
    rounded = biased;
    if (biased < 0) {
        rounded = pixelCount + 0xFFE;
    }
    decodeState->pixelBuffer = x3_memPoolAlloc((rounded >> 0xB) << 0xB);
    height = imageSize->height;
    wideBufferBytes = (imageSize->width * height) * 4;
    biased = wideBufferBytes + 0x7FF;
    rounded = biased;
    if (biased < 0) {
        rounded = wideBufferBytes + 0xFFE;
    }
    decodeState->wideBuffer = x3_memPoolAlloc((rounded >> 0xB) << 0xB);
}

s32 x3_xglJpegDecode(void **request);

/* Loads a jpeg synchronously: clears both decode buffers, reads the file into the pixel
 * buffer and, when the read returns nonzero, decodes it with xglJpegDecode. Returns the read result. */
s32 x3_jpegLoadSync(const char *path) {
    void *decodeArgs[8];
    CdFileRequest request;
    s32 pixelCount;
    s32 biased;
    s32 rounded;
    s32 readResult;

    pixelCount = gJpegImageSize.width * gJpegImageSize.height;
    biased = pixelCount + 0x7FF;
    rounded = biased;
    if (biased < 0) {
        rounded = pixelCount + 0xFFE;
    }
    memset(gJpegDecodeState.pixelBuffer, 0, (rounded >> 0xB) << 0xB);
    pixelCount = (gJpegImageSize.width * gJpegImageSize.height) << 2;
    biased = pixelCount + 0x7FF;
    rounded = biased;
    if (biased < 0) {
        rounded = pixelCount + 0xFFE;
    }
    memset(gJpegDecodeState.wideBuffer, 0, (rounded >> 0xB) << 0xB);
    x3_xglCdFileRequestClear(&request);
    request.path = path;
    request.fileBuffer = gJpegDecodeState.pixelBuffer;
    request.callback = 0;
    request.channel = 0;
    readResult = x3_xglCdReadRecordPrepare(&request);
    x3_xglCdWaitQueueDrain(0, 0, 0);
    if (readResult == 0) {
        return 0;
    }
    memset(decodeArgs, 0, 0x20);
    decodeArgs[0] = gJpegDecodeState.pixelBuffer;
    decodeArgs[1] = gJpegDecodeState.wideBuffer;
    x3_xglJpegDecode(decodeArgs);
    return readResult;
}

static s32 gJpegDecodeStage[14];

/* Returns 1 when gJpegDecodeStage[0] (the same byte as JpegDecodeState.decodeStage) is 2, that is the picture is
   decoded, 0 otherwise. */
s32 x3_jpegDecodeIsDone(void) {
    return gJpegDecodeStage[0] == 2;
}

s32 x3_xglCdReadQueuedCount(s32 mode);

/* Decodes the image once xglCdReadQueuedCount reports 1: the decoder gets the pixel buffer and the wide buffer. */
void x3_jpegDecodeOnce(void) {
    JpegDecodeState *decodeState;
    void *decodeArgs[8];
    s32 pollResult;

    pollResult = x3_xglCdReadQueuedCount(0);
    decodeState = &gJpegDecodeState;
    decodeState->pollResult = pollResult;
    if (pollResult == 1) {
        memset(&decodeArgs[0], 0, 0x20);
        decodeArgs[0] = decodeState->pixelBuffer;
        decodeArgs[1] = decodeState->wideBuffer;
        x3_xglJpegDecode(&decodeArgs[0]);
        decodeState->decodeStage = 2;
    }
}

/* Starts an asynchronous jpeg load: clears both decode buffers, sets decodeStage to 0 and
 * reads the file with jpegDecodeOnce as the completion callback. Returns the read result. */
s32 x3_jpegLoadAsync(const char *path) {
    CdFileRequest request;
    s32 pixelCount;
    s32 biased;
    s32 rounded;
    s32 readResult;

    pixelCount = gJpegImageSize.width * gJpegImageSize.height;
    biased = pixelCount + 0x7FF;
    rounded = biased;
    if (biased < 0) {
        rounded = pixelCount + 0xFFE;
    }
    memset(gJpegDecodeState.pixelBuffer, 0, (rounded >> 0xB) << 0xB);
    pixelCount = (gJpegImageSize.width * gJpegImageSize.height) << 2;
    biased = pixelCount + 0x7FF;
    rounded = biased;
    if (biased < 0) {
        rounded = pixelCount + 0xFFE;
    }
    memset(gJpegDecodeState.wideBuffer, 0, (rounded >> 0xB) << 0xB);
    gJpegDecodeState.decodeStage = 0;
    x3_xglCdFileRequestClear(&request);
    request.path = path;
    request.callbackParam = (int)&gJpegDecodeState;
    request.fileBuffer = gJpegDecodeState.pixelBuffer;
    request.callback = x3_jpegDecodeOnce;
    request.channel = 0;
    readResult = x3_xglCdReadRecordPrepare(&request);
    x3_xglCdWaitQueueDrain(0, 0, 0);
    return readResult;
}

/* Frees the two decode buffers. */
void x3_jpegBuffersFree(void) {
    JpegDecodeState *decodeState = &gJpegDecodeState;

    x3_memPoolFree(decodeState->pixelBuffer);
    x3_memPoolFree(decodeState->wideBuffer);
}

s32 x3_xglDirectQueueLoadImage(void *buffer, s32 first, s32 second);

/* Queues the decoded picture (the wide buffer) for drawing with the fixed arguments 0xD3 and 0x86 (their meaning is
   not proven). Called by the Database picture panel. */
void x3_jpegDrawDecoded(void) {
    x3_xglDirectQueueLoadImage(gJpegDecodeState.wideBuffer, 0xD3, 0x86);
}

/* Queues the decoded picture (the wide buffer) for drawing with the stored image size as arguments. No caller. */
void x3_jpegDrawDecodedAtImageSize(void) {
    x3_xglDirectQueueLoadImage(gJpegDecodeState.wideBuffer, gJpegImageSize.width, gJpegImageSize.height);
}

/* .data: the image size (212 x 144) read by the functions above, and the 512 Database entry flags (byte 0 holds the
   completion bits) that the save image keeps. */
JpegImageSize x3_gJpegImageSizeStorage = {212, 144};

unsigned char x3_gDatabaseEntryFlags[512] = {0};
