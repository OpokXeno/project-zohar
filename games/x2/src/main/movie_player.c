#include "common.h"
#include "shared.h"
#include "gs.h"
#include "main/movie_player.h"
#include "main/sound_driver.h"
#include "main/gr_screen.h"
#include "main/xgl_cd.h"
#include "main/xgl_dma.h"
#include "main/xgl_packet.h"

/* Movie playback through the player library at 0x14E8A8..0x151CE8. Its creation parameters, its
 * frame record and its method table have the layout of CRI Sofdec's MWPLY interface (creation
 * parameters: file type, maximum bit rate, maximum size, frame pools, streams, work area and its
 * size, composition mode). The names below follow that interface where this TU's own accesses
 * agree with it; each such access is noted at the member. */

/* GIF tag fields (64-bit view of the tag's low doubleword). */
#define GIF_TAG_EOP 0x8000
#define GIF_TAG_NREG_1 0x1000000000000000
#define GIF_TAG_FLG_IMAGE 0x0800000000000000
/* TRXDIR: local-to-local transfer. */
#define GS_TRXDIR_LOCAL_TO_LOCAL 2
#define MOVIE_GIF_TAG_AD_2 (GIF_TAG_NREG_1 | GIF_TAG_EOP | 2)
#define MOVIE_GIF_TAG_AD_5 (GIF_TAG_NREG_1 | GIF_TAG_EOP | 5)
#define MOVIE_GIF_TAG_IMAGE_BLOCK (GIF_TAG_FLG_IMAGE | GIF_TAG_EOP | MOVIE_MACROBLOCK_QWORDS)
/* BITBLTBUF buffer widths, in units of 64 pixels: source 512, destination 512 and 896. */
#define MOVIE_BITBLTBUF_SBW_512 0x80000
#define MOVIE_BITBLTBUF_DBW_512 0x8000000000000
#define MOVIE_BITBLTBUF_DBW_896 ((u64)0xe000 << 36)
#define MOVIE_TRXREG_MACROBLOCK GS_SET_TRXREG(MOVIE_MACROBLOCK, MOVIE_MACROBLOCK)
/* The frame copy of moviePlayerUpdate: one tag quadword, one GIF tag and five A+D registers. */
#define MOVIE_COPY_QWORDS 7
/* EE scratchpad RAM. */
#define SCRATCHPAD_BASE 0x70000000
#define UNCACHED(address) ((u64 *)(((address) & 0x0fffffff) | 0x20000000))

/* Builds the DMA chain that uploads a width x height RGBA32 image at `image` to the GS, one
 * 16x16 macroblock per REF tag, and returns its length in quadwords. With a null `destination`
 * nothing is written and only the length is computed. The destination BITBLTBUF of the header is
 * a placeholder; moviePlayerUpdate overwrites it. */
