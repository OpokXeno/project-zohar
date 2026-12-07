/* The render services without a window: frames, every blend equation by name, the alpha
 * test's fail actions, the mask, captures, runtime images and the render thread.
 * The backend comes from the second argument: default or vulkan. */
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "ztest.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static ZrContext *ctx;
static std::vector<uint8_t> pixels(ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4);

static uint32_t rgba(int r, int g, int b, int a) {
    return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) | (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(a) << 24);
}

static void sprite(ZrFrame *f, int x0, int y0, int x1, int y1, uint32_t z, uint32_t color, float s0 = 0, float t0 = 0,
                   float s1 = 1, float t1 = 1) {
    Zr2dVertex corners[2] = {{x0 * 16, y0 * 16, z, color, s0, t0, 1, 255},
                             {x1 * 16, y1 * 16, z, color, s1, t1, 1, 255}};
    zr_2d_sprite(f, corners);
}

static void read() {
    ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels.data()), Z_OK);
}

static bool near(int x, int y, int r, int g, int b, int tolerance = 2) {
    const uint8_t *p = &pixels[(y * ZR_GAME_WIDTH + x) * 4];
    bool ok = std::abs(p[0] - r) <= tolerance && std::abs(p[1] - g) <= tolerance && std::abs(p[2] - b) <= tolerance;
    if (!ok)
        std::fprintf(stderr, "  pixel (%d,%d) is %d %d %d, expected %d %d %d\n", x, y, p[0], p[1], p[2], r, g, b);
    return ok;
}

static int clamp255(double v) {
    return static_cast<int>(std::lround(std::min(255.0, std::max(0.0, v))));
}

