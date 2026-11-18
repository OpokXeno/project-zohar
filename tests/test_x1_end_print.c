/* The print module of the menus (main/end_print.c) on the render services.
 *
 * Each frame draws a known picture (colored bars with a white grid), then queues print commands
 * through endPrintExtFunc and the flush command, and is stepped with the render thread's step,
 * which flushes the font queue and with it the print queue. The finished frame is read back.
 *
 * Most checks run with a synthetic window texture: the texture lookup of the battle interface
 * glue (x1_battle_ui_texture_at) is replaced by one that returns a picture whose texel (u, v)
 * has the color (u & 255, v & 255, 16 + 64 * (u >> 8)), so that each sprite's place, size and
 * texture rectangle can be checked pixel by pixel. One frame is drawn with the real window
 * texture of the field (the twin of data\endou\cfwin.xtx) for looking at. Pictures are written
 * to PICTURE_FOLDER. Exit code 77 means that the packs or a graphics device are not there. */
#include "shared.h"
#include "main/end_print.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_jpeg.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "x1_battle_ui.h"
#include "x1_boot.h"
#include "x1_files.h"
#include "x1_font.h"
#include "x1_frame.h"
#include "x1_picture.h"
#include "x1_window.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <stdlib.h>
#include <sys/stat.h>
#include "x1_test_data.h"

#undef printf

#define MAIN_PACK X1_TEST_MAIN_PACK
#ifndef RENDER_PACK
#define RENDER_PACK X1_TEST_RENDER_PACK
#endif
#define PICTURE_FOLDER X1_TEST_OUTPUT("endprint-check")
#define W ZR_GAME_WIDTH
#define H ZR_GAME_HEIGHT

void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
int x1_WindowTexLoad(unsigned char *buffer, unsigned int request);

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

static ZrContext *context;
static unsigned char background[W * H * 4];
static unsigned char pixels[W * H * 4];
static ZrImage *background_image;
static int frames;

/* ---- The records of the print commands, as end_print.c reads them ---- */
typedef struct PointInfo {
    short x, y;
    int depth;
    unsigned char color[4];
} PointInfo;
typedef struct CircleInfo {
    short x, y;
    int depth;
    unsigned char color[4];
    int radius;
    int pointCount;
    unsigned char pointColor[4];
} CircleInfo;
typedef struct TagInfo {
    short x;
    unsigned short y;
    int depth;
    unsigned char color[4];
    const char *text;
} TagInfo;
typedef struct NumberInfo {
    short x;
    unsigned short y;
    int depth;
    unsigned char color[4];
    int value;
    unsigned short digits;
    unsigned short flags;
} NumberInfo;
typedef struct LinePoint {
    int x, y, z, terminator;
    unsigned char color[4];
    unsigned char unmodeled[12];
} LinePoint;
typedef struct RectInfo {
    short x, y;
    int depth;
    short width, height;
} RectInfo;
typedef struct ThumbInfo {
    short x, y;
    int depth;
    unsigned char unmodeled[4];
    const void *image;
} ThumbInfo;
typedef struct QuadVertex {
    int position[3];
    unsigned char unmodeled[4];
} QuadVertex;
typedef struct QuadInfo {
    unsigned char flags;
    signed char coordinateMode;
    unsigned short uv;
    unsigned char unmodeled[12];
    QuadVertex vertices[4];
    unsigned char colors[4][4];
} QuadInfo;
typedef struct FrameInfo {
    short x, y;
    int depth;
    short width, height;
    unsigned char color[4];
} FrameInfo;
typedef struct EtherEnd {
    float x, y, depth;
    unsigned char unmodeled_0c[4];
    unsigned char color[4];
    unsigned char unmodeled_14[12];
} EtherEnd;
typedef struct JpegInfo {
    short x, y;
    int depth;
    short width, height;
    short offsetX, offsetY;
    unsigned char unmodeled[0x24];
    const unsigned char *image;
} JpegInfo;
typedef struct DecodeContext {
    unsigned char unmodeled_00[8];
    short width, height;
    unsigned char unmodeled_0c[4];
    JpegDecodeControl decode;
    unsigned char *source;
    unsigned char *destination;
} DecodeContext;

void x1_endPrintDirectRibbon(PointInfo *ribbon);
void x1_endPrintDirectCircle(CircleInfo *circle);
void x1_endDecodeJpeg(DecodeContext *context);
void x1_endPrintJpeg(JpegInfo *jpeg);
void x1_endSpriteSet(PrintSpriteInfo *sprite, int flags);

