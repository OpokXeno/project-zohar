#include "common.h"
#include "main/sce_libgraph.h"
#include "shared.h"
#include "gs.h"
#include "main/xgl_cd.h"
#include "main/xgl_render.h"
#include "main/moviePlayer.h"

/* DMA chain tags (EE DMAC packet words) and the GIF tag bits of the image block. */
#define DMA_TAG_ID_RET 0x60000000U

#define DMA_TAG_ID_CNT 0x10000000U

#define DMA_TAG_ID_REF 0x30000000U

#define DMA_TAG_VIF_DIRECT(count) ((0x51000000ULL | (count)) << 32)

#define GIF_TAG_NREG_1 0x1000000000000000ULL

#define GIF_TAG_FLG_IMAGE 0x0800000000000000ULL

#define MOVIE_MACROBLOCK 16

#define MOVIE_MACROBLOCK_BYTES 0x400

#define MOVIE_MACROBLOCK_QWORDS 0x40

#define MOVIE_GIF_TAG_AD_2 (GIF_TAG_NREG_1 | GIF_TAG_EOP | 2)

#define MOVIE_GIF_TAG_IMAGE_BLOCK (GIF_TAG_FLG_IMAGE | GIF_TAG_EOP | MOVIE_MACROBLOCK_QWORDS)

/* BITBLTBUF destination: 896 pixels wide, placeholder until moviePlayerUpdate / moviePlayerPause set it. */
#define MOVIE_BITBLTBUF_DBW_896 (0xe000ULL << 36)

#define MOVIE_TRXREG_MACROBLOCK GS_SET_TRXREG(MOVIE_MACROBLOCK, MOVIE_MACROBLOCK)

/* A DMA REF tag: the tag word, the source address, then the VIF direct word. */
typedef struct DmaRefTag {
    unsigned int tag;
    unsigned int address;
    u64 upperQword;
} DmaRefTag;

/* Builds the DMA chain that uploads a frame's RGBA32 image to the GS, one 16x16 macroblock per
 * REF tag, and returns its length in quadwords. With a null `chainAddress` nothing is written
 * and only the length is computed. */
int x3_makeGstransChain(unsigned int chainAddress, unsigned int image, const MoviePlayerRecord *frame) {
    u64 *packet = (u64 *)((chainAddress & 0x0fffffffU) | 0x20000000U);
    unsigned int macroblockSource = image;
    DmaRefTag *refTag;
    int x;
    int y;

    if (chainAddress != 0) {
        packet[0] = DMA_TAG_ID_CNT | 3;
        packet[1] = DMA_TAG_VIF_DIRECT(3);
        packet[2] = MOVIE_GIF_TAG_AD_2;
        packet[3] = GIF_AD;
        packet[4] = MOVIE_BITBLTBUF_DBW_896;
        packet[5] = GS_BITBLTBUF;
        packet[6] = MOVIE_TRXREG_MACROBLOCK;
        packet[7] = GS_TRXREG;
    }
    packet += 8;
    for (x = 0; x < frame->frame_width; x += MOVIE_MACROBLOCK) {
        for (y = 0; y < frame->frame_height; y += MOVIE_MACROBLOCK) {
            if (chainAddress != 0) {
                packet[0] = DMA_TAG_ID_CNT | 4;
                packet[1] = DMA_TAG_VIF_DIRECT(4);
                packet[2] = MOVIE_GIF_TAG_AD_2;
                packet[3] = GIF_AD;
                packet[4] = ((u64)(frame->origin_x + x) << 32) | ((u64)(frame->origin_y + y) << 48);
                packet[5] = GS_TRXPOS;
                packet[6] = 0;
                packet[7] = GS_TRXDIR;
                packet[8] = MOVIE_GIF_TAG_IMAGE_BLOCK;
                packet[9] = 0;
            }
            packet += 10;
            refTag = (DmaRefTag *)packet;
            if (chainAddress != 0) {
                refTag->address = macroblockSource;
                refTag->tag = DMA_TAG_ID_REF | MOVIE_MACROBLOCK_QWORDS;
                refTag->upperQword = DMA_TAG_VIF_DIRECT(MOVIE_MACROBLOCK_QWORDS);
            }
            packet += 2;
            macroblockSource += MOVIE_MACROBLOCK_BYTES;
        }
    }
    if (chainAddress != 0) {
        packet[1] = 0;
        packet[0] = DMA_TAG_ID_RET;
    }
    packet += 2;
    return (((unsigned int)packet - chainAddress) & 0x00ffffffU) >> 4;
}

