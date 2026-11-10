#include "common.h"
#include "game_snap_shot.h"
#include "main/game_loop_state.h"
#include "main/game_snap_shot.h"
#include "main/xgl_cd.h"
#include "main/xgl_jpeg.h"
#include "main/xgl_render.h"
#include "x1_picture.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"

#include <stdio.h>
#include <stdlib.h>

/*
 * Snapshots of the picture as JPEG files, a tool of the developers that the debug menu and
 * the pause screen start, and the thumbnail of the picture that a save file carries.
 *
 * The original wrote the files to the developer's computer under host0:/home/xeno/work/snap.
 * The port writes them to the user's data folder, named "x1-snap-" and the original's file
 * name (game0000.jpg and so on).
 */

enum {
    SNAPSHOT_CACHE_LINE_SIZE = 64,
    SNAPSHOT_WIDTH = 512,
    SNAPSHOT_HEIGHT = 448,
    SNAPSHOT_METADATA_SIZE = 160,
    SNAPSHOT_CHANNEL_LUMA = 0,
    SNAPSHOT_CHANNEL_CB = 1,
    SNAPSHOT_CHANNEL_CR = 2,
    SNAPSHOT_THUMBNAIL_WIDTH = 128,
    SNAPSHOT_THUMBNAIL_HEIGHT = 112,
    /* The area of picture memory the original drew the reduced copy into, and its width in
     * units of 64 pixels. */
    SNAPSHOT_THUMBNAIL_BASE = 0x3800,
    SNAPSHOT_THUMBNAIL_BUFFER_WIDTH = 8,
    SNAPSHOT_FRAME_BUFFER_WIDTH = 8,
    SNAPSHOT_THUMBNAIL_QUALITY = 50,
    SNAPSHOT_SEGMENT_OVERHEAD = 4,
    SNAPSHOT_MARKER_PREFIX = 0xFF,
    SNAPSHOT_MARKER_SOI = 0xD8,
    SNAPSHOT_MARKER_APP14 = 0xEE,
    /* The file name: the four digits and the extension in snapname. */
    SNAPSHOT_NAME_NUMBER = 4,
    SNAPSHOT_NAME_EXTENSION = 9,
};

typedef struct {
    unsigned char quality;
    unsigned char unmodeled_01[3];
} GameSnapShotQualityChannel;

/* Luma and chroma quality, then the chroma sampling (0, 4:4:4, in every preset). */
typedef struct {
    GameSnapShotQualityChannel channel[3];
    unsigned char unmodeled_0c[4];
} GameSnapShotQuality;

typedef struct {
    XglClock clock_reading;
    XglClock game_time;
    int game_state_value;
    unsigned char unmodeled_14[SNAPSHOT_METADATA_SIZE - 20];
} GameSnapShotMetadata;

static char snapname[16] = "game0000.jpg";

/* Points at the four-digit number in the snapshot file name. */
static char *snapnameno = snapname + SNAPSHOT_NAME_NUMBER;

/* Luma, Cb and Cr quality presets, selected by ~quality when the quality argument is negative. */
static GameSnapShotQuality quality_table[5] = {{{{100, {0}}, {100, {0}}, {0, {0}}}, {0}},
                                               {{{90, {0}}, {90, {0}}, {0, {0}}}, {0}},
                                               {{{75, {0}}, {75, {0}}, {0, {0}}}, {0}},
                                               {{{50, {0}}, {50, {0}}, {0, {0}}}, {0}},
                                               {{{30, {0}}, {30, {0}}, {0, {0}}}, {0}}};

/* Points at the file name extension. */
static char *snapnamext = snapname + SNAPSHOT_NAME_EXTENSION;

char x1_GameMovieTransparent = 0;

char x1_GameMovieAlpha = 0;

short x1_GameMovieFrame = 0;

const char x1_snapShotLogFormat[] = "*** SnapShot:%s,%08x ***\n";

const char x1_snapShotQualityFormat[24] = "%d,%d,%d\n";

/* Writes size bytes to the file of the given name in the user's data folder. */
static void snapshot_write(const char *name, const void *data, int size) {
    char path[1024];
    FILE *file;

    if (zp_path(ZP_PATH_USER_DATA, path, sizeof(path)) != 0 ||
        strlen(path) + sizeof("x1-snap-") + strlen(name) > sizeof(path)) {
        zlog_write(zlog_channel("x1"), ZLOG_ERROR, "snapshot: the user data folder is not available");
        return;
    }
    strcat(path, "x1-snap-");
    strcat(path, name);
    file = fopen(path, "wb");
    if (file == NULL) {
        zlog_write(zlog_channel("x1"), ZLOG_ERROR, "snapshot: cannot write %s", path);
        return;
    }
    if (size > 0) {
        fwrite(data, 1, (size_t)size, file);
    }
    fclose(file);
}