int x2_makeGstransChain(unsigned int destination, unsigned int image, int width, int height) {
    u64 *packet = UNCACHED(destination);
    /* a copy of image: stepping the parameter itself puts its register copy earlier */
    unsigned int block = image;
    int x;
    int y;

    if (destination != 0) {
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
    for (x = 0; x < width; x += MOVIE_MACROBLOCK) {
        for (y = 0; y < height; y += MOVIE_MACROBLOCK) {
            if (destination != 0) {
                packet[0] = DMA_TAG_ID_CNT | 4;
                packet[1] = DMA_TAG_VIF_DIRECT(4);
                packet[2] = MOVIE_GIF_TAG_AD_2;
                packet[3] = GIF_AD;
                packet[4] = ((u64)x << 32) | ((u64)y << 48);
                packet[5] = GS_TRXPOS;
                packet[6] = 0;
                packet[7] = GS_TRXDIR;
                packet[8] = MOVIE_GIF_TAG_IMAGE_BLOCK;
                packet[9] = 0;
            }
            packet += 10;
            if (destination != 0) {
                ((XglDmaRefTag *)packet)->address = block;
                ((XglDmaRefTag *)packet)->tag = DMA_TAG_ID_REF | MOVIE_MACROBLOCK_QWORDS;
                ((XglDmaRefTag *)packet)->upperQword = DMA_TAG_VIF_DIRECT(MOVIE_MACROBLOCK_QWORDS);
            }
            packet += 2;
            block += MOVIE_MACROBLOCK_BYTES;
        }
    }
    if (destination != 0) {
        packet[1] = 0;
        packet[0] = DMA_TAG_ID_RET;
    }
    packet += 2;
    /* the length in quadwords, from the 24-bit address difference */
    return (((unsigned int)packet - destination) & 0xFFFFFF) >> 4;
}

typedef struct MoviePlayer MoviePlayer;
typedef void (*MoviePlayerMethod)(MoviePlayer *self);

/* The player's method table. Evidenced here: start_file gets the file key (moviePlayerStartFile),
 * get_status returns the MOVIE_STATUS_* value moviePlayerUpdate tests, set_volume gets the result
 * of seVolumeCurve, pause gets game_movie's on/off flag (moviePlayerPause passes its second
 * argument through in $a1). destroy and stop are called with the player alone (moviePlayerDestroy);
 * their names follow the interface order. */
typedef struct MoviePlayerMethods {
    MoviePlayerMethod unmodeled_00[5];
    void (*destroy)(MoviePlayer *self);
    void (*start_file)(MoviePlayer *self, const char *file_key);
    void (*stop)(MoviePlayer *self);
    int (*get_status)(MoviePlayer *self);
    MoviePlayerMethod unmodeled_24;
    void (*pause)(MoviePlayer *self, int on);
    void (*set_volume)(MoviePlayer *self, int volume);
} MoviePlayerMethods;

struct MoviePlayer {
    MoviePlayerMethods *methods;
};

/* get_status values moviePlayerUpdate tells apart: 3 is the end of the movie, 4 a playback error. */
#define MOVIE_STATUS_PLAY_END 3
#define MOVIE_STATUS_ERROR 4

/* The creation parameters moviePlayerParamsInit fills and mwPlyCreateSofdec takes. max_width and
 * max_height are also the size makeGstransChain is built for; base and size are the work area.
 * The other members are only stored here. */
typedef struct MoviePlayerParams {
    int file_type;
    int max_bit_rate;
    int max_width;
    int max_height;
    int frame_pool_count;
    int stream_count;
    int base;
    int size;
    int composition_mode;
    unsigned char unmodeled_24[0xC];
} MoviePlayerParams;

#define MOVIE_FILE_TYPE 1
#define MOVIE_MAX_BIT_RATE 7000000
#define MOVIE_FRAME_POOL_COUNT 3
#define MOVIE_STREAM_COUNT 1

/* The record's handle is the player object mwPlyCreateSofdec creates. It stays an int: typed as a
 * pointer it lands in another alias set and movieRenderBufferAlloc stores it in a different order. */
#define RECORD_PLAYER(record) ((MoviePlayer *)(record)->handle)

#define MOVIE_PATH_MAX 256
/* The parts of a render buffer are rounded up to 64 bytes. */
#define MOVIE_ALIGN 0x40

/* The disc folder of the movie files ("movie\"), and the "%08x.%08x" key format (start sector,
 * then sectors). */
extern const char *x2_moviePathPrefix;
extern const char x2_movieFileKeyFormat[];

/* Starts the movie file `name` on the record's player: sets the volume (unless the record has the
 * extra sound block), builds "<moviePathPrefix><name with / as \>", looks it up on the disc and
 * gives the player the key "lbn.sectors". Returns -1 when the file is missing, else 0. */
int x2_moviePlayerStartFile(MoviePlayerRecord *player, const char *name) {
    char path[MOVIE_PATH_MAX];
    CdFilePosition file;
    const char *source;
    char *destination;
    char character;

    if (player->extra_enabled == 0) {
        RECORD_PLAYER(player)->methods->set_volume(RECORD_PLAYER(player), x2_seVolumeCurve(player->volume));
    }
    destination = path;
    source = x2_moviePathPrefix;
    while (*source != 0) {
        *destination = *source;
        destination++;
        source++;
    }
    source = name;
    do {
        character = *source++;
        if (character == '/') {
            character = '\\';
        }
        *destination++ = character;
    } while (character != 0);
    /* As in the original, this third copy goes on from the byte after the name's terminator
     * (the code at 0x1A0410..0x1A0430 does not load a new source). */
    while (*source != 0) {
        *destination = *source;
        destination++;
        source++;
    }
    if (x2_xglCdGetFileData(path, &file) != 0) {
        return -1;
    }
    /* the key is written over the path, from its second character on */
    /* turned into sectors with a logical shift (srl at 0x1A045C) */
    sprintf(path + 1, x2_movieFileKeyFormat, file.lbn, (unsigned int)file.stored_bytes >> CD_SECTOR_SHIFT);
    RECORD_PLAYER(player)->methods->start_file(RECORD_PLAYER(player), path + 1);
    player->frame_stamp = -1;
    return 0;
}

typedef struct XglPacket XglPacket;

/* The frame record mwPlyGetCurFrm fills: a null image means no new frame. width and height go to
 * makeGstransChain; stamp is kept in the record (never negative for a frame, see frame_stamp). */
typedef struct MovieFrame {
    unsigned int image;
    unsigned char unmodeled_04[4];
    int width;
    int height;
    unsigned char unmodeled_10[0x10];
    int stamp;
    unsigned char unmodeled_24[0x2C];
} MovieFrame;

/* The decoded frame is uploaded to the page sRender.vram.work_buffer_base and copied from there to the page
 * sRender.vram.display_page (main/gr_screen.h). */
void mwPlyGetCurFrm(int handle, MovieFrame *frame);
void mwPlyRelCurFrm(int handle);

/* One step of playback: releases the frame taken last time, takes the next one and, when there is
 * one, queues its upload chain; then, once a frame has arrived, queues the copy of the uploaded
 * page to the page shown. Returns 1 when the player reports the end of the movie, -1 on a playback
 * error (GameMpeg2Play shows the seek-error prompt), 0 otherwise. */
int x2_moviePlayerUpdate(MoviePlayerRecord *player) {
    MovieFrame frame;
    XglPacket *packet;
    u64 *scratch;
    u64 *chain;
    int status;

    packet = x2_xglPacketGetCurrent();
    if (player->frame_held != 0) {
        mwPlyRelCurFrm(player->handle);
    }
    mwPlyGetCurFrm(player->handle, &frame);
    player->frame_held = 0;
    if (frame.image != 0) {
        player->frame_stamp = frame.stamp;
        x2_makeGstransChain(player->chain_address, frame.image, frame.width, frame.height);
        chain = UNCACHED(player->chain_address);
        chain[4] = ((u64)x2_sRender.vram.work_buffer_base << 37) | MOVIE_BITBLTBUF_DBW_512;
        sceVif1PkCall(packet, player->chain_address, 0);
        player->frame_held = 1;
    }
    if (player->frame_stamp >= 0) {
        scratch = (u64 *)SCRATCHPAD_BASE;
        scratch[0] = 0;
        scratch[1] = VIF_DIRECT | (MOVIE_COPY_QWORDS - 1);
        scratch[2] = MOVIE_GIF_TAG_AD_5;
        scratch[3] = GIF_AD;
        scratch[4] = (MOVIE_BITBLTBUF_SBW_512 | (x2_sRender.vram.work_buffer_base << 5)) |
                     ((u64)x2_sRender.vram.display_page << 37) | MOVIE_BITBLTBUF_DBW_512;
        scratch[5] = GS_BITBLTBUF;
        scratch[6] = 0;
        scratch[7] = GS_TRXPOS;
        scratch[8] = GS_SET_TRXREG(MOVIE_WIDTH, MOVIE_HEIGHT);
        scratch[9] = GS_TRXREG;
        scratch[10] = GS_TRXDIR_LOCAL_TO_LOCAL;
        scratch[11] = GS_TRXDIR;
        scratch[12] = 0;
        scratch[13] = GS_TEXFLUSH;
        sceVif1PkCnt(packet, 0);
        sceVif1PkOpenDirectHLCode(packet, 0);
        sceVif1PkAddDirectDataN(packet, scratch, MOVIE_COPY_QWORDS);
        sceVif1PkCloseDirectHLCode(packet);
    }
    status = RECORD_PLAYER(player)->methods->get_status(RECORD_PLAYER(player));
    switch (status) {
    case MOVIE_STATUS_PLAY_END: return 1;
    case MOVIE_STATUS_ERROR: return -1;
    default: return 0;
    }
}

/* Pauses (on != 0) or resumes the player of record; game_movie toggles it with START. */
int x2_moviePlayerPause(MoviePlayerRecord *player, int on) {
    RECORD_PLAYER(player)->methods->pause(RECORD_PLAYER(player), on);
    return 0;
}

void mwPlyDestroyStm(int handle);
void ADXM_Unlock(void);
void ADXM_ExecMain(void);
void korgEvagSetDmaTransCallback(int value);

/* Stops and destroys the player of record, and when the record had the extra sound block,
 * releases it and brings the sound slots back. */
int x2_moviePlayerDestroy(MoviePlayerRecord *player) {
    RECORD_PLAYER(player)->methods->stop(RECORD_PLAYER(player));
    if (player->extra_enabled != 0) {
        mwPlyDestroyStm(player->handle);
    }
    RECORD_PLAYER(player)->methods->destroy(RECORD_PLAYER(player));
    if (player->extra_enabled != 0) {
        ADXM_Unlock();
        ADXM_ExecMain();
        korgEvagSetDmaTransCallback(-1);
        x2_soundSlotsReopen();
    }
    return 0;
}

int mwPlyCalcWorkCprmSfd(MoviePlayerParams *layout);

/* Fills the creation parameters for one 512x448 movie player and has mwPlyCalcWorkCprmSfd compute the
 * size of the work area they need. */
void x2_moviePlayerParamsInit(MoviePlayerParams *layout) {
    memset(layout, 0, sizeof(*layout));
    layout->file_type = MOVIE_FILE_TYPE;
    layout->max_bit_rate = MOVIE_MAX_BIT_RATE;
    layout->max_width = MOVIE_WIDTH;
    layout->max_height = MOVIE_HEIGHT;
    layout->frame_pool_count = MOVIE_FRAME_POOL_COUNT;
    layout->stream_count = MOVIE_STREAM_COUNT;
    layout->composition_mode = 0;
    layout->size = mwPlyCalcWorkCprmSfd(layout);
}

int mwPlyCalcWorkStm(void);

/*
 * Bytes one render buffer needs: the layout block, the GS packet chain for max_width x max_height
 * (16 bytes per quadword), and the optional extra block. Each part is rounded up to 64 bytes.
 */
int x2_movieRenderBufferSize(int include_extra) {
    MoviePlayerParams layout;
    int align_mask;
    int total;

    align_mask = -MOVIE_ALIGN;
    x2_moviePlayerParamsInit(&layout);
    total = (layout.size + MOVIE_ALIGN - 1) & align_mask;
    total += ((x2_makeGstransChain(0, 0, layout.max_width, layout.max_height) * 0x10) + MOVIE_ALIGN - 1) & align_mask;
    if (include_extra != 0) {
        total += (mwPlyCalcWorkStm() + MOVIE_ALIGN - 1) & align_mask;
    }
    return total;
}

int mwPlyCreateStm(int handle, int address, int size);
int mwPlyCreateSofdec(MoviePlayerParams *layout);
int ADXM_Lock(void);

/* Fills one allocation record for the render buffer placed at cursor and returns the cursor past its data. */
int x2_movieRenderBufferAlloc(MoviePlayerRecord *record, int cursor, int extra_enabled) {
    MoviePlayerParams layout;
    int align_mask;

    record->volume = SOUND_LEVEL_MAX;
    record->frame_held = 0;
    record->extra_enabled = extra_enabled;
    if ((unsigned char)extra_enabled != 0) {
        ADXM_Lock();
    }
    align_mask = -MOVIE_ALIGN;
    x2_moviePlayerParamsInit(&layout);
    layout.base = cursor;
    cursor += (layout.size + MOVIE_ALIGN - 1) & align_mask;
    record->handle = mwPlyCreateSofdec(&layout);
    record->chain_address = cursor;
    cursor +=
        ((x2_makeGstransChain(cursor, 0, layout.max_width, layout.max_height) * 0x10) + MOVIE_ALIGN - 1) & align_mask;
    if (record->extra_enabled != 0) {
        int extra_size;

        extra_size = mwPlyCalcWorkStm();
        mwPlyCreateStm(record->handle, cursor, extra_size);
        cursor += (mwPlyCalcWorkStm() + MOVIE_ALIGN - 1) & align_mask;
    }
    return cursor;
}

int sceIpuInit(void);

/* Movie subsystem start, called by InitializeSystem. */
void x2_xglMovieInit(void) {
    sceIpuInit();
}

typedef struct MoviePlayerInitParams {
    float value;
    int flag_a;
    int flag_b;
    int flag_c;
    unsigned char unmodeled_10[0x10];
} MoviePlayerInitParams;

int mwPlyInitSfdFx(MoviePlayerInitParams *params);
extern float x2_movieFrameRate;

void x2_moviePlayerLibraryInit(void) {
    MoviePlayerInitParams params;

    memset(&params, 0, sizeof(params));
    params.flag_c = 0;
    params.value = x2_movieFrameRate;
    params.flag_b = (params.flag_a = 1);
    mwPlyInitSfdFx(&params);
}

int korgEvagSuspend(void);
int mwPlyFinishSfdFx(void);
int ADXT_Finish(void);
int ADXT_DestroyAll(void);
int sceGsSyncVCallback(int (*callback)(void));

void x2_xglRenderAndMovieShutdown(void) {
    sceGsSyncVCallback(0);
    korgEvagSuspend();
    mwPlyFinishSfdFx();
    ADXT_DestroyAll();
    ADXT_Finish();
}

const char x2_movieFileKeyFormat[16] = "%08x.%08x";

float x2_movieFrameRate = 59.9399986f;

const char *x2_moviePathPrefix = "movie\\";