/* ---- Stand-ins for the parts of the game this test does not link or does not want ---- */
void x1_sefDrawEffect3D(void) {}
void x1_nmlModelFlush(void) {}
void x1_nmlModelFlushClear(void) {}
void x1_nmlModelConstruct(void) {}
int x1_nmlModelIsBackBufferRequest(void) {
    return 0;
}
int x1_nmlModelSendPacketChangeSignal(void) {
    return 0;
}
void x1_xglSendSePacket(void) {}
void x1_xglPadFrameRead(void) {}
void x1_xglPadRead(void) {}
void x1_xglPadInitial(void) {}
__attribute__((weak)) void x1_Logo(void) {}
/* Names that files of the main library refer to while their own files are being ported. */
__attribute__((weak)) unsigned char UmnDataBaseStateData[4096];
__attribute__((weak)) unsigned char x1_ItemBoxTbl[4096];
__attribute__((weak)) unsigned char x1_EvtItemTbl[4096];
__attribute__((weak)) unsigned char x1_PauseMenuFieldObjectLabel[64];
__attribute__((weak)) int x1_lineflg, x1_dispflg, x1_printflg, x1_collflg;
__attribute__((weak)) void x1_HexToStr(void) {}
__attribute__((weak)) void x1_updateWind(void) {}
__attribute__((weak)) void x1_updateLight(void) {}
__attribute__((weak)) void x1_initLight2(void) {}
__attribute__((weak)) void x1_initLight3(void) {}
__attribute__((weak)) void x1_initCursor(void) {}
__attribute__((weak)) void x1_drawRect2(void) {}
__attribute__((weak)) void x1_drawBox2(void) {}

/* ---- The texture lookup of the glue ---- */
#define SYN_W 1024
#define SYN_H 256
static unsigned char synthetic_texels[SYN_W * SYN_H * 4];
static ZrImage *synthetic_image;
static int synthetic = 1;
static unsigned int last_palette = 0xFFFFFFFFu;
static unsigned int last_format;
static const void *buffer_log[8];
static int buffer_log_count;

static void texel(int u, int v, unsigned char out[3]) {
    out[0] = u & 255;
    out[1] = v & 255;
    out[2] = 16 + 64 * ((u >> 8) & 3);
}

ZrImage *x1_battle_ui_texture_at(const void *buffer, unsigned int base_block, unsigned int buffer_width,
                                 unsigned int pixel_format, unsigned int palette_block, int *left, int *top,
                                 int *width, int *height) {
    (void)base_block;
    if (buffer_log_count < 8)
        buffer_log[buffer_log_count++] = buffer;
    last_palette = palette_block;
    last_format = pixel_format;
    if (left)
        *left = 0;
    if (top)
        *top = 0;
    if (!synthetic) {
        /* The real twin has the window of the field's window texture with the palette at
         * block 0x378 only. */
        if (pixel_format == X1_TEXTURE_FORMAT_INDEX_8 && buffer_width == 16 && palette_block == 0x378)
            return x1_window_texture(width, height);
        return 0;
    }
    if (synthetic_image == 0) {
        int u, v;
        for (v = 0; v < SYN_H; v++)
            for (u = 0; u < SYN_W; u++) {
                unsigned char *p = &synthetic_texels[(v * SYN_W + u) * 4];
                texel(u, v, p);
                p[3] = 0x80;
            }
        synthetic_image = zr_image_create(context, SYN_W, SYN_H);
        zr_image_update(synthetic_image, synthetic_texels);
    }
    if (width)
        *width = SYN_W;
    if (height)
        *height = SYN_H;
    return synthetic_image;
}

/* ---- The known picture ---- */
static const unsigned char bar_colors[8][3] = {{200, 40, 40},  {40, 200, 40},  {40, 40, 200}, {200, 200, 40},
                                               {40, 200, 200}, {200, 40, 200}, {120, 120, 120}, {230, 150, 60}};

static void make_background(void) {
    int x, y;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            unsigned char *p = &background[(y * W + x) * 4];
            const unsigned char *bar = bar_colors[x / 64];
            int grid = (x % 32) == 16 || (y % 32) == 16;
            p[0] = grid ? 255 : bar[0];
            p[1] = grid ? 255 : bar[1];
            p[2] = grid ? 255 : bar[2];
            p[3] = 0x80;
        }
    }
}

static const unsigned char *bg_at(int x, int y) {
    return &background[(y * W + x) * 4];
}
static const unsigned char *px_at(int x, int y) {
    return &pixels[(y * W + x) * 4];
}

static void draw_background(void) {
    if (background_image == 0) {
        background_image = x1_picture_image(background, W, H);
        zr_image_update(background_image, background);
    }
    x1_picture_draw(background_image, 0, 0, W, H, 0, 0);
}

