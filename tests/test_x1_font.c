/* The game's text drawing on the render services, against the converted data: the font is
 * loaded through the game's own function, texts with the control codes that change color,
 * position, size and style are printed, and the frame that the render thread's step flushes
 * them into is read back.
 *
 * The picture is also written to PICTURE_PATH for looking at. Exit code 77 means that the
 * packs or a graphics device are not there and the test was skipped. */
#include "shared.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "x1_files.h"
#include "x1_font.h"
#include "x1_frame.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <sys/stat.h>
#include "x1_test_data.h"

#undef printf

#define MAIN_PACK X1_TEST_MAIN_PACK
#define RENDER_PACK X1_TEST_RENDER_PACK
#define PICTURE_FOLDER X1_TEST_OUTPUT("font-check")
#define PICTURE_PATH PICTURE_FOLDER "/test_x1_font.png"

/* Reset, proportional and wide ASCII, effect mode 0: the style most of the game's texts start with. */
#define STYLE "\x0b\x19\x03\x0d\x00"
/* Depth of the texts, in ordering bucket 0. */
#define DEPTH 0x00fffff0

void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
unsigned char x1_xglFontLoad(int font_index, int load_flags);
int x1_xglFontCheckProportional(unsigned char high, int low);
void x1_xglFontDebugHex(int x, int y, unsigned int value, int digits);

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

static ZrContext *context;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];
/* The clear color: red 16, green 32, blue 64. */
static const int background[3] = {16, 32, 64};

/* ---- Stand-ins for the parts of the game this test does not link ---- */
signed char x1_FLAG_FRAME_60;
unsigned char x1_PadData[0x68];
static int window_loads;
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
void x1_xglStudioInit(void) {}
void x1_xglStudioPictureWidth(int before, int now) {
    (void)before;
    (void)now;
}
void x1_xglStudioMainCameraInit(void) {}
void x1_xglStudioEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}
int x1_WindowTexLoad(unsigned char *buffer, unsigned int request) {
    (void)request;
    window_loads += buffer != 0;
    return 0;
}
static unsigned int random_calls;
unsigned short x1_xglSRand(void) {
    random_calls++;
    return 0x1234;
}

/* ---- Looking at the frame ---- */
/* Writes the frame as a picture without its alpha, which is the frame's mask and not coverage. */
static void write_picture(const char *path) {
    static unsigned char rgb[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3];
    int i;
    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++)
        memcpy(&rgb[i * 3], &pixels[i * 4], 3);
    x1_test_make_output(PICTURE_FOLDER);
    if (stbi_write_png(path, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 3, rgb, ZR_GAME_WIDTH * 3))
        printf("picture: %s\n", path);
}

static int is_background(int x, int y) {
    const unsigned char *p = &pixels[(y * ZR_GAME_WIDTH + x) * 4];
    return abs(p[0] - background[0]) <= 3 && abs(p[1] - background[1]) <= 3 && abs(p[2] - background[2]) <= 3;
}

typedef struct Area {
    int count;       /* pixels that are not background */
    long sum[3];     /* their colors added up */
    int black;       /* pixels that are black */
    int right, left; /* extent of the pixels that are not background */
    int bottom;
} Area;

static Area look(int x0, int y0, int x1, int y1) {
    Area area;
    int x, y;
    memset(&area, 0, sizeof(area));
    area.left = x1;
    area.right = x0 - 1;
    area.bottom = y0 - 1;
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            const unsigned char *p = &pixels[(y * ZR_GAME_WIDTH + x) * 4];
            if (is_background(x, y))
                continue;
            area.count++;
            area.sum[0] += p[0];
            area.sum[1] += p[1];
            area.sum[2] += p[2];
            area.black += p[0] < 4 && p[1] < 4 && p[2] < 4;
            if (x > area.right)
                area.right = x;
            if (x < area.left)
                area.left = x;
            if (y > area.bottom)
                area.bottom = y;
        }
    }
    return area;
}

/* True when one color channel of the area clearly leads the other two. */
static int dominant(const Area *area, int channel) {
    int other;
    for (other = 0; other < 3; other++)
        if (other != channel && area->sum[channel] < area->sum[other] * 2)
            return 0;
    return area->count > 0;
}

/* ---- Draw callbacks ---- */
static int queued_calls, code_calls;
static unsigned int code_argument;
static int queued_marker;

/* A callback queued by xglFontPrintExtFunc: draws a yellow square with a state of its own. */
static void queued_callback(FontDrawCursor *cursor, void *argument) {
    ZrState state;
    Zr2dVertex corners[2] = {{420 * 16, 300 * 16, 0, 0x8000ffffu, 0, 0, 1, 255},
                             {450 * 16, 330 * 16, 0, 0x8000ffffu, 0, 0, 1, 255}};
    queued_calls += argument == &queued_marker;
    zr_state_default(&state);
    zr_2d_set_state(cursor->frame, &state);
    zr_2d_sprite(cursor->frame, corners);
}

/* A callback named inside a text: moves the cursor to the right by its argument. */
static void code_callback(FontDrawCursor *cursor, unsigned int argument) {
    code_calls++;
    code_argument = argument;
    cursor->x += argument;
}

