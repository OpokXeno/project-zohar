/* The pick tool (zohar/zdbg_pick.h, zr_views_pick): the hit tests of the world layers' shapes on a
 * synthetic view, the choice of the pick pass's view by blend, the world point of a pixel from a
 * projection, and the pick pass over a small synthetic frame without a window: the draw under a
 * pixel, blended draws that change nothing left out, an effect over everything told apart, the
 * tags of 2D draws, the mark following a draw, and the actions. The game target never changes.
 * The second argument chooses the backend: default, vulkan or gl. Exit 77 without a device for the
 * picture part. */
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_pick.h"
#include "zohar/zdbg_world.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zr_gpu.h"
#include "zohar/zr_views.h"
#include "ztest.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

/* ---- World shapes ---- */

/* The camera of test_zdbg_world: at the origin looking along +z, clip w = z, the near plane at
 * z = 1, a pixel the divided x and y times 100 from the centre of the 512 x 448 picture. */
bool test_view(void *, ZdbgWorldView *out) {
    std::memset(out->m, 0, sizeof(out->m));
    out->m[0] = 1;
    out->m[5] = 1;
    out->m[10] = 1;
    out->m[14] = -2;
    out->m[11] = 1;
    out->scale[0] = out->scale[1] = 100;
    out->offset[0] = 256;
    out->offset[1] = 224;
    out->width = 512;
    out->height = 448;
    return true;
}

/* Layer "floor": a big square at y = 1 from z = 2 to 10, tag 7. Layer "ring": a ring of radius
 * 0.5 on that floor at z = 5, tag 3, and a line at z = 4 from x = 1 to 2, tag 9. */
void emit_floor(void *) {
    zdbg_world_pick_tag(7);
    const float square[12] = {-4, 1, 2, 4, 1, 2, 4, 1, 10, -4, 1, 10};
    zdbg_world_convex(square, 4, 0, 0x80FFFFFFu);
}

void emit_ring(void *) {
    zdbg_world_pick_tag(3);
    const float centre[3] = {0, 1, 5};
    zdbg_world_circle(centre, 0.5f, 1, 0xFFFFFFFFu);
    zdbg_world_pick_tag(9);
    const float a[3] = {1, 0, 4}, b[3] = {2, 0, 4};
    zdbg_world_line(a, b, 0xFFFFFFFFu);
}

void describe(void *, uint64_t tag, char *out, size_t size) {
    std::snprintf(out, size, "tag %llu", static_cast<unsigned long long>(tag));
}

void world_hits() {
    zdbg_world_clear();
    zdbg_world_set_view_source(test_view, nullptr);
    ZdbgWorldLayerDesc d = {};
    d.id = "test.floor";
    d.title_key = "Floor";
    d.emit = emit_floor;
    d.describe = describe;
    zdbg_add_world_layer(&d);
    d.id = "test.ring";
    d.title_key = "Ring";
    d.emit = emit_ring;
    zdbg_add_world_layer(&d);

    ZdbgWorldHit hits[4];
    /* Every layer off: nothing. */
    ZTEST_CHECK_EQ(zdbg_world_pick(256, 244, 4, hits, 4), 0);
    zdbg_world_layer_set("all", true);

    /* The ring's centre on the floor (pixel 256, 224 + 100 / 5): the ring before the floor. */
    int n = zdbg_world_pick(256, 244, 4, hits, 4);
    ZTEST_CHECK_EQ(n, 2);
    ZTEST_CHECK(std::strcmp(hits[0].layer, "test.ring") == 0);
    ZTEST_CHECK_EQ(static_cast<int>(hits[0].tag), 3);
    ZTEST_CHECK(std::strcmp(hits[0].text, "tag 3") == 0);
    /* Its nearest line, at z = 4.5, lies within 4 pixels: the ring is nearer than the floor. */
    ZTEST_CHECK(hits[0].distance > 4.4f && hits[0].distance < 5.05f);
    ZTEST_CHECK(std::strcmp(hits[1].layer, "test.floor") == 0);
    ZTEST_CHECK_EQ(static_cast<int>(hits[1].tag), 7);

    /* The floor alone farther back, at z = 8: pixel y = 224 + 100 / 8, distance 8. */
    n = zdbg_world_pick(300, 236.5f, 4, hits, 4);
    ZTEST_CHECK_EQ(n, 1);
    ZTEST_CHECK_EQ(static_cast<int>(hits[0].tag), 7);
    ZTEST_CHECK(std::fabs(hits[0].distance - 8.0f) < 0.1f);

    /* The line at z = 4 from pixel 281 to 306 at y = 224: within 4 pixels, not at 10. */
    n = zdbg_world_pick(290, 227, 4, hits, 4);
    ZTEST_CHECK(n >= 1);
    ZTEST_CHECK_EQ(static_cast<int>(hits[0].tag), 9);
    ZTEST_CHECK(std::fabs(hits[0].distance - 4.0f) < 0.05f);
    ZTEST_CHECK_EQ(zdbg_world_pick(290, 230, 4, hits, 4), 0);

    /* Outside everything, and a layer that is off. */
    ZTEST_CHECK_EQ(zdbg_world_pick(10, 10, 4, hits, 4), 0);
    zdbg_world_layer_set("test.ring", false);
    n = zdbg_world_pick(256, 244, 4, hits, 4);
    ZTEST_CHECK_EQ(n, 1);
    ZTEST_CHECK(std::strcmp(hits[0].layer, "test.floor") == 0);
    /* A layer without describe is named by its title. */
    zdbg_world_layer_set("test.ring", true);
    d.id = "test.ring";
    d.describe = nullptr;
    zdbg_add_world_layer(&d);
    n = zdbg_world_pick(256, 244, 4, hits, 4);
    ZTEST_CHECK(n >= 1 && std::strcmp(hits[0].text, "Ring") == 0);
    zdbg_world_clear();
}

