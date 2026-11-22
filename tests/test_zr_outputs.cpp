/* The extra outputs of the game target through the frame services: the motion a scene draw
 * writes from the positions of the frame before that its vertices carry, what 2D draws, clears and
 * auxiliary targets do to it, its size at a raised internal resolution, and a picture that is the
 * same with and without the outputs. The backend comes from the second argument. */
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "render/services/zr_vstage.h"
#include "ztest.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

float half(uint16_t h) {
    const int exponent = (h >> 10) & 31, mantissa = h & 1023;
    const float value = exponent == 0 ? std::ldexp(static_cast<float>(mantissa), -24)
                                      : std::ldexp(static_cast<float>(mantissa | 1024), exponent - 25);
    return (h & 0x8000) ? -value : value;
}

struct Motion {
    int width = 0, height = 0;
    std::vector<uint16_t> lanes;
    bool near(int x, int y, float mx, float my) const {
        const size_t at = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 2;
        const float vx = half(lanes[at]), vy = half(lanes[at + 1]);
        const bool ok = std::fabs(vx - mx) < 0.02f && std::fabs(vy - my) < 0.02f;
        if (!ok)
            std::fprintf(stderr, "  motion (%d,%d) is %g %g, expected %g %g\n", x, y, vx, vy, mx, my);
        return ok;
    }
};

Motion read_motion(ZrContext *c) {
    Motion m;
    ZTEST_CHECK_EQ(zr_target_read_output(c, ZR_GPU_OUTPUT_MOTION, &m.width, &m.height, nullptr), Z_OK);
    m.lanes.assign(static_cast<size_t>(m.width) * static_cast<size_t>(m.height) * 2, 0x7C00);
    ZTEST_CHECK_EQ(zr_target_read_output(c, ZR_GPU_OUTPUT_MOTION, nullptr, nullptr, m.lanes.data()), Z_OK);
    return m;
}

/* A rectangle of two triangles as a scene draw, in picture pixels, with a perspective term that
 * changes across it. Its vertices were moved by (dx, dy) pixels in the frame before. */
void scene_rect(ZrFrame *f, int x0, int y0, int x1, int y1, uint32_t z, uint32_t color, float dx, float dy) {
    ZrState state;
    zr_state_default(&state);
    state.depth_test = ZR_DEPTH_GEQUAL;
    state.depth_write = 1;
    zr_frame_scene_state(f, &state);
    const float q[4] = {1.0f, 0.5f, 0.8f, 0.25f};
    Zr2dVertex v[4] = {{x0 * 16, y0 * 16, z, color, 0, 0, q[0], 255},
                       {x1 * 16, y0 * 16, z, color, 1, 0, q[1], 255},
                       {x0 * 16, y1 * 16, z, color, 0, 1, q[2], 255},
                       {x1 * 16, y1 * 16, z, color, 1, 1, q[3], 255}};
    ZrGpuSurface previous[4] = {};
    for (int i = 0; i < 4; i++)
        previous[i].previous = {static_cast<float>(v[i].x) / 16.0f + dx, static_cast<float>(v[i].y) / 16.0f + dy, q[i]};
    const uint32_t indices[6] = {0, 1, 2, 2, 1, 3};
    zr_frame_scene_indexed(f, v, 4, indices, 6, nullptr, previous);
}

void sprite(ZrFrame *f, int x0, int y0, int x1, int y1, uint32_t z, uint32_t color, bool depth_write) {
    ZrState state;
    zr_state_default(&state);
    state.depth_test = ZR_DEPTH_GEQUAL;
    state.depth_write = depth_write ? 1 : 0;
    if (!depth_write)
        state.blend = ZR_BLEND_NORMAL;
    zr_2d_set_state(f, &state);
    Zr2dVertex corners[2] = {{x0 * 16, y0 * 16, z, color, 0, 0, 1, 255}, {x1 * 16, y1 * 16, z, color, 1, 1, 1, 255}};
    zr_2d_sprite(f, corners);
}

/* The frame of the checks: a moving scene rectangle, a still one over part of it, a blended 2D
 * sprite over both, a 2D sprite that writes depth, and the same inside an auxiliary target. */
void draw_frame(ZrContext *c) {
    ZrFrame *f = zr_frame_begin(c);
    zr_clear(f, 1, 1, 0x00302010u);
    scene_rect(f, 20, 20, 220, 180, 1000000, 0x80406080u, 3.0f, -2.0f);
    scene_rect(f, 150, 100, 300, 250, 2000000, 0x80803010u, 0.0f, 0.0f);
    sprite(f, 30, 150, 90, 220, 3000000, 0x40FFFFFFu, false);
    sprite(f, 260, 200, 320, 260, 4000000, 0x80102030u, true);
    zr_target_aux_begin(f, 64, 64);
    scene_rect(f, 0, 0, 64, 64, 5000000, 0x80FFFFFFu, 9.0f, 9.0f);
    zr_target_aux_end(f);
    zr_frame_submit(f);
}

std::vector<uint8_t> read_picture(ZrContext *c) {
    int width = 0, height = 0;
    ZTEST_CHECK_EQ(zr_target_size(c, ZR_SOURCE_FRAME, 0, &width, &height), Z_OK);
    std::vector<uint8_t> rgba(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
    ZTEST_CHECK_EQ(zr_target_read_from(c, ZR_SOURCE_FRAME, 0, 0, 0, width, height, rgba.data()), Z_OK);
    return rgba;
}

} // namespace

