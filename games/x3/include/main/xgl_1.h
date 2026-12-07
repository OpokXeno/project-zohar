#ifndef INCLUDE_MAIN_XGL_1_H
#define INCLUDE_MAIN_XGL_1_H

/* The picture stream player of src/main/xgl_1.c: its work record and its functions. */

typedef struct XglMovieSourceHeader {
    unsigned int signature; /* "ipum" */
    unsigned char unmodeled_04[4];
    unsigned short width;      /* +0x08 */
    unsigned short height;     /* +0x0a */
    unsigned short frameCount; /* +0x0c */
    unsigned char unmodeled_0e[2];
} XglMovieSourceHeader;

/* The work record. The original kept transfer addresses as 32-bit words: the port keeps the
 * members a caller sets and reads as pointers and drops the transfer state of the decoder. */
typedef struct XglMovieWork {
    unsigned char unmodeled_00[0x3c];
    short width;
    short height;
    short frameCount;
    short currentFrame;
    int stripQwords; /* quadwords per strip row */
    int imageQwords; /* quadwords of one decoded frame */
    unsigned char unmodeled_4c[0x40];
    XglMovieSourceHeader *movieSourceHeader; /* the movie in memory */
    int movieSourceBytes;
    unsigned char unmodeled_94;
    unsigned char streamOpen;
    unsigned char loop;
    unsigned char unmodeled_97[4];
    unsigned char bitPosition;
    unsigned char *imageAddress[2]; /* the two decoded frame buffers */
    void *packetAddress[2];         /* the original's packet areas, not used */
    unsigned long long bitbltbuf;   /* the upload destination of transMode 2 */
    unsigned char activeBuffer;
    unsigned char transMode;
    unsigned char ipuThresholdHigh;
    unsigned char ipuThresholdLow;
    unsigned char *decodeBuffer; /* memory-mode decode buffer, 0 for the player's own */
} XglMovieWork;

void x3_xglMcInitial(void);
void x3_xglMovieInfoInit(XglMovieWork *movie);
int x3_xglMovieOpen(XglMovieWork *movie, const char *streamName);
int x3_xglMoviePlay(XglMovieWork *movie);
int x3_xglMovieRewind(XglMovieWork *movie);
int x3_xglMovieIpuReset(XglMovieWork *movie);

#endif /* INCLUDE_MAIN_XGL_1_H */