/* The coding quality of a request: a preset through ~quality when quality is negative,
 * otherwise quality for luma and chroma with 4:4:4 sampling. */
static void snapshot_quality(JpegEncodeRequest *request, int quality) {
    if (quality < 0) {
        request->luminanceQuality = quality_table[~quality].channel[SNAPSHOT_CHANNEL_LUMA].quality;
        request->chrominanceQuality = quality_table[~quality].channel[SNAPSHOT_CHANNEL_CB].quality;
        request->samplingMode = quality_table[~quality].channel[SNAPSHOT_CHANNEL_CR].quality;
    } else {
        request->luminanceQuality = quality;
        request->chrominanceQuality = quality;
        request->samplingMode = JPEG_SAMPLING_444;
    }
}

/* The request for the whole picture. The original named the buffer on screen through the
 * drawing settings. Any picture buffer reads the last finished frame here. */
static void snapshot_frame_request(JpegEncodeRequest *request, unsigned char *output) {
    memset(request, 0, sizeof(*request));
    request->outputBuffer = output;
    request->bufferBase = x1_sRender.draw_buffer_base << 5;
    request->bufferWidth = SNAPSHOT_FRAME_BUFFER_WIDTH;
    request->width = SNAPSHOT_WIDTH;
    request->height = SNAPSHOT_HEIGHT;
}

/* Sets the first digit of the file name number when number is not negative, and returns that digit. */
int x1_GameSnapShotNumber(int number) {
    if (number >= 0) {
        *snapnameno = number + '0';
    }
    return *snapnameno - '0';
}

void x1_GameSnapShotCheck(void) {}

/* Advance the file number, carrying into the higher digits. */
static void snapshot_number_advance(void) {
    if (snapnameno[3] == '9') {
        if (snapnameno[2] == snapnameno[3]) {
            snapnameno[1]++;
            snapnameno[2] = '0';
        } else {
            snapnameno[2]++;
        }
        snapnameno[3] = '0';
    } else {
        snapnameno[3]++;
    }
}

/*
 * Encodes the displayed frame as a JPEG and writes it to snapname. A negative quality selects a
 * preset through ~quality, otherwise it is the luma quality. Flags bit 0 also writes a .bin
 * metadata file. Then the file number advances.
 *
 * The original encoded into the free memory behind WorkEnd. The file goes to a buffer of its
 * own here, of the size of the uncompressed picture.
 */
void x1_GameSnapShotExecute(int quality, int flags) {
    JpegEncodeRequest request;
    unsigned char *output;

    output = malloc(SNAPSHOT_WIDTH * SNAPSHOT_HEIGHT * 4);
    if (output == NULL) {
        return;
    }
    snapshot_frame_request(&request, output);
    printf(x1_snapShotLogFormat, snapname, 0);
    snapshot_quality(&request, quality);
    printf(x1_snapShotQualityFormat, request.luminanceQuality, request.chrominanceQuality, request.samplingMode);
    x1_xglJpegEncode(&request);
    snapshot_write(snapname, output, request.outputSize);
    free(output);

    /* Optionally write the metadata to the .bin file that shares the image's name. */
    if (flags & 1) {
        GameSnapShotMetadata metadata;

        snapnamext[0] = 'b';
        snapnamext[1] = 'i';
        snapnamext[2] = 'n';
        memset(&metadata, 0, SNAPSHOT_METADATA_SIZE);
        x1_xglClockRead(&metadata.clock_reading);
        x1_xglClockUInt2DayTime(&metadata.game_time, 0);
        /* The original took the halfword at +0x50 of the record, the map number. */
        metadata.game_state_value = x1_GameLoopState.map_number;
        snapshot_write(snapname, &metadata, SNAPSHOT_METADATA_SIZE);

        snapnamext[0] = 'j';
        snapnamext[1] = 'p';
        snapnamext[2] = 'g';
    }
    snapshot_number_advance();
}

/*
 * Encodes the picture reduced to 128 by 112 as a JPEG into output_buffer and returns its size.
 *
 * The original drew the draw buffer a quarter of its size into an area of picture memory with
 * linear filtering, then encoded that area. The reduction is computed here from the last
 * finished frame with the same filter: each pixel mixes two columns half and half and two
 * rows a quarter and three quarters, where the sprite's texture positions fell. The result is
 * registered as that area for the encoder.
 */