int main(int argc, char **argv) {
    zlog_add_console_sink();
    std::string backend = argc > 2 ? argv[2] : "default";
    ZrContextDesc desc = {};
    desc.backend = backend == "gl"       ? ZR_GPU_BACKEND_GL
                   : backend == "vulkan" ? ZR_GPU_BACKEND_VULKAN
                                         : ZR_GPU_BACKEND_DEFAULT;
    ZrContext *c = zr_context_create(&desc);
    if (!c) {
        std::printf("no device for backend '%s', skipped\n", backend.c_str());
        return 77;
    }
    if (!zr_gpu_outputs_supported(zr_context_gpu(c), 1 << ZR_GPU_OUTPUT_MOTION)) {
        std::printf("no extra outputs on this device, skipped\n");
        zr_context_destroy(c);
        return 77;
    }
    /* The test reads the outputs: they are drawn only for a reader that asks. */
    ZTEST_CHECK((zr_context_outputs_ask(c, 1 << ZR_GPU_OUTPUT_MOTION) & (1 << ZR_GPU_OUTPUT_MOTION)) != 0);

    /* ---- What each draw leaves in the motion output ---- */
    draw_frame(c);
    const std::vector<uint8_t> with = read_picture(c);
    {
        const Motion m = read_motion(c);
        ZTEST_CHECK_EQ(m.width, ZR_GAME_WIDTH);
        ZTEST_CHECK_EQ(m.height, ZR_GAME_HEIGHT);
        ZTEST_CHECK(m.near(25, 25, 3.0f, -2.0f));  /* the moving rectangle */
        ZTEST_CHECK(m.near(140, 90, 3.0f, -2.0f)); /* the same, far from its first corner */
        ZTEST_CHECK(m.near(200, 150, 0.0f, 0.0f)); /* the still rectangle over it */
        ZTEST_CHECK(m.near(40, 170, 3.0f, -2.0f)); /* under the blended sprite, which writes no depth */
        ZTEST_CHECK(m.near(270, 240, 0.0f, 0.0f)); /* the sprite that writes depth */
        ZTEST_CHECK(m.near(400, 400, 0.0f, 0.0f)); /* cleared */
        ZTEST_CHECK(m.near(10, 10, 0.0f, 0.0f));   /* the auxiliary target's draw is not here */
    }

    /* ---- A frame without scene draws starts its outputs cleared ---- */
    {
        ZrFrame *f = zr_frame_begin(c);
        sprite(f, 0, 0, 8, 8, 1, 0x80000000u, false);
        zr_frame_submit(f);
        const Motion m = read_motion(c);
        ZTEST_CHECK(m.near(25, 25, 0.0f, 0.0f));
    }

    /* ---- Passes without writers between a clear and the next writer, and a clear after the last
     * writer: the outputs hold what they would if every pass had them ---- */
    {
        ZrFrame *f = zr_frame_begin(c);
        scene_rect(f, 20, 20, 220, 180, 1000000, 0x80406080u, 3.0f, -2.0f);
        zr_clear(f, 1, 1, 0x00302010u);
        sprite(f, 0, 0, 8, 8, 1, 0x80000000u, false);
        zr_target_capture(f, 0);
        sprite(f, 0, 0, 8, 8, 1, 0x80000000u, false);
        scene_rect(f, 300, 300, 340, 340, 1000000, 0x80406080u, 1.0f, 2.0f);
        zr_frame_submit(f);
        const Motion m = read_motion(c);
        ZTEST_CHECK(m.near(25, 25, 0.0f, 0.0f));   /* cleared after its draw */
        ZTEST_CHECK(m.near(310, 310, 1.0f, 2.0f)); /* drawn after the capture */

        f = zr_frame_begin(c);
        scene_rect(f, 20, 20, 220, 180, 1000000, 0x80406080u, 3.0f, -2.0f);
        zr_target_capture(f, 0);
        sprite(f, 0, 0, 8, 8, 1, 0x80000000u, false);
        zr_clear(f, 1, 1, 0x00302010u);
        sprite(f, 0, 0, 8, 8, 1, 0x80000000u, false);
        zr_target_capture(f, 0);
        zr_frame_submit(f);
        const Motion n = read_motion(c);
        ZTEST_CHECK(n.near(25, 25, 0.0f, 0.0f));   /* the clear after the last writer */
        ZTEST_CHECK(n.near(310, 310, 0.0f, 0.0f)); /* the frame before's motion is gone */
    }

    /* ---- At a raised internal resolution the output has the target's size and pixels ---- */
    {
        zr_context_set_resolution(c, ZR_GAME_WIDTH * 2, ZR_GAME_HEIGHT * 2);
        draw_frame(c);
        const Motion m = read_motion(c);
        ZTEST_CHECK_EQ(m.width, ZR_GAME_WIDTH * 2);
        ZTEST_CHECK_EQ(m.height, ZR_GAME_HEIGHT * 2);
        ZTEST_CHECK(m.near(50, 50, 6.0f, -4.0f));
        ZTEST_CHECK(m.near(400, 300, 0.0f, 0.0f));
        zr_context_set_resolution(c, 0, 0);
    }
    zr_context_destroy(c);

    /* ---- The same frame without the outputs draws the same picture ---- */
    setenv("ZOHAR_GPU_OUTPUTS", "0", 1);
    c = zr_context_create(&desc);
    ZTEST_CHECK(c != nullptr);
    if (c) {
        zr_context_outputs_ask(c, 1 << ZR_GPU_OUTPUT_MOTION);
        draw_frame(c);
        const std::vector<uint8_t> without = read_picture(c);
        ZTEST_CHECK(with == without);
        int width = 0, height = 0;
        ZTEST_CHECK_EQ(zr_target_read_output(c, ZR_GPU_OUTPUT_MOTION, &width, &height, nullptr), Z_ERROR_UNSUPPORTED);
        zr_context_destroy(c);
    }
    ZTEST_END();
}
