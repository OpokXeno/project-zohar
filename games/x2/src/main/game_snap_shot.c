#include "common.h"
#include "shared.h"
#include "main/game_snap_shot.h"
#include "main/xgl_jpeg.h"
#include "main/xgl_dma.h"
#include "main/game_data.h"
#include "main/control_entry.h"
#include "main/gr_screen.h"
#include "main/xgl_cd.h"

typedef unsigned int XglQuadword __attribute__((mode(TI)));

typedef union SnapshotDmaPacket {
    u64 words[24];
    XglQuadword quadwords[12];
} SnapshotDmaPacket;

enum {
    SNAPSHOT_OPEN_FLAGS = 0x602,
    SNAPSHOT_CACHE_LINE_SIZE = 64,
    SNAPSHOT_WIDTH = 512,
    SNAPSHOT_HEIGHT = 448,
    SNAPSHOT_METADATA_SIZE = 160,
    SNAPSHOT_HEADER_SIZE = 6, /* SOI marker, APP14 marker and its length */
    SNAPSHOT_CHANNEL_LUMA = 0,
    SNAPSHOT_CHANNEL_CB = 1,
    SNAPSHOT_CHANNEL_CR = 2,
    SNAPSHOT_THUMBNAIL_WIDTH = 128,
    SNAPSHOT_THUMBNAIL_HEIGHT = 112,
    SNAPSHOT_THUMBNAIL_SOURCE_X = 0x3800,
    SNAPSHOT_THUMBNAIL_SOURCE_Y = 8,
    SNAPSHOT_THUMBNAIL_QUALITY = 50,
    SNAPSHOT_SEGMENT_OVERHEAD = 4,
    SNAPSHOT_MARKER_PREFIX = 0xFF,
    SNAPSHOT_MARKER_SOI = 0xD8,
    SNAPSHOT_MARKER_APP14 = 0xEE,
    SNAPSHOT_FILE_MODE = 0666,
    SNAPSHOT_FRAME1_FBP_MASK = 0x1ff,
    SNAPSHOT_FRAME1_FBW_MASK = 0x3f,
};

typedef struct {
    unsigned char quality;
    unsigned char unmodeled_01[3];
} GameSnapShotQualityChannel;

typedef struct {
    GameSnapShotQualityChannel channel[3];
    unsigned char unmodeled_0c[4];
} GameSnapShotQuality;

extern void SyncDCache(void *start, void *end);
extern int sceGsSyncPath(int mode, int timeout);
/* Points at the slot digit inside the snapshot file name (snapname + 0x1F). */
extern char *x2_snapnameno;
extern GameSnapShotQuality x2_quality_table[5];
extern SnapshotDmaPacket x2_TestPrim_0_002BC220;

int x2_GameSnapShotNumber(int number) {
    if (number >= 0) {
        *x2_snapnameno = number + '0';
    }
    return *x2_snapnameno - '0';
}

void x2_GameSnapShotCheck(void) {}

typedef struct {
    unsigned char unmodeled_00[0x10];
    unsigned long long frame1;
} GameSnapShotDrawEnv;

extern GameSnapShotDrawEnv x2_DrawEnv;
extern const char x2_snapShotLogFormat[];
extern const char x2_snapShotQualityFormat[];
extern int sceOpen(const char *path, int flags, ...);
extern int sceWrite(int fd, const void *buffer, int size);
extern int sceClose(int fd);

