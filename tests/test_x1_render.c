/* The game's frame control on the render services: the render thread's step finishes the
 * frame that the control thread drew into, with the clears, the late layers and the global
 * fade in the original order, and paces the game on the frame clock. Scan line mode 2 leaves
 * the game picture as drawn and hands its mix of the lines to the presenter. */
#include "shared.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "x1_frame.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#include <stdlib.h>

#undef printf

void x1_xglRenderDispOn(void);
void x1_xglRenderClearOn(void);
void x1_xglRenderClearDepth(void);
void x1_xglRenderGlobalFadeSet(float red, float green, float blue, float alpha);
extern int x1_FrameCount;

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

static void sprite(int x0, int y0, int x1, int y1, unsigned int rgba) {
    ZrFrame *frame = x1_frame_current();
    ZrState state;
    Zr2dVertex corners[2] = {{x0 * 16, y0 * 16, 0, rgba, 0, 0, 1, 255}, {x1 * 16, y1 * 16, 0, rgba, 0, 0, 1, 255}};
    zr_state_default(&state);
    zr_2d_set_state(frame, &state);
    zr_2d_sprite(frame, corners);
}

/* ---- Stand-ins for the parts of the game this test does not link ---- */
signed char x1_FLAG_FRAME_60;
static int font_flushes, model_flushes, change_signals, pad_reads;
void x1_sefDrawEffect3D(void) {}
void x1_nmlModelFlush(void) {
    model_flushes++;
}
void x1_nmlModelFlushClear(void) {}
void x1_nmlModelConstruct(void) {}
int x1_nmlModelIsBackBufferRequest(void) {
    return 0;
}
int x1_nmlModelSendPacketChangeSignal(void) {
    change_signals++;
    return 0;
}
void x1_xglFontFlush(void) {
    font_flushes++;
}
void x1_xglSendSePacket(void) {}
void x1_xglPadFrameRead(void) {}
void x1_xglPadRead(void) {
    pad_reads++;
}
void x1_xglStudioInit(void) {}
void x1_xglStudioPictureWidth(int before, int now) {
    (void)before;
    (void)now;
}
void x1_xglStudioMainCameraInit(void) {}

void x1_xglCdControlThread(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}
void x1_xglStudioEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}

/* A late layer: runs in the render step, after the packet clear. */
static void late_layer(XglPacket *packet) {
    (void)packet;
    sprite(300, 300, 350, 350, 0x8000FF00u);
}

static void known_sprite(void) {
    sprite(100, 100, 200, 150, 0x803264C8u); /* red 200, green 100, blue 50 */
}