static void read_frame(void) {
    CHECK(zr_target_read(context, 0, 0, W, H, pixels) == 0);
}

static void write_picture(const char *name) {
    static unsigned char rgb[W * H * 3];
    char path[256];
    int i;
    for (i = 0; i < W * H; i++)
        memcpy(&rgb[i * 3], &pixels[i * 4], 3);
    x1_test_make_output(PICTURE_FOLDER);
    snprintf(path, sizeof(path), PICTURE_FOLDER "/%s", name);
    if (stbi_write_png(path, W, H, 3, rgb, W * 3))
        printf("picture: %s\n", path);
}

static int near(int a, int b, int tolerance) {
    return abs(a - b) <= tolerance;
}

static int is_color(int x, int y, int r, int g, int b, int tolerance) {
    const unsigned char *p = px_at(x, y);
    return near(p[0], r, tolerance) && near(p[1], g, tolerance) && near(p[2], b, tolerance);
}

static int is_background(int x, int y) {
    const unsigned char *b = bg_at(x, y);
    return is_color(x, y, b[0], b[1], b[2], 2);
}

/* The pixel shows texel (u, v), within one texel, modulated by scale/128 per channel. */
static int shows_texel(int x, int y, int u, int v, const int scale[3]) {
    int du, dv, c;
    unsigned char t[3];
    for (dv = -1; dv <= 1; dv++)
        for (du = -1; du <= 1; du++) {
            int ok = 1;
            texel(u + du, v + dv, t);
            for (c = 0; c < 3; c++)
                ok &= near(px_at(x, y)[c], t[c] * scale[c] / 128, 3);
            if (ok)
                return 1;
        }
    return 0;
}

static const int neutral[3] = {128, 128, 128};

/* Checks a rectangle of pixels against a texture rectangle mapped onto it, sampling a grid. */
static int texture_mismatches(int x, int y, int width, int height, int u, int v, int texture_width,
                              int texture_height, const int scale[3]) {
    int i, j, bad = 0;
    for (j = 0; j < height; j += 3)
        for (i = 0; i < width; i += 3) {
            int tu = u + (int)((i + 0.5) * texture_width / width);
            int tv = v + (int)((j + 0.5) * texture_height / height);
            if (!shows_texel(x + i, y + j, tu, tv, scale)) {
                if (bad < 3)
                    fprintf(stderr, "  pixel (%d, %d) is %d %d %d, texel (%d, %d) expected\n", x + i, y + j,
                            px_at(x + i, y + j)[0], px_at(x + i, y + j)[1], px_at(x + i, y + j)[2], tu, tv);
                bad++;
            }
        }
    return bad;
}

/* One frame: the known picture, the scene's direct draws and print commands, the flush and the
 * render thread's step. */
static void step(void (*scene)(void)) {
    draw_background();
    if (scene)
        scene();
    x1_endPrintExtFunc(0, END_PRINT_CMD_EXT_BASE + END_PRINT_EXT_FLUSH, 0);
    x1_xglSleep();
    frames++;
}

/* ---- Frame 1: windows, sprites, quads, numbers, tags ---- */
static FrameInfo window_record;
static FrameInfo frame_record;
static PrintSpriteInfo sprite_record, sprite_record2;
static QuadInfo quad_record;
static NumberInfo number_record, negative_record;
static TagInfo tag_record;

static void scene_sprites(void) {
    window_record = (FrameInfo){40, 40, 100, 100, 60, {128, 128, 128, 128}};
    x1_endPrintExtFunc(0, END_PRINT_CMD_WINDOW, &window_record);
    frame_record = (FrameInfo){40, 120, 100, 80, 40, {128, 128, 128, 128}};
    x1_endPrintExtFunc(0, END_PRINT_CMD_FRAME, &frame_record);

    memset(&sprite_record, 0, sizeof(sprite_record));
    sprite_record.uv = END_PRINT_UV_CUR << 8;
    x1_endSpriteSet(&sprite_record, END_SPRITE_SET_ALL);
    sprite_record.x = 200;
    sprite_record.y = 40;
    sprite_record.depth = 100;
    x1_endPrintExtFunc(0, END_PRINT_CMD_SPRITE, &sprite_record);
    /* The same cell, the next column, at twice the size and with red halved. */
    sprite_record2 = sprite_record;
    sprite_record2.x = 230;
    sprite_record2.column = 1;
    sprite_record2.width = 32;
    sprite_record2.height = 32;
    sprite_record2.color[0] = 64;
    x1_endPrintExtFunc(0, END_PRINT_CMD_SPRITE, &sprite_record2);

    memset(&quad_record, 0, sizeof(quad_record));
    quad_record.flags = 1;
    quad_record.coordinateMode = 0;
    quad_record.uv = (END_PRINT_UV_CUR << 8) | 1;
    quad_record.vertices[0].position[0] = 300;
    quad_record.vertices[0].position[1] = 100;
    quad_record.vertices[0].position[2] = 100;
    x1_endPrintExtFunc(0, END_PRINT_CMD_SPRITE_QUAD, &quad_record);

    number_record = (NumberInfo){200, 100, 100, {128, 128, 128, 128}, 1234, 4, 0};
    x1_endPrintExtFunc(0, END_PRINT_CMD_NUMBER, &number_record);
    negative_record = (NumberInfo){200, 130, 100, {128, 128, 128, 128}, -5, 2, 0};
    x1_endPrintExtFunc(0, END_PRINT_CMD_NUMBER, &negative_record);

    tag_record = (TagInfo){300, 40, 101, {128, 128, 128, 128}, "Ab"};
    x1_endPrintExtFunc(0, END_PRINT_CMD_TAG_FONT, &tag_record);
}