extern const char *x3_gMoviePathPrefix;

int x3_seVolumeCurve(unsigned int volume);

void mwPlySetVolumeSofdec(int playerHandle, int value);

void mwPlyStartFileSofdec(int playerHandle, const char *name);

int x3_xglCdCheckFile(const char *path, void *record);


/* Starts the movie file `name` on the player record: sets the volume (unless the record has the
 * extra sound flag), builds the path from the prefix with / as \, looks it up and gives the
 * player the key "lbn.sectors" over the path from its second character. Returns -1 when the
 * file is missing, else 0. */
int x3_moviePlayerStartFile(MoviePlayerRecord *player, const char *name) {
    char path[256];
    CdFilePosition file;
    const char *sourceCursor;
    char *pathCursor;
    char character;

    if (player->extra_enabled == 0) {
        mwPlySetVolumeSofdec(player->playerHandle, x3_seVolumeCurve(player->volume));
    }
    pathCursor = path;
    sourceCursor = x3_gMoviePathPrefix;
    while (*sourceCursor != 0) {
        *pathCursor = *sourceCursor;
        pathCursor++;
        sourceCursor++;
    }
    sourceCursor = name;
    do {
        character = *sourceCursor++;
        if (character == '/') {
            character = '\\';
        }
        *pathCursor++ = character;
    } while (character != 0);
    /* the third copy goes on from the byte after the name's terminator, as the original does */
    while (*sourceCursor != 0) {
        *pathCursor = *sourceCursor;
        pathCursor++;
        sourceCursor++;
    }
    if (x3_xglCdCheckFile(path, &file) != 0) {
        return -1;
    }
    sprintf(path + 1, "%08x.%08x", file.lbn, file.stored_bytes >> 11);
    mwPlyStartFileSofdec(player->playerHandle, path + 1);
    player->frame_stamp = -1;
    return 0;
}

extern XglRenderStateBlock x3_gRenderStateBlock;
/* BITBLTBUF of the frame upload: the destination page (the previous display page) in DBP as page * 32,
 * and DBW 8 (512 pixels). */
#define MOVIE_BITBLTBUF_DBP_SHIFT 37
#define MOVIE_BITBLTBUF_DBW_512 ((u64)8 << 48)

void mwPlyPauseSofdec(int playerHandle, int value);

void sceVif1PkCall(int packet, int dma_address, int flags);

int x3_xglPacketGetCurrent(void);

/* The frame record mwPlyGetCurFrm fills: a null image means no new frame. */
typedef struct MovieCurrentFrame {
    unsigned int image;
    unsigned char unmodeled_04[8];
    int width;
    int height;
    unsigned char unmodeled_14[0x10];
    int stamp;
    unsigned char unmodeled_28[0x68];
} MovieCurrentFrame;

/* Player statuses mwPlyGetStatusSofdec returns that the frame step tells apart. */
#define MOVIE_STATUS_PLAY_END 3
#define MOVIE_STATUS_ERROR 4

void mwPlyRelCurFrm(int playerHandle);
void mwPlyGetCurFrm(int playerHandle, MovieCurrentFrame *frame);
int mwPlyGetStatusSofdec(int playerHandle);

/* Releases the frame taken last time, takes the next one and, when there
 * is one, builds its upload chain (with the previous display page as BITBLTBUF destination)
 * and queues it. Returns 1 at the end of the movie, -1 on a playback error, 0 otherwise. */
