/* The end of Episode II's frame on the render services: the global fade's sprite, drawn on
 * every frame after the text, leaves the depth at its farthest, so that text drawn at the
 * nearest depth with the depth test GREATER is drawn again on the next frame while the clear
 * at the start of a frame is switched off (xglRenderClearSkipOn). The chapter-end screen asks
 * its question so, over a picture that writes no depth. The game's code is linked in as it is
 * in the program; no game data is read. Without a graphics device the test is skipped. */
#include "main/xgl_render.h"
#include "x2_frame.h"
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

/* The font's queue, empty: the text of the test is drawn as sprites of its own. */
void x2_buffer_reset(void);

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
    ZrFrame *frame = x2_frame_current();
    ZrState state;
    Zr2dVertex corners[2] = {{x0 * 16, y0 * 16, z, rgba, 0, 0, 1, 255}, {x1 * 16, y1 * 16, z, rgba, 0, 0, 1, 255}};

    zr_state_default(&state);
    state.depth_test = test;
    state.depth_write = write;
    x2_frame_layer_begin(ZR_LAYER_INTERFACE);
    zr_2d_set_state(frame, &state);
    zr_2d_sprite(frame, corners);
    x2_frame_layer_end();
}

/* One frame of the chapter-end question: the picture over the whole screen as the image
 * transfer put it (no depth test, no depth written), then a line of text as the font draws it
 * (the nearest depth, the test GREATER, the depth written). */
static void question_frame(void) {
    sprite(0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 0x80404040u, 0, ZR_DEPTH_ALWAYS, 0);
    sprite(32, 32, 160, 56, 0x80FFFFFFu, 0xFFFFFF, ZR_DEPTH_GREATER, 1);
    x2_xglRenderFrame();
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
    x2_frame_session_set(&args);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);
    x2_xglRenderInit();
    x2_buffer_reset();
    x2_ScanLineInterpolate = 0;
    x2_xglRenderDispOn();

    /* The field has switched the clear off: the depth of one frame stays for the next. */
    x2_xglRenderClearSkipOn();
    for (i = 0; i < 4; i++)
        question_frame();
    read_target();
    CHECK(near(100, 40, 255, 255, 255));
    CHECK(near(300, 300, 64, 64, 64));

    /* With a fade on, the text is drawn on every frame too, under the fade. */
    x2_xglRenderGlobalFadeSet(0.0f, 0.0f, 0.0f, 0.5f);
    for (i = 0; i < 3; i++)
        question_frame();
    read_target();
    CHECK(near(100, 40, 127, 127, 127));
    CHECK(near(300, 300, 32, 32, 32));

    /* Scan line mode 2 hands its mix of each line with the one below to the presenter, one line at
     * one half, and leaves the game picture as drawn. Mode 0 mixes nothing. */
    {
        int lines = -1, weight = -1;

        x2_ScanLineInterpolate = 2;
        question_frame();
        zr_frame_line_blend_get(context, &lines, &weight);
        CHECK(lines == 1 && weight == 128);
        read_target();
        CHECK(near(100, 40, 127, 127, 127));
        x2_ScanLineInterpolate = 0;
        question_frame();
        zr_frame_line_blend_get(context, &lines, &weight);
        CHECK(lines == 0);
    }

    x2_frame_session_set(NULL);
    zr_context_destroy(context);
    printf("%d failures\n", failures);
    return failures ? 1 : 0;
}