static void check_sprites(void) {
    int bad;
    int k;
    static const int digits[4] = {1, 2, 3, 4};
    static const int half_red[3] = {64, 128, 128};

    step(scene_sprites);
    read_frame();
    write_picture("01-sprites-synthetic.png");

    /* The window: corner pieces 3 by 3, the inside win_uv[8] (0, 0, 128, 128) stretched over
     * 94 by 54 pixels at (43, 43) for the first 54 rows of the texture. */
    bad = texture_mismatches(43, 43, 94, 54, 0, 0, 128, 54, neutral);
    printf("window inside: %d mismatches\n", bad);
    CHECK(bad == 0);
    CHECK(shows_texel(40, 40, 141, 141, neutral));
    CHECK(shows_texel(138, 98, 145, 145, neutral));
    CHECK(is_background(39, 70) && is_background(141, 70) && is_background(90, 39) && is_background(90, 101));
    CHECK(!is_background(40, 70) && !is_background(139, 70));
    /* The frame: the borders only. */
    CHECK(shows_texel(40, 120, 141, 141, neutral));
    CHECK(shows_texel(41, 140, 142, 50, neutral) || !is_background(41, 140));
    CHECK(is_background(80, 140) && is_background(39, 140) && is_background(121, 140));

    /* The sprite: cur_uv[0] (0, 192, 16, 16), 1 to 1. */
    bad = texture_mismatches(200, 40, 16, 16, 0, 192, 16, 16, neutral);
    printf("sprite: %d mismatches\n", bad);
    CHECK(bad == 0);
    CHECK(is_background(199, 48) && is_background(216, 48) && is_background(208, 39) && is_background(208, 56));
    /* Column 1, twice the size, red halved. */
    bad = texture_mismatches(230, 40, 32, 32, 16, 192, 16, 16, half_red);
    printf("scaled sprite: %d mismatches\n", bad);
    CHECK(bad == 0);
    CHECK(is_background(262, 50) && is_background(250, 72));
    /* The quad: cur_uv[1] (64, 160, 16, 16) at (300, 100). */
    bad = texture_mismatches(300, 100, 16, 16, 64, 160, 16, 16, neutral);
    printf("quad: %d mismatches\n", bad);
    CHECK(bad == 0);
    CHECK(is_background(299, 108) && is_background(316, 108));
    /* The number 1234: four digits of num_uv[0] (88, 227, 11, 16), column by digit. */
    for (k = 0; k < 4; k++) {
        bad = texture_mismatches(200 + 11 * k, 100, 11, 16, 88 + 11 * digits[k], 227, 11, 16, neutral);
        printf("digit %d: %d mismatches\n", digits[k], bad);
        CHECK(bad == 0);
    }
    CHECK(is_background(244, 108) && is_background(199, 108));
    /* -5 with two places: the minus sign twice, num_uv[6] (99, 211, 11, 16). */
    printf("minus signs: %d mismatches\n", texture_mismatches(200, 130, 11, 16, 99, 211, 11, 16, neutral) +
                                                 texture_mismatches(211, 130, 11, 16, 99, 211, 11, 16, neutral));
    CHECK(texture_mismatches(200, 130, 11, 16, 99, 211, 11, 16, neutral) == 0);
    CHECK(texture_mismatches(211, 130, 11, 16, 99, 211, 11, 16, neutral) == 0);
    /* Tag "Ab": A is tag_uv[0] (253, 0, 10, 16), b is tag_uv[27] (261, 16, 8, 11) 5 rows lower. */
    bad = texture_mismatches(300, 40, 10, 16, 253, 0, 10, 16, neutral) +
          texture_mismatches(310, 45, 8, 11, 261, 16, 8, 11, neutral);
    printf("tag: %d mismatches\n", bad);
    CHECK(bad == 0);
    CHECK(is_background(312, 42));
    /* The tag and the numbers asked for the palette at block 0x36C, the window for 0x378. */
    CHECK(last_palette == 0x36C && last_format == X1_TEXTURE_FORMAT_INDEX_8);
}

