#include "common.h"
#include "x2_host.h"
#include "shared.h"
#include "main/game_snap_shot.h"
#include "main/xgl_jpeg.h"
#include "main/game_data.h"
#include "main/control_entry.h"
#include "main/gr_screen.h"
#include "main/xgl_cd.h"
#include "x2_picture.h"

#include <string.h>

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
    /* The picture buffer width unit of the original: 64 pixels. */
    SNAPSHOT_BUFFER_WIDTH_UNIT = 64,
};

typedef struct {
    unsigned char quality;
    unsigned char unmodeled_01[3];
} GameSnapShotQualityChannel;

typedef struct {
    GameSnapShotQualityChannel channel[3];
    unsigned char unmodeled_0c[4];
} GameSnapShotQuality;

/* Points at the slot digit inside the snapshot file name (snapname + 0x1F). */
extern char *x2_snapnameno;
extern GameSnapShotQuality x2_quality_table[5];

int x2_GameSnapShotNumber(int number) {
    if (number >= 0) {
        *x2_snapnameno = number + '0';
    }
    return *x2_snapnameno - '0';
}

void x2_GameSnapShotCheck(void) {}

extern const char x2_snapShotLogFormat[];
extern const char x2_snapShotQualityFormat[];

/* Encodes the 512x448 frame of the draw buffer into the WorkEnd buffer and writes the JPEG to path. The original took
 * the buffer base and width from the FRAME_1 word of its draw environment, which names the draw buffer. */