/* ---- Pure functions ---- */

void pure_functions() {
    /* The pick pass's view by blend. */
    ZTEST_CHECK_EQ(zr_views_pick_view(0, 0, 0, 0, 0, 0), ZR_GPU_VIEW_ID);
    ZTEST_CHECK_EQ(zr_views_pick_view(1, ZR_SEL_CS, ZR_SEL_CD, ZR_SEL_AS, ZR_SEL_CD, 0), ZR_GPU_VIEW_ID_ALPHA);
    ZTEST_CHECK_EQ(zr_views_pick_view(1, ZR_SEL_CS, ZR_SEL_ZERO, ZR_SEL_AS, ZR_SEL_CD, 0), ZR_GPU_VIEW_ID_COLOR_ALPHA);
    ZTEST_CHECK_EQ(zr_views_pick_view(1, ZR_SEL_CS, ZR_SEL_ZERO, ZR_SEL_FIX, ZR_SEL_CD, 64), ZR_GPU_VIEW_ID_COLOR);
    ZTEST_CHECK_EQ(zr_views_pick_view(1, ZR_SEL_CS, ZR_SEL_CD, ZR_SEL_FIX, ZR_SEL_CD, 64), ZR_GPU_VIEW_ID);
    ZTEST_CHECK_EQ(zr_views_pick_view(1, ZR_SEL_CS, ZR_SEL_CD, ZR_SEL_FIX, ZR_SEL_CD, 0), -1);

    /* The world point of a pixel: a perspective view of the game's kind (clip z = clip w - 0.02,
     * a near plane at 0.01), its depth scale and offset, and the drawing area of 4096 units. */
    ZrViewParams v = {};
    v.clip_matrix[0] = 1.0f;
    v.clip_matrix[5] = 1.0f;
    v.clip_matrix[10] = 1.0f;
    v.clip_matrix[11] = 1.0f;
    v.clip_matrix[14] = -0.02f;
    v.screen_scale[0] = 300.0f;
    v.screen_scale[1] = 300.0f;
    v.screen_scale[2] = -8388607.5f;
    v.screen_offset[0] = 2048.0f;
    v.screen_offset[1] = 2048.0f;
    v.screen_offset[2] = 8388607.5f;
    v.draw_origin[0] = 1792.0f;
    v.draw_origin[1] = 1824.0f;
    const float points[2][3] = {{0.5f, -0.25f, 3.0f}, {-2.0f, 1.0f, 20.0f}};
    for (const auto &p : points) {
        const double w = p[2], z = p[2] - 0.02;
        const double px = p[0] / w * 300.0 + 2048.0 - 1792.0, py = p[1] / w * 300.0 + 2048.0 - 1824.0;
        const uint32_t depth = static_cast<uint32_t>(std::lround(-8388607.5 * (z / w) + 8388607.5));
        float back[3], distance = 0;
        ZTEST_CHECK(zr_views_unproject(&v, static_cast<float>(px), static_cast<float>(py), depth, back, &distance));
        /* The depth is kept in 24 bits: the error grows with the distance. */
        const float tolerance = 0.002f * p[2] * p[2];
        ZTEST_CHECK(std::fabs(back[0] - p[0]) < tolerance + 1e-3f);
        ZTEST_CHECK(std::fabs(back[1] - p[1]) < tolerance + 1e-3f);
        ZTEST_CHECK(std::fabs(back[2] - p[2]) < tolerance + 1e-3f);
        ZTEST_CHECK(std::fabs(distance - p[2]) < tolerance + 1e-3f);
    }
    ZrViewParams flat = {};
    float out[3];
    ZTEST_CHECK(!zr_views_unproject(&flat, 0, 0, 100, out, nullptr));
}

