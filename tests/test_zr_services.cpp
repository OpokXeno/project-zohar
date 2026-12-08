/* The frame services without a window: capture slots, the redraw of a capture whole and in
 * pieces, frame hold, the auxiliary target and the read-back of every source.
 * The backend comes from the second argument: default or vulkan.
 * With ZR_SERVICES_PICTURES set to a folder, two pictures are written there for a look. */
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "ztest.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static ZrContext *ctx;
static std::vector<uint8_t> pixels(ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4);
static int pixels_width = ZR_GAME_WIDTH;

static uint32_t rgba(int r, int g, int b, int a) {
    return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) | (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(a) << 24);
}

static const uint32_t kNeutral = 0x80808080u;

static void sprite(ZrFrame *f, int x0, int y0, int x1, int y1, uint32_t z, uint32_t color, float s0 = 0, float t0 = 0,
                   float s1 = 1, float t1 = 1) {
    Zr2dVertex corners[2] = {{x0 * 16, y0 * 16, z, color, s0, t0, 1, 255},
                             {x1 * 16, y1 * 16, z, color, s1, t1, 1, 255}};
    zr_2d_sprite(f, corners);
}

/* Reads a whole source into the pixel buffer. */
static void read(int source = ZR_SOURCE_FRAME, int index = 0) {
    int width = 0, height = 0;
    ZTEST_CHECK_EQ(zr_target_size(ctx, source, index, &width, &height), Z_OK);
    pixels.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0);
    pixels_width = width;
    ZTEST_CHECK_EQ(zr_target_read_from(ctx, source, index, 0, 0, width, height, pixels.data()), Z_OK);
}

static bool near(int x, int y, int r, int g, int b, int tolerance = 2) {
    const uint8_t *p = &pixels[static_cast<size_t>(y * pixels_width + x) * 4];
    bool ok = std::abs(p[0] - r) <= tolerance && std::abs(p[1] - g) <= tolerance && std::abs(p[2] - b) <= tolerance;
    if (!ok)
        std::fprintf(stderr, "  pixel (%d,%d) is %d %d %d, expected %d %d %d\n", x, y, p[0], p[1], p[2], r, g, b);
    return ok;
}

/* The test picture: two ramps and a checker of 32 pixel cells. */
static void pattern(int x, int y, int out[3]) {
    out[0] = x / 2;
    out[1] = y / 2;
    out[2] = (((x / 32) + (y / 32)) & 1) ? 200 : 60;
}

static bool near_pattern(int x, int y, int px, int py, int tolerance = 1) {
    int p[3];
    pattern(px, py, p);
    return near(x, y, p[0], p[1], p[2], tolerance);
}

static void write_picture(const char *name) {
    const char *folder = std::getenv("ZR_SERVICES_PICTURES");
    if (!folder || !*folder)
        return;
    std::vector<uint8_t> rgb(static_cast<size_t>(ZR_GAME_WIDTH) * ZR_GAME_HEIGHT * 3);
    for (size_t i = 0; i < rgb.size() / 3; i++)
        for (size_t k = 0; k < 3; k++)
            rgb[i * 3 + k] = pixels[i * 4 + k];
    std::string path = std::string(folder) + "/" + name;
    if (stbi_write_png(path.c_str(), ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 3, rgb.data(), ZR_GAME_WIDTH * 3))
        std::printf("picture: %s\n", path.c_str());
}

/* Draws the test picture over the whole frame from a runtime image. */
static void draw_pattern(ZrFrame *f, ZrImage *image) {
    ZrState state;
    zr_state_default(&state);
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.image = image;
    state.texture_function = ZR_TFX_DECAL;
    state.texture_alpha = 0;
    zr_2d_set_state(f, &state);
    sprite(f, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 0, kNeutral);
    zr_state_default(&state);
    zr_2d_set_state(f, &state);
}