void x2_GameSnapShotWriteJpeg(const char *path, int quality) {
    JpegEncodeRequest params;
    void *output_buffer;
    int fd;

    memset(&params, 0, sizeof(params));
    output_buffer =
        (void *)(((uintptr_t)x2_WorkEnd + (SNAPSHOT_CACHE_LINE_SIZE - 1)) & ~(uintptr_t)(SNAPSHOT_CACHE_LINE_SIZE - 1));
    params.outputBuffer = output_buffer;
    printf(x2_snapShotLogFormat, path, output_buffer);
    params.bufferBase = x2_sRender.draw_buffer_base << 5;
    params.bufferWidth = x2_sRender.reso.frame_width / SNAPSHOT_BUFFER_WIDTH_UNIT;
    params.width = SNAPSHOT_WIDTH;
    params.height = SNAPSHOT_HEIGHT;
    params.x = 0;
    params.y = 0;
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
    fd = x2_host_open(path, SNAPSHOT_OPEN_FLAGS, SNAPSHOT_FILE_MODE);
    x2_host_write(fd, params.outputBuffer, params.outputSize);
    x2_host_close(fd);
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

/* The metadata block is written to files as it is. */
_Static_assert(sizeof(GameSnapShotMetadata) == SNAPSHOT_METADATA_SIZE, "snapshot metadata size");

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
        file_handle = x2_host_open(x2_snapname, SNAPSHOT_OPEN_FLAGS, SNAPSHOT_FILE_MODE);
        x2_host_write(file_handle, &metadata, sizeof(metadata));
        x2_host_close(file_handle);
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

/* The picture read back for the reduced copy, and the reduced copy, which stays registered as the area the encoder
 * reads. */
static unsigned char snapshotFrame[SNAPSHOT_WIDTH * SNAPSHOT_HEIGHT * 4];
static unsigned char snapshotThumbnail[SNAPSHOT_THUMBNAIL_WIDTH * SNAPSHOT_THUMBNAIL_HEIGHT * 4];

/*
 * Makes the reduced copy of the screen the thumbnail is encoded from, and registers it as the area of picture memory
 * at thumbnailBase that the encoder reads (x2_picture_area_set).
 *
 * The original drew the draw buffer (drawBufferBase) as one sprite with bilinear filtering onto a 128 x 112
 * rectangle at block 0x3800, a quarter of its size. The reduction is computed here from the last finished frame with
 * the same filter: each pixel mixes two columns half and half and two rows a quarter and three quarters, where the
 * sprite's texture positions fell. An unreadable frame gives a black thumbnail.
 */
static void snapshot_emit_thumbnail_copy(int drawBufferBase, int width, int height, int thumbnailWidth,
                                         int thumbnailHeight, int thumbnailBase) {
    int x;
    int y;
    int channel;

    memset(snapshotThumbnail, 0, sizeof(snapshotThumbnail));
    if (width == SNAPSHOT_WIDTH && height == SNAPSHOT_HEIGHT && thumbnailWidth == SNAPSHOT_THUMBNAIL_WIDTH &&
        thumbnailHeight == SNAPSHOT_THUMBNAIL_HEIGHT &&
        x2_picture_read(drawBufferBase << 5, 0, 0, SNAPSHOT_WIDTH, SNAPSHOT_HEIGHT, snapshotFrame) == 0) {
        for (y = 0; y < SNAPSHOT_THUMBNAIL_HEIGHT; y++) {
            const unsigned char *upper = snapshotFrame + (size_t)(y * 4 + 1) * SNAPSHOT_WIDTH * 4;
            const unsigned char *lower = snapshotFrame + (size_t)(y * 4 + 2) * SNAPSHOT_WIDTH * 4;

            for (x = 0; x < SNAPSHOT_THUMBNAIL_WIDTH; x++) {
                for (channel = 0; channel < 4; channel++) {
                    int left = (x * 4 + 1) * 4 + channel;
                    int right = (x * 4 + 2) * 4 + channel;
                    int sum = (upper[left] + upper[right]) + 3 * (lower[left] + lower[right]);

                    snapshotThumbnail[(y * SNAPSHOT_THUMBNAIL_WIDTH + x) * 4 + channel] = (sum + 4) / 8;
                }
            }
        }
    }
    x2_picture_area_set(thumbnailBase, snapshotThumbnail, SNAPSHOT_THUMBNAIL_WIDTH, SNAPSHOT_THUMBNAIL_HEIGHT);
}

unsigned int x2_GameSnapShotSaveThumbnail(int quality, void *output_buffer) {
    JpegEncodeRequest params;

    snapshot_emit_thumbnail_copy(x2_sRender.draw_buffer_base, SNAPSHOT_WIDTH, SNAPSHOT_HEIGHT, SNAPSHOT_THUMBNAIL_WIDTH,
                                 SNAPSHOT_THUMBNAIL_HEIGHT, SNAPSHOT_THUMBNAIL_SOURCE_X);

    memset(&params, 0, sizeof(params));
    params.outputBuffer = output_buffer;
    params.bufferBase = SNAPSHOT_THUMBNAIL_SOURCE_X;
    params.bufferWidth = SNAPSHOT_THUMBNAIL_SOURCE_Y;
    params.width = SNAPSHOT_THUMBNAIL_WIDTH;
    params.height = SNAPSHOT_THUMBNAIL_HEIGHT;
    params.x = 0;
    params.y = 0;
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

    output_head = output;
    write_cursor = output;
    write_cursor[1] = SNAPSHOT_MARKER_SOI;
    write_cursor[0] = SNAPSHOT_MARKER_PREFIX;
    write_cursor[2] = SNAPSHOT_MARKER_PREFIX;
    write_cursor[3] = SNAPSHOT_MARKER_APP14;
    write_cursor += SNAPSHOT_HEADER_SIZE;

    memset(&meta, 0, sizeof(meta));
    x2_xglClockRead(&meta.save_time);
    x2_xglClockUInt2DayTime(&meta.play_time, 0);
    meta.save_word = x2_gameWork.resourceId;
    memcpy(write_cursor, &meta, SNAPSHOT_METADATA_SIZE);
    write_cursor += SNAPSHOT_METADATA_SIZE;

    thumbnail_size = x2_GameSnapShotSaveThumbnail(SNAPSHOT_THUMBNAIL_QUALITY, write_cursor);
    app14_length = thumbnail_size + SNAPSHOT_METADATA_SIZE + SNAPSHOT_SEGMENT_OVERHEAD;
    output_head[5] = app14_length;
    output_head[4] = app14_length >> 8;
    write_cursor += thumbnail_size;
    thumbnail_size += SNAPSHOT_METADATA_SIZE + SNAPSHOT_HEADER_SIZE;

    memset(&params, 0, sizeof(params));
    params.outputBuffer = write_cursor;
    params.bufferBase = x2_sRender.draw_buffer_base << 5;
    params.bufferWidth = x2_sRender.reso.frame_width / SNAPSHOT_BUFFER_WIDTH_UNIT;
    params.width = SNAPSHOT_WIDTH;
    params.height = SNAPSHOT_HEIGHT;
    params.x = 0;
    params.y = 0;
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
    file_handle = x2_host_open(x2_snapname, SNAPSHOT_OPEN_FLAGS, SNAPSHOT_FILE_MODE);
    x2_host_write(file_handle, data, size);
    x2_host_close(file_handle);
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