/* Encodes the 512x448 display frame (DrawEnv display origin) into the WorkEnd buffer and writes the JPEG to path. */
void x2_GameSnapShotWriteJpeg(const char *path, int quality) {
    JpegEncodeRequest params;
    void *output_buffer;
    int fd;
    int frame_base;

    memset(&params, 0, sizeof(params));
    output_buffer =
        (void *)(((unsigned int)x2_WorkEnd + (SNAPSHOT_CACHE_LINE_SIZE - 1)) & ~(SNAPSHOT_CACHE_LINE_SIZE - 1));
    params.outputBuffer = output_buffer;
    printf(x2_snapShotLogFormat, path, output_buffer);
    frame_base = x2_DrawEnv.frame1 & SNAPSHOT_FRAME1_FBP_MASK;
    params.frameBufferBase = frame_base << 5;
    params.frameBufferWidth = (x2_DrawEnv.frame1 >> 16) & SNAPSHOT_FRAME1_FBW_MASK;
    params.width = SNAPSHOT_WIDTH;
    params.height = SNAPSHOT_HEIGHT;
    params.originX = 0;
    params.originY = 0;
    if (quality < 0) {
        params.luminanceQuality = x2_quality_table[~quality].channel[SNAPSHOT_CHANNEL_LUMA].quality;
        params.chrominanceQuality = x2_quality_table[~quality].channel[SNAPSHOT_CHANNEL_CB].quality;
        params.samplingMode = x2_quality_table[~quality].channel[SNAPSHOT_CHANNEL_CR].quality;
    } else {
        params.luminanceQuality = quality;
        params.chrominanceQuality = quality;
        params.samplingMode = JPEG_SAMPLING_444;
    }
    printf(x2_snapShotQualityFormat, params.luminanceQuality, params.chrominanceQuality, params.samplingMode);
    x2_xglJpegEncode(&params);
    fd = sceOpen(path, SNAPSHOT_OPEN_FLAGS, SNAPSHOT_FILE_MODE);
    sceWrite(fd, params.outputBuffer, params.outputSize);
    sceClose(fd);
}

/* Points at the three-character extension of the snapshot file name. */
extern char *x2_snapnamext;
extern char x2_snapname[];

typedef struct {
    XglClock save_time;
    XglClock play_time;
    int save_word;
    unsigned char unmodeled_14[0x8C];
} GameSnapShotMetadata;

/* Calls GameSnapShotWriteJpeg; with flags & 1 writes the
 * 160-byte metadata to the .bin name first, then advances the four-digit counter in snapnameno. */
void x2_GameSnapShotExecute(int quality, int flags) {
    GameSnapShotMetadata metadata;
    int file_handle;

    x2_GameSnapShotWriteJpeg(x2_snapname, quality);
    if (flags & 1) {
        x2_snapnamext[0] = 'b';
        x2_snapnamext[1] = 'i';
        x2_snapnamext[2] = 'n';
        memset(&metadata, 0, sizeof(metadata));
        x2_xglClockRead(&metadata.save_time);
        x2_xglClockUInt2DayTime(&metadata.play_time, 0);
        metadata.save_word = x2_gameWork.resourceId;
        file_handle = sceOpen(x2_snapname, SNAPSHOT_OPEN_FLAGS, SNAPSHOT_FILE_MODE);
        sceWrite(file_handle, &metadata, sizeof(metadata));
        sceClose(file_handle);
        x2_snapnamext[0] = 'j';
        x2_snapnamext[1] = 'p';
        x2_snapnamext[2] = 'g';
    }
    if (x2_snapnameno[3] == '9') {
        if (x2_snapnameno[2] == '9') {
            x2_snapnameno[1]++;
            x2_snapnameno[2] = '0';
        } else {
            x2_snapnameno[2]++;
        }
        x2_snapnameno[3] = '0';
    } else {
        x2_snapnameno[3]++;
    }
}

