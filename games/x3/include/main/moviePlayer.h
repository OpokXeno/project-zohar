/* header_harvest: hand-maintained (tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_MOVIEPLAYER_H
#define INCLUDE_MAIN_MOVIEPLAYER_H

/* The movie player record moviePlayerSetupObject fills in: the player handle, the GS transfer chain, the stamp of
 * the current frame, the origin added to each macroblock position, the frame size (the maximum after the setup,
 * then the size of each frame), the frame-held flag, and the extra-sound flag and volume. */
typedef struct MoviePlayerRecord {
    int playerHandle;            /* +0x00: returned by mwPlyCreateSofdec */
    unsigned int dma_address;    /* +0x04: the GS transfer chain */
    int frame_stamp;             /* +0x08: passed to captionPlayIndex */
    short origin_x;              /* +0x0C */
    short origin_y;              /* +0x0E */
    short frame_width;           /* +0x10 */
    short frame_height;          /* +0x12 */
    unsigned char frame_held;    /* +0x14 */
    unsigned char extra_enabled; /* +0x15 */
    unsigned char volume;        /* +0x16 */
    signed char waitFrames;      /* +0x17: frames the pad is ignored for after a seek/pause */
    unsigned char unmodeled_18[8];
} MoviePlayerRecord;

int x3_moviePlayerUpdate(MoviePlayerRecord *player);

#endif