/* ---- The pick pass ---- */

ZrContext *ctx;

uint32_t rgba(int r, int g, int b, int a) {
    return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) | (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(a) << 24);
}

void sprite(ZrFrame *f, int x0, int y0, int x1, int y1, uint32_t z, uint32_t color) {
    Zr2dVertex corners[2] = {{x0 * 16, y0 * 16, z, color, 0, 0, 1, 255}, {x1 * 16, y1 * 16, z, color, 1, 1, 1, 255}};
    zr_2d_sprite(f, corners);
}

/* The frame: A an opaque square (draw 0, tag 11), B a half transparent square over its corner
 * (draw 1, tag 12), C a fade over the whole picture at alpha 0 (draw 2), D a black square added
 * over A (draw 3); with effect, E a copy of the picture drawn half over everything (draw 4). */
void draw_frame(bool effect) {
    ZrFrame *f = zr_frame_begin(ctx);
    zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
    ZrState state;
    zr_state_default(&state);
    state.depth_write = 1;
    zr_2d_set_state(f, &state);
    zr_frame_set_tag(f, 11);
    sprite(f, 100, 100, 300, 300, 1000000, rgba(255, 64, 64, 128));
    zr_state_default(&state);
    state.blend = ZR_BLEND_NORMAL;
    zr_2d_set_state(f, &state);
    zr_frame_set_tag(f, 12);
    sprite(f, 200, 200, 400, 400, 2000000, rgba(0, 255, 0, 64));
    zr_frame_set_tag(f, 0);
    sprite(f, 0, 0, 512, 448, 3000000, rgba(255, 255, 255, 0));
    zr_state_default(&state);
    state.blend = ZR_BLEND_ADD;
    zr_2d_set_state(f, &state);
    sprite(f, 120, 120, 180, 180, 3000000, rgba(0, 0, 0, 128));
    if (effect) {
        zr_target_capture(f, 0);
        zr_state_default(&state);
        state.blend = ZR_BLEND_FIXED;
        state.fixed_alpha = 64;
        state.texture.kind = ZR_TEXTURE_CAPTURE;
        state.texture.slot = 0;
        zr_2d_set_state(f, &state);
        sprite(f, 0, 0, 512, 448, 3000000, rgba(128, 128, 128, 128));
    }
    zr_frame_submit(f);
}

void pick_pass() {
    ZrViewPick p;
    /* Nothing kept yet. */
    ZTEST_CHECK_EQ(zr_views_pick(ctx, 150, 150, &p), Z_ERROR_UNSUPPORTED);
    zr_views_keep_frames(ctx, 4);
    draw_frame(false);
    std::vector<uint8_t> game(static_cast<size_t>(ZR_GAME_WIDTH) * ZR_GAME_HEIGHT * 4);
    ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, game.data()), Z_OK);

    ZTEST_CHECK_EQ(zr_views_pick(ctx, 150, 250, &p), Z_OK);
    ZTEST_CHECK_EQ(p.draw, 0); /* A: the fade at alpha 0 above it does not count */
    ZTEST_CHECK_EQ(p.over, -1);
    ZTEST_CHECK(!p.has_depth); /* no 3D scene */
    ZTEST_CHECK_EQ(zr_views_pick(ctx, 250, 250, &p), Z_OK);
    ZTEST_CHECK_EQ(p.draw, 1); /* B over A */
    ZTEST_CHECK_EQ(zr_views_pick(ctx, 350, 350, &p), Z_OK);
    ZTEST_CHECK_EQ(p.draw, 1);
    ZTEST_CHECK_EQ(zr_views_pick(ctx, 150, 150, &p), Z_OK);
    ZTEST_CHECK_EQ(p.draw, 0); /* black added changes nothing */
    ZTEST_CHECK_EQ(zr_views_pick(ctx, 20, 20, &p), Z_OK);
    ZTEST_CHECK_EQ(p.draw, -1); /* only the clear */
    ZTEST_CHECK_EQ(zr_views_pick(ctx, 600, 20, &p), Z_ERROR_RANGE);

    ZrViewDrawInfo info;
    ZTEST_CHECK_EQ(zr_views_draw_info(ctx, 0, &info), Z_OK);
    ZTEST_CHECK_EQ(static_cast<int>(info.tag), 11);
    ZTEST_CHECK_EQ(zr_views_draw_info(ctx, 1, &info), Z_OK);
    ZTEST_CHECK_EQ(static_cast<int>(info.tag), 12);

    /* The mark: B, then the same draw in the next frame. */
    zr_views_set_highlight(ctx, 1);
    ZTEST_CHECK_EQ(zr_views_highlighted(ctx), 1);

    /* An effect over everything is told apart from the draw under it. */
    draw_frame(true);
    ZTEST_CHECK_EQ(zr_views_highlighted(ctx), 1);
    ZTEST_CHECK_EQ(zr_views_pick(ctx, 250, 250, &p), Z_OK);
    ZTEST_CHECK_EQ(p.draw, 1);
    ZTEST_CHECK_EQ(p.over, 4);
    ZTEST_CHECK_EQ(zr_views_draw_info(ctx, 4, &info), Z_OK);
    ZTEST_CHECK_EQ(info.kind, ZR_DRAW_KIND_EFFECT);
    ZTEST_CHECK_EQ(zr_views_pick(ctx, 20, 20, &p), Z_OK);
    ZTEST_CHECK_EQ(p.draw, 4); /* nothing but the effect */
    ZTEST_CHECK_EQ(p.over, -1);
    zr_views_set_highlight(ctx, -1);
    ZTEST_CHECK_EQ(zr_views_highlighted(ctx), -1);

    /* Picking drew nothing into the game target: the frame without the effect again. */
    draw_frame(false);
    std::vector<uint8_t> after(game.size());
    ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, after.data()), Z_OK);
    ZTEST_CHECK_EQ(zr_views_pick(ctx, 250, 250, &p), Z_OK);
    ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, after.data()), Z_OK);
    ZTEST_CHECK(after == game);
}

