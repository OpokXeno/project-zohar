#ifndef INCLUDE_MAIN_XGL_1_H
#define INCLUDE_MAIN_XGL_1_H

#include "shared.h"

/* XglMovieWork.transMode: where the original put a decoded picture. Modes 0 to 2 named a
 * buffer of the video memory, and the caller then drew a sprite textured with that buffer.
 * In the port the picture of every mode is the work record's runtime image (x1_movie.h).
 * MOVIE_TRANS_MEMORY also copies the pixels to imageAddress[bufferIndex]. */
#define MOVIE_TRANS_BUFFER_0 0
#define MOVIE_TRANS_BUFFER_1 1
#define MOVIE_TRANS_BITBLTBUF 2
#define MOVIE_TRANS_MEMORY 0xff

/* The header of a picture stream file. This layout comes from the disc. */
typedef struct XglMovieSourceHeader {
    unsigned int signature; /* "ipum" */
    unsigned char unmodeled_04[4];
    unsigned short width;      /* +0x08 */
    unsigned short height;     /* +0x0a */
    unsigned short frameCount; /* +0x0c */
    unsigned char unmodeled_0e[2];
} XglMovieSourceHeader;

/*
 * The work record of a picture stream movie. It exists only at run time. The callers set
 * source and sourceSize, loop, transMode, the thresholds and, for MOVIE_TRANS_MEMORY, the
 * two image addresses, and they read the size, the frame count and the current frame.
 *
 * The members up to imageQwords keep the places they had in the original, 0x40 to 0x4f.
 * The original began with the record of a disc stream and held the state of its decoder
 * hardware and of its transfers. Those members are gone: the decoder and the picture now
 * belong to the port's movie table, which is keyed by the address of this record.
 */
typedef struct XglMovieWork {
    unsigned char unmodeled_00[0x40]; /* was the disc stream record */
    short width;                      /* +0x40, the callers also take nonzero as "a movie is open" */
    short height;                     /* +0x42 */
    short frameCount;                 /* +0x44 */
    short currentFrame;               /* +0x46 */
    int stripQwords;                  /* +0x48, 16-byte units in a strip of 16 pixel rows */
    unsigned int imageQwords;         /* +0x4c, 16-byte units in a picture */
    /* The stream data in memory when the movie is opened without a path. With a path the
     * original used it as the ring buffer of the disc stream, and the port leaves it alone. */
    XglMovieSourceHeader *source;
    int sourceSize;
    unsigned char streamOpen;  /* the movie was opened by path */
    unsigned char loop;        /* start over after the last picture */
    unsigned char bufferIndex; /* which of the two image addresses the next picture goes to */
    unsigned char transMode;   /* MOVIE_TRANS_ */
    unsigned char threshold1;  /* pixels darker than this are half transparent */
    unsigned char threshold0;  /* pixels darker than this are transparent */
    /* MOVIE_TRANS_MEMORY: where the RGBA pixels of a picture are copied to, width * height * 4
     * bytes each. In the other modes these were staging areas and are not used. */
    unsigned char *imageAddress[2];
    /* Were the areas for the transfer packets. The player does not use them. The monitor unit
     * keeps the addresses of its two texture headers here. */
    void *packetAddress[2];
    unsigned long long bitbltbuf; /* destination of MOVIE_TRANS_BITBLTBUF, not used */
} XglMovieWork;

/* What xglMovieMakeXtxHeader writes: the header of a texture set with one 32-bit image of
 * the movie's size, followed in memory by the pixels. This layout comes from the disc. */
typedef struct XglXtxEntry {
    unsigned int imageWidth;
    unsigned int imageHeight;
    unsigned int imageReserved;
    unsigned int imageQwordOffset;
} XglXtxEntry;

typedef struct XglXtxHeader {
    x1_u64 identity;
    x1_u64 imageCount;
    XglXtxEntry x1_image;
    x1_u64 dataOffset;
    x1_u64 zero28;
    x1_u64 zero30;
    XglXtxEntry texture;
    x1_u64 zero48;
} XglXtxHeader;

/* The decoder's report inside the program stream work record. */
typedef struct XglMpegState {
    int width;      /* +0x00 */
    int height;     /* +0x04 */
    int frameCount; /* +0x08, the number of the picture shown last, 0 for the first */
    unsigned char unmodeled_0c[0x14];
    x1_u64 pictureType; /* +0x20, not filled by the port */
} XglMpegState;

/*
 * The work record of a program stream movie. It exists only at run time and holds no
 * addresses, so the members that callers read through their own views keep their places:
 * the frame number is at +0x38 and the record is not larger than the original's 0xc0 bytes.
 */
typedef struct XglMovieInfo {
    unsigned char unmodeled_00[0x18]; /* was the start of the disc stream record */
    int errorState;                   /* +0x18, was the stream's read error. Always 0 */
    unsigned char unmodeled_1c[0x14];
    XglMpegState mpeg;   /* +0x30 */
    int audioSampleRate; /* +0x58, samples per second of the movie's sound, 0 without sound */
    unsigned char isOpen;
    unsigned char audioOpen;  /* the sound driver's stereo stream was created for this movie */
    unsigned char audioEnded; /* the file has no more sound */
    unsigned char unmodeled_5f;
    int audioPending; /* bytes of sound read ahead that wait for the driver (two pieces at most) */
} XglMovieInfo;

_Static_assert(__builtin_offsetof(XglMovieInfo, mpeg.frameCount) == 0x38, "callers read the frame number at +0x38");
_Static_assert(sizeof(XglMovieInfo) <= 0xc0, "callers reserve 0xc0 bytes for the record");

int x1_xglMovieInit(void);
void x1_xglMovieInfoInit(XglMovieWork *info);
/* path names the movie file. Null opens the stream data at info->source. */
int x1_xglMovieOpen(XglMovieWork *info, const char *path);
int x1_xglMoviePlay(XglMovieWork *info);
int x1_xglMovieClose(XglMovieWork *info);
XglXtxHeader *x1_xglMovieMakeXtxHeader(XglMovieWork *info, XglXtxHeader *header);

void x1_xglMpeg2InfoInit(void *info, void *arena);
void *x1_xglMpeg2InfoInit2(void *info, void *arena, int ring_size);
int x1_xglMpeg2Open(XglMovieInfo *info, const char *path);
int x1_xglMpeg2Play(XglMovieInfo *info);
int x1_xglMpeg2Close(XglMovieInfo *info);
/* A replacement movie's pictures between two logic frames (xgl_1.c). */
int x1_xglMpeg2Paced(XglMovieInfo *info);
void x1_xglMpeg2Show(XglMovieInfo *info, float fraction);

#endif /* INCLUDE_MAIN_XGL_1_H */