int x3_moviePlayerUpdate(MoviePlayerRecord *player) {
    MovieCurrentFrame frame;
    int packet;
    u64 *dma_words;

    packet = x3_xglPacketGetCurrent();
    if (player->frame_held != 0) {
        mwPlyRelCurFrm(player->playerHandle);
    }
    mwPlyGetCurFrm(player->playerHandle, &frame);
    player->frame_held = 0;
    if (frame.image != 0) {
        player->frame_stamp = frame.stamp;
        player->frame_width = frame.width;
        player->frame_height = frame.height;
        x3_makeGstransChain(player->dma_address, frame.image, player);
        dma_words = (u64 *)((player->dma_address & 0x0FFFFFFF) | 0x20000000);
        dma_words[4] = ((u64)x3_gRenderStateBlock.prev_dispfb_base << MOVIE_BITBLTBUF_DBP_SHIFT) | MOVIE_BITBLTBUF_DBW_512;
        sceVif1PkCall(packet, player->dma_address, 0);
        player->frame_held = 1;
    }
    switch (mwPlyGetStatusSofdec(player->playerHandle)) {
    case MOVIE_STATUS_PLAY_END: return 1;
    case MOVIE_STATUS_ERROR: return -1;
    default: return 0;
    }
}

/* Forwards `value` to mwPlyPauseSofdec for the player's handle. When `value` is 0 and the player
 * has a frame, it stores the BITBLTBUF word (the previous display page as destination) at
 * offset 0x20 of the player's DMA packet, then calls sceVif1PkCall on the packet. */
int x3_moviePlayerPause(MoviePlayerRecord *player, int value) {
    int packet;
    unsigned int dma_address;
    u64 *dma_words;

    mwPlyPauseSofdec(player->playerHandle, value);
    if (value == 0 && player->frame_stamp > 0) {
        packet = x3_xglPacketGetCurrent();
        dma_address = player->dma_address;
        dma_words = (u64 *)((dma_address & 0x0FFFFFFF) | 0x20000000);
        dma_words[4] = ((u64)x3_gRenderStateBlock.prev_dispfb_base << MOVIE_BITBLTBUF_DBP_SHIFT) | MOVIE_BITBLTBUF_DBW_512;
        sceVif1PkCall(packet, dma_address, 0);
    }
    return 0;
}

void x3_moviePlayerInit(void);


typedef struct MoviePlayerInitParams {
    float frameRate;
    int flag_a;
    int flag_b;
    int flag_c;
    unsigned char unmodeled_10[0x10];
} MoviePlayerInitParams;

int mwPlyInitSfdFx(MoviePlayerInitParams *sfdInitParams);

typedef int s32;

s32 mwPlyDestroySofdec(s32 value);

s32 mwPlyStopSofdec(s32 value);

/* Stops and destroys the player whose handle is *playerHandle; returns 0. */
s32 x3_moviePlayerReleaseHandle(s32 *playerHandle) {
    mwPlyStopSofdec(*playerHandle);
    mwPlyDestroySofdec(*playerHandle);
    return 0;
}

typedef struct MoviePlayerParams {
    int file_type;
    int max_bit_rate;
    int max_width;
    int max_height;
    int frame_pool_count;
    int stream_count;
    int movieWorkAreaBase;
    int movieWorkAreaSize;
    int composition_mode;
    unsigned char unmodeled_24[0xC];
} MoviePlayerParams;

#define MOVIE_FILE_TYPE 1

#define MOVIE_MAX_BIT_RATE 7000000

#define MOVIE_FRAME_POOL_COUNT 3

#define MOVIE_STREAM_COUNT 1

#define MOVIE_COMPOSITION_MODE 17

int mwPlyCalcWorkCprmSfd(MoviePlayerParams *creationParams);

/* Two halfwords in the .sdata of this TU (no symbol name): the movie width and height. */
extern unsigned short x3_moviePlayerWidth;

extern unsigned short x3_moviePlayerHeight;

void moviePlayerResetDisplayState(void);

void korgEvagSuspend(void);

void mwPlyFinishSfdFx(void);

void ADXT_DestroyAll(void);

/* Fills the creation parameters of one movie player: file type, bit rate, the size from
 * moviePlayerWidth and moviePlayerHeight, frame pools, one stream and the composition mode, and
 * stores the work area size the library computes for them. */