/* The tool and its actions: a pick request runs once frames are kept, and the result. */
void tool() {
    zdbg_pick_register(ctx);
    char error[256];
    auto run = [&](const char *line) {
        int r = zdbg_action_submit(line, ZDBG_FROM_COMMAND_LINE, error, sizeof(error));
        zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
        return r;
    };
    ZTEST_CHECK(!zdbg_pick_tags_on());
    ZTEST_CHECK_EQ(run("pick.at x=250 y=250"), Z_OK);
    ZTEST_CHECK(zdbg_pick_tags_on());
    /* The frames after the request carry the tags; the pick runs on the turn after them. */
    for (int i = 0; i < 4; i++) {
        draw_frame(false);
        zdbg_pick_turn();
    }
    ZdbgPickResult r;
    ZTEST_CHECK(zdbg_pick_result(&r));
    ZTEST_CHECK_EQ(r.status, Z_OK);
    ZTEST_CHECK(r.has_draw);
    ZTEST_CHECK_EQ(r.draw, 1);
    ZTEST_CHECK_EQ(static_cast<int>(r.info.tag), 12);
    float point[3];
    ZTEST_CHECK(!zdbg_pick_world_point(point)); /* no 3D scene in this frame */
    ZTEST_CHECK_EQ(zr_views_highlighted(ctx), 1);
    ZTEST_CHECK_EQ(run("pick.arm on=1"), Z_OK);
    ZTEST_CHECK(zdbg_pick_armed());
    ZTEST_CHECK_EQ(run("pick.arm on=0"), Z_OK);
    ZTEST_CHECK_EQ(run("pick.clear"), Z_OK);
    ZTEST_CHECK(!zdbg_pick_result(&r));
    ZTEST_CHECK_EQ(zr_views_highlighted(ctx), -1);
    /* Outside the picture: refused when the request runs. */
    run("pick.at x=900 y=10");
    ZTEST_CHECK(!zdbg_pick_result(&r));
    for (int i = 0; i < 4; i++)
        zdbg_pick_turn();
    ZTEST_CHECK(!zdbg_pick_tags_on());
    zdbg_content_clear();
}

} // namespace

int main(int argc, char **argv) {
    zlog_add_console_sink();
    world_hits();
    pure_functions();
    std::string backend = argc > 2 ? argv[2] : "default";
    ZrContextDesc desc = {};
    desc.backend = backend == "gl"       ? ZR_GPU_BACKEND_GL
                   : backend == "vulkan" ? ZR_GPU_BACKEND_VULKAN
                                         : ZR_GPU_BACKEND_DEFAULT;
    desc.window_width = 1280;
    desc.window_height = 720;
    ctx = zr_context_create(&desc);
    if (!ctx) {
        std::printf("no device for backend '%s': the picture part is skipped\n", backend.c_str());
        if (ztest_failures > 0)
            ZTEST_END();
        return 77;
    }
    pick_pass();
    tool();
    zr_context_destroy(ctx);
    ZTEST_END();
}
