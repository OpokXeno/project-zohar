/* The end of Episode III's frame on the render services: depth-only clear keeps the picture
 * while clearing depth for text drawn at the nearest depth with ZR_DEPTH_GREATER, the global
 * fade darkens the picture without disturbing depth, the frame lock keeps the previous frame
 * untouched across frames, and the scan line blend modes hand their mix to the presenter while
 * leaving the game target pixels untouched. The game's code is linked in as it is in the program;
 * no game data is read. Without a graphics device the test is skipped. */
#include "main/xgl_render.h"
#include "x3_frame.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef printf

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

/* The font's queue, empty: the test draws sprites of its own. */
void x3_xglFontBufferReset(void);

static ZrContext *context;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

static void read_target(void) {
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
}

static int near(int x, int y, int r, int g, int b) {
    const unsigned char *p = &pixels[(y * ZR_GAME_WIDTH + x) * 4];
    int ok = abs(p[0] - r) <= 2 && abs(p[1] - g) <= 2 && abs(p[2] - b) <= 2;
    if (!ok)
        fprintf(stderr, "  pixel (%d,%d) is %d %d %d, expected %d %d %d\n", x, y, p[0], p[1], p[2], r, g, b);
    return ok;
}

/* An interface sprite between two corners in pixels, at depth z, with the given depth test and
 * depth write. */
static void sprite(int x0, int y0, int x1, int y1, unsigned int rgba, unsigned int z, int test, int write) {
    ZrFrame *frame = x3_frame_current();
    ZrState state;
    Zr2dVertex corners[2] = {{x0 * 16, y0 * 16, z, rgba, 0, 0, 1, 255}, {x1 * 16, y1 * 16, z, rgba, 0, 0, 1, 255}};

    zr_state_default(&state);
    state.depth_test = test;
    state.depth_write = write;
    x3_frame_layer_begin(ZR_LAYER_INTERFACE);
    zr_2d_set_state(frame, &state);
    zr_2d_sprite(frame, corners);
    x3_frame_layer_end();
}

static void draw_backdrop_and_text(void) {
    sprite(0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 0x80404040u, 0, ZR_DEPTH_ALWAYS, 0);
    sprite(32, 32, 160, 56, 0x80FFFFFFu, 0xFFFFFF, ZR_DEPTH_GREATER, 1);
    x3_xglRenderFrame();
}

int main(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;
    int i;

    zlog_add_console_sink();
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        return 77;
    }
    memset(&args, 0, sizeof(args));
    args.render = context;
    x3_frame_session_set(&args);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);
    x3_xglRenderInit();
    x3_xglFontBufferReset();
    x3_ScanLineInterpolate = 0;
    x3_xglRenderDispEnvFlagSet();

    /* Depth-only clear: draw the grey backdrop once, then clear only depth on the next frames
     * while drawing the white text sprite at nearest depth with ZR_DEPTH_GREATER. */
    x3_xglRenderClearDepth();
    sprite(0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 0x80404040u, 0, ZR_DEPTH_ALWAYS, 0);
    x3_xglRenderFrame();
    for (i = 0; i < 4; i++) {
        sprite(32, 32, 160, 56, 0x80FFFFFFu, 0xFFFFFF, ZR_DEPTH_GREATER, 1);
        x3_xglRenderFrame();
    }
    read_target();
    CHECK(near(100, 40, 255, 255, 255));
    CHECK(near(300, 300, 64, 64, 64));

    /* With a 50% black global fade on, the backdrop and text darken by half on every frame. */
    x3_xglRenderClearFrame();
    x3_xglRenderGlobalFadeSet(0.0f, 0.0f, 0.0f, 0.5f);
    for (i = 0; i < 3; i++)
        draw_backdrop_and_text();
    read_target();
    CHECK(near(100, 40, 127, 127, 127));
    CHECK(near(300, 300, 32, 32, 32));

    /* Frame lock: skip both colour and depth clear so an empty frame preserves the previous one. */
    x3_xglRenderGlobalFadeReset();
    x3_xglRenderLockSet();
    draw_backdrop_and_text();
    x3_xglRenderLockClear();
    x3_xglRenderFrame();
    read_target();
    CHECK(near(100, 40, 255, 255, 255));
    CHECK(near(300, 300, 64, 64, 64));

    /* Scan line mode 1 (the release's circuit blend) and mode 2 hand a one-line half-weight blend
     * to the presenter and leave the game target untouched. Mode 0 mixes nothing. */
    {
        int lines = -1, weight = -1;

        x3_ScanLineInterpolate = 1;
        draw_backdrop_and_text();
        zr_frame_line_blend_get(context, &lines, &weight);
        CHECK(lines == 1 && weight == 128);
        read_target();
        CHECK(near(100, 40, 255, 255, 255));

        x3_ScanLineInterpolate = 2;
        draw_backdrop_and_text();
        zr_frame_line_blend_get(context, &lines, &weight);
        CHECK(lines == 1 && weight == 128);

        x3_ScanLineInterpolate = 0;
        draw_backdrop_and_text();
        zr_frame_line_blend_get(context, &lines, &weight);
        CHECK(lines == 0);
    }

    x3_frame_session_set(NULL);
    zr_context_destroy(context);
    printf("%d failures\n", failures);
    return failures ? 1 : 0;
}
