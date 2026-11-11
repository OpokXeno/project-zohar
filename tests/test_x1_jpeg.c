/* The game's JPEG decoder and encoder.
 *
 * Without game data: a test picture goes through the game's encoder and back through its
 * decoder in the three sampling modes, and the pixels must come back close to the original.
 * With a graphics device: the encoder reads a drawn frame, and a decode without destination
 * buffer lands in the frame. With the user's converted data: the title picture and the logo
 * decode to their full size. An optional argument names a folder that receives the decoded
 * pictures as PPM files and the encoded test pictures, for a look at them and for a
 * comparison with another decoder. */
#include "shared.h"
#include "main/xgl_jpeg.h"
#include "x1_frame.h"
#include "x1_picture.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "x1_test_data.h"

#undef printf

#define PACK_PATH X1_TEST_MAIN_PACK
/* Stands for an area of picture memory that holds the test picture. */
#define TEST_AREA_BASE 0x3800

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

static const char *output_folder;

/* ---- Stand-ins for the parts of the game this test does not link ---- */

/* The console's float to integer conversion: truncation toward zero, saturating. */
__attribute__((weak)) int x1_F2I(float value) {
    if (value >= 2147483648.0f)
        return INT32_MAX;
    if (value <= -2147483648.0f)
        return INT32_MIN;
    return (int)value;
}
__attribute__((weak)) float x1_I2F(int value) {
    return (float)value;
}

/* ---- Helpers ---- */

static void write_file(const char *name, const void *data, size_t size) {
    char path[512];
    FILE *file;

    if (!output_folder)
        return;
    snprintf(path, sizeof(path), "%s/%s", output_folder, name);
    file = fopen(path, "wb");
    if (!file) {
        fprintf(stderr, "cannot write %s\n", path);
        return;
    }
    fwrite(data, 1, size, file);
    fclose(file);
}

static void write_ppm(const char *name, const unsigned char *rgba, int width, int height) {
    char path[512];
    FILE *file;
    int i;

    if (!output_folder)
        return;
    snprintf(path, sizeof(path), "%s/%s", output_folder, name);
    file = fopen(path, "wb");
    if (!file) {
        fprintf(stderr, "cannot write %s\n", path);
        return;
    }
    fprintf(file, "P6\n%d %d\n255\n", width, height);
    for (i = 0; i < width * height; i++)
        fwrite(rgba + i * 4, 1, 3, file);
    fclose(file);
}

/* Gentle gradients in the three channels, a bright and a dark rectangle with hard edges, and
 * a diagonal band that is a little brighter than what it crosses. */
static void make_picture(unsigned char *rgba, int width, int height) {
    int x, y, c;

    for (y = 0; y < height; y++) {
        for (x = 0; x < width; x++) {
            unsigned char *p = rgba + (y * width + x) * 4;
            p[0] = (unsigned char)(60 + x * 120 / (width - 1));
            p[1] = (unsigned char)(70 + y * 110 / (height - 1));
            p[2] = (unsigned char)(190 - (x + y) * 120 / (width + height - 2));
            p[3] = 0x80;
            if (x >= width / 8 && x < width * 3 / 8 && y >= height / 6 && y < height / 2)
                p[0] = p[1] = p[2] = 235;
            if (x >= width * 5 / 8 && x < width * 7 / 8 && y >= height / 2 && y < height * 5 / 6)
                p[0] = p[1] = p[2] = 20;
            if (abs(x - y - width / 4) < 3)
                for (c = 0; c < 3; c++)
                    p[c] = (unsigned char)(p[c] + (255 - p[c]) / 4);
        }
    }
}

/* Mean absolute difference per channel between two pictures. a has rows of a_stride pixels
 * and b rows of b_stride pixels, 4 bytes per pixel. */
static void difference(const unsigned char *a, int a_stride, const unsigned char *b, int b_stride, int width,
                       int height, double mean[3], int *largest) {
    double sum[3] = {0, 0, 0};
    int x, y, c;

    *largest = 0;
    for (y = 0; y < height; y++) {
        for (x = 0; x < width; x++) {
            for (c = 0; c < 3; c++) {
                int d = abs(a[(y * a_stride + x) * 4 + c] - b[(y * b_stride + x) * 4 + c]);
                sum[c] += d;
                if (d > *largest)
                    *largest = d;
            }
        }
    }
    for (c = 0; c < 3; c++)
        mean[c] = sum[c] / ((double)width * height);
}

