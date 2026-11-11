/* The picture's rectangle in the window for each scale mode, and the present mode chosen for
 * each wait for the display. Neither needs a graphics device. */
#include "zohar/zr.h"
#include "ztest.h"

#include <cstdio>

namespace {

struct RectCase {
    int window_w, window_h, scale, aspect;
    int x, y, w, h;
};

const RectCase kRects[] = {
    /* fit: the largest 4:3 picture */
    {1920, 1080, ZR_SCALE_FIT, 0, 240, 0, 1440, 1080},
    {1280, 960, ZR_SCALE_FIT, 0, 0, 0, 1280, 960},
    {1280, 720, ZR_SCALE_FIT, 0, 160, 0, 960, 720},
    {1000, 1000, ZR_SCALE_FIT, 0, 0, 125, 1000, 750},
    {3840, 2160, ZR_SCALE_FIT, 0, 480, 0, 2880, 2160},
    {100, 50, ZR_SCALE_FIT, 0, 17, 0, 66, 50},
    /* stretch: the whole window */
    {1920, 1080, ZR_SCALE_STRETCH, 0, 0, 0, 1920, 1080},
    {640, 480, ZR_SCALE_STRETCH, 0, 0, 0, 640, 480},
    /* integer 4:3: whole vertical factor, 4:3 width rounded */
    {1920, 1080, ZR_SCALE_INTEGER, ZR_ASPECT_4_3, 362, 92, 1195, 896},
    {1280, 960, ZR_SCALE_INTEGER, ZR_ASPECT_4_3, 42, 32, 1195, 896},
    {2560, 1440, ZR_SCALE_INTEGER, ZR_ASPECT_4_3, 384, 48, 1792, 1344},
    {3840, 2160, ZR_SCALE_INTEGER, ZR_ASPECT_4_3, 725, 184, 2389, 1792},
    {1195, 896, ZR_SCALE_INTEGER, ZR_ASPECT_4_3, 0, 0, 1195, 896},
    {1194, 896, ZR_SCALE_INTEGER, ZR_ASPECT_4_3, 298, 224, 597, 448}, /* one pixel short of 2x */
    {500, 400, ZR_SCALE_INTEGER, ZR_ASPECT_4_3, 0, 12, 500, 375},     /* too small: fit */
    /* integer square pixels: 8:7 */
    {1920, 1080, ZR_SCALE_INTEGER, ZR_ASPECT_SQUARE, 448, 92, 1024, 896},
    {1920, 1080, ZR_SCALE_SQUARE_PIXELS, 0, 448, 92, 1024, 896},
    {3840, 2160, ZR_SCALE_INTEGER, ZR_ASPECT_SQUARE, 896, 184, 2048, 1792},
    {1600, 900, ZR_SCALE_INTEGER, ZR_ASPECT_SQUARE, 288, 2, 1024, 896},
    /* integer 640 x 448 */
    {1920, 1080, ZR_SCALE_INTEGER, ZR_ASPECT_640_448, 320, 92, 1280, 896},
    {1280, 1080, ZR_SCALE_INTEGER, ZR_ASPECT_640_448, 0, 92, 1280, 896},
    {1279, 1080, ZR_SCALE_INTEGER, ZR_ASPECT_640_448, 319, 316, 640, 448},
    {3840, 2160, ZR_SCALE_INTEGER, ZR_ASPECT_640_448, 640, 184, 2560, 1792},
    /* integer whole pair nearest 5:4 per pixel: 3 x 2 at 1080, 5 x 4 at 2160 */
    {1920, 1080, ZR_SCALE_INTEGER, ZR_ASPECT_WHOLE_PAIR, 192, 92, 1536, 896},
    {3840, 2160, ZR_SCALE_INTEGER, ZR_ASPECT_WHOLE_PAIR, 640, 184, 2560, 1792},
    {1280, 960, ZR_SCALE_INTEGER, ZR_ASPECT_WHOLE_PAIR, 128, 32, 1024, 896}, /* 3 x 2 does not fit: 2 x 2 */
    {1024, 448, ZR_SCALE_INTEGER, ZR_ASPECT_WHOLE_PAIR, 256, 0, 512, 448},
};

} // namespace