void x3_moviePlayerParamsInit(MoviePlayerParams *creationParams) {
    unsigned short width;
    unsigned short height;
    memset(creationParams, 0, sizeof(*creationParams));
    width = x3_moviePlayerWidth;
    height = x3_moviePlayerHeight;
    creationParams->file_type = MOVIE_FILE_TYPE;
    creationParams->composition_mode = MOVIE_COMPOSITION_MODE;
    creationParams->max_bit_rate = MOVIE_MAX_BIT_RATE;
    creationParams->max_width = width;
    creationParams->max_height = height;
    creationParams->frame_pool_count = MOVIE_FRAME_POOL_COUNT;
    creationParams->stream_count = MOVIE_STREAM_COUNT;
    creationParams->movieWorkAreaSize = mwPlyCalcWorkCprmSfd(creationParams);
}

/* Sets the movie size that moviePlayerParamsInit reads. */
void x3_moviePlayerSetDimensions(u16 width, u16 height) {
    x3_moviePlayerWidth = width;
    x3_moviePlayerHeight = height;
}

/* The bytes moviePlayerSetupObject uses: the work area and the GS transfer chain, each rounded up to 64. */
s32 x3_movieRenderBufferBaseSize(void) {
    MoviePlayerRecord player;
    MoviePlayerParams creationParams;
    s32 workAreaBytes;
    s32 alignMask;

    alignMask = ~0x3F;
    x3_moviePlayerParamsInit(&creationParams);
    player.frame_width = creationParams.max_width;
    player.frame_height = creationParams.max_height;
    workAreaBytes = (creationParams.movieWorkAreaSize + 0x3F) & alignMask;
    return workAreaBytes + (((x3_makeGstransChain(0, 0, &player) * 0x10) + 0x3F) & alignMask);
}

s32 mwPlyCreateSofdec();

/* Sets up a movie player record: default volume 0x7F, origin 0, no frame held and no extra sound block.
 * Creates the player in the work area at movieWorkAreaBase, then builds its GS upload chain right after the
 * work area. Returns the first address past the chain. */
s32 x3_moviePlayerSetupObject(MoviePlayerRecord *player, s32 movieWorkAreaBase) {
    MoviePlayerParams creationParams;
    s32 chainBase;
    s32 movieWorkAreaSize;

    player->volume = 0x7F;
    player->origin_y = 0;
    player->origin_x = 0;
    player->frame_held = 0;
    player->extra_enabled = 0;
    x3_moviePlayerParamsInit(&creationParams);
    movieWorkAreaSize = creationParams.movieWorkAreaSize;
    creationParams.movieWorkAreaBase = movieWorkAreaBase;
    chainBase = movieWorkAreaBase + ((movieWorkAreaSize + 0x3F) & (~0x3F));
    player->playerHandle = mwPlyCreateSofdec(&creationParams);
    player->frame_width = creationParams.max_width;
    player->frame_height = creationParams.max_height;
    player->dma_address = chainBase;
    return chainBase + (((x3_makeGstransChain(chainBase, 0, player) * 0x10) + 0x3F) & (~0x3F));
}

/* Calls moviePlayerResetDisplayState, then sets the movie size to 512 x 448. */
void x3_moviePlayerSetSize(void) {
    moviePlayerResetDisplayState();
    x3_moviePlayerWidth = 512;
    x3_moviePlayerHeight = 448;
}

/* Starts the movie library with the 59.94 frame rate and the flag set (a and b 1, c 0). */
void x3_moviePlayerInit(void) {
    MoviePlayerInitParams sfdInitParams;

    memset(&sfdInitParams, 0, sizeof(sfdInitParams));
    sfdInitParams.flag_c = 0;
    sfdInitParams.frameRate = 59.94f;
    sfdInitParams.flag_b = (sfdInitParams.flag_a = 1);
    mwPlyInitSfdFx(&sfdInitParams);
}

/* Ends the movie playback subsystems: clears the vertical sync callback, then calls the three shutdown routines
   (korgEvagSuspend, whose role the code does not show, then mwPlyFinishSfdFx and ADXT_DestroyAll). */
void x3_moviePlayerTerminate(void) {
    sceGsSyncVCallback(0);
    korgEvagSuspend();
    mwPlyFinishSfdFx();
    ADXT_DestroyAll();
}

extern const char x3_gMoviePathPrefixText[];

const char *x3_gMoviePathPrefix = x3_gMoviePathPrefixText;

unsigned short x3_moviePlayerWidth = 0;

unsigned short x3_moviePlayerHeight = 0;