static void services(bool threaded) {
    ZrState state;
    ZrImage *image = zr_image_create(ctx, ZR_GAME_WIDTH, ZR_GAME_HEIGHT);
    {
        std::vector<uint8_t> texels(static_cast<size_t>(ZR_GAME_WIDTH) * ZR_GAME_HEIGHT * 4);
        for (int y = 0; y < ZR_GAME_HEIGHT; y++) {
            for (int x = 0; x < ZR_GAME_WIDTH; x++) {
                int p[3];
                pattern(x, y, p);
                uint8_t *t = &texels[static_cast<size_t>(y * ZR_GAME_WIDTH + x) * 4];
                t[0] = static_cast<uint8_t>(p[0]);
                t[1] = static_cast<uint8_t>(p[1]);
                t[2] = static_cast<uint8_t>(p[2]);
                t[3] = 128;
            }
        }
        zr_image_update(image, texels.data());
    }

    /* ---- Capture slots: the picture at the point of the call, kept across frames ---- */
    {
        ZrFrame *f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
        draw_pattern(f, image);
        zr_target_capture(f, 0);
        zr_clear(f, 1, 1, rgba(40, 0, 0, 0));
        zr_target_capture(f, 2);
        zr_target_capture(f, -1);               /* ignored */
        zr_target_capture(f, ZR_CAPTURE_SLOTS); /* ignored */
        zr_clear(f, 1, 1, rgba(0, 90, 0, 0));
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(5, 5, 0, 90, 0));
        ZTEST_CHECK(near(300, 300, 0, 90, 0));
        read(ZR_SOURCE_CAPTURE, 0);
        ZTEST_CHECK(near_pattern(0, 0, 0, 0, 0));
        ZTEST_CHECK(near_pattern(511, 447, 511, 447, 0));
        ZTEST_CHECK(near_pattern(100, 37, 100, 37, 0));
        ZTEST_CHECK(near_pattern(301, 250, 301, 250, 0));
        read(ZR_SOURCE_CAPTURE, 2);
        ZTEST_CHECK(near(5, 5, 40, 0, 0));
        ZTEST_CHECK(near(400, 400, 40, 0, 0));

        /* Frames later the slots still hold their pictures, and a slot is an image for draws. */
        f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(9, 9, 9, 0));
        zr_frame_submit(f);
        f = zr_frame_begin(ctx);
        zr_state_default(&state);
        state.texture.kind = ZR_TEXTURE_CAPTURE;
        state.texture.slot = 0;
        state.texture_function = ZR_TFX_DECAL;
        state.texture_alpha = 0;
        zr_2d_set_state(f, &state);
        /* The part of the capture at 64, 96, one texel per pixel. */
        sprite(f, 200, 100, 264, 164, 0, kNeutral, 64.0f / ZR_GAME_WIDTH, 96.0f / ZR_GAME_HEIGHT,
               128.0f / ZR_GAME_WIDTH, 160.0f / ZR_GAME_HEIGHT);
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(199, 100, 9, 9, 9));
        ZTEST_CHECK(near_pattern(200, 100, 64, 96, 0));
        ZTEST_CHECK(near_pattern(263, 163, 127, 159, 0));
        ZTEST_CHECK(near_pattern(231, 140, 95, 136, 0));
        ZTEST_CHECK(near(264, 163, 9, 9, 9));
        read(ZR_SOURCE_CAPTURE, 2);
        ZTEST_CHECK(near(256, 224, 40, 0, 0));
        /* The capture reads the frame, which reads the capture: a slot can refresh itself. */
        f = zr_frame_begin(ctx);
        zr_fx_draw_capture(f, 0, nullptr, nullptr, kNeutral);
        zr_clear(f, 0, 1, 0);
        sprite(f, 0, 0, 16, 16, 0, rgba(255, 255, 255, 128));
        zr_target_capture(f, 0);
        zr_frame_submit(f);
        read(ZR_SOURCE_CAPTURE, 0);
        ZTEST_CHECK(near(8, 8, 255, 255, 255));
        ZTEST_CHECK(near_pattern(100, 37, 100, 37));
    }

    /* ---- Read-back: sources, rectangles and refusals ---- */
    {
        int w = 0, h = 0;
        ZTEST_CHECK_EQ(zr_target_size(ctx, ZR_SOURCE_FRAME, 0, &w, &h), Z_OK);
        ZTEST_CHECK(w == ZR_GAME_WIDTH && h == ZR_GAME_HEIGHT);
        ZTEST_CHECK_EQ(zr_target_size(ctx, ZR_SOURCE_CAPTURE, 3, &w, &h), Z_OK);
        ZTEST_CHECK(w == ZR_GAME_WIDTH && h == ZR_GAME_HEIGHT);
        uint8_t part[4 * 3 * 4];
        ZTEST_CHECK_EQ(zr_target_read_from(ctx, ZR_SOURCE_CAPTURE, 0, 300, 200, 4, 3, part), Z_OK);
        for (int i = 0; i < 12; i++) {
            int p[3];
            pattern(300 + i % 4, 200 + i / 4, p);
            ZTEST_CHECK(std::abs(part[i * 4] - p[0]) <= 1 && std::abs(part[i * 4 + 1] - p[1]) <= 1 &&
                        std::abs(part[i * 4 + 2] - p[2]) <= 1);
        }
        /* The frame source is what zr_target_read gives. */
        uint8_t a[16 * 4], b[16 * 4];
        ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, 16, 1, a), Z_OK);
        ZTEST_CHECK_EQ(zr_target_read_from(ctx, ZR_SOURCE_FRAME, 0, 0, 0, 16, 1, b), Z_OK);
        ZTEST_CHECK(std::memcmp(a, b, sizeof(a)) == 0);
        ZTEST_CHECK_EQ(zr_target_read_from(ctx, ZR_SOURCE_CAPTURE, ZR_CAPTURE_SLOTS, 0, 0, 1, 1, part), Z_ERROR_RANGE);
        ZTEST_CHECK_EQ(zr_target_read_from(ctx, ZR_SOURCE_CAPTURE, -1, 0, 0, 1, 1, part), Z_ERROR_RANGE);
        ZTEST_CHECK_EQ(zr_target_read_from(ctx, 99, 0, 0, 0, 1, 1, part), Z_ERROR_RANGE);
        ZTEST_CHECK_EQ(zr_target_read_from(ctx, ZR_SOURCE_FRAME, 0, 510, 0, 4, 1, part), Z_ERROR_RANGE);
        /* No auxiliary target has been used yet. */
        ZTEST_CHECK_EQ(zr_target_size(ctx, ZR_SOURCE_AUX, 0, &w, &h), Z_ERROR_RANGE);
        ZTEST_CHECK_EQ(zr_target_read_from(ctx, ZR_SOURCE_AUX, 0, 0, 0, 1, 1, part), Z_ERROR_RANGE);
        /* The alpha the clear stored: 64 of 128 reads as half. */
        ZrFrame *f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(1, 2, 3, 64));
        zr_frame_submit(f);
        ZTEST_CHECK_EQ(zr_target_read_from(ctx, ZR_SOURCE_FRAME, 0, 7, 7, 1, 1, part), Z_OK);
        ZTEST_CHECK(part[0] == 1 && part[1] == 2 && part[2] == 3 && std::abs(part[3] - 128) <= 1);
    }

    /* ---- Capture redraw: whole, a part, with color and blend ---- */
    {
        /* Slot 1 takes the clean test picture. */
        ZrFrame *f = zr_frame_begin(ctx);
        draw_pattern(f, image);
        zr_target_capture(f, 1);
        zr_frame_submit(f);

        /* Whole, as it is, and the 2D state of the frame survives the call. */
        f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
        zr_state_default(&state);
        state.blend = ZR_BLEND_FIXED;
        state.fixed_alpha = 64;
        zr_2d_set_state(f, &state);
        zr_fx_draw_capture(f, 1, nullptr, nullptr, kNeutral);
        sprite(f, 0, 0, 32, 32, 0, rgba(255, 255, 255, 128)); /* half white over the picture */
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near_pattern(40, 40, 40, 40));
        ZTEST_CHECK(near_pattern(511, 447, 511, 447));
        ZTEST_CHECK(near_pattern(256, 3, 256, 3));
        {
            int p[3];
            pattern(10, 20, p);
            ZTEST_CHECK(near(10, 20, (255 + p[0]) / 2, (255 + p[1]) / 2, (255 + p[2]) / 2));
        }

        /* The upper left quarter over the whole frame. Odd pixels fall on texel centres. */
        const float quarter[4] = {0.0f, 0.0f, 0.5f, 0.5f};
        f = zr_frame_begin(ctx);
        zr_fx_draw_capture(f, 1, nullptr, quarter, kNeutral);
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near_pattern(1, 1, 0, 0));
        ZTEST_CHECK(near_pattern(301, 201, 150, 100));
        ZTEST_CHECK(near_pattern(511, 447, 255, 223));

        /* A color: red at half, green as it is, blue at zero. */
        f = zr_frame_begin(ctx);
        zr_fx_draw_capture(f, 1, nullptr, nullptr, rgba(64, 128, 0, 128));
        zr_frame_submit(f);
        read();
        {
            int p[3];
            pattern(400, 300, p);
            ZTEST_CHECK(near(400, 300, p[0] / 2, p[1], 0));
        }

        /* A blend: the capture at a quarter over a flat color, then added to it. */
        f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(100, 100, 100, 0));
        zr_state_default(&state);
        state.blend = ZR_BLEND_FIXED;
        state.fixed_alpha = 32;
        state.texture_alpha = 0;
        zr_fx_draw_capture(f, 1, &state, nullptr, kNeutral);
        zr_frame_submit(f);
        read();
        {
            int p[3];
            pattern(333, 111, p);
            ZTEST_CHECK(near(333, 111, 100 + (p[0] - 100) / 4, 100 + (p[1] - 100) / 4, 100 + (p[2] - 100) / 4));
        }
        f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(100, 100, 100, 0));
        state.blend = ZR_BLEND_ADD;
        zr_fx_draw_capture(f, 1, &state, nullptr, kNeutral);
        zr_fx_draw_capture(f, -1, &state, nullptr, kNeutral); /* ignored */
        zr_frame_submit(f);
        read();
        {
            int p[3];
            pattern(333, 111, p);
            ZTEST_CHECK(
                near(333, 111, std::min(255, 100 + p[0]), std::min(255, 100 + p[1]), std::min(255, 100 + p[2])));
        }

        /* Luminance weights: pure luminance, tinted (with >128 overbright under integer_color),
         * and tinted with ZR_BLEND_FIXED while verifying the prior 2D state is restored. */
        const int luma_pts[3][2] = {{64, 64}, {333, 111}, {400, 300}};
        auto expected_luma = [](int x, int y) {
            int p[3];
            pattern(x, y, p);
            return std::min((p[0] * 0x26) / 128 + (p[1] * 0x4B) / 128 + (p[2] * 0x0F) / 128, 255);
        };
        f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
        zr_state_default(&state);
        state.texture_alpha = 0;
        state.integer_color = 1;
        state.luma_weights[0] = 0x26;
        state.luma_weights[1] = 0x4B;
        state.luma_weights[2] = 0x0F;
        zr_fx_draw_capture(f, 1, &state, nullptr, kNeutral);
        zr_frame_submit(f);
        read();
        for (const auto &pt : luma_pts) {
            const int luma = expected_luma(pt[0], pt[1]);
            ZTEST_CHECK(near(pt[0], pt[1], luma, luma, luma, 1));
        }

        f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
        zr_fx_draw_capture(f, 1, &state, nullptr, rgba(200, 128, 64, 128));
        zr_frame_submit(f);
        read();
        for (const auto &pt : luma_pts) {
            const int luma = expected_luma(pt[0], pt[1]);
            ZTEST_CHECK(near(pt[0], pt[1], std::min(luma * 200 / 128, 255), luma, luma * 64 / 128, 1));
        }

        f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(100, 100, 100, 0));
        ZrState saved;
        zr_state_default(&saved);
        saved.texture.kind = ZR_TEXTURE_CAPTURE;
        saved.texture.slot = 1;
        saved.texture_function = ZR_TFX_DECAL;
        saved.texture_alpha = 0;
        zr_2d_set_state(f, &saved);
        state.blend = ZR_BLEND_FIXED;
        state.fixed_alpha = 64;
        zr_fx_draw_capture(f, 1, &state, nullptr, rgba(200, 128, 64, 128));
        sprite(f, 0, 0, 32, 32, 0, kNeutral, 300.0f / ZR_GAME_WIDTH, 200.0f / ZR_GAME_HEIGHT,
               332.0f / ZR_GAME_WIDTH, 232.0f / ZR_GAME_HEIGHT);
        zr_frame_submit(f);
        read();
        for (const auto &pt : luma_pts) {
            const int luma = expected_luma(pt[0], pt[1]);
            const int tr = std::min(luma * 200 / 128, 255);
            const int tg = luma;
            const int tb = luma * 64 / 128;
            ZTEST_CHECK(near(pt[0], pt[1], (100 + tr) / 2, (100 + tg) / 2, (100 + tb) / 2));
        }
        ZTEST_CHECK(near_pattern(10, 10, 310, 210, 0));
    }

    /* ---- The grid: the capture cut into cells with gaps, each cell with its own color ---- */
    {
        const int cell = 64, gap = 6, columns = ZR_GAME_WIDTH / cell, rows = ZR_GAME_HEIGHT / cell;
        std::vector<ZrFxRect> rects;
        for (int row = 0; row < rows; row++) {
            for (int column = 0; column < columns; column++) {
                /* Each cell keeps its place and loses a border, so the picture stays put. */
                int x0 = column * cell + gap, y0 = row * cell + gap;
                int x1 = (column + 1) * cell - gap, y1 = (row + 1) * cell - gap;
                int level = 128 - column * 12;
                ZrFxRect r = {};
                r.x0 = x0 * 16;
                r.y0 = y0 * 16;
                r.x1 = x1 * 16;
                r.y1 = y1 * 16;
                r.u0 = static_cast<float>(x0) / ZR_GAME_WIDTH;
                r.v0 = static_cast<float>(y0) / ZR_GAME_HEIGHT;
                r.u1 = static_cast<float>(x1) / ZR_GAME_WIDTH;
                r.v1 = static_cast<float>(y1) / ZR_GAME_HEIGHT;
                r.rgba = rgba(level, level, level, 128);
                rects.push_back(r);
            }
        }
        ZrFrame *f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(0, 0, 48, 0));
        zr_fx_draw_capture_rects(f, 1, nullptr, rects.data(), static_cast<int>(rects.size()));
        zr_fx_draw_capture_rects(f, 1, nullptr, rects.data(), 0); /* nothing */
        zr_frame_submit(f);
        read();
        for (int row = 0; row < rows; row++) {
            for (int column = 0; column < columns; column++) {
                int level = 128 - column * 12;
                int x = column * cell, y = row * cell;
                int p[3];
                pattern(x + 30, y + 21, p);
                ZTEST_CHECK(near(x + 30, y + 21, p[0] * level / 128, p[1] * level / 128, p[2] * level / 128));
                pattern(x + gap, y + gap, p);
                ZTEST_CHECK(near(x + gap, y + gap, p[0] * level / 128, p[1] * level / 128, p[2] * level / 128));
                ZTEST_CHECK(near(x + gap - 1, y + 30, 0, 0, 48));
                ZTEST_CHECK(near(x + 30, y + cell - gap, 0, 0, 48));
            }
        }
        write_picture("capture-grid.png");

        /* Cells that shrink towards their centres under a fixed mix, as a transition does. */
        for (ZrFxRect &r : rects) {
            r.x0 += 10 * 16;
            r.y0 += 10 * 16;
            r.x1 -= 10 * 16;
            r.y1 -= 10 * 16;
            r.rgba = kNeutral;
        }
        f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(200, 0, 0, 0));
        zr_state_default(&state);
        state.blend = ZR_BLEND_FIXED;
        state.fixed_alpha = 64;
        state.texture_alpha = 0;
        state.filter_linear = 1;
        zr_fx_draw_capture_rects(f, 1, &state, rects.data(), static_cast<int>(rects.size()));
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(64 + 12, 64 + 30, 200, 0, 0));
        {
            /* The centre of a cell shows the centre of its piece, which lies on an edge of
             * the checker: red and green are checked. */
            int p[3];
            pattern(64 + 32, 128 + 32, p);
            const uint8_t *q = &pixels[static_cast<size_t>((128 + 32) * ZR_GAME_WIDTH + 64 + 32) * 4];
            ZTEST_CHECK(std::abs(q[0] - (200 + p[0]) / 2) <= 3 && std::abs(q[1] - p[1] / 2) <= 3);
        }
    }

    /* ---- Frame hold: frames run, the shown picture stays ---- */
    {
        ZrFrame *f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(150, 0, 0, 0));
        zr_frame_submit(f);
        read(ZR_SOURCE_SHOWN);
        ZTEST_CHECK(near(50, 50, 150, 0, 0));
        uint64_t before = zr_context_frames(ctx);

        zr_frame_hold(ctx, 1);
        f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(0, 150, 0, 0));
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(50, 50, 0, 150, 0));
        read(ZR_SOURCE_SHOWN);
        ZTEST_CHECK(near(50, 50, 150, 0, 0));
        ZTEST_CHECK(near(500, 440, 150, 0, 0));
        /* Held frames build on each other, and a capture sees them. */
        for (int i = 0; i < 3; i++) {
            f = zr_frame_begin(ctx);
            sprite(f, i * 20, 0, i * 20 + 20, 20, 0, rgba(0, 0, 80 * (i + 1), 128));
            if (i == 2)
                zr_target_capture(f, 3);
            zr_frame_submit(f);
        }
        read();
        ZTEST_CHECK(near(10, 10, 0, 0, 80));
        ZTEST_CHECK(near(30, 10, 0, 0, 160));
        ZTEST_CHECK(near(50, 10, 0, 0, 240));
        ZTEST_CHECK(near(70, 10, 0, 150, 0));
        read(ZR_SOURCE_CAPTURE, 3);
        ZTEST_CHECK(near(30, 10, 0, 0, 160));
        ZTEST_CHECK(near(70, 10, 0, 150, 0));
        read(ZR_SOURCE_SHOWN);
        ZTEST_CHECK(near(10, 10, 150, 0, 0));
        ZTEST_CHECK(near(50, 10, 150, 0, 0));
        ZTEST_CHECK_EQ(zr_context_frames(ctx), before + 4);

        /* The first frame after the hold continues from the last held one and is shown. */
        zr_frame_hold(ctx, 0);
        f = zr_frame_begin(ctx);
        sprite(f, 100, 0, 120, 20, 0, rgba(255, 255, 0, 128));
        zr_frame_submit(f);
        read(ZR_SOURCE_SHOWN);
        ZTEST_CHECK(near(30, 10, 0, 0, 160));
        ZTEST_CHECK(near(110, 10, 255, 255, 0));
        ZTEST_CHECK(near(300, 300, 0, 150, 0));
        read();
        ZTEST_CHECK(near(110, 10, 255, 255, 0));
        /* And the frame after that, in the other target. */
        f = zr_frame_begin(ctx);
        sprite(f, 120, 0, 140, 20, 0, rgba(0, 255, 255, 128));
        zr_frame_submit(f);
        read(ZR_SOURCE_SHOWN);
        ZTEST_CHECK(near(110, 10, 255, 255, 0));
        ZTEST_CHECK(near(130, 10, 0, 255, 255));
        ZTEST_CHECK(near(10, 10, 0, 0, 80));
        /* A hold of one frame, switched back on at once. */
        zr_frame_hold(ctx, 1);
        f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(77, 77, 77, 0));
        zr_frame_submit(f);
        zr_frame_hold(ctx, 0);
        read(ZR_SOURCE_SHOWN);
        ZTEST_CHECK(near(130, 10, 0, 255, 255));
        f = zr_frame_begin(ctx);
        zr_frame_submit(f);
        read(ZR_SOURCE_SHOWN);
        ZTEST_CHECK(near(130, 10, 77, 77, 77));
    }

    /* ---- The auxiliary target ---- */
    {
        ZrFrame *f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(30, 30, 30, 0));
        sprite(f, 0, 400, 512, 448, 500, rgba(90, 0, 90, 128)); /* game target, before */
        zr_target_aux_begin(f, 64, 32);
        zr_target_aux_begin(f, 16, 16); /* does not nest: ignored */
        /* Without a clear the target is empty. Left half blue, with a depth of its own. */
        zr_state_default(&state);
        state.depth_test = ZR_DEPTH_GEQUAL;
        state.depth_write = 1;
        zr_2d_set_state(f, &state);
        sprite(f, 0, 0, 32, 32, 1000, rgba(0, 0, 255, 128));
        sprite(f, 16, 0, 48, 16, 500, rgba(255, 255, 0, 128)); /* behind the blue, visible beside it */
        /* Far outside a 64 x 32 target: nothing of this may reach the game target. */
        sprite(f, 200, 200, 300, 300, 2000, rgba(255, 255, 255, 128));
        zr_target_aux_end(f);
        zr_target_aux_end(f); /* nothing open: ignored */
        /* Back on the game target, with its depth untouched by the draws above. */
        sprite(f, 0, 0, 20, 20, 1, rgba(0, 200, 0, 128));
        zr_state_default(&state);
        state.texture.kind = ZR_TEXTURE_AUX;
        state.texture_function = ZR_TFX_DECAL;
        zr_2d_set_state(f, &state);
        sprite(f, 100, 100, 164, 132, 0, kNeutral); /* one texel per pixel */
        sprite(f, 200, 200, 456, 328, 0, kNeutral); /* four times the size */
        zr_frame_submit(f);
        int w = 0, h = 0;
        ZTEST_CHECK_EQ(zr_target_size(ctx, ZR_SOURCE_AUX, 0, &w, &h), Z_OK);
        ZTEST_CHECK(w == 64 && h == 32);
        read(ZR_SOURCE_AUX);
        ZTEST_CHECK(near(0, 0, 0, 0, 255, 0));
        ZTEST_CHECK(near(31, 31, 0, 0, 255, 0));
        ZTEST_CHECK(near(20, 8, 0, 0, 255, 0)); /* the yellow one is behind */
        ZTEST_CHECK(near(32, 0, 255, 255, 0, 0));
        ZTEST_CHECK(near(47, 15, 255, 255, 0, 0));
        ZTEST_CHECK(near(48, 15, 0, 0, 0, 0));
        ZTEST_CHECK(near(40, 16, 0, 0, 0, 0));
        ZTEST_CHECK(near(63, 31, 0, 0, 0, 0));
        ZTEST_CHECK_EQ(pixels[(31 * 64 + 63) * 4 + 3], 0); /* empty alpha */
        ZTEST_CHECK_EQ(pixels[3], 255);                    /* drawn alpha */
        uint8_t one[4];
        ZTEST_CHECK_EQ(zr_target_read_from(ctx, ZR_SOURCE_AUX, 0, 60, 30, 8, 1, pixels.data()), Z_ERROR_RANGE);
        ZTEST_CHECK_EQ(zr_target_read_from(ctx, ZR_SOURCE_AUX, 0, 33, 1, 1, 1, one), Z_OK);
        ZTEST_CHECK(one[0] == 255 && one[1] == 255 && one[2] == 0);
        read();
        ZTEST_CHECK(near(10, 10, 0, 200, 0));
        ZTEST_CHECK(near(250, 180, 30, 30, 30)); /* the outside sprite stayed in the auxiliary pass */
        ZTEST_CHECK(near(250, 420, 90, 0, 90));
        ZTEST_CHECK(near(99, 100, 30, 30, 30));
        ZTEST_CHECK(near(100, 100, 0, 0, 255, 0));
        ZTEST_CHECK(near(131, 131, 0, 0, 255, 0));
        ZTEST_CHECK(near(132, 100, 255, 255, 0, 0));
        ZTEST_CHECK(near(147, 115, 255, 255, 0, 0));
        ZTEST_CHECK(near(148, 115, 0, 0, 0, 0));
        ZTEST_CHECK(near(163, 131, 0, 0, 0, 0));
        ZTEST_CHECK(near(164, 131, 30, 30, 30));
        ZTEST_CHECK(near(200 + 60, 200 + 60, 0, 0, 255));
        ZTEST_CHECK(near(200 + 160, 200 + 30, 255, 255, 0));
        ZTEST_CHECK(near(200 + 230, 200 + 100, 0, 0, 0));
        ZTEST_CHECK(near(457, 300, 30, 30, 30));

        /* A later frame samples the same picture without drawing it again. Its alpha takes
         * part: the empty texels fail an alpha test and leave the frame alone. */
        f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, rgba(10, 60, 10, 0));
        zr_state_default(&state);
        state.texture.kind = ZR_TEXTURE_AUX;
        state.texture_function = ZR_TFX_DECAL;
        state.alpha_test = ZR_ATEST_GREATER;
        state.alpha_ref = 0;
        zr_2d_set_state(f, &state);
        sprite(f, 300, 50, 364, 82, 0, kNeutral);
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(300, 50, 0, 0, 255, 0));
        ZTEST_CHECK(near(340, 60, 255, 255, 0, 0));
        ZTEST_CHECK(near(360, 80, 10, 60, 10));

        /* A new begin empties the target. A clear inside goes to it and not to the frame. The
         * target drawn into itself draws nothing. A frame submitted with it open ends it. */
        f = zr_frame_begin(ctx);
        zr_target_aux_begin(f, 64, 32);
        zr_frame_submit(f);
        read(ZR_SOURCE_AUX);
        ZTEST_CHECK(near(5, 5, 0, 0, 0, 0));
        ZTEST_CHECK(near(40, 8, 0, 0, 0, 0));
        ZTEST_CHECK_EQ(pixels[3], 0);
        f = zr_frame_begin(ctx);
        zr_target_aux_begin(f, 64, 32);
        zr_clear(f, 1, 1, rgba(0, 99, 199, 128));
        zr_state_default(&state);
        state.texture.kind = ZR_TEXTURE_AUX;
        state.texture_function = ZR_TFX_DECAL;
        zr_2d_set_state(f, &state);
        sprite(f, 0, 0, 8, 8, 0, rgba(255, 0, 0, 128));
        zr_frame_submit(f);
        read(ZR_SOURCE_AUX);
        ZTEST_CHECK(near(4, 4, 0, 99, 199, 0));
        ZTEST_CHECK(near(60, 30, 0, 99, 199, 0));
        read();
        ZTEST_CHECK(near(4, 4, 10, 60, 10));
        ZTEST_CHECK(near(340, 60, 255, 255, 0, 0));

        /* Another size, filled from a capture: a small copy of the frame as an image. The
         * capture is taken while the target is open and still copies the game target. */
        f = zr_frame_begin(ctx);
        draw_pattern(f, image);
        zr_target_aux_begin(f, 256, 224);
        zr_target_capture(f, 2);
        zr_state_default(&state);
        state.texture_alpha = 0;
        state.filter_linear = 1;
        zr_fx_draw_capture(f, 2, &state, nullptr, kNeutral);
        zr_target_aux_end(f);
        zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
        zr_state_default(&state);
        state.texture.kind = ZR_TEXTURE_AUX;
        state.texture_function = ZR_TFX_DECAL;
        state.texture_alpha = 0;
        zr_2d_set_state(f, &state);
        sprite(f, 128, 112, 384, 336, 0, kNeutral);
        zr_frame_submit(f);
        ZTEST_CHECK_EQ(zr_target_size(ctx, ZR_SOURCE_AUX, 0, &w, &h), Z_OK);
        ZTEST_CHECK(w == 256 && h == 224);
        read(ZR_SOURCE_AUX);
        ZTEST_CHECK(near_pattern(8, 8, 16, 16, 2));
        ZTEST_CHECK(near_pattern(200, 100, 400, 200, 2));
        ZTEST_CHECK(near_pattern(248, 216, 496, 432, 2));
        read();
        ZTEST_CHECK(near(100, 100, 0, 0, 0));
        ZTEST_CHECK(near_pattern(128 + 8, 112 + 8, 16, 16, 2));
        ZTEST_CHECK(near_pattern(128 + 200, 112 + 100, 400, 200, 2));
        read(ZR_SOURCE_CAPTURE, 2);
        ZTEST_CHECK(near_pattern(401, 201, 401, 201, 0));

        /* More sizes than the context keeps at once, over several frames. */
        for (int i = 0; i < 12; i++) {
            f = zr_frame_begin(ctx);
            zr_target_aux_begin(f, 8 + i, 8);
            zr_clear(f, 1, 1, rgba(i * 20, 0, 0, 0));
            zr_target_aux_end(f);
            zr_frame_submit(f);
        }
        ZTEST_CHECK_EQ(zr_target_size(ctx, ZR_SOURCE_AUX, 0, &w, &h), Z_OK);
        ZTEST_CHECK(w == 19 && h == 8);
        read(ZR_SOURCE_AUX);
        ZTEST_CHECK(near(18, 7, 220, 0, 0));
    }

    /* ---- A picture: figures drawn once into an auxiliary target, used as a texture ---- */
    if (!threaded) {
        ZrFrame *f = zr_frame_begin(ctx);
        zr_target_aux_begin(f, 128, 128);
        zr_state_default(&state);
        zr_2d_set_state(f, &state);
        sprite(f, 8, 8, 120, 120, 0, rgba(255, 200, 0, 128));
        sprite(f, 24, 24, 104, 104, 0, rgba(200, 30, 30, 128));
        Zr2dVertex triangle[3] = {{64 * 16, 30 * 16, 0, rgba(255, 255, 255, 128), 0, 0, 1, 255},
                                  {98 * 16, 96 * 16, 0, rgba(0, 255, 255, 128), 0, 0, 1, 255},
                                  {30 * 16, 96 * 16, 0, rgba(0, 0, 255, 128), 0, 0, 1, 255}};
        zr_2d_triangles(f, triangle, 3);
        zr_target_aux_end(f);
        zr_clear(f, 1, 1, rgba(20, 40, 70, 0));
        zr_state_default(&state);
        state.texture.kind = ZR_TEXTURE_AUX;
        state.texture_function = ZR_TFX_MODULATE;
        state.alpha_test = ZR_ATEST_GREATER; /* the empty border of the target stays out */
        state.alpha_ref = 0;
        zr_2d_set_state(f, &state);
        sprite(f, 16, 16, 144, 144, 0, kNeutral);
        sprite(f, 160, 16, 224, 80, 0, kNeutral);
        sprite(f, 240, 16, 272, 48, 0, kNeutral);
        sprite(f, 160, 96, 496, 432, 0, kNeutral);
        sprite(f, 16, 160, 144, 288, 0, rgba(128, 40, 40, 128)); /* tinted */
        state.blend = ZR_BLEND_FIXED;
        state.fixed_alpha = 64;
        state.filter_linear = 1;
        zr_2d_set_state(f, &state);
        sprite(f, 16, 304, 144, 432, 0, kNeutral); /* half mixed */
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(16 + 4, 16 + 4, 20, 40, 70));
        ZTEST_CHECK(near(16 + 12, 16 + 12, 255, 200, 0));
        ZTEST_CHECK(near(16 + 28, 16 + 28, 200, 30, 30));
        ZTEST_CHECK(near(160 + 6, 16 + 6, 255, 200, 0));
        ZTEST_CHECK(near(160 + 40, 96 + 40, 255, 200, 0));
        ZTEST_CHECK(near(16 + 12, 160 + 12, 255, 200 * 40 / 128, 0, 3));
        ZTEST_CHECK(near(16 + 14, 304 + 14, (255 + 20) / 2, (200 + 40) / 2, 70 / 2, 3));
        write_picture("aux-texture.png");
    }

    zr_image_destroy(image);
    zr_frame_submit(zr_frame_begin(ctx));
    ZTEST_CHECK_EQ(zr_gpu_error_count(zr_context_gpu(ctx)), 0);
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
    ZrGpuInfo info;
    zr_gpu_get_info(zr_context_gpu(ctx), &info);
    std::printf("device: %s (%s)\n", info.adapter, info.backend);
    services(false);
    zr_context_destroy(ctx);

    /* ---- The same through a render thread ---- */
    desc.threaded = true;
    ctx = zr_context_create(&desc);
    ZTEST_CHECK(ctx != nullptr);
    if (ctx) {
        services(true);
        zr_context_destroy(ctx);
    }
    ZTEST_END();
}