/* ---- Frame 2: untextured primitives ---- */
static PointInfo line_points[3], ribbon_points[5], point_record, direct_ribbon[5];
static CircleInfo circle_record, direct_circle;
static LinePoint line2_points[3];
static EtherEnd ether[2];

static void set_point(PointInfo *p, int x, int y, int depth, int r, int g, int b, int a) {
    p->x = x;
    p->y = y;
    p->depth = depth;
    p->color[0] = r;
    p->color[1] = g;
    p->color[2] = b;
    p->color[3] = a;
}

static void scene_primitives(void) {
    set_point(&line_points[0], 20, 200, 50, 255, 0, 0, 128);
    set_point(&line_points[1], 120, 200, 50, 255, 0, 0, 128);
    line_points[2].depth = 0;
    x1_endPrintExtFunc(0, END_PRINT_CMD_LINE, line_points);

    set_point(&ribbon_points[0], 20, 220, 50, 0, 255, 0, 128);
    set_point(&ribbon_points[1], 20, 260, 50, 0, 255, 0, 128);
    set_point(&ribbon_points[2], 120, 220, 50, 0, 255, 0, 128);
    set_point(&ribbon_points[3], 120, 260, 50, 0, 255, 0, 128);
    ribbon_points[4].depth = 0;
    x1_endPrintExtFunc(0, END_PRINT_CMD_RIBBON, ribbon_points);

    set_point(&point_record, 300, 200, 50, 0, 0, 255, 128);
    x1_endPrintExtFunc(0, END_PRINT_CMD_POINT, &point_record);

    circle_record = (CircleInfo){400, 300, 50, {255, 255, 255, 128}, 30, 33, {255, 255, 0, 128}};
    x1_endPrintExtFunc(0, END_PRINT_CMD_CIRCLE, &circle_record);

    memset(line2_points, 0, sizeof(line2_points));
    line2_points[0] = (LinePoint){20 * 16 + 0x6FF8, 300 * 16 + 0x71F8, 50, 1, {255, 0, 255, 128}, {0}};
    line2_points[1] = (LinePoint){120 * 16 + 0x6FF8, 300 * 16 + 0x71F8, 50, 1, {255, 0, 255, 128}, {0}};
    x1_endPrintExtFunc(0, END_PRINT_CMD_LINE_RAW, line2_points);

    memset(ether, 0, sizeof(ether));
    ether[0].x = 300;
    ether[0].y = 380;
    ether[0].depth = 50;
    ether[1].x = 450;
    ether[1].y = 380;
    ether[1].depth = 50;
    memcpy(ether[0].color, (unsigned char[4]){0, 255, 255, 128}, 4);
    memcpy(ether[1].color, (unsigned char[4]){0, 255, 255, 128}, 4);
    x1_endPrintExtFunc(0, END_PRINT_CMD_ETHER_LINE, ether);

    /* The direct entries draw at once, before the queue. */
    set_point(&direct_ribbon[0], 150, 220, 1, 255, 128, 0, 128);
    set_point(&direct_ribbon[1], 150, 260, 1, 255, 128, 0, 128);
    set_point(&direct_ribbon[2], 190, 220, 1, 255, 128, 0, 128);
    set_point(&direct_ribbon[3], 190, 260, 1, 255, 128, 0, 128);
    direct_ribbon[4].depth = 0;
    x1_endPrintDirectRibbon(direct_ribbon);
    direct_circle = (CircleInfo){100, 380, 50, {0, 0, 0, 128}, 20, 17, {0, 0, 0, 128}};
    x1_endPrintDirectCircle(&direct_circle);
}

static int count_color(int x0, int y0, int x1, int y1, int r, int g, int b) {
    int x, y, n = 0;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
            n += is_color(x, y, r, g, b, 3);
    return n;
}

/* The rows of column x between y0 and y1 that a line of channel c (0 red, 1 green, 2 blue)
 * lights over the background, with the number of them at about half the way to 255 in
 * *half. The print lines are antialiased like the original's (AA1): a line on a pixel
 * boundary covers the two rows beside it at half intensity. */
