#ifndef INCLUDE_MAIN_XGL_1_H
#define INCLUDE_MAIN_XGL_1_H

#include "main/xgl_cd.h"
#include "main/xgl_dma.h"

/* Functions of src/main/xgl_1.c that other files call. */

/* The IPU movie player of src/main/xgl_1.c: its work record and the functions other files call. */

typedef struct XglMovieSourceHeader XglMovieSourceHeader;

/* One entry of the chain that feeds the picture decoder from the source buffer: tag holds the
 * quadword count, address the first byte. */
typedef struct XglMovieChainTag {
    unsigned int tag;
    unsigned char *address;
} XglMovieChainTag;

typedef struct XglMovieWork {
    /* The CD stream the original read a streamed movie through, its ring the source buffer. The
     * port's movie module (x2_movie.h) reads the file on its own: only the record's reset uses it. */
    CdStreamParam stream;
    short width;
    short height;
    short frameCount;
    short currentFrame;
    int stripQwords;          /* 16-byte units in a strip of 16 pixel rows */
    unsigned int imageQwords; /* 16-byte units in a picture */
    /* The feed chain of a streamed movie: the first half after the header, each ring half, and
     * the last chunk. */
    XglMovieChainTag chain[4];
    XglMovieSourceHeader *source; /* the source buffer (the ring when streaming) */
    int sourceSize;
    unsigned char decodeState;
    unsigned char streamOpen;
    unsigned char loop;
    unsigned char unmodeled_9b[4];
    unsigned char bitPosition;     /* the decoder's bit position, kept from one frame to the next */
    unsigned int dmaControl;       /* the feed's control word, kept from one frame to the next */
    unsigned char *dmaAddress;     /* where the feed goes on in the source buffer */
    unsigned int dmaQwords;        /* the quadwords the feed has left */
    XglMovieChainTag *dmaTag;      /* the chain entry the feed goes on with */
    unsigned char *imageAddress[2]; /* the two decoded frame buffers */
    void *packetAddress[2];         /* the original's packet areas; not used */
    unsigned long long bitbltbuf;   /* the upload destination of transMode 2 */
    unsigned char bufferIndex;
    unsigned char transMode;
    unsigned char threshold1;
    unsigned char threshold0;
    /* Memory-mode decode buffer; 0 uses the player's own strip buffer. */
    unsigned char *workBuffer;
} XglMovieWork;

struct XglMovieSourceHeader {
    unsigned int signature; /* "ipum" */
    unsigned char unmodeled_04[4];
    unsigned short width;      /* +0x08 */
    unsigned short height;     /* +0x0a */
    unsigned short frameCount; /* +0x0c */
    unsigned char unmodeled_0e[2];
};

void x2_xglMovieInfoInit(XglMovieWork *info);
int x2_xglMovieOpen(XglMovieWork *info, const char *name);
int x2_xglMoviePlay(XglMovieWork *info);
int x2_xglMovieRewind(XglMovieWork *info);
int x2_xglMovieClose(XglMovieWork *info);

#endif /* INCLUDE_MAIN_XGL_1_H */