int main() {
    for (const RectCase &c : kRects) {
        int r[4];
        zr_present_rect(c.window_w, c.window_h, c.scale, c.aspect, r);
        bool ok = r[0] == c.x && r[1] == c.y && r[2] == c.w && r[3] == c.h;
        if (!ok)
            std::fprintf(stderr, "window %dx%d scale %d aspect %d: got %d,%d %dx%d, want %d,%d %dx%d\n", c.window_w,
                         c.window_h, c.scale, c.aspect, r[0], r[1], r[2], r[3], c.x, c.y, c.w, c.h);
        ZTEST_CHECK(ok);
        /* The picture is always inside the window. */
        ZTEST_CHECK(r[0] >= 0 && r[1] >= 0 && r[0] + r[2] <= c.window_w && r[1] + r[3] <= c.window_h);
    }

    /* ---- Present modes: the order of preference and the fallbacks ---- */
    const int all[] = {ZR_GPU_PRESENT_FIFO, ZR_GPU_PRESENT_FIFO_RELAXED, ZR_GPU_PRESENT_MAILBOX,
                       ZR_GPU_PRESENT_IMMEDIATE};
    const int fifo_only[] = {ZR_GPU_PRESENT_FIFO};
    const int mailbox[] = {ZR_GPU_PRESENT_FIFO, ZR_GPU_PRESENT_MAILBOX};
    const int immediate[] = {ZR_GPU_PRESENT_IMMEDIATE, ZR_GPU_PRESENT_FIFO};
    ZTEST_CHECK_EQ(zr_gpu_present_mode_choose(ZR_VSYNC_ON, all, 4), ZR_GPU_PRESENT_FIFO);
    ZTEST_CHECK_EQ(zr_gpu_present_mode_choose(ZR_VSYNC_OFF, all, 4), ZR_GPU_PRESENT_IMMEDIATE);
    ZTEST_CHECK_EQ(zr_gpu_present_mode_choose(ZR_VSYNC_ADAPTIVE, all, 4), ZR_GPU_PRESENT_FIFO_RELAXED);
    ZTEST_CHECK_EQ(zr_gpu_present_mode_choose(ZR_VSYNC_OFF, mailbox, 2), ZR_GPU_PRESENT_MAILBOX);
    ZTEST_CHECK_EQ(zr_gpu_present_mode_choose(ZR_VSYNC_OFF, immediate, 2), ZR_GPU_PRESENT_IMMEDIATE);
    ZTEST_CHECK_EQ(zr_gpu_present_mode_choose(ZR_VSYNC_OFF, fifo_only, 1), ZR_GPU_PRESENT_FIFO);
    ZTEST_CHECK_EQ(zr_gpu_present_mode_choose(ZR_VSYNC_ADAPTIVE, mailbox, 2), ZR_GPU_PRESENT_FIFO);
    ZTEST_CHECK_EQ(zr_gpu_present_mode_choose(ZR_VSYNC_ADAPTIVE, fifo_only, 1), ZR_GPU_PRESENT_FIFO);
    ZTEST_CHECK_EQ(zr_gpu_present_mode_choose(ZR_VSYNC_ON, immediate, 2), ZR_GPU_PRESENT_FIFO);
    /* A surface that reports nothing still gets fifo, which every surface has. */
    ZTEST_CHECK_EQ(zr_gpu_present_mode_choose(ZR_VSYNC_OFF, nullptr, 0), ZR_GPU_PRESENT_FIFO);
    ZTEST_CHECK_STR(zr_gpu_present_mode_name(ZR_GPU_PRESENT_MAILBOX), "mailbox");
    ZTEST_END();
}