static int line_rows(int x, int y0, int y1, int c, int *half) {
    int y, rows = 0;
    *half = 0;
    for (y = y0; y < y1; y++) {
        int value = px_at(x, y)[c], back = bg_at(x, y)[c];
        if (value > back + 24) {
            int middle = (back + 255) / 2;
            rows++;
            if (value >= middle - 12 && value <= middle + 12)
                (*half)++;
        }
    }
    return rows;
}

static void check_primitives(void) {
    int n;

    step(scene_primitives);
    read_frame();
    write_picture("02-primitives.png");
    /* The line: red from x 20 to 120 on the boundary above row 200, two rows at half
     * intensity, and no full red pixel. */
    {
        int half;
        n = line_rows(60, 195, 205, 0, &half);
        printf("line: %d rows lit at column 60, %d at half intensity\n", n, half);
        CHECK(n == 2 && half == 2);
        CHECK(count_color(10, 195, 130, 205, 255, 0, 0) == 0);
        CHECK(line_rows(15, 195, 205, 0, &half) == 0 && line_rows(125, 195, 205, 0, &half) == 0);
    }
    /* The ribbon: a green rectangle from (20, 220) to (120, 260). */
    n = count_color(10, 210, 130, 270, 0, 255, 0);
    printf("ribbon: %d green pixels\n", n);
    CHECK(n == 100 * 40);
    CHECK(is_color(20, 220, 0, 255, 0, 3) && is_color(119, 259, 0, 255, 0, 3));
    CHECK(is_background(19, 240) && is_background(120, 240) && is_background(70, 219) && is_background(70, 260));
    /* The point: one blue pixel at (300, 200). */
    n = count_color(295, 195, 305, 205, 0, 0, 255);
    printf("point: %d blue pixels\n", n);
    CHECK(n == 1 && is_color(300, 200, 0, 0, 255, 3));
    /* The circle: white in the middle, yellow at the rim, nothing beyond 31 pixels. */
    CHECK(is_color(400, 300, 255, 255, 255, 12));
    CHECK(is_color(428, 300, 255, 255, 0, 40) && is_color(400, 272, 255, 255, 0, 40));
    CHECK(is_background(433, 300) && is_background(400, 333) && is_background(367, 300));
    /* The raw line: magenta from 20 to 120 on the boundary above row 300, antialiased like
     * the line above. */
    {
        int half;
        n = line_rows(60, 296, 304, 0, &half);
        printf("raw line: %d rows lit at column 60, %d at half intensity\n", n, half);
        CHECK(n == 2 && half == 2);
        CHECK(count_color(10, 296, 130, 304, 255, 0, 255) == 0);
    }
    /* The ether line: cyan from 300 to 450 at row 380 with a glow that fades. */
    {
        /* Its center line is a print line too: the two rows beside it are lit. */
        int half;
        CHECK(line_rows(375, 376, 384, 1, &half) >= 2);
    }
    {
        const unsigned char *glow = px_at(375, 383), *b = bg_at(375, 383);
        printf("ether glow at 3 rows: %d %d %d over %d %d %d\n", glow[0], glow[1], glow[2], b[0], b[1], b[2]);
        CHECK(glow[1] > b[1] && glow[1] < 255);
    }
    CHECK(is_background(375, 392));
    /* The direct ribbon: orange from (150, 220) to (190, 260). */
    n = count_color(140, 210, 200, 270, 255, 128, 0);
    printf("direct ribbon: %d orange pixels\n", n);
    CHECK(n == 40 * 40);
    /* The direct circle: black, radius 20. */
    CHECK(is_color(100, 380, 0, 0, 0, 3) && is_color(115, 380, 0, 0, 0, 3) && is_background(123, 380));
}

/* ---- Frame 3: clip, depth, thumbnail, texture change, JPEG ---- */
static RectInfo scissor_rect, zscissor_rect;
static PrintSpriteInfo clipped_sprite, depth_sprite, changed_sprite;
static ThumbInfo thumb_record;
static unsigned char thumb_pixels[128 * 112 * 4];
static unsigned char other_buffer[16];
static const void *other_buffer_pointer = other_buffer;
static unsigned char *jpeg_pixels;
static JpegInfo jpeg_record;