unsigned int x2_GameSnapShotSaveThumbnail(int quality, void *output_buffer) {
    JpegEncodeRequest params;
    unsigned long long bitbltbuf;

    bitbltbuf = 0x24020000 | (x2_sRender.draw_buffer_base << 5);
    x2_TestPrim_0_002BC220.words[10] = bitbltbuf | (0xC800ULL << 19);
    x2_TestPrim_0_002BC220.words[8] = 0x801C0;
    SyncDCache(x2_TestPrim_0_002BC220.words, x2_TestPrim_0_002BC220.words + 24);
    sceGsSyncPath(0, 0);
    x2_xglDmaDirectNormal(2, (u32)x2_TestPrim_0_002BC220.words, 12);
    sceGsSyncPath(0, 0);

    memset(&params, 0, sizeof(params));
    params.outputBuffer = output_buffer;
    params.frameBufferBase = SNAPSHOT_THUMBNAIL_SOURCE_X;
    params.frameBufferWidth = SNAPSHOT_THUMBNAIL_SOURCE_Y;
    params.width = SNAPSHOT_THUMBNAIL_WIDTH;
    params.height = SNAPSHOT_THUMBNAIL_HEIGHT;
    params.originX = 0;
    params.originY = 0;
    if (quality < 0) {
        params.luminanceQuality = x2_quality_table[~quality].channel[SNAPSHOT_CHANNEL_LUMA].quality;
        params.chrominanceQuality = x2_quality_table[~quality].channel[SNAPSHOT_CHANNEL_CB].quality;
        params.samplingMode = x2_quality_table[~quality].channel[SNAPSHOT_CHANNEL_CR].quality;
    } else {
        params.luminanceQuality = quality;
        params.chrominanceQuality = quality;
        params.samplingMode = JPEG_SAMPLING_444;
    }
    x2_xglJpegEncode(&params);
    return params.outputSize;
}

int x2_GameSnapShotSave(int quality, unsigned char *output) {
    JpegEncodeRequest params;
    GameSnapShotMetadata meta;
    unsigned char *output_head;
    unsigned char *write_cursor;
    unsigned int thumbnail_size;
    int app14_length;
    int frame_base;

    output_head = output;
    write_cursor = output;
    write_cursor[1] = SNAPSHOT_MARKER_SOI;
    write_cursor[0] = SNAPSHOT_MARKER_PREFIX;
    write_cursor[2] = SNAPSHOT_MARKER_PREFIX;
    write_cursor[3] = SNAPSHOT_MARKER_APP14;
    write_cursor += SNAPSHOT_HEADER_SIZE;

    memset(&meta, 0, SNAPSHOT_METADATA_SIZE);
    x2_xglClockRead(&meta.save_time);
    x2_xglClockUInt2DayTime(&meta.play_time, 0);
    meta.save_word = x2_gameWork.resourceId;
    *(GameSnapShotMetadata *)write_cursor = meta;
    write_cursor += SNAPSHOT_METADATA_SIZE;

    thumbnail_size = x2_GameSnapShotSaveThumbnail(SNAPSHOT_THUMBNAIL_QUALITY, write_cursor);
    app14_length = thumbnail_size + SNAPSHOT_METADATA_SIZE + SNAPSHOT_SEGMENT_OVERHEAD;
    output_head[5] = app14_length;
    output_head[4] = app14_length >> 8;
    write_cursor += thumbnail_size;
    thumbnail_size += SNAPSHOT_METADATA_SIZE + SNAPSHOT_HEADER_SIZE;

    memset(&params, 0, sizeof(params));
    params.outputBuffer = write_cursor;
    frame_base = x2_DrawEnv.frame1 & SNAPSHOT_FRAME1_FBP_MASK;
    params.frameBufferBase = frame_base << 5;
    params.frameBufferWidth = (x2_DrawEnv.frame1 >> 16) & SNAPSHOT_FRAME1_FBW_MASK;
    params.width = SNAPSHOT_WIDTH;
    params.height = SNAPSHOT_HEIGHT;
    params.originX = 0;
    params.originY = 0;
    if (quality < 0) {
        params.luminanceQuality = x2_quality_table[~quality].channel[SNAPSHOT_CHANNEL_LUMA].quality;
        params.chrominanceQuality = x2_quality_table[~quality].channel[SNAPSHOT_CHANNEL_CB].quality;
        params.samplingMode = x2_quality_table[~quality].channel[SNAPSHOT_CHANNEL_CR].quality;
    } else {
        params.luminanceQuality = quality;
        params.chrominanceQuality = quality;
        params.samplingMode = JPEG_SAMPLING_444;
    }
    printf(x2_snapShotLogFormat, x2_snapname, params.outputBuffer);
    printf(x2_snapShotQualityFormat, params.luminanceQuality, params.chrominanceQuality, params.samplingMode);
    x2_xglJpegEncode(&params);
    return thumbnail_size + params.outputSize;
}