int main(int argc, char **argv) {
    zlog_add_console_sink();
    std::string backend = argc > 2 ? argv[2] : "default";
    ZrContextDesc desc = {};
    desc.backend = backend == "vulkan" ? ZR_GPU_BACKEND_VULKAN : ZR_GPU_BACKEND_DEFAULT;
    desc.window_width = 1920;
    desc.window_height = 1080;
    ctx = zr_context_create(&desc);
    if (!ctx) {
        std::printf("no device for backend '%s', skipped\n", backend.c_str());
        return 77;
    }
    ZrState state;

    /* ---- Clear, an opaque sprite, and the next frame starting from this one ---- */
    {
        ZrFrame *f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(10, 20, 30, 0));
        sprite(f, 100, 100, 200, 150, 0, rgba(255, 128, 0, 128));
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(0, 0, 10, 20, 30));
        ZTEST_CHECK(near(100, 100, 255, 128, 0));
        ZTEST_CHECK(near(199, 149, 255, 128, 0));
        ZTEST_CHECK(near(200, 149, 10, 20, 30));
        f = zr_frame_begin(ctx);
        sprite(f, 0, 0, 16, 16, 0, rgba(0, 0, 255, 128));
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(8, 8, 0, 0, 255));
        ZTEST_CHECK(near(150, 120, 255, 128, 0)); /* kept from the frame before */
        ZTEST_CHECK_EQ(zr_context_frames(ctx), 2);
    }

    /* ---- Every blend equation by name, with factors below and above 1.0 ---- */
    {
        const double dst[3] = {64, 128, 191}, src[3] = {200, 100, 40};
        for (int as : {96, 200}) {
            /* The console's equation, clamped only at the end, with FIX below and above 1.0 too. */
            const double an = as / 128.0;
            const int fixed = as == 96 ? 48 : 200;
            const double fix = fixed / 128.0;
            for (int blend = 0; blend < ZR_BLEND_COUNT; blend++) {
                if (blend >= ZR_BLEND_DEST_ALPHA)
                    continue; /* checked on their own below */
                ZrFrame *f = zr_frame_begin(ctx);
                zr_clear(f, 1, 1, rgba(64, 128, 191, 0));
                zr_state_default(&state);
                state.blend = static_cast<uint8_t>(blend);
                state.fixed_alpha = static_cast<uint8_t>(fixed);
                zr_2d_set_state(f, &state);
                sprite(f, 0, 0, 64, 64, 0, rgba(200, 100, 40, as));
                zr_frame_submit(f);
                read();
                int expected[3];
                for (int i = 0; i < 3; i++) {
                    double s = src[i], d = dst[i], v = 0;
                    switch (blend) {
                    case ZR_BLEND_NONE: v = s; break;
                    case ZR_BLEND_NORMAL: v = (s - d) * an + d; break;
                    case ZR_BLEND_ADD: v = s * an + d; break;
                    case ZR_BLEND_SUBTRACT: v = d - std::min(255.0, s * an); break;
                    case ZR_BLEND_FIXED: v = (s - d) * fix + d; break;
                    case ZR_BLEND_FIXED_ADD: v = s * fix + d; break;
                    case ZR_BLEND_FIXED_SUBTRACT: v = d - s * fix; break;
                    case ZR_BLEND_DARKEN: v = d * an; break;
                    case ZR_BLEND_DARKEN_FIXED: v = d * fix; break;
                    case ZR_BLEND_DARKEN_FIXED_ADD: v = d * fix + s; break;
                    case ZR_BLEND_DIFFERENCE: v = (s - d) * an; break;
                    case ZR_BLEND_KEEP: v = d; break;
                    case ZR_BLEND_ZERO: v = 0; break;
                    }
                    expected[i] = clamp255(v);
                }
                /* A pair of draws for a factor above 1.0 rounds between them. */
                bool ok = near(32, 32, expected[0], expected[1], expected[2], as > 128 ? 3 : 2);
                if (!ok)
                    std::fprintf(stderr, "  blend %d with alpha %d and FIX %d\n", blend, as, fixed);
                ZTEST_CHECK(ok);
            }
        }
        /* Destination alpha: the clear stores alpha 64 (half), the mix follows it. */
        ZrFrame *f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(64, 128, 191, 64));
        zr_state_default(&state);
        state.blend = ZR_BLEND_DEST_ALPHA;
        zr_2d_set_state(f, &state);
        sprite(f, 0, 0, 64, 64, 0, rgba(200, 100, 40, 128));
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(32, 32, clamp255((64 - 200) * 0.5 + 200), clamp255((128 - 100) * 0.5 + 100),
                         clamp255((191 - 40) * 0.5 + 40)));
        /* By destination alpha: the source mixed over the destination by the destination's alpha,
         * whatever the source's own. */
        f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(64, 128, 191, 32));
        zr_state_default(&state);
        state.blend = ZR_BLEND_BY_DEST_ALPHA;
        zr_2d_set_state(f, &state);
        sprite(f, 0, 0, 64, 64, 0, rgba(200, 100, 40, 128));
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(32, 32, clamp255((200 - 64) * 0.25 + 64), clamp255((100 - 128) * 0.25 + 128),
                         clamp255((40 - 191) * 0.25 + 191)));
        /* Added and taken away by destination alpha. */
        const uint8_t by_dest[2] = {ZR_BLEND_ADD_BY_DEST_ALPHA, ZR_BLEND_SUBTRACT_BY_DEST_ALPHA};
        for (int i = 0; i < 2; i++) {
            f = zr_frame_begin(ctx);
            zr_clear(f, 1, 1, rgba(64, 128, 191, 32));
            zr_state_default(&state);
            state.blend = by_dest[i];
            zr_2d_set_state(f, &state);
            sprite(f, 0, 0, 64, 64, 0, rgba(200, 100, 40, 128));
            zr_frame_submit(f);
            read();
            const double sign = i == 0 ? 1.0 : -1.0;
            ZTEST_CHECK(near(32, 32, clamp255(64 + sign * 200 * 0.25), clamp255(128 + sign * 100 * 0.25),
                             clamp255(191 + sign * 40 * 0.25)));
        }
    }

    /* ---- The source scaled by its alpha, with nothing of the destination ---- */
    {
        for (int as : {96, 200}) {
            ZrFrame *f = zr_frame_begin(ctx);
            zr_clear(f, 1, 1, rgba(64, 128, 191, 0));
            zr_state_default(&state);
            state.blend = ZR_BLEND_SOURCE_BY_ALPHA;
            zr_2d_set_state(f, &state);
            sprite(f, 0, 0, 64, 64, 0, rgba(200, 100, 40, as));
            zr_frame_submit(f);
            read();
            const double an = as / 128.0;
            ZTEST_CHECK(near(32, 32, clamp255(200 * an), clamp255(100 * an), clamp255(40 * an), as > 128 ? 3 : 2));
        }
    }

    /* ---- Alpha test fail actions ---- */
    {
        ZrFrame *f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
        zr_state_default(&state);
        state.depth_test = ZR_DEPTH_GEQUAL;
        state.depth_write = 1;
        state.alpha_test = ZR_ATEST_GEQUAL;
        state.alpha_ref = 100;
        /* Four columns, each drawn with alpha 50 (fails the test) at depth 1000. */
        const uint8_t fails[4] = {ZR_AFAIL_KEEP, ZR_AFAIL_COLOR_ONLY, ZR_AFAIL_DEPTH_ONLY, ZR_AFAIL_RGB_ONLY};
        for (int i = 0; i < 4; i++) {
            state.alpha_fail = fails[i];
            zr_2d_set_state(f, &state);
            sprite(f, i * 64, 0, i * 64 + 64, 64, 1000, rgba(255, 0, 0, 50));
        }
        /* A column that passes, for comparison. */
        state.alpha_fail = ZR_AFAIL_KEEP;
        zr_2d_set_state(f, &state);
        sprite(f, 256, 0, 320, 64, 1000, rgba(255, 0, 0, 120));
        /* Then a green band at depth 500 over all of them: it shows where depth was not written. */
        zr_state_default(&state);
        state.depth_test = ZR_DEPTH_GEQUAL;
        zr_2d_set_state(f, &state);
        sprite(f, 0, 32, 320, 64, 500, rgba(0, 255, 0, 128));
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(32, 16, 0, 0, 0));    /* keep: nothing drawn */
        ZTEST_CHECK(near(32, 48, 0, 255, 0));  /* and no depth */
        ZTEST_CHECK(near(96, 16, 255, 0, 0));  /* color only: color drawn */
        ZTEST_CHECK(near(96, 48, 0, 255, 0));  /* without depth */
        ZTEST_CHECK(near(160, 16, 0, 0, 0));   /* depth only: no color */
        ZTEST_CHECK(near(160, 48, 0, 0, 0));   /* but the band is hidden */
        ZTEST_CHECK(near(224, 16, 255, 0, 0)); /* rgb only: color drawn */
        ZTEST_CHECK(near(224, 48, 0, 255, 0)); /* without depth */
        ZTEST_CHECK(near(288, 16, 255, 0, 0)); /* passing column: color */
        ZTEST_CHECK(near(288, 48, 255, 0, 0)); /* and depth */
        /* "Never" with color only is the original's way to draw without depth. */
        f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
        zr_state_default(&state);
        state.depth_test = ZR_DEPTH_GEQUAL;
        state.depth_write = 1;
        state.alpha_test = ZR_ATEST_NEVER;
        state.alpha_fail = ZR_AFAIL_COLOR_ONLY;
        zr_2d_set_state(f, &state);
        sprite(f, 0, 0, 64, 64, 1000, rgba(255, 0, 0, 128));
        zr_state_default(&state);
        state.depth_test = ZR_DEPTH_GEQUAL;
        zr_2d_set_state(f, &state);
        sprite(f, 0, 32, 64, 64, 500, rgba(0, 255, 0, 128));
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(32, 16, 255, 0, 0));
        ZTEST_CHECK(near(32, 48, 0, 255, 0));
    }

    /* ---- The mask: set, clear, from alpha, and tests both ways ---- */
    {
        ZrFrame *f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(0, 0, 0, 0x80)); /* the clear value's top alpha bit sets the mask everywhere */
        zr_state_default(&state);
        state.mask_write = ZR_MASK_CLEAR;
        state.color_mask = 0;
        zr_2d_set_state(f, &state);
        sprite(f, 0, 0, 64, 448, 0, rgba(0, 0, 0, 0)); /* column 0: mask cleared without drawing color */
        zr_state_default(&state);
        state.mask_write = ZR_MASK_FROM_ALPHA;
        zr_2d_set_state(f, &state);
        sprite(f, 64, 0, 128, 448, 0, rgba(50, 50, 50, 0x7F));  /* column 1: alpha below 128 clears */
        sprite(f, 128, 0, 192, 448, 0, rgba(50, 50, 50, 0x80)); /* column 2: alpha 128 sets */
        zr_state_default(&state);
        state.mask_test = ZR_MASKTEST_WHERE_SET;
        zr_2d_set_state(f, &state);
        sprite(f, 0, 0, 256, 32, 0, rgba(255, 0, 0, 128));
        state.mask_test = ZR_MASKTEST_WHERE_CLEAR;
        zr_2d_set_state(f, &state);
        sprite(f, 0, 32, 256, 64, 0, rgba(0, 0, 255, 128));
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(32, 16, 0, 0, 0));   /* cleared: the where-set draw misses */
        ZTEST_CHECK(near(32, 48, 0, 0, 255)); /* and the where-clear draw hits */
        ZTEST_CHECK(near(96, 16, 50, 50, 50));
        ZTEST_CHECK(near(96, 48, 0, 0, 255));
        ZTEST_CHECK(near(160, 16, 255, 0, 0));
        ZTEST_CHECK(near(160, 48, 50, 50, 50));
        ZTEST_CHECK(near(224, 16, 255, 0, 0)); /* untouched column keeps the clear's mask */
    }

    /* ---- Runtime images, a capture and its redraw, strips, fans and lines ---- */
    {
        ZrImage *image = zr_image_create(ctx, 4, 4);
        std::vector<uint8_t> texels(4 * 4 * 4);
        for (int i = 0; i < 16; i++) {
            texels[i * 4 + 0] = static_cast<uint8_t>(i * 16);
            texels[i * 4 + 1] = static_cast<uint8_t>(255 - i * 16);
            texels[i * 4 + 2] = 7;
            texels[i * 4 + 3] = 128;
        }
        zr_image_update(image, texels.data());
        ZrFrame *f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
        zr_state_default(&state);
        state.texture.kind = ZR_TEXTURE_IMAGE;
        state.texture.image = image;
        state.texture_function = ZR_TFX_DECAL;
        zr_2d_set_state(f, &state);
        sprite(f, 10, 10, 14, 14, 0, rgba(128, 128, 128, 128)); /* one texel per pixel */
        zr_target_capture(f, 1);
        /* The capture drawn again elsewhere, one texel per pixel. */
        zr_state_default(&state);
        state.texture.kind = ZR_TEXTURE_CAPTURE;
        state.texture.slot = 1;
        state.texture_function = ZR_TFX_DECAL;
        state.texture_alpha = 0;
        zr_2d_set_state(f, &state);
        sprite(f, 100, 200, 132, 232, 0, rgba(128, 128, 128, 128), 0.0f, 0.0f, 32.0f / ZR_GAME_WIDTH,
               32.0f / ZR_GAME_HEIGHT);
        /* A strip, a fan and lines. */
        zr_state_default(&state);
        zr_2d_set_state(f, &state);
        uint32_t white = rgba(255, 255, 255, 128);
        Zr2dVertex strip[4] = {{300 * 16, 10 * 16, 0, white, 0, 0, 1, 255},
                               {340 * 16, 10 * 16, 0, white, 0, 0, 1, 255},
                               {300 * 16, 50 * 16, 0, white, 0, 0, 1, 255},
                               {340 * 16, 50 * 16, 0, white, 0, 0, 1, 255}};
        zr_2d_strip(f, strip, 4);
        Zr2dVertex fan[4] = {{400 * 16, 10 * 16, 0, white, 0, 0, 1, 255},
                             {440 * 16, 10 * 16, 0, white, 0, 0, 1, 255},
                             {440 * 16, 50 * 16, 0, white, 0, 0, 1, 255},
                             {400 * 16, 50 * 16, 0, white, 0, 0, 1, 255}};
        zr_2d_fan(f, fan, 4);
        Zr2dVertex line[2] = {{0, 300 * 16, 0, rgba(0, 255, 0, 128), 0, 0, 1, 255},
                              {512 * 16, 300 * 16, 0, rgba(0, 255, 0, 128), 0, 0, 1, 255}};
        zr_2d_lines(f, line, 2);
        zr_frame_submit(f);
        zr_image_destroy(image);
        read();
        for (int i = 0; i < 16; i++) {
            int x = 10 + i % 4, y = 10 + i / 4;
            ZTEST_CHECK(near(x, y, i * 16, 255 - i * 16, 7, 0));
            ZTEST_CHECK(near(100 + x, 200 + y, i * 16, 255 - i * 16, 7, 0)); /* through the capture */
        }
        ZTEST_CHECK(near(320, 30, 255, 255, 255));
        ZTEST_CHECK(near(341, 30, 0, 0, 0));
        ZTEST_CHECK(near(420, 30, 255, 255, 255));
        ZTEST_CHECK(near(256, 300, 0, 255, 0));
        /* An empty frame after the destroy runs the image's release. */
        zr_frame_submit(zr_frame_begin(ctx));
    }

    /* ---- Picture placement in a 1920 x 1080 window ---- */
    {
        int x, y, w, h;
        ZrPresentOptions options = {
            ZR_SCALE_FIT, ZR_PRESENT_LINEAR, ZR_VSYNC_ON, ZR_ASPECT_4_3, ZR_LINE_BLEND_GAME, 0, 0, 0, 0};
        zr_context_set_present(ctx, &options);
        zr_context_picture_rect(ctx, &x, &y, &w, &h);
        ZTEST_CHECK(x == 240 && y == 0 && w == 1440 && h == 1080);
        options.scale_mode = ZR_SCALE_INTEGER;
        zr_context_set_present(ctx, &options);
        zr_context_picture_rect(ctx, &x, &y, &w, &h);
        ZTEST_CHECK(w == 1195 && h == 896 && y == 92);
        options.scale_mode = ZR_SCALE_SQUARE_PIXELS;
        zr_context_set_present(ctx, &options);
        zr_context_picture_rect(ctx, &x, &y, &w, &h);
        ZTEST_CHECK(w == 1024 && h == 896);
    }
    ZTEST_CHECK_EQ(zr_gpu_error_count(zr_context_gpu(ctx)), 0);
    zr_context_destroy(ctx);

    /* ---- The same through a render thread ---- */
    desc.threaded = true;
    ctx = zr_context_create(&desc);
    ZTEST_CHECK(ctx != nullptr);
    if (ctx) {
        for (int i = 0; i < 20; i++) {
            ZrFrame *f = zr_frame_begin(ctx);
            if (i == 0)
                zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
            sprite(f, i * 8, 0, i * 8 + 8, 8, 0, rgba(i * 12, 255 - i * 12, 0, 128));
            zr_frame_submit(f);
        }
        read(); /* waits for the render thread */
        ZTEST_CHECK_EQ(zr_context_frames(ctx), 20);
        for (int i = 0; i < 20; i++)
            ZTEST_CHECK(near(i * 8 + 4, 4, i * 12, 255 - i * 12, 0));
        ZTEST_CHECK_EQ(zr_gpu_error_count(zr_context_gpu(ctx)), 0);
        zr_context_destroy(ctx);
    }
    ZTEST_END();
}