static void print_scene(int callback_index) {
    char text[96];
    FontPrintArgument arguments[5];

    /* Plain text, and the same measured by the game. */
    x1_xglFontPrint(32, 32, DEPTH, STYLE "Hello, Zohar! 0123");
    /* Color (code 12) and an absolute position inside the text (code 8, X only). */
    x1_xglFontPrint(32, 64, DEPTH,
                    STYLE "\x0c\xff\x20\x20"
                          "Red"
                          "\x08\x01\x00\xc8\x0c\x20\xff\x20"
                          "Green"
                          "\x08\x01\x01\x68\x0c\x20\x20\xff"
                          "Blue");
    /* Size (code 18): twice, then back. */
    x1_xglFontPrint(32, 96, DEPTH,
                    STYLE "\x12\x20\x20"
                          "Big"
                          "\x12\x10\x10"
                          " normal");
    /* Effects (codes 13 and 14): shadow, bold, outline in red. */
    x1_xglFontPrint(32, 150, DEPTH,
                    STYLE "\x0d\x02\x0e\x02\x02\x00\x00\x00"
                          "Shadow "
                          "\x0d\x04"
                          "Bold "
                          "\x0d\x03\x0e\x01\x01\xff\x00\x00"
                          "Outline");
    /* Without the wide style: the small glyphs at twice their size. With effect mode 1 the
     * whole cell is drawn, so the text stands in a black box. */
    x1_xglFontPrint(32, 184, DEPTH,
                    "\x0b"
                    "Small 8x8 <box>");
    /* Line height (code 21), newline (10), tab (9) and a relative step (code 8, flags 0x18). */
    x1_xglFontPrint(32, 210, DEPTH,
                    STYLE "\x15\x02\x01\x0c"
                          "Line one\nLine two\tTab"
                          "\x08\x18\x00\x10\x00\x08"
                          "step");
    /* Two-byte characters, the compact style (code 24), the hash escape and a blend with
     * half the alpha (code 15). The line height goes back to its default. */
    x1_xglFontPrint(32, 270, DEPTH,
                    STYLE "\x15\x02\x01\x08"
                          "\xa4\xa2\xa4\xa4\xa4\xa6\xb4\xc1\xbb\xfa "
                          "\x18\x01\xa5\xa2\xa5\xa4\xa5\xa6\x18\x00"
                          " p#28ch#28 "
                          "\x0f\x44\x00\x40"
                          "faint");
    /* A slant (code 21, sub-command 5), then upright again. */
    x1_xglFontPrint(32, 300, DEPTH,
                    STYLE "\x15\x02\x05\x06"
                          "Slanted"
                          "\x15\x02\x05\x00"
                          " upright");
    /* A callback named in the text between two letters, with an argument of 40. */
    memset(text, 0, sizeof(text));
    memcpy(text, STYLE "A", 6);
    text[6] = 0x17;
    text[7] = 0;
    text[8] = 0;
    text[9] = (char)callback_index;
    text[10] = 0;
    text[11] = 0;
    text[12] = 0;
    text[13] = 40;
    text[14] = 'B';
    x1_xglFontPrint(32, 330, DEPTH, text);
    /* Formatted numbers, with the small digits. */
    arguments[0].text = "\x0b\x0d\x00"
                        "N=%5d H=%4x F=%f S=%s";
    arguments[1].integer = (unsigned int)-1234;
    arguments[2].integer = 0xbeef;
    arguments[3].real = 3.25;
    arguments[4].text = "ok";
    x1_xglFontPrintf(32, 360, DEPTH, arguments);
    /* A queued callback, in a later bucket than the texts. */
    x1_xglFontPrintExtFunc(0x01ffffff, queued_callback, &queued_marker);
    /* Debug prints are off in the shipped game: nothing comes of these. */
    x1_xglFontDebugPrintf(200, 200, "debug %d %s", 5, "text");
    x1_xglFontDebugHex(200, 210, 0x1234, 4);
    /* The repeating region of code 19 is not drawn. It still takes its random numbers. */
    x1_xglFontPrintDirectOT(0, "\x13\x83\x83");
}