/* The control thread. Each x1_xglSleep is one turn of the render thread, so one frame. */
void x1_ControlEntry(void *argument) {
    int i;
    unsigned int late_before;
    (void)argument;
    x1_xglSleep(); /* the render thread initialises on its first turn */

    /* ---- Full clear in a colour, a sprite of the control thread, the global fade ---- */
    x1_xglRenderDispOn();
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80402010u); /* red 16, green 32, blue 64 */
    x1_xglRenderGlobalFadeSet(1.0f, 0.0f, 0.0f, 0.25f);
    for (i = 0; i < 4; i++) {
        known_sprite();
        x1_xglSleep();
    }
    read_target();
    /* The fade mixes a quarter of pure red in: Cd + (Cs - Cd) * 32 / 128. */
    CHECK(near(10, 10, 76, 24, 48));
    CHECK(near(511, 447, 76, 24, 48));
    CHECK(near(150, 120, 214, 75, 38));
    CHECK(near(199, 149, 214, 75, 38));
    CHECK(near(200, 150, 76, 24, 48));
    /* One frame per turn of the render thread, the first one before this thread drew. */
    CHECK(x1_FrameCount == 5);
    CHECK(x1_frame_flips() == 5);
    CHECK(zr_context_frames(context) == 5);
    CHECK(font_flushes == 5 && model_flushes == 5 && change_signals == 5 && pad_reads == 5);
    CHECK(x1_sRender.frame_delta == 0);

    /* ---- The packet clear wipes what the control thread drew, not the late layers ---- */
    x1_xglRenderGlobalFadeSet(0.0f, 0.0f, 0.0f, 0.0f);
    x1_xglRenderClearOn();
    x1_sRender.final_packet_callback[3] = late_layer;
    known_sprite();
    x1_xglSleep();
    read_target();
    CHECK(near(150, 120, 200, 100, 50)); /* the first frame only counts the clear down */
    CHECK(near(320, 320, 0, 255, 0));
    for (i = 0; i < 2; i++) {
        known_sprite();
        x1_xglSleep();
    }
    read_target();
    CHECK(near(150, 120, 16, 32, 64));
    CHECK(near(0, 0, 16, 32, 64));
    CHECK(near(511, 447, 16, 32, 64));
    CHECK(near(320, 320, 0, 255, 0));
    x1_xglRenderClearOff();
    x1_sRender.final_packet_callback[3] = 0;

    /* ---- The depth-only clear keeps the picture of the frame before ---- */
    x1_xglRenderClearDepth();
    x1_xglRenderClearColor(0x80FFFFFFu);
    x1_xglSleep(); /* this frame had begun with the full clear */
    known_sprite();
    x1_xglSleep();
    x1_xglRenderCopyDisp2Draw();
    for (i = 0; i < 3; i++)
        x1_xglSleep();
    read_target();
    CHECK(near(150, 120, 200, 100, 50));
    CHECK(near(10, 10, 16, 32, 64));
    CHECK(near(320, 320, 16, 32, 64));

    /* ---- Scene passes off: no fade, the text is still flushed ---- */
    x1_xglRenderGlobalFadeSet(0.0f, 0.0f, 1.0f, 1.0f);
    x1_sRender.scene_disabled = 1;
    i = font_flushes;
    x1_xglSleep();
    read_target();
    CHECK(near(10, 10, 16, 32, 64));
    CHECK(font_flushes == i + 1);
    x1_sRender.scene_disabled = 0;
    x1_xglSleep();
    read_target();
    CHECK(near(10, 10, 0, 0, 255));
    x1_xglRenderGlobalFadeSet(0.0f, 0.0f, 0.0f, 0.0f);

    /* ---- Scan line mode 2: the game picture stays as drawn, and the mix of each line with the
     * one below goes to the presenter, one line at one half. Mode 0 mixes nothing. ---- */
    {
        int lines = -1, weight = -1;

        x1_xglRenderClearFrame();
        x1_xglRenderClearColor(0x80000000u);
        x1_ScanLineInterpolate = 2;
        for (i = 0; i < 3; i++) {
            sprite(100, 100, 200, 200, 0x80FFFFFFu);
            x1_xglSleep();
        }
        read_target();
        CHECK(near(150, 99, 0, 0, 0));
        CHECK(near(150, 100, 255, 255, 255));
        CHECK(near(150, 199, 255, 255, 255));
        CHECK(near(150, 200, 0, 0, 0));
        zr_frame_line_blend_get(context, &lines, &weight);
        CHECK(lines == 1 && weight == 128);
        x1_ScanLineInterpolate = 0;
        x1_xglSleep();
        zr_frame_line_blend_get(context, &lines, &weight);
        CHECK(lines == 0);
    }

    /* ---- Pacing: no late frame on the deterministic clock ---- */
    CHECK(x1_sRender.frame_count == 0);
    printf("step clock: %d frames, %u late\n", x1_FrameCount, x1_sRender.frame_count);

    /* ---- Pacing: a control thread that needs 60 ms makes every frame late ---- */
    zrt_clock_set_mode(ZRT_CLOCK_TIMER);
    zrt_clock_restart();
    x1_xglSleep();
    late_before = x1_sRender.frame_count;
    CHECK(late_before == 0);
    for (i = 0; i < 4; i++) {
        zp_sleep_until_ns(zp_time_ns() + 60000000ull);
        x1_xglSleep();
    }
    printf("timer clock, slow control thread: 4 frames, %u late\n", x1_sRender.frame_count - late_before);
    CHECK(x1_sRender.frame_count - late_before >= 3);
    CHECK(x1_sRender.frame_delta == 0); /* the buffer exchange takes it into frame_count */
    /* On time again: two frames without extra work are not late. */
    late_before = x1_sRender.frame_count;
    x1_xglSleep();
    x1_xglSleep();
    CHECK(x1_sRender.frame_count == late_before);

    zrt_coop_request_exit(0);
}

int main(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;

    zlog_add_console_sink();
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        return 77;
    }
    memset(&args, 0, sizeof(args));
    args.render = context;
    x1_frame_session_set(&args);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);

    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("%d frames, %d failures\n", x1_FrameCount, failures);
    return failures ? 1 : 0;
}
