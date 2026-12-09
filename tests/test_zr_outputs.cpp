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

/* Draws a scene with >= 8 strictly opaque scene draws (triggering the automatic Z-Prepass) mixed
 * with coplanar draws, an interleaved alpha-tested cutout draw, a blended non-depth-writing sprite,
 * a scissored opaque scene draw, and a trailing hazard draw followed by more opaque draws.
 * With inhibit_prepass == true, a 1x1 corner ZR_DEPTH_ALWAYS depth-writing draw is placed at the
 * start so the pass runs without Z-Prepass, giving an exact reference image and MRT outputs. */
void draw_zprepass_scene(ZrContext *c, ZrImage *cutout_tex, bool inhibit_prepass, int default_color_mask = ZR_WRITE_ALL,
                         int default_mask_write = ZR_MASK_KEEP, bool screen_clear_preamble = false,
                         bool skip_frame_clear = false) {
    ZrFrame *f = zr_frame_begin(c);
    if (!skip_frame_clear)
        zr_clear(f, 1, 1, 0x00102030u);
    auto emit_inhibit_corner = [&]() {
        if (!inhibit_prepass)
            return;
        /* Placed in (0, 0)-(1, 1) outside all checked pixels; depth_test=ALWAYS + depth_write=1
         * breaks any contiguous run so fewer than 8 eligible draws appear between hazards. */
        ZrState h;
        zr_state_default(&h);
        h.depth_test = ZR_DEPTH_ALWAYS;
        h.depth_write = 1;
        zr_2d_set_state(f, &h);
        Zr2dVertex corners[2] = {{0, 0, 1, 0x80000000u, 0, 0, 1, 255}, {16, 16, 1, 0x80000000u, 1, 1, 1, 255}};
        zr_2d_sprite(f, corners);
    };
    if (screen_clear_preamble) {
        /* Mirrors Ep2's x2_nmlPacketAddScreenClear / Ep3's x3_pxyPacketQueueFrameClear:
         * fullscreen 2D clear quad with depth_test=ALWAYS, depth_write=1, z=1, RGB|A, mask=CLEAR. */
        ZrState sc;
        zr_state_default(&sc);
        sc.depth_test = ZR_DEPTH_ALWAYS;
        sc.depth_write = 1;
        sc.color_mask = ZR_WRITE_ALL;
        sc.mask_write = ZR_MASK_CLEAR;
        zr_2d_set_state(f, &sc);
        Zr2dVertex corners[2] = {{0, 0, 1, 0x00182838u, 0, 0, 1, 255},
                                 {ZR_GAME_WIDTH * 16, ZR_GAME_HEIGHT * 16, 1, 0x00182838u, 1, 1, 1, 255}};
        zr_2d_sprite(f, corners);
    }
    ZrGpuLighting light = {};
    light.direction[0][0] = 0.0f;
    light.direction[0][1] = 0.0f;
    light.direction[0][2] = 1.0f;
    light.color[0][0] = 1.0f;
    light.color[0][1] = 1.0f;
    light.color[0][2] = 1.0f;
    light.ambient[0] = 0.25f;
    light.ambient[1] = 0.25f;
    light.ambient[2] = 0.25f;
    light.material[0] = 1.0f;
    light.material[1] = 1.0f;
    light.material[2] = 1.0f;
    light.program = ZR_GPU_LIGHT_PROGRAM_LIGHT;
    const uint32_t light_id = zr_gpu_lighting_supported(zr_context_gpu(c)) ? zr_frame_scene_lighting(f, &light) : 0;

    auto emit_scene_quad = [&](int x0, int y0, int x1, int y1, uint32_t z, uint32_t color, float dx, float dy,
                               uint32_t id_val, bool lit, bool scissor, int sx, int sy, int sw, int sh,
                               ZrImage *tex = nullptr, int atest = ZR_ATEST_ALWAYS, int aref = 0,
                               int color_mask = -1, int mask_write = -1) {
        ZrState state;
        zr_state_default(&state);
        state.depth_test = ZR_DEPTH_GEQUAL;
        state.depth_write = 1;
        state.color_mask = static_cast<uint8_t>(color_mask >= 0 ? color_mask : default_color_mask);
        state.mask_write = static_cast<uint8_t>(mask_write >= 0 ? mask_write : default_mask_write);
        if (tex) {
            state.texture.kind = ZR_TEXTURE_IMAGE;
            state.texture.image = tex;
            state.texture_function = ZR_TFX_MODULATE;
            state.texture_alpha = 1;
            state.alpha_test = static_cast<uint8_t>(atest);
            state.alpha_ref = static_cast<uint8_t>(aref);
        }
        if (scissor) {
            state.scissor_enable = 1;
            state.scissor[0] = sx;
            state.scissor[1] = sy;
            state.scissor[2] = sw;
            state.scissor[3] = sh;
        }
        zr_frame_scene_surface_outputs(f, true);
        zr_frame_scene_lighting_number(f, lit ? light_id : 0);
        zr_frame_scene_state(f, &state);
        const float q[4] = {1.0f, 0.75f, 0.9f, 0.5f};
        Zr2dVertex v[4] = {{x0 * 16, y0 * 16, z, color, 0, 0, q[0], 255},
                           {x1 * 16, y0 * 16, z, color, 1, 0, q[1], 255},
                           {x0 * 16, y1 * 16, z, color, 0, 1, q[2], 255},
                           {x1 * 16, y1 * 16, z, color, 1, 1, q[3], 255}};
        ZrGpuSurface surf[4] = {};
        for (int i = 0; i < 4; i++) {
            surf[i].previous = {static_cast<float>(v[i].x) / 16.0f + dx, static_cast<float>(v[i].y) / 16.0f + dy, q[i]};
            surf[i].world[0] = static_cast<float>(v[i].x) / 16.0f;
            surf[i].world[1] = static_cast<float>(v[i].y) / 16.0f;
            surf[i].world[2] = static_cast<float>(z) / 1000.0f;
            surf[i].normal[0] = 0;
            surf[i].normal[1] = 0;
            surf[i].normal[2] = 32767;
            surf[i].normal[3] = ZR_GPU_NORMAL_VERTEX;
            surf[i].base_color[0] = static_cast<uint8_t>(color);
            surf[i].base_color[1] = static_cast<uint8_t>(color >> 8);
            surf[i].base_color[2] = static_cast<uint8_t>(color >> 16);
            surf[i].base_color[3] = 128;
            surf[i].id[0] = id_val;
            surf[i].id[1] = 0;
        }
        const uint32_t indices[6] = {0, 1, 2, 2, 1, 3};
        zr_frame_scene_indexed(f, v, 4, indices, 6, nullptr, surf);
        zr_frame_scene_lighting_number(f, 0);
        zr_frame_scene_surface_outputs(f, false);
    };

    /* 10 opaque scene draws with heavy back-to-front + front-to-back overdraw, coplanar ties,
     * per-pixel lighting, and scissor clipping. */
    for (int k = 0; k < 6; k++) {
        if (k == 4)
            emit_inhibit_corner();
        emit_scene_quad(20 + k * 8, 20 + k * 6, 300 - k * 8, 260 - k * 6, static_cast<uint32_t>(1000000 + k * 100000),
                        0x80000000u | static_cast<uint32_t>((30 + k * 30) | ((200 - k * 25) << 8) | ((40 + k * 20) << 16)),
                        static_cast<float>(k) - 2.0f, 1.5f - static_cast<float>(k) * 0.5f, static_cast<uint32_t>(10 + k),
                        (k & 1) != 0, false, 0, 0, 0, 0);
    }
    /* Interleaved alpha-tested cutout draw (half pixels pass, half discard) straddling Z. */
    emit_scene_quad(80, 60, 240, 220, 1450000, 0x8020E040u, 2.0f, -1.0f, 50, false, false, 0, 0, 0, 0, cutout_tex,
                    ZR_ATEST_GEQUAL, 64);
    /* Interleaved blended sprite (writes no depth; respects default_color_mask). */
    {
        ZrState s;
        zr_state_default(&s);
        s.depth_test = ZR_DEPTH_GEQUAL;
        s.depth_write = 0;
        s.blend = ZR_BLEND_NORMAL;
        s.color_mask = static_cast<uint8_t>(default_color_mask);
        zr_2d_set_state(f, &s);
        Zr2dVertex corners[2] = {{100 * 16, 100 * 16, 1350000, 0x40A040C0u, 0, 0, 1, 255},
                                 {200 * 16, 200 * 16, 1350000, 0x40A040C0u, 1, 1, 1, 255}};
        zr_2d_sprite(f, corners);
    }
    emit_inhibit_corner();
    /* Two coplanar opaque draws at IDENTICAL Z = 1600000: later draw MUST win via ZR_DEPTH_EQUAL. */
    emit_scene_quad(120, 80, 260, 200, 1600000, 0x801010E0u, -3.0f, 2.0f, 60, true, false, 0, 0, 0, 0);
    emit_scene_quad(140, 100, 280, 220, 1600000, 0x80E0D010u, 4.0f, -3.0f, 61, true, false, 0, 0, 0, 0, nullptr,
                    ZR_ATEST_ALWAYS, 0, -1, default_mask_write == ZR_MASK_SET ? ZR_MASK_CLEAR : default_mask_write);
    /* Scissored opaque scene draws (also tests scaled-resolution scissor conversion). */
    emit_scene_quad(200, 180, 460, 400, 1700000, 0x80D030A0u, 1.0f, 1.0f, 70, false, true, 240, 200, 160, 140);
    emit_scene_quad(200, 180, 460, 400, 1650000, 0x8030A0D0u, -1.0f, -1.0f, 71, false, true, 220, 220, 200, 120);
    /* Depth-only hazard draw (color_mask == 0, depth_write == 1) followed by an opaque draw:
     * must terminate the Z-Prepass prefix cleanly without corrupting pixels behind the hazard. */
    emit_scene_quad(300, 60, 380, 140, 1800000, 0x80FFFFFFu, 0.0f, 0.0f, 80, false, false, 0, 0, 0, 0, nullptr,
                    ZR_ATEST_ALWAYS, 0, 0);
    emit_scene_quad(290, 50, 390, 150, 1750000, 0x805090F0u, 0.5f, 0.5f, 81, false, false, 0, 0, 0, 0);
    if (default_mask_write != ZR_MASK_KEEP) {
        /* Read back the stencil (mask) bit by tinting pixels where mask == 1. */
        ZrState mt;
        zr_state_default(&mt);
        mt.depth_test = ZR_DEPTH_ALWAYS;
        mt.depth_write = 0;
        mt.mask_test = ZR_MASKTEST_WHERE_SET;
        mt.blend = ZR_BLEND_FIXED;
        mt.fixed_alpha = 64;
        zr_2d_set_state(f, &mt);
        Zr2dVertex corners[2] = {{16, 16, 0, 0x80FFFFFFu, 0, 0, 1, 255},
                                 {ZR_GAME_WIDTH * 16, ZR_GAME_HEIGHT * 16, 0, 0x80FFFFFFu, 1, 1, 1, 255}};
        zr_2d_sprite(f, corners);
    }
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
    desc.backend = backend == "vulkan" ? ZR_GPU_BACKEND_VULKAN : ZR_GPU_BACKEND_DEFAULT;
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

    /* ---- Automatic Z-Prepass: exact pixel and MRT match at 1x and 2x resolution ---- */
    {
        ZrImage *cutout = zr_image_create(c, 16, 16);
        std::vector<uint8_t> texels(16 * 16 * 4);
        for (int y = 0; y < 16; y++) {
            for (int x = 0; x < 16; x++) {
                uint8_t *t = &texels[static_cast<size_t>(y * 16 + x) * 4];
                const bool on = ((x / 4 + y / 4) & 1) != 0;
                t[0] = 200;
                t[1] = 220;
                t[2] = 180;
                t[3] = on ? 128 : 0;
            }
        }
        zr_image_update(cutout, texels.data());
        const struct {
            int scale;
            int color_mask;
            int mask_write;
            bool screen_clear_preamble;
            bool skip_frame_clear;
            uint32_t extra_passes;
        } cases[] = {
            {1, ZR_WRITE_ALL, ZR_MASK_KEEP, false, false, 1},
            {2, ZR_WRITE_ALL, ZR_MASK_KEEP, false, false, 1},
            {1, ZR_WRITE_RGB, ZR_MASK_KEEP, false, false, 1},
            {1, ZR_WRITE_ALL, ZR_MASK_SET, false, false, 1},
            /* Ep2/Ep3 field pass: zr_clear + fullscreen 2D clear quad (ALWAYS, RGB|A, mask=CLEAR)
             * followed by RGB-only opaque 3D draws (+2 passes: preamble split + depth-only prepass). */
            {1, ZR_WRITE_RGB, ZR_MASK_KEEP, true, false, 2},
            /* Ep3 battle pass: no zr_clear, starts directly with fullscreen 2D clear quad at cmd 0. */
            {2, ZR_WRITE_RGB, ZR_MASK_KEEP, true, true, 2},
        };
        for (const auto &tc : cases) {
            if (tc.scale == 2)
                zr_context_set_resolution(c, ZR_GAME_WIDTH * 2, ZR_GAME_HEIGHT * 2);
            else
                zr_context_set_resolution(c, 0, 0);
            draw_zprepass_scene(c, cutout, false, tc.color_mask, tc.mask_write, tc.screen_clear_preamble,
                                tc.skip_frame_clear);
            ZrGpuStats zp_stats = {};
            zr_gpu_last_stats(&zp_stats);
            const std::vector<uint8_t> zp_img = read_picture(c);
            const Motion zp_motion = read_motion(c);

            draw_zprepass_scene(c, cutout, true, tc.color_mask, tc.mask_write, tc.screen_clear_preamble,
                                tc.skip_frame_clear);
            ZrGpuStats ref_stats = {};
            zr_gpu_last_stats(&ref_stats);
            const std::vector<uint8_t> ref_img = read_picture(c);
            const Motion ref_motion = read_motion(c);

            /* Confirm the Z-Prepass actually opened its depth-only pass (and preamble split if any). */
            ZTEST_CHECK_EQ(zp_stats.passes, ref_stats.passes + tc.extra_passes);
            ZTEST_CHECK_EQ(zp_img.size(), ref_img.size());
            ZTEST_CHECK_EQ(zp_motion.lanes.size(), ref_motion.lanes.size());
            const int w = zp_motion.width, h = zp_motion.height;
            int max_diff = 0, diff_pixels = 0, motion_diffs = 0;
            for (int y = 0; y < h; y++) {
                for (int x = 0; x < w; x++) {
                    /* Ignore the 1x1 (scaled) corner where inhibit_prepass placed its hazard quad. */
                    if (x < tc.scale * 2 && y < tc.scale * 2)
                        continue;
                    const size_t p = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4;
                    int d = 0;
                    for (int ch = 0; ch < 4; ch++)
                        d = std::max(d, std::abs(static_cast<int>(zp_img[p + ch]) - static_cast<int>(ref_img[p + ch])));
                    if (d > 0) {
                        diff_pixels++;
                        max_diff = std::max(max_diff, d);
                    }
                    const size_t m_at = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 2;
                    if (zp_motion.lanes[m_at] != ref_motion.lanes[m_at] ||
                        zp_motion.lanes[m_at + 1] != ref_motion.lanes[m_at + 1])
                        motion_diffs++;
                }
            }
            ZTEST_CHECK_EQ(max_diff, 0);
            ZTEST_CHECK_EQ(diff_pixels, 0);
            ZTEST_CHECK_EQ(motion_diffs, 0);
            ZTEST_CHECK_EQ(zr_gpu_error_count(zr_context_gpu(c)), 0);
        }
        zr_context_set_resolution(c, 0, 0);
        zr_image_destroy(cutout);
    }
    zr_context_destroy(c);

    /* ---- The same frame without the outputs draws the same picture ---- */
    ztest_setenv("ZOHAR_GPU_OUTPUTS", "0");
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
