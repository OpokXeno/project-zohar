/*
 * OV01 original TU 20: 0x00a332e0..0x00a33648 (6 functions)
 */
#include "common.h"
#include "shared.h"

static int mvFlags_00A43724 = 0;
static unsigned char mv2MpegContext[0xC0];

#define MV2_FLAG_INITIALIZED 0x1
#define MV2_FLAG_PLAYING 0x2
#define MV2_FLAG_SKIP_ENABLED 0x4
#define MV2_PLAYING_BIT 1

/* Pad bit that skips a playing movie (PadData.half_2a). */
#define MV2_PAD_SKIP_PRESSED 0x800
/* Decoder arena and CD stream ring size handed to xglMpeg2InfoInit2. */
#define MV2_ARENA_BASE 0x01b9e000
#define MV2_CD_RING_SIZE 0x80000
/* Retry policy: a failed decode is retried until the counter reaches the limit. */
#define MV2_RETRY_LIMIT 2
#define MV2_RETRY_SLEEP_CALLS 10

extern void x1_xglRenderCopyDisp2Draw(void);
extern int x1_xglMpeg2Close(unsigned char *mpegContext);

/*
 * Movie-parameter block that immediately precedes mv2MpegContext. MMv2Play
 * copies its filename argument into the first 0x80 bytes (at most 0x80 bytes,
 * the last byte forced to '\0'). MMv2Exec and MMv2Play both read, increment
 * and clear the retry counter at +0x80. The 6 bytes past the counter are
 * untouched by either function.
 */
typedef struct Mv2Params {
    char filename[0x80];
    short retryCount;
    unsigned char unmodeled_82[6];
} Mv2Params;

static Mv2Params mv2Params;

extern void x1_xglSleep(void);
extern int x1_xglMpeg2Play(unsigned char *mpegContext);
extern int x1_xglMpeg2Open(unsigned char *mpegContext, const char *filename);
extern void *x1_xglMpeg2InfoInit2(void *info, void *arena, int ring_size);
extern void *memset(void *destination, int value, unsigned int count);
extern char *strncpy(char *dest, const char *src, unsigned int n);
extern void x1_MOutputDebugStringWarn(const char *format, ...);
extern PadPrefix x1_PadData;
extern void x1_MMv2Stop(void);

int x1_MMv2Init(void) {
    mvFlags_00A43724 = MV2_FLAG_INITIALIZED | MV2_FLAG_SKIP_ENABLED;
    return 1;
}

/* Advances the playing movie one step: retries a failed decode and stops the movie when skip is pressed. */
void x1_MMv2Exec(void) {
    unsigned char *mpegContext = mv2MpegContext;
    int retryFailed = 0;
    int playResult;

    if (!(mvFlags_00A43724 & MV2_FLAG_PLAYING)) {
        return;
    }

    if ((mvFlags_00A43724 & MV2_FLAG_SKIP_ENABLED) && (x1_PadData.half_2a & MV2_PAD_SKIP_PRESSED)) {
        x1_MMv2Stop();
        return;
    }

    playResult = x1_xglMpeg2Play(mpegContext);

    if (playResult < 0) {
        int i;

        mv2Params.retryCount++;
        x1_xglMpeg2Close(mpegContext);

        for (i = MV2_RETRY_SLEEP_CALLS - 1; i >= 0; i--) {
            x1_xglSleep();
        }

        if (mv2Params.retryCount >= MV2_RETRY_LIMIT) {
            retryFailed = 1;
        } else {
            x1_MOutputDebugStringWarn("MMv2Exec: Retrying...(%d/%d)", mv2Params.retryCount, 1);
            memset(mpegContext, 0, sizeof(mv2MpegContext));
            x1_xglMpeg2InfoInit2(mpegContext, (void *)MV2_ARENA_BASE, MV2_CD_RING_SIZE);
            if (x1_xglMpeg2Open(mpegContext, mv2Params.filename) != 0) {
                x1_MOutputDebugStringWarn("MMv2Exec: Failed to open '%s'", mv2Params.filename);
                retryFailed = 1;
            }
        }
    }

    if (retryFailed) {
        x1_MOutputDebugStringWarn("MMv2Exec: Failed to retry, abort");
        mvFlags_00A43724 &= ~MV2_FLAG_PLAYING;
        return;
    }

    if (playResult > 0) {
        x1_xglRenderCopyDisp2Draw();
        x1_xglMpeg2Close(mpegContext);
        mvFlags_00A43724 &= ~MV2_FLAG_PLAYING;
    }
}

/* Opens filename for playback and resets the retry counter; fails while another movie is playing. */
int x1_MMv2Play(const char *filename) {
    unsigned char *mpegContext = mv2MpegContext;
    Mv2Params *params;

    if (mvFlags_00A43724 & MV2_FLAG_PLAYING) {
        x1_MOutputDebugStringWarn("MMv2Play: Now playing, wait for the end of movie");
        return 0;
    }

    params = (Mv2Params *)(mpegContext - sizeof(Mv2Params));
    memset(params, 0, sizeof(Mv2Params) + sizeof(mv2MpegContext));
    strncpy(params->filename, filename, sizeof(params->filename));
    params->filename[sizeof(params->filename) - 1] = '\0';
    params->retryCount = 0;
    x1_xglMpeg2InfoInit2(mpegContext, (void *)MV2_ARENA_BASE, MV2_CD_RING_SIZE);

    if (x1_xglMpeg2Open(mpegContext, params->filename) != 0) {
        x1_MOutputDebugStringWarn("MMv2Play: Failed to open '%s'", params->filename);
        return 0;
    }

    mvFlags_00A43724 |= MV2_FLAG_PLAYING;
    return 1;
}

/* Stops the playing movie, copying the display to the draw buffer and closing its decoder. */
void x1_MMv2Stop(void) {
    unsigned char *mpegContext = mv2MpegContext;

    if (mvFlags_00A43724 & MV2_FLAG_PLAYING) {
        x1_xglRenderCopyDisp2Draw();
        x1_xglMpeg2Close(mpegContext);
        mvFlags_00A43724 &= ~MV2_FLAG_PLAYING;
    }
}

int x1_MMv2IsPlaying(void) {
    return (mvFlags_00A43724 >> MV2_PLAYING_BIT) & 1;
}

void x1_MMv2SkipEnabled(short enable) {
    if (enable != 0)
        mvFlags_00A43724 |= MV2_FLAG_SKIP_ENABLED;
    else
        mvFlags_00A43724 &= ~MV2_FLAG_SKIP_ENABLED;
}