/* The control thread. Each x1_xglSleep is one turn of the render thread, so one frame. */
void x1_ControlEntry(void *argument) {
    Area area, red, green, blue, big, box;
    const unsigned char *file_bytes;
    int width, callback_index, sheets, sheet_width, sheet_height;
    (void)argument;
    x1_xglSleep(); /* the render thread initialises on its first turn */

    /* ---- Loading, through the game's own function ---- */
    x1_xglFontInitial();
    CHECK(window_loads == 1);
    CHECK(x1_font_twin_ready());
    sheets = x1_font_twin_sheets(&sheet_width, &sheet_height);
    CHECK(sheets == 4 && sheet_width == 640 && sheet_height == 768);
    CHECK(x1_xglFontLoad(1, 0) == 1); /* returns the font that was selected */
    file_bytes = x1_xglFontGetLoadAddress();
    CHECK(file_bytes != 0 && file_bytes[12] == 0x01 && file_bytes[13] == 0x3c && file_bytes[15] == 0x51);
    CHECK((x1_xglFontGetFlags() & 1) == 1);

    /* ---- Measuring, from the bytes of the font file ---- */
    CHECK(x1_xglFontGetSPcodeSize(12, (const unsigned char *)"\x0c\x01\x02\x03") == 3);
    CHECK(x1_xglFontGetSPcodeSize(8, (const unsigned char *)"\x08\x07") == 8);
    CHECK(x1_xglFontGetSPcodeSize(21, (const unsigned char *)"\x15\x02\x01\x0c") == 3);
    CHECK(x1_xglFontGetSPcodeSize(23, (const unsigned char *)"\x17") == 7);
    CHECK(x1_xglFontCheckProportional(0xa3, 0xc1) == 11); /* the capital A */
    CHECK(x1_xglFontAscii2Euc('A', 0) == 0xa3c1);
    CHECK(x1_xglFontGetStringWidth("abc") == 48); /* the small glyphs at twice their size */
    width = x1_xglFontGetStringWidth(STYLE "Hello, Zohar! 0123");
    CHECK(width > 80 && width < 18 * 20);

    callback_index = x1_xglFontRegisterExtFunc(code_callback);
    CHECK(callback_index >= 1);
    CHECK(x1_xglFontRegisterExtFunc(code_callback) == callback_index);

    /* ---- One frame of text ---- */
    x1_xglRenderDispOn();
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80402010u);
    x1_xglSleep();
    print_scene(callback_index);
    x1_xglSleep();
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
    write_picture(PICTURE_PATH);

    /* The first line stands where it was printed and is as wide as the game measured it. */
    area = look(24, 28, 500, 58);
    CHECK(area.count > 300);
    CHECK(area.left >= 32 && area.left <= 40);
    CHECK(area.right <= 32 + width && area.right >= 32 + width - 12);
    CHECK(area.bottom < 56);
    /* Nothing far from the texts: the top and bottom bands and the left edge. */
    CHECK(look(0, 0, ZR_GAME_WIDTH, 24).count == 0);
    CHECK(look(0, 400, ZR_GAME_WIDTH, ZR_GAME_HEIGHT).count == 0);
    CHECK(look(0, 0, 28, ZR_GAME_HEIGHT).count == 0);
    CHECK(look(500, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT).count == 0);

    /* The color code changes the color of the glyphs behind it, and the position code moves them. */
    red = look(32, 64, 190, 90);
    green = look(200, 64, 350, 90);
    blue = look(360, 64, 500, 90);
    CHECK(red.count > 50 && dominant(&red, 0));
    CHECK(green.count > 50 && dominant(&green, 1));
    CHECK(blue.count > 50 && dominant(&blue, 2));
    CHECK(green.left >= 200 && green.left <= 208 && blue.left >= 360 && blue.left <= 368);

    /* Twice the size reaches below the height of a cell, the text behind it does not. */
    big = look(32, 96 + 24, 500, 96 + 48);
    CHECK(big.count > 30 && big.right < 140);
    CHECK(look(32, 96, 140, 96 + 24).count > 30);

    /* Effect mode 1 draws the cells whole: black around the glyphs. */
    box = look(32, 184, 500, 200);
    CHECK(box.black > 500 && box.count > box.black);

    /* The newline went down by twice the line height of 12 and back to the line's start. */
    CHECK(look(32, 210, 200, 232).count > 100);
    area = look(32, 234, 500, 266);
    CHECK(area.count > 100 && area.left >= 32 && area.left <= 40);

    /* The callbacks ran, with their arguments, and the glyph behind one is drawn 40 further. */
    CHECK(queued_calls == 1);
    CHECK(code_calls == 1 && code_argument == 40);
    area = look(32, 330, 200, 354);
    CHECK(area.count > 40 && area.right > 32 + 40 + 10 && area.right < 32 + 40 + 40);
    area = look(420, 300, 450, 330);
    CHECK(area.count == 30 * 30 && area.sum[0] > 250 * 900 && area.sum[1] > 250 * 900 && area.sum[2] == 0);
    CHECK(random_calls == 2);

    /* ---- The queue is empty after a flush, and the other font draws too ---- */
    x1_xglSleep();
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
    CHECK(look(0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT).count == 0);
    CHECK(x1_xglFontLoad(0, 0) == 1);
    CHECK(x1_font_twin_ready());
    x1_xglFontPrint(32, 32, DEPTH, STYLE "Hello, Zohar! 0123");
    x1_xglSleep();
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
    write_picture(PICTURE_FOLDER "/test_x1_font_font0.png");
    area = look(24, 28, 500, 58);
    CHECK(area.count > 400);
    CHECK(look(0, 60, ZR_GAME_WIDTH, ZR_GAME_HEIGHT).count == 0);

    /* A disabled font queues nothing. */
    x1_xglFontSetFlags(0);
    x1_xglFontPrint(32, 32, DEPTH, STYLE "hidden");
    x1_xglSleep();
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
    CHECK(look(0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT).count == 0);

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

    printf("%d failures\n", failures);
    return failures ? 1 : 0;
}