static void scene_states(void) {
    int x, y;

    if (jpeg_pixels) {
        jpeg_record.x = 300;
        jpeg_record.y = 300;
        jpeg_record.width = 128;
        jpeg_record.height = 112;
        jpeg_record.offsetX = 4;
        jpeg_record.offsetY = 2;
        jpeg_record.depth = 0;
        jpeg_record.image = jpeg_pixels;
        x1_endPrintJpeg(&jpeg_record);
    }

    scissor_rect = (RectInfo){400, 40, 0, 10, 10};
    x1_endPrintExtFunc(0, END_PRINT_CMD_SCISSOR_SET, &scissor_rect);
    memset(&clipped_sprite, 0, sizeof(clipped_sprite));
    clipped_sprite.uv = END_PRINT_UV_CUR << 8;
    x1_endSpriteSet(&clipped_sprite, END_SPRITE_SET_ALL);
    clipped_sprite.x = 395;
    clipped_sprite.y = 35;
    clipped_sprite.depth = 100;
    x1_endPrintExtFunc(0, END_PRINT_CMD_SPRITE, &clipped_sprite);
    x1_endPrintExtFunc(0, END_PRINT_CMD_SCISSOR_RESET, 0);

    /* Depth 1000 over (200, 300, 40, 40), then a sprite at depth 100 across it. */
    zscissor_rect = (RectInfo){200, 300, 1000, 40, 40};
    x1_endPrintExtFunc(0, END_PRINT_CMD_Z_SCISSOR, &zscissor_rect);
    depth_sprite = clipped_sprite;
    depth_sprite.x = 190;
    depth_sprite.y = 290;
    depth_sprite.width = 64;
    depth_sprite.height = 64;
    x1_endPrintExtFunc(0, END_PRINT_CMD_SPRITE, &depth_sprite);

    for (y = 0; y < 112; y++)
        for (x = 0; x < 128; x++) {
            unsigned char *p = &thumb_pixels[(y * 128 + x) * 4];
            p[0] = x * 2;
            p[1] = y * 2;
            p[2] = 200;
            p[3] = 0x80;
        }
    thumb_record.x = 20;
    thumb_record.y = 40;
    thumb_record.depth = 100;
    thumb_record.image = thumb_pixels;
    x1_endPrintExtFunc(0, END_PRINT_CMD_THUMBNAIL, &thumb_record);

    x1_endPrintExtFunc(0, END_PRINT_CMD_FONT_TEX_CHANGE, &other_buffer_pointer);
    changed_sprite = clipped_sprite;
    changed_sprite.x = 450;
    changed_sprite.y = 40;
    x1_endPrintExtFunc(0, END_PRINT_CMD_SPRITE, &changed_sprite);
    x1_endPrintExtFunc(0, END_PRINT_CMD_FONT_TEX_RELOAD, 0);
    x1_endPrintExtFunc(0, END_PRINT_CMD_SPRITE, &changed_sprite);
}

static void check_states(void) {
    int bad, x, y, inside = 0, outside = 0;

    /* A JPEG of the disc, decoded by endDecodeJpeg. */
    {
        static const char path[] = "data\\yajima\\im00.jpg";
        int size = x1_xglCdGetFileSize(path);
        if (size > 0) {
            static DecodeContext decode;
            unsigned char *file = malloc((size_t)size + 2048);
            jpeg_pixels = calloc(512 * (448 + 16), 4);
            x1_xglCdReadFile(path, file, 0, 1);
            memset(&decode, 0, sizeof(decode));
            decode.source = file;
            decode.destination = jpeg_pixels;
            x1_endDecodeJpeg(&decode);
            printf("jpeg: %d by %d\n", decode.decode.imageLimits.width, decode.decode.imageLimits.height);
            CHECK(decode.width == 512 && decode.height == 448);
            CHECK(decode.decode.imageLimits.width == 512 && decode.decode.imageLimits.height == 448);
            free(file);
        } else {
            printf("jpeg: %s not found, left out\n", path);
        }
    }
    buffer_log_count = 0;
    step(scene_states);
    read_frame();
    write_picture("03-states.png");

    /* The clip: only (400..409, 40..49) of the sprite at (395, 35). */
    bad = texture_mismatches(400, 40, 10, 10, 5, 197, 10, 10, neutral);
    printf("clipped sprite: %d mismatches\n", bad);
    CHECK(bad == 0);
    CHECK(is_background(399, 45) && is_background(410, 45) && is_background(405, 39) && is_background(405, 50));
    CHECK(is_background(396, 36));
    /* The depth rectangle keeps the color and holds the nearer depth against the sprite. */
    for (y = 290; y < 354; y += 2)
        for (x = 190; x < 254; x += 2) {
            int in = x >= 200 && x < 240 && y >= 300 && y < 340;
            if (in)
                inside += !is_background(x, y);
            else
                outside += is_background(x, y);
        }
    printf("depth rectangle: %d drawn inside, %d left outside\n", inside, outside);
    CHECK(inside == 0 && outside == 0);
    /* The thumbnail: texels (0, 0) to (128, 102) on 128 by 94 pixels at (20, 40). */
    CHECK(near(px_at(20 + 50, 40 + 40)[0], 100, 4) && near(px_at(20 + 50, 40 + 40)[1], (int)(40.5 * 102 / 94) * 2, 4));
    CHECK(near(px_at(147, 133)[2], 200, 3) && is_background(148, 100) && is_background(80, 134));
    /* The texture change: the sprite after it asked for the other buffer, the one after the
     * reload for the window texture buffer again. */
    {
        int i, saw_other = 0, back = 0;
        for (i = 0; i < buffer_log_count; i++) {
            if (buffer_log[i] == other_buffer)
                saw_other = 1;
            else if (saw_other && buffer_log[i] != other_buffer)
                back = 1;
        }
        printf("texture buffers asked for: %d\n", buffer_log_count);
        CHECK(saw_other && back);
    }
    if (jpeg_pixels) {
        /* The picture at (304, 302), 128 by 112: drawn there, nothing around it. */
        int changed_inside = 0;
        for (y = 302; y < 414; y += 4)
            for (x = 304; x < 432; x += 4)
                changed_inside += !is_background(x, y);
        printf("jpeg: %d of %d samples differ from the background\n", changed_inside, 28 * 32);
        CHECK(changed_inside > 28 * 32 / 2);
        CHECK(is_background(303, 350) && is_background(432, 350) && is_background(350, 301) &&
              is_background(350, 414));
    }
}