int x2_GameSnapShotSaveFile(int slot_number, const void *data, int size) {
    int file_handle;

    if (slot_number >= 0) {
        x2_snapnameno[3] = slot_number % 10 + '0';
        slot_number /= 10;
        x2_snapnameno[2] = slot_number % 10 + '0';
        slot_number /= 10;
        x2_snapnameno[1] = slot_number % 10 + '0';
        slot_number /= 10;
        x2_snapnameno[0] = slot_number % 10 + '0';
    }
    file_handle = sceOpen(x2_snapname, SNAPSHOT_OPEN_FLAGS, SNAPSHOT_FILE_MODE);
    sceWrite(file_handle, data, size);
    sceClose(file_handle);
    slot_number =
        (x2_snapnameno[3] - '0') * 1000 + (x2_snapnameno[2] - '0') * 100 + (x2_snapnameno[1] - '0') * 10 + (x2_snapnameno[0] - '0');
    if (x2_snapnameno[3] == '9') {
        if (x2_snapnameno[2] == '9') {
            x2_snapnameno[1]++;
            x2_snapnameno[2] = '0';
        } else {
            x2_snapnameno[2]++;
        }
        x2_snapnameno[3] = '0';
        return slot_number;
    }
    x2_snapnameno[3]++;
    return slot_number;
}

const char x2_snapShotLogFormat[32] = "*** SnapShot:%s,%08x ***\n";

const char x2_snapShotQualityFormat[24] = "%d,%d,%d\n";

char x2_snapname[40] = "host0:/home/xeno/work/snap/game0000.jpg";

GameSnapShotQuality x2_quality_table[5] = {
    {{{100, 0, 0, 0}, {100, 0, 0, 0}, {0, 0, 0, 0}}, {0, 0, 0, 0}},
    {{{90, 0, 0, 0}, {90, 0, 0, 0}, {0, 0, 0, 0}}, {0, 0, 0, 0}},
    {{{75, 0, 0, 0}, {75, 0, 0, 0}, {0, 0, 0, 0}}, {0, 0, 0, 0}},
    {{{50, 0, 0, 0}, {50, 0, 0, 0}, {0, 0, 0, 0}}, {0, 0, 0, 0}},
    {{{30, 0, 0, 0}, {30, 0, 0, 0}, {0, 0, 0, 0}}, {0, 0, 0, 0}},
};

char *x2_snapnameno = x2_snapname + 31;

char *x2_snapnamext = x2_snapname + 36;

SnapshotDmaPacket x2_TestPrim_0_002BC220 = {{
    0x0000000000000000ULL, 0x5100000B00000000ULL, 0xA08B400000008001ULL, 0x000000E53531EEEEULL, 0x0000000000071001ULL,
    0x0000000000000047ULL, 0x0000000000000060ULL, 0x0000000000000014ULL, 0x0000000000000000ULL, 0x000000000000004CULL,
    0x0000000000000000ULL, 0x0000000000000006ULL, 0x0000008000000080ULL, 0x0000000000000080ULL, 0x0000000000000000ULL,
    0x0000000000000000ULL, 0x000071F700006FF8ULL, 0x00000000FFFFFFFFULL, 0x00001C0000002000ULL, 0x0000000000000000ULL,
    0x000078F7000077F8ULL, 0x00000000FFFFFFFFULL, 0x0000000000000000ULL, 0x000000000000003FULL,
}};