/* A decode buffer for a picture of any size up to 512 by 448, with room for the rows of
 * the last coded units, and a guard value after it. */
#define DECODE_ROWS (448 + 16)
#define DECODE_BYTES (512 * DECODE_ROWS * 4)
static unsigned char decoded[DECODE_BYTES + 16];
static unsigned char decoded16[512 * DECODE_ROWS * 2];
static unsigned char encoded[512 * 448 * 3];
static unsigned char target[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

static const char *const sampling_name[3] = {"4:4:4", "4:2:2", "4:2:0"};

/* Encodes a rectangle of picture memory and decodes the file again. Returns the size of
 * the file, or 0 when the encoder failed. */
static int round_trip(int base, int width, int height, int quality, int sampling, int *out_width, int *out_height) {
    JpegEncodeRequest encode;
    JpegDecodeControl decode;

    memset(&encode, 0, sizeof(encode));
    encode.outputBuffer = encoded;
    encode.bufferBase = (short)base;
    encode.bufferWidth = 8;
    encode.width = (short)width;
    encode.height = (short)height;
    encode.luminanceQuality = (unsigned char)quality;
    encode.chrominanceQuality = (unsigned char)quality;
    encode.samplingMode = (unsigned char)sampling;
    if (x1_xglJpegEncode(&encode) != 0)
        return 0;
    CHECK(encode.outputSize > 0x26F && encode.outputSize < (int)sizeof(encoded));
    CHECK(encoded[0] == 0xFF && encoded[1] == 0xD8);
    CHECK(encoded[encode.outputSize - 2] == 0xFF && encoded[encode.outputSize - 1] == 0xD9);

    memset(decoded, 0xA5, sizeof(decoded));
    memset(&decode, 0, sizeof(decode));
    decode.source = encoded;
    decode.destination = decoded;
    CHECK(x1_xglJpegDecode(&decode) == 0);
    *out_width = decode.imageLimits.width;
    *out_height = decode.imageLimits.height;
    return encode.outputSize;
}

/* ---- a) The round trip on a picture in memory ---- */

static void test_round_trip(void) {
    static unsigned char picture[64 * 48 * 4];
    static unsigned char odd[50 * 37 * 4];
    static const int qualities[2] = {90, 50};
    char name[64];
    int sampling, q, width, height, size, largest, i;
    double mean[3];
    double limit;

    make_picture(picture, 64, 48);
    x1_picture_area_set(TEST_AREA_BASE, picture, 64, 48);
    for (q = 0; q < 2; q++) {
        for (sampling = 0; sampling < 3; sampling++) {
            size = round_trip(TEST_AREA_BASE, 64, 48, qualities[q], sampling, &width, &height);
            CHECK(size > 0);
            CHECK(width == 64 && height == 48);
            difference(picture, 64, decoded, 64, 64, 48, mean, &largest);
            printf("round trip 64x48 %s quality %d: %d bytes, mean absolute difference R %.2f G %.2f B %.2f, "
                   "largest %d\n",
                   sampling_name[sampling], qualities[q], size, mean[0], mean[1], mean[2], largest);
            /* Under 6 per channel at quality 90. Quality 50 quantizes twice as coarsely and
             * gets a wider limit. */
            limit = qualities[q] >= 90 ? 6.0 : 10.0;
            CHECK(mean[0] < limit && mean[1] < limit && mean[2] < limit);
            /* Alpha is 0 in every pixel, and nothing is written past the picture. */
            for (i = 0; i < 64 * 48; i++)
                if (decoded[i * 4 + 3] != 0)
                    break;
            CHECK(i == 64 * 48);
            CHECK(decoded[64 * 48 * 4] == 0xA5);
            snprintf(name, sizeof(name), "roundtrip_%d_q%d.jpg", sampling, qualities[q]);
            write_file(name, encoded, (size_t)size);
            snprintf(name, sizeof(name), "roundtrip_%d_q%d.ppm", sampling, qualities[q]);
            write_ppm(name, decoded, 64, 48);
        }
    }
    write_ppm("roundtrip_source.ppm", picture, 64, 48);

    /* The 16-bit destination holds the same pixels with 5 bits per channel. */
    {
        JpegDecodeControl decode;
        unsigned short word;
        int same = 1;

        size = round_trip(TEST_AREA_BASE, 64, 48, 90, JPEG_SAMPLING_420, &width, &height);
        memset(&decode, 0, sizeof(decode));
        decode.source = encoded;
        decode.destination = decoded16;
        decode.pixelFormat = JPEG_PIXEL_FORMAT_RGB555;
        CHECK(x1_xglJpegDecode(&decode) == 0);
        CHECK(decode.imageLimits.width == 64 && decode.imageLimits.height == 48);
        for (i = 0; i < 64 * 48; i++) {
            memcpy(&word, decoded16 + i * 2, 2);
            if (word != ((decoded[i * 4] >> 3) | ((decoded[i * 4 + 1] >> 3) << 5) | ((decoded[i * 4 + 2] >> 3) << 10)))
                same = 0;
        }
        CHECK(same);
    }

    /* The crop limit: coded units that start beyond it are left out, the size is still
     * reported in full. */
    {
        JpegDecodeControl decode;

        size = round_trip(TEST_AREA_BASE, 64, 48, 90, JPEG_SAMPLING_420, &width, &height);
        memcpy(target, decoded, 64 * 48 * 4);
        memset(decoded, 0xA5, sizeof(decoded));
        memset(&decode, 0, sizeof(decode));
        decode.source = encoded;
        decode.destination = decoded;
        decode.imageLimits.width = 32;
        decode.imageLimits.height = 16;
        CHECK(x1_xglJpegDecode(&decode) == 0);
        CHECK(decode.imageLimits.width == 64 && decode.imageLimits.height == 48);
        CHECK(memcmp(decoded, target, 32 * 4) == 0);                             /* first row, inside */
        CHECK(memcmp(decoded + 15 * 64 * 4, target + 15 * 64 * 4, 32 * 4) == 0); /* last row inside */
        CHECK(decoded[32 * 4] == 0xA5 && decoded[16 * 64 * 4] == 0xA5);          /* outside */
    }

    /* A size that is not a multiple of the coded unit. The encoder reads past the area and
     * gets its edge pixels, the decoder clips the rows to the width. */
    make_picture(odd, 50, 37);
    x1_picture_area_set(TEST_AREA_BASE, odd, 50, 37);
    for (sampling = 0; sampling < 3; sampling++) {
        size = round_trip(TEST_AREA_BASE, 50, 37, 90, sampling, &width, &height);
        CHECK(size > 0);
        CHECK(width == 50 && height == 37);
        difference(odd, 50, decoded, 50, 50, 37, mean, &largest);
        printf("round trip 50x37 %s quality 90: %d bytes, mean absolute difference R %.2f G %.2f B %.2f, largest %d\n",
               sampling_name[sampling], size, mean[0], mean[1], mean[2], largest);
        CHECK(mean[0] < 6.0 && mean[1] < 6.0 && mean[2] < 6.0);
    }

    /* Without a session and without an area there is nothing to read. */
    x1_picture_area_set(TEST_AREA_BASE, 0, 0, 0);
    {
        JpegEncodeRequest encode;

        memset(&encode, 0, sizeof(encode));
        encode.outputBuffer = encoded;
        encode.bufferBase = TEST_AREA_BASE;
        encode.width = 64;
        encode.height = 48;
        encode.luminanceQuality = encode.chrominanceQuality = 90;
        CHECK(x1_xglJpegEncode(&encode) == -1 && encode.outputSize == 0);
    }
}

/* ---- The frame as the encoder's source, and a decode into the frame ---- */

static void sprite(int x0, int y0, int x1, int y1, unsigned int rgba_first, unsigned int rgba_second) {
    ZrFrame *frame = x1_frame_current();
    ZrState state;
    Zr2dVertex corners[4];

    /* Two triangles with a color per corner make a gradient. */
    memset(corners, 0, sizeof(corners));
    corners[0].x = x0 * 16, corners[0].y = y0 * 16, corners[0].rgba = rgba_first;
    corners[1].x = x1 * 16, corners[1].y = y0 * 16, corners[1].rgba = rgba_second;
    corners[2].x = x0 * 16, corners[2].y = y1 * 16, corners[2].rgba = rgba_first;
    corners[3].x = x1 * 16, corners[3].y = y1 * 16, corners[3].rgba = rgba_second;
    corners[0].q = corners[1].q = corners[2].q = corners[3].q = 1.0f;
    corners[0].fog = corners[1].fog = corners[2].fog = corners[3].fog = 255;
    zr_state_default(&state);
    zr_2d_set_state(frame, &state);
    zr_2d_strip(frame, corners, 4);
}

static void draw_scene(void) {
    sprite(0, 0, 512, 448, 0x80201008u, 0x8040C0F0u);
    sprite(64, 64, 256, 200, 0x80E0E0E0u, 0x80E0E0E0u);
    sprite(300, 240, 460, 400, 0x80000000u, 0x8000FF00u);
}

static int test_frame(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZrContext *context;
    JpegDecodeControl decode;
    int width, height, size, largest;
    double mean[3];

    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, the frame part is skipped\n");
        return 0;
    }
    memset(&args, 0, sizeof(args));
    args.render = context;
    x1_frame_session_set(&args);

    /* The encoder reads the finished frame. */
    x1_frame_set_clear(1, 1, 0x80000000u);
    draw_scene();
    x1_frame_flip();
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, target) == 0);
    size = round_trip(0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 90, JPEG_SAMPLING_420, &width, &height);
    CHECK(size > 0);
    CHECK(width == ZR_GAME_WIDTH && height == ZR_GAME_HEIGHT);
    difference(target, ZR_GAME_WIDTH, decoded, ZR_GAME_WIDTH, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, mean, &largest);
    printf("frame 512x448 4:2:0 quality 90: %d bytes, mean absolute difference R %.2f G %.2f B %.2f, largest %d\n",
           size, mean[0], mean[1], mean[2], largest);
    CHECK(mean[0] < 6.0 && mean[1] < 6.0 && mean[2] < 6.0);
    write_ppm("frame_source.ppm", target, ZR_GAME_WIDTH, ZR_GAME_HEIGHT);
    write_ppm("frame_decoded.ppm", decoded, ZR_GAME_WIDTH, ZR_GAME_HEIGHT);
    write_file("frame.jpg", encoded, (size_t)size);

    /* A thumbnail-sized rectangle of the frame, away from the corner. */
    size = round_trip(0, 128, 112, 50, JPEG_SAMPLING_444, &width, &height);
    CHECK(size > 0 && width == 128 && height == 112);
    {
        JpegEncodeRequest encode;

        memset(&encode, 0, sizeof(encode));
        encode.outputBuffer = encoded;
        encode.x = 200;
        encode.y = 150;
        encode.width = 128;
        encode.height = 112;
        encode.luminanceQuality = encode.chrominanceQuality = 90;
        CHECK(x1_xglJpegEncode(&encode) == 0);
        memset(&decode, 0, sizeof(decode));
        decode.source = encoded;
        decode.destination = decoded;
        CHECK(x1_xglJpegDecode(&decode) == 0);
        difference(target + (150 * ZR_GAME_WIDTH + 200) * 4, ZR_GAME_WIDTH, decoded, 128, 128, 112, mean, &largest);
        printf("frame rectangle 128x112 at (200,150): mean absolute difference R %.2f G %.2f B %.2f, largest %d\n",
               mean[0], mean[1], mean[2], largest);
        CHECK(mean[0] < 6.0 && mean[1] < 6.0 && mean[2] < 6.0);
    }

    /* A decode without destination draws the picture into the frame at the origin. The
     * file is the 128 by 112 rectangle encoded above, and decoded holds its pixels. */
    memset(&decode, 0, sizeof(decode));
    decode.source = encoded;
    decode.originX = 40;
    decode.originY = 24;
    x1_frame_set_clear(1, 1, 0x80FF00FFu);
    x1_frame_flip(); /* the next frame starts with the new clear */
    CHECK(x1_xglJpegDecode(&decode) == 0);
    CHECK(decode.imageLimits.width == 128 && decode.imageLimits.height == 112);
    x1_frame_flip();
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, target) == 0);
    difference(target + (24 * ZR_GAME_WIDTH + 40) * 4, ZR_GAME_WIDTH, decoded, 128, 128, 112, mean, &largest);
    printf("decode into the frame at (40,24): mean absolute difference from the buffer decode R %.2f G %.2f B %.2f, "
           "largest %d\n",
           mean[0], mean[1], mean[2], largest);
    CHECK(largest <= 1);
    /* Around the picture the clear color is untouched. */
    CHECK(target[(24 * ZR_GAME_WIDTH + 39) * 4] == 255 && target[(24 * ZR_GAME_WIDTH + 39) * 4 + 1] == 0);
    CHECK(target[(23 * ZR_GAME_WIDTH + 40) * 4] == 255 && target[(23 * ZR_GAME_WIDTH + 40) * 4 + 1] == 0);
    CHECK(target[(136 * ZR_GAME_WIDTH + 40) * 4] == 255 && target[(136 * ZR_GAME_WIDTH + 40) * 4 + 1] == 0);
    CHECK(target[(24 * ZR_GAME_WIDTH + 168) * 4] == 255 && target[(24 * ZR_GAME_WIDTH + 168) * 4 + 1] == 0);
    write_ppm("frame_with_picture.ppm", target, ZR_GAME_WIDTH, ZR_GAME_HEIGHT);

    zr_context_finish(context);
    x1_frame_session_set(0);
    return 1;
}