/* ---- Frame 4: the real window texture ---- */
static void scene_real(void) {
    window_record = (FrameInfo){40, 40, 100, 200, 120, {128, 128, 128, 128}};
    x1_endPrintExtFunc(0, END_PRINT_CMD_WINDOW, &window_record);
    frame_record = (FrameInfo){260, 40, 100, 200, 60, {128, 128, 128, 128}};
    x1_endPrintExtFunc(0, END_PRINT_CMD_FRAME, &frame_record);
    memset(&sprite_record, 0, sizeof(sprite_record));
    sprite_record.uv = END_PRINT_UV_CUR << 8;
    x1_endSpriteSet(&sprite_record, END_SPRITE_SET_ALL);
    sprite_record.x = 60;
    sprite_record.y = 200;
    sprite_record.depth = 100;
    x1_endPrintExtFunc(0, END_PRINT_CMD_SPRITE, &sprite_record);
    memset(&sprite_record2, 0, sizeof(sprite_record2));
    sprite_record2.uv = (END_PRINT_UV_PAD << 8) | 0;
    x1_endSpriteSet(&sprite_record2, END_SPRITE_SET_ALL);
    sprite_record2.x = 100;
    sprite_record2.y = 200;
    sprite_record2.depth = 100;
    x1_endPrintExtFunc(0, END_PRINT_CMD_SPRITE, &sprite_record2);
    number_record = (NumberInfo){260, 140, 100, {128, 128, 128, 128}, 1234, 4, 0};
    x1_endPrintExtFunc(0, END_PRINT_CMD_NUMBER, &number_record);
}

static void check_real(void) {
    static unsigned char window_buffer[0x80000];
    int width = 0, height = 0;

    synthetic = 0;
    x1_WindowTexLoad(window_buffer, 0);
    if (x1_window_texture(&width, &height) == 0) {
        printf("the render pack has no window texture picture: the real frame is left out\n");
        return;
    }
    printf("window texture: %d by %d\n", width, height);
    step(scene_real);
    read_frame();
    write_picture("04-real-window-texture.png");
    /* The window and frame are drawn, the number with its palette at 0x36C is not. */
    CHECK(!is_background(41, 100) && !is_background(90, 100) && !is_background(261, 70));
    CHECK(is_background(300, 70));
    CHECK(is_background(270, 148));
    synthetic = 1;
}

/* The control thread. Each x1_xglSleep is one turn of the render thread, so one frame. */
void x1_ControlEntry(void *argument) {
    (void)argument;
    zrt_float_mode_enter();
    x1_xglSleep();

    x1_xglFontInitial();
    x1_xglRenderDispOn();
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80000000u);
    x1_xglSleep();
    x1_endPrintInit();

    make_background();
    check_sprites();
    check_primitives();
    check_states();
    check_real();
    CHECK(zr_gpu_error_count(zr_context_gpu(context)) == 0);

    zrt_coop_request_exit(0);
}

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");
    if (probe)
        fclose(probe);
    return probe != 0;
}

int main(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZfsSystem *files;

    zrt_float_mode_enter();
    zlog_add_console_sink();
    if (!file_exists(MAIN_PACK) || !file_exists(RENDER_PACK)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
        return 77;
    }
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        return 77;
    }
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, RENDER_PACK, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);

    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("%d frames, %d failures\n", frames, failures);
    return failures ? 1 : 0;
}