unsigned int x1_GameSnapShotSaveThumbnail(int quality, void *output_buffer) {
    static unsigned char thumbnail[SNAPSHOT_THUMBNAIL_WIDTH * SNAPSHOT_THUMBNAIL_HEIGHT * 4];
    JpegEncodeRequest request;
    unsigned char *frame;
    int x;
    int y;
    int channel;

    memset(thumbnail, 0, sizeof(thumbnail));
    frame = malloc(SNAPSHOT_WIDTH * SNAPSHOT_HEIGHT * 4);
    if (frame != NULL) {
        if (x1_picture_read(x1_sRender.draw_buffer_base << 5, 0, 0, SNAPSHOT_WIDTH, SNAPSHOT_HEIGHT, frame) == 0) {
            for (y = 0; y < SNAPSHOT_THUMBNAIL_HEIGHT; y++) {
                const unsigned char *upper = frame + (size_t)(y * 4 + 1) * SNAPSHOT_WIDTH * 4;
                const unsigned char *lower = frame + (size_t)(y * 4 + 2) * SNAPSHOT_WIDTH * 4;
                for (x = 0; x < SNAPSHOT_THUMBNAIL_WIDTH; x++) {
                    for (channel = 0; channel < 4; channel++) {
                        int left = (x * 4 + 1) * 4 + channel;
                        int right = (x * 4 + 2) * 4 + channel;
                        int sum = (upper[left] + upper[right]) + 3 * (lower[left] + lower[right]);
                        thumbnail[(y * SNAPSHOT_THUMBNAIL_WIDTH + x) * 4 + channel] = (sum + 4) / 8;
                    }
                }
            }
        }
        free(frame);
    }
    x1_picture_area_set(SNAPSHOT_THUMBNAIL_BASE, thumbnail, SNAPSHOT_THUMBNAIL_WIDTH, SNAPSHOT_THUMBNAIL_HEIGHT);

    memset(&request, 0, sizeof(request));
    request.outputBuffer = output_buffer;
    request.bufferBase = SNAPSHOT_THUMBNAIL_BASE;
    request.bufferWidth = SNAPSHOT_THUMBNAIL_BUFFER_WIDTH;
    request.width = SNAPSHOT_THUMBNAIL_WIDTH;
    request.height = SNAPSHOT_THUMBNAIL_HEIGHT;
    snapshot_quality(&request, quality);
    x1_xglJpegEncode(&request);
    x1_picture_area_set(SNAPSHOT_THUMBNAIL_BASE, NULL, 0, 0);
    return request.outputSize;
}

/*
 * Writes a snapshot into image: the SOI marker and APP14 segment header, the metadata block, the thumbnail,
 * then the full frame encoded after them. Returns the total size.
 */
int x1_GameSnapShotSave(int quality, unsigned char *x1_image) {
    JpegEncodeRequest request;
    GameSnapShotMetadata metadata;
    unsigned char *header;
    int thumbnail_size;
    int segment_length;

    header = x1_image;
    header[0] = SNAPSHOT_MARKER_PREFIX;
    header[1] = SNAPSHOT_MARKER_SOI;
    header[2] = SNAPSHOT_MARKER_PREFIX;
    header[3] = SNAPSHOT_MARKER_APP14;
    x1_image += 6;
    memset(&metadata, 0, SNAPSHOT_METADATA_SIZE);
    x1_xglClockRead(&metadata.clock_reading);
    x1_xglClockUInt2DayTime(&metadata.game_time, 0);
    metadata.game_state_value = x1_GameLoopState.map_number;
    memcpy(x1_image, &metadata, SNAPSHOT_METADATA_SIZE);
    x1_image += SNAPSHOT_METADATA_SIZE;

    thumbnail_size = x1_GameSnapShotSaveThumbnail(SNAPSHOT_THUMBNAIL_QUALITY, x1_image);
    segment_length = thumbnail_size + SNAPSHOT_METADATA_SIZE + SNAPSHOT_SEGMENT_OVERHEAD;
    header[4] = segment_length >> 8;
    header[5] = segment_length;
    x1_image += thumbnail_size;
    thumbnail_size += SNAPSHOT_METADATA_SIZE + 6;

    /* The full frame starts right after the thumbnail, with the same quality rules as GameSnapShotExecute. */
    snapshot_frame_request(&request, x1_image);
    snapshot_quality(&request, quality);
    printf(x1_snapShotLogFormat, snapname, 0);
    printf(x1_snapShotQualityFormat, request.luminanceQuality, request.chrominanceQuality, request.samplingMode);
    x1_xglJpegEncode(&request);
    return thumbnail_size + request.outputSize;
}

/*
 * Writes size bytes of data to the snapshot file. A non-negative number first sets the
 * four-digit name. Returns the number used, then advances the file number.
 */
int x1_GameSnapShotSaveFile(int number, const void *data, int size) {
    if (number >= 0) {
        snapnameno[3] = number % 10 + '0';
        number /= 10;
        snapnameno[2] = number % 10 + '0';
        number /= 10;
        snapnameno[1] = number % 10 + '0';
        number /= 10;
        snapnameno[0] = number % 10 + '0';
    }
    snapshot_write(snapname, data, size);

    number =
        (snapnameno[3] - '0') * 1000 + (snapnameno[2] - '0') * 100 + (snapnameno[1] - '0') * 10 + (snapnameno[0] - '0');
    snapshot_number_advance();
    return number;
}