/* ---- b) The pictures of the user's data ---- */

static int ends_with(const char *text, const char *tail) {
    size_t a = strlen(text), b = strlen(tail), i;

    if (a < b)
        return 0;
    for (i = 0; i < b; i++) {
        char c = text[a - b + i], d = tail[i];
        if (c >= 'A' && c <= 'Z')
            c += 32;
        if (c == '/')
            c = '\\';
        if (c != d)
            return 0;
    }
    return 1;
}

/* The entry of a disc file, whatever spelling the pack uses for its path. */
static int64_t find_entry(const ZpkPack *pack, const char *path) {
    int64_t index = zpk_find(pack, path, 0);
    uint64_t i;
    ZpkEntryInfo info;

    if (index >= 0)
        return index;
    for (i = 0; i < zpk_entry_count(pack); i++) {
        if (zpk_entry_info(pack, i, &info) == 0 && info.key && ends_with(info.key, path))
            return (int64_t)i;
    }
    return -1;
}

static void decode_disc_picture(const ZpkPack *pack, const char *path, const char *name, int expect_width,
                                int expect_height) {
    JpegDecodeControl decode;
    ZpkEntryInfo info;
    unsigned char *file;
    int64_t index = find_entry(pack, path);
    char out_name[64];

    CHECK(index >= 0);
    if (index < 0)
        return;
    CHECK(zpk_entry_info(pack, (uint64_t)index, &info) == 0);
    /* The decoder looks for markers past the last one, so the file gets a closed end. */
    file = calloc(1, (size_t)info.size + 16);
    CHECK(file != 0);
    if (!file)
        return;
    CHECK(zpk_read(pack, (uint64_t)index, 0, file, (size_t)info.size) == 0);
    file[info.size] = 0xFF;
    file[info.size + 1] = 0xD9;

    memset(decoded, 0xA5, sizeof(decoded));
    memset(&decode, 0, sizeof(decode));
    decode.source = file;
    decode.destination = decoded;
    CHECK(x1_xglJpegDecode(&decode) == 0);
    printf("%s (key \"%s\", %llu bytes): %d x %d\n", path, info.key, (unsigned long long)info.size,
           decode.imageLimits.width, decode.imageLimits.height);
    CHECK(decode.imageLimits.width == expect_width && decode.imageLimits.height == expect_height);
    CHECK(decoded[DECODE_BYTES] == 0xA5);
    if (decode.imageLimits.width > 0 && decode.imageLimits.width <= 512 && decode.imageLimits.height > 0 &&
        decode.imageLimits.height <= 448) {
        snprintf(out_name, sizeof(out_name), "%s.ppm", name);
        write_ppm(out_name, decoded, decode.imageLimits.width, decode.imageLimits.height);
        snprintf(out_name, sizeof(out_name), "%s.jpg", name);
        write_file(out_name, file, (size_t)info.size);
    }
    free(file);
}

static int test_disc_pictures(void) {
    int error = 0;
    ZpkPack *pack = zpk_open(PACK_PATH, &error);

    if (!pack) {
        printf("no converted data, the disc pictures are skipped\n");
        return 0;
    }
    decode_disc_picture(pack, "data\\title.jpg", "title", 512, 448);
    decode_disc_picture(pack, "data\\monologo.jpg", "monologo", 512, 448);
    zpk_close(pack);
    return 1;
}

int main(int argc, char **argv) {
    int with_frame, with_data;

    zlog_add_console_sink();
    if (argc > 1)
        output_folder = argv[1];

    test_round_trip();
    with_frame = test_frame();
    with_data = test_disc_pictures();

    printf("round trip done, frame part %s, disc pictures %s, %d failures\n", with_frame ? "done" : "skipped",
           with_data ? "done" : "skipped", failures);
    return failures ? 1 : 0;
}
