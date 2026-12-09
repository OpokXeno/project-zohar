/* The debug views of the picture (zohar/zr_views.h) and their panel's actions
 * (zohar/zdbg_render_views.h): the line topology builder, the depth mapping, and a tiny known
 * picture drawn in each view and read back pixel by pixel, without a window. The views are drawn
 * again from the kept frame when their settings change while no frame comes, as in a paused
 * game, and the game target never changes. The second run takes the path of a device without
 * triangles drawn as lines. The backend comes from the second argument: default or vulkan. */
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_render_views.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zr_views.h"
#include "ztest.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static ZrContext *ctx;
static std::vector<uint8_t> pixels(ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4);

static uint32_t rgba(int r, int g, int b, int a) {
    return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) | (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(a) << 24);
}

static const uint8_t *at(int x, int y) {
    return &pixels[static_cast<size_t>(y * ZR_GAME_WIDTH + x) * 4];
}

static bool near(int x, int y, int r, int g, int b, int tolerance = 3) {
    const uint8_t *p = at(x, y);
    bool ok = std::abs(p[0] - r) <= tolerance && std::abs(p[1] - g) <= tolerance && std::abs(p[2] - b) <= tolerance;
    if (!ok)
        std::fprintf(stderr, "  pixel (%d,%d) is %d %d %d, expected %d %d %d\n", x, y, p[0], p[1], p[2], r, g, b);
    return ok;
}

static bool black(int x, int y) {
    return near(x, y, 0, 0, 0, 0);
}

/* Any pixel of the 3 x 3 around (x, y) that is not black. */
static bool lit_around(int x, int y) {
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            const uint8_t *p = at(x + dx, y + dy);
            if (p[0] || p[1] || p[2])
                return true;
        }
    return false;
}

static void read_view() {
    ZTEST_CHECK_EQ(zr_target_read_from(ctx, ZR_SOURCE_VIEW, 0, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels.data()),
                   Z_OK);
}

static void view(int mode, uint32_t hide = 0, int step = 0) {
    ZrViewSettings st;
    zr_views_get(ctx, &st);
    st.mode = mode;
    st.hide = hide;
    st.step = step;
    zr_views_set(ctx, &st);
    read_view();
}

static void sprite(ZrFrame *f, int x0, int y0, int x1, int y1, uint32_t z, uint32_t color) {
    Zr2dVertex corners[2] = {{x0 * 16, y0 * 16, z, color, 0, 0, 1, 255}, {x1 * 16, y1 * 16, z, color, 1, 1, 1, 255}};
    zr_2d_sprite(f, corners);
}

/* The known picture: on black, A an opaque textured square (a blue image under a reddish
 * vertex color) at depth 1000000, then B a half transparent green square over its corner,
 * nearer, at depth 2000000. */
static void draw_picture(ZrImage *image) {
    ZrFrame *f = zr_frame_begin(ctx);
    zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
    ZrState state;
    zr_state_default(&state);
    state.depth_write = 1;
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.image = image;
    state.texture_alpha = 0;
    zr_2d_set_state(f, &state);
    sprite(f, 100, 100, 300, 300, 1000000, rgba(255, 64, 64, 128));
    zr_state_default(&state);
    state.depth_write = 1;
    state.blend = ZR_BLEND_NORMAL;
    zr_2d_set_state(f, &state);
    sprite(f, 200, 200, 400, 400, 2000000, rgba(0, 255, 0, 64));
    zr_frame_submit(f);
}

static void pure_functions() {
    /* The edges of two triangles. */
    const uint32_t triangles[6] = {0, 1, 2, 2, 1, 3};
    uint32_t lines[12];
    ZTEST_CHECK_EQ(zr_views_line_indices(triangles, 6, lines), 12);
    const uint32_t expected[12] = {0, 1, 1, 2, 2, 0, 2, 1, 1, 3, 3, 2};
    ZTEST_CHECK(std::memcmp(lines, expected, sizeof(lines)) == 0);
    ZTEST_CHECK_EQ(zr_views_line_indices(triangles, 2, lines), 0);
    ZTEST_CHECK_EQ(zr_views_line_indices(triangles, 5, lines), 6);

    /* A perspective projection of the game's kind: clip z = clip w - 0.02 (a near plane at 0.01),
     * the depth scale and offset of its camera. */
    float m[16] = {};
    m[0] = 1.0f;
    m[5] = 1.0f;
    m[6] = -0.369624f;
    m[10] = -0.929182f;
    m[14] = -0.0199334f;
    m[7] = -0.369624f;
    m[11] = -0.929182f;
    m[15] = 6.6638e-05f;
    const float scale = -8388607.5f, offset = 8388607.5f;
    ZrViewDepthMapping map;
    ZTEST_CHECK(zr_views_depth_mapping(m, scale, offset, &map));
    ZTEST_CHECK(map.linear);
    ZTEST_CHECK(map.raw_near > map.raw_far);
    /* A point at distance w is stored as D = scale * (z / w) + offset; the mapping gives w back. */
    for (float w : {0.5f, 10.0f, 300.0f}) {
        const double z = w + (m[14] - m[15]);
        const double depth = scale * (z / w) + offset;
        const float back = zr_views_depth_distance(&map, static_cast<float>(depth));
        ZTEST_CHECK(std::fabs(back - w) < w * 0.01f);
    }
    /* An orthographic projection has no distance, and a view without depth scale no mapping. */
    float ortho[16] = {};
    ortho[0] = ortho[5] = 1.0f;
    ortho[10] = 0.01f;
    ortho[15] = 1.0f;
    ZTEST_CHECK(zr_views_depth_mapping(ortho, scale, offset, &map));
    ZTEST_CHECK(!map.linear);
    ZTEST_CHECK(!zr_views_depth_mapping(ortho, 0.0f, offset, &map));

    /* The picture's extent: percentiles of the drawn pixels, the cleared ones left out. */
    std::vector<uint8_t> packed(1000 * 4, 0);
    for (int i = 0; i < 900; i++) {
        const uint32_t depth = 1000 + static_cast<uint32_t>(i) * 10;
        packed[static_cast<size_t>(i) * 4] = static_cast<uint8_t>(depth >> 16);
        packed[static_cast<size_t>(i) * 4 + 1] = static_cast<uint8_t>(depth >> 8);
        packed[static_cast<size_t>(i) * 4 + 2] = static_cast<uint8_t>(depth);
    }
    uint32_t nearest = 0, farthest = 0;
    ZTEST_CHECK(zr_views_depth_extent(packed.data(), 1000, &nearest, &farthest));
    ZTEST_CHECK(farthest >= 1000 && farthest <= 1100);
    ZTEST_CHECK(nearest >= 9900 && nearest <= 9990);
    std::vector<uint8_t> empty(16, 0);
    ZTEST_CHECK(!zr_views_depth_extent(empty.data(), 4, &nearest, &farthest));

    /* The ramp: the nearest white, the farthest black, halfway grey in even distances. */
    ZrViewDepthMapping linear;
    zr_views_depth_mapping(m, scale, offset, &linear);
    const uint32_t d_near = static_cast<uint32_t>(scale * ((1.0 + (m[14] - m[15]) / 2.0)) + offset);
    const uint32_t d_far = static_cast<uint32_t>(scale * ((1.0 + (m[14] - m[15]) / 20.0)) + offset);
    float white, black_value;
    zr_views_depth_ramp(&linear, ZR_VIEW_DEPTH_LINEAR, 1.0f, d_near, d_far, &white, &black_value);
    ZTEST_CHECK(std::fabs(white - 2.0f) < 0.05f && std::fabs(black_value - 20.0f) < 0.3f);
    ZTEST_CHECK(std::fabs(zr_views_depth_grey(&linear, ZR_VIEW_DEPTH_LINEAR, white, black_value, d_near) - 1.0f) < 0.02f);
    ZTEST_CHECK(std::fabs(zr_views_depth_grey(&linear, ZR_VIEW_DEPTH_LINEAR, white, black_value, d_far)) < 0.02f);
    const uint32_t d_mid = static_cast<uint32_t>(scale * ((1.0 + (m[14] - m[15]) / 11.0)) + offset);
    ZTEST_CHECK(std::fabs(zr_views_depth_grey(&linear, ZR_VIEW_DEPTH_LINEAR, white, black_value, d_mid) - 0.5f) < 0.03f);
    ZTEST_CHECK_EQ(static_cast<int>(zr_views_depth_grey(&linear, ZR_VIEW_DEPTH_LINEAR, white, black_value, 0)), -1);
    /* The raw ramp ends at the stored depth of the same far end, so the middle distance is
     * darker than halfway: stored depth crowds far things together. */
    zr_views_depth_ramp(&linear, ZR_VIEW_DEPTH_RAW, 1.0f, d_near, d_far, &white, &black_value);
    ZTEST_CHECK(std::fabs(white - static_cast<float>(d_near)) < 1.0f);
    ZTEST_CHECK(std::fabs(black_value - static_cast<float>(d_far)) < 2.0f);
    ZTEST_CHECK(zr_views_depth_grey(&linear, ZR_VIEW_DEPTH_RAW, white, black_value, d_mid) < 0.3f);

    /* Settings: the default is the normal picture, any change is a view. */
    ZrViewSettings st;
    zr_views_default(&st);
    ZTEST_CHECK(!zr_views_settings_on(&st));
    st.step = 3;
    ZTEST_CHECK(zr_views_settings_on(&st));
    zr_views_default(&st);
    st.hide = ZR_VIEW_HIDE_FOG;
    ZTEST_CHECK(zr_views_settings_on(&st));
    ZTEST_CHECK(zr_view_class_color(ZR_VIEW_CLASS_ADD) != zr_view_class_color(ZR_VIEW_CLASS_BLEND));
}

/* The known picture in every view. */
static void views(bool polygon_lines) {
    ZrImage *image = zr_image_create(ctx, 4, 4);
    std::vector<uint8_t> blue(4 * 4 * 4);
    for (size_t i = 0; i < blue.size(); i += 4) {
        blue[i + 2] = 255;
        blue[i + 3] = 128;
    }
    zr_image_update(image, blue.data());
    ZrGpuDevice *gpu = zr_context_gpu(ctx);
    ZTEST_CHECK_EQ(zr_gpu_polygon_lines(gpu), polygon_lines);

    /* The frame is kept for the views, then drawn once: every view below comes from it. */
    zr_views_keep_frames(ctx, 1);
    draw_picture(image);
    std::vector<uint8_t> game(pixels.size());
    ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, game.data()), Z_OK);
    pixels = game;
    /* The game picture: A blue under the reddish color, B green half over A and over black. */
    ZTEST_CHECK(near(150, 150, 0, 0, 127));
    ZTEST_CHECK(near(250, 250, 0, 127, 63, 4));
    ZTEST_CHECK(near(350, 350, 0, 127, 0, 4));

    ZrViewStatus status;
    zr_views_status(ctx, &status);
    ZTEST_CHECK(status.frame_kept);
    ZTEST_CHECK_EQ(status.draws, 2);
    ZTEST_CHECK_EQ(status.draws_by_kind[ZR_DRAW_KIND_2D], 2);
    ZrViewDrawInfo info;
    ZTEST_CHECK_EQ(zr_views_draw_info(ctx, 0, &info), Z_OK);
    ZTEST_CHECK_EQ(info.kind, ZR_DRAW_KIND_2D);
    ZTEST_CHECK_EQ(info.texture_kind, ZR_TEXTURE_IMAGE);
    ZTEST_CHECK_EQ(info.texture_width, 4);
    ZTEST_CHECK_EQ(info.count, 6);
    ZTEST_CHECK_EQ(info.view_class, ZR_VIEW_CLASS_OPAQUE);
    ZTEST_CHECK_EQ(zr_views_draw_info(ctx, 1, &info), Z_OK);
    ZTEST_CHECK_EQ(info.view_class, ZR_VIEW_CLASS_BLEND);
    ZTEST_CHECK_EQ(zr_views_draw_info(ctx, 2, &info), Z_ERROR_RANGE);

    /* Normal: the game picture itself. */
    view(ZR_VIEW_NORMAL);
    ZTEST_CHECK(pixels == game);

    /* Wireframe: the insides are black, the edges lit (the sprite's two triangles share the
     * diagonal from its top right to its bottom left corner). */
    view(ZR_VIEW_WIREFRAME);
    ZTEST_CHECK(black(130, 130));
    ZTEST_CHECK(black(10, 10));
    ZTEST_CHECK(lit_around(150, 100));
    ZTEST_CHECK(lit_around(100, 150));
    ZTEST_CHECK(lit_around(200, 200));
    ZTEST_CHECK(lit_around(390, 400));

    /* Wireframe over the picture: the picture inside, an edge lit in the 2D color. */
    view(ZR_VIEW_WIREFRAME_OVER);
    ZTEST_CHECK(near(130, 130, 0, 0, 127));

    /* Depth: B nearer is white, A farther black, nothing drawn dark blue. */
    view(ZR_VIEW_DEPTH);
    ZTEST_CHECK(near(350, 350, 255, 255, 255, 3));
    ZTEST_CHECK(near(150, 150, 0, 0, 0, 3));
    ZTEST_CHECK(near(10, 10, 0, 0, 46, 2));

    /* No textures: the vertex color. Textures only: the image. */
    view(ZR_VIEW_NO_TEXTURES);
    ZTEST_CHECK(near(150, 150, 255, 64, 64));
    view(ZR_VIEW_TEXTURES_ONLY);
    ZTEST_CHECK(near(150, 150, 0, 0, 255));

    /* Overdraw: one draw blue, two draws further up the ramp, none black. */
    view(ZR_VIEW_OVERDRAW);
    ZTEST_CHECK(near(150, 150, 25, 38, 178, 4));
    ZTEST_CHECK(near(250, 250, 7, 138, 215, 6));
    ZTEST_CHECK(black(10, 10));

    /* States: A opaque grey, B's blend blue over it. */
    view(ZR_VIEW_STATES);
    {
        const uint8_t *p = at(150, 150);
        ZTEST_CHECK(p[0] == p[1] && p[1] == p[2] && p[0] > 20);
        const uint8_t *q = at(350, 350);
        ZTEST_CHECK(q[2] > q[0] && q[2] > q[1]);
    }

    /* Only the first draw: B is not there, A is marked. */
    view(ZR_VIEW_NORMAL, 0, 1);
    ZTEST_CHECK(black(350, 350));
    {
        const uint8_t *p = at(150, 150);
        ZTEST_CHECK(p[0] > 100 && p[2] > 100 && p[1] < 60);
    }
    view(ZR_VIEW_NORMAL, 0, 2);
    ZTEST_CHECK(at(350, 350)[0] > 0);

    /* Leaving the 2D interface out leaves nothing of this picture. Effects are other draws. */
    view(ZR_VIEW_NORMAL, ZR_VIEW_HIDE_2D);
    ZTEST_CHECK(black(150, 150));
    ZTEST_CHECK(black(350, 350));
    view(ZR_VIEW_NORMAL, ZR_VIEW_HIDE_EFFECTS);
    ZTEST_CHECK(near(150, 150, 0, 0, 127));

    /* Back to normal: the view shows the game target again, which no view changed. */
    view(ZR_VIEW_NORMAL);
    ZTEST_CHECK(pixels == game);
    std::vector<uint8_t> after(pixels.size());
    ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, after.data()), Z_OK);
    ZTEST_CHECK(after == game);

    /* A frame executed with every view off and no lease keeps nothing. */
    ZrFrame *f = zr_frame_begin(ctx);
    zr_frame_submit(f);
    zr_views_status(ctx, &status);
    ZTEST_CHECK(!status.frame_kept);
    zr_image_destroy(image);
    f = zr_frame_begin(ctx);
    zr_frame_submit(f);
}

/* The panel's actions change the settings. */
static void actions() {
    zdbg_render_views_register(ctx);
    char error[256];
    auto run = [&](const char *line) {
        int r = zdbg_action_submit(line, ZDBG_FROM_COMMAND_LINE, error, sizeof(error));
        zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
        return r;
    };
    ZrViewSettings st;
    ZTEST_CHECK_EQ(run("render.view name=depth"), Z_OK);
    zr_views_get(ctx, &st);
    ZTEST_CHECK_EQ(st.mode, ZR_VIEW_DEPTH);
    ZTEST_CHECK_EQ(run("render.option name=hide_2d on=1"), Z_OK);
    ZTEST_CHECK_EQ(run("render.option name=hide_family_6 on=1"), Z_OK);
    zr_views_get(ctx, &st);
    ZTEST_CHECK_EQ(st.hide, ZR_VIEW_HIDE_2D | (1u << (ZR_VIEW_HIDE_FAMILY_SHIFT + 6)));
    ZTEST_CHECK_EQ(run("render.option name=hide_2d on=0"), Z_OK);
    ZTEST_CHECK_EQ(run("render.option name=depth_linear on=0"), Z_OK);
    ZTEST_CHECK_EQ(run("render.step n=7"), Z_OK);
    ZTEST_CHECK_EQ(run("render.depth_range percent=20"), Z_OK);
    ZTEST_CHECK_EQ(run("render.heat max=16"), Z_OK);
    zr_views_get(ctx, &st);
    ZTEST_CHECK_EQ(st.hide, 1u << (ZR_VIEW_HIDE_FAMILY_SHIFT + 6));
    ZTEST_CHECK_EQ(st.depth_mapping, ZR_VIEW_DEPTH_RAW);
    ZTEST_CHECK_EQ(st.step, 7);
    ZTEST_CHECK(std::fabs(st.depth_range - 0.2f) < 1e-6f);
    ZTEST_CHECK_EQ(st.heat_max, 16);
    /* An unknown name is refused when the request runs, and nothing changes. */
    run("render.view name=nothing_like_this");
    zr_views_get(ctx, &st);
    ZTEST_CHECK_EQ(st.mode, ZR_VIEW_DEPTH);
    ZTEST_CHECK_EQ(run("render.view name=normal"), Z_OK);
    ZTEST_CHECK_EQ(run("render.step n=0"), Z_OK);
    ZTEST_CHECK_EQ(run("render.option name=hide_family_6 on=0"), Z_OK);
    zr_views_get(ctx, &st);
    ZTEST_CHECK(!zr_views_settings_on(&st));
    zdbg_content_clear();
}

/* Layer marks: every draw carries the layer current when it was recorded, marks nest, a draw does
 * not continue one of another layer, and the picture is the one drawn without marks. */
static void draw_layers(bool marks) {
    ZrFrame *f = zr_frame_begin(ctx);
    zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
    ZrState state;
    zr_state_default(&state);
    state.depth_write = 1;
    state.blend = ZR_BLEND_NORMAL;
    zr_2d_set_state(f, &state);
    ZTEST_CHECK_EQ(zr_frame_layer(f), ZR_LAYER_SCENE);
    sprite(f, 10, 10, 60, 60, 1000, rgba(255, 0, 0, 128));
    sprite(f, 70, 10, 120, 60, 1000, rgba(255, 0, 0, 128));
    if (marks)
        zr_frame_layer_begin(f, ZR_LAYER_INTERFACE);
    sprite(f, 30, 30, 90, 90, 2000, rgba(0, 255, 0, 128));
    if (marks)
        zr_frame_layer_begin(f, ZR_LAYER_POST);
    ZTEST_CHECK_EQ(zr_frame_layer(f), marks ? ZR_LAYER_POST : ZR_LAYER_SCENE);
    sprite(f, 0, 0, 512, 448, 3000, rgba(0, 0, 255, 32));
    if (marks)
        zr_frame_layer_end(f);
    ZTEST_CHECK_EQ(zr_frame_layer(f), marks ? ZR_LAYER_INTERFACE : ZR_LAYER_SCENE);
    sprite(f, 50, 50, 100, 100, 4000, rgba(255, 255, 0, 128));
    if (marks) {
        zr_frame_layer_end(f);
        zr_frame_layer_end(f); /* without a begin: ignored */
    }
    sprite(f, 200, 200, 300, 300, 5000, rgba(255, 0, 255, 128));
    zr_frame_submit(f);
}

static void layers() {
    zr_views_keep_frames(ctx, 1);
    draw_layers(false);
    std::vector<uint8_t> plain(pixels.size());
    ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, plain.data()), Z_OK);
    ZrViewStatus status;
    zr_views_status(ctx, &status);
    ZTEST_CHECK_EQ(status.draws, 1); /* one state, contiguous vertices: one draw */
    zr_views_keep_frames(ctx, 1);
    draw_layers(true);
    std::vector<uint8_t> marked(pixels.size());
    ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, marked.data()), Z_OK);
    ZTEST_CHECK(marked == plain);
    zr_views_status(ctx, &status);
    ZTEST_CHECK_EQ(status.draws, 5);
    const int expected[5] = {ZR_LAYER_SCENE, ZR_LAYER_INTERFACE, ZR_LAYER_POST, ZR_LAYER_INTERFACE, ZR_LAYER_SCENE};
    for (int i = 0; i < 5; i++) {
        ZrViewDrawInfo info;
        ZTEST_CHECK_EQ(zr_views_draw_info(ctx, i, &info), Z_OK);
        ZTEST_CHECK_EQ(info.layer, expected[i]);
        ZTEST_CHECK_EQ(info.count, i == 0 ? 12u : 6u);
    }
    /* Marks beyond the places kept count for their ends, a null frame is accepted. */
    ZrFrame *f = zr_frame_begin(ctx);
    for (int i = 0; i < 10; i++)
        zr_frame_layer_begin(f, ZR_LAYER_INTERFACE);
    for (int i = 0; i < 9; i++)
        zr_frame_layer_end(f);
    ZTEST_CHECK_EQ(zr_frame_layer(f), ZR_LAYER_INTERFACE);
    zr_frame_layer_end(f);
    ZTEST_CHECK_EQ(zr_frame_layer(f), ZR_LAYER_SCENE);
    zr_frame_layer_begin(nullptr, ZR_LAYER_POST);
    zr_frame_layer_end(nullptr);
    ZTEST_CHECK_EQ(zr_frame_layer(nullptr), ZR_LAYER_SCENE);
    zr_frame_submit(f);
}

/* A draw that reads a capture of the view's own picture carries that picture in the views that
 * recolor draws, and a stretch marked as a page of an effect is left out: the draws that read the
 * page's capture read the frame's. */
static void captures_and_pages() {
    /* A red square, copied back over the whole picture from a capture. */
    zr_views_keep_frames(ctx, 1);
    ZrFrame *f = zr_frame_begin(ctx);
    zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
    ZrState state;
    zr_state_default(&state);
    state.depth_write = 1;
    zr_2d_set_state(f, &state);
    sprite(f, 100, 100, 300, 300, 1000, rgba(255, 0, 0, 128));
    zr_target_capture(f, 2);
    zr_fx_draw_capture(f, 2, nullptr, nullptr, 0x80808080u);
    zr_frame_submit(f);
    view(ZR_VIEW_STATES);
    const uint8_t *p = at(200, 200);
    ZTEST_CHECK(p[0] == p[1] && p[1] == p[2] && p[0] > 40); /* the opaque square's grey */
    ZTEST_CHECK(black(10, 10));
    view(ZR_VIEW_NORMAL);

    /* A page drawn in place into slot 3 (white with a green square) while the target keeps the frame,
     * then the page copied over everything. */
    zr_views_keep_frames(ctx, 1);
    f = zr_frame_begin(ctx);
    zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
    zr_2d_set_state(f, &state);
    sprite(f, 100, 100, 300, 300, 1000, rgba(255, 0, 0, 128));
    zr_target_page_begin(f, 3);
    sprite(f, 0, 0, 512, 448, 2000, rgba(255, 255, 255, 128));
    sprite(f, 50, 50, 150, 150, 3000, rgba(0, 255, 0, 128));
    zr_target_capture(f, 3); /* the page's own slot: nothing to copy */
    zr_target_page_end(f);
    zr_target_page_end(f); /* without a begin: ignored */
    zr_fx_draw_capture(f, 3, nullptr, nullptr, 0x80808080u);
    zr_frame_submit(f);
    std::vector<uint8_t> game(pixels.size());
    ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, game.data()), Z_OK);
    view(ZR_VIEW_NORMAL);
    ZTEST_CHECK(pixels == game);
    ZTEST_CHECK(near(100, 100, 0, 255, 0));
    /* Without the page's draws, the copy reads the page as the frame made it, not one tinted by the
     * states view: the green square stays green. */
    view(ZR_VIEW_STATES);
    ZTEST_CHECK(near(100, 100, 0, 255, 0));
    ZTEST_CHECK(near(400, 400, 255, 255, 255));
    view(ZR_VIEW_NORMAL);
}

/* The glow of the render services (video.glow, zr_frame_glow): the views show the frame with it, as
 * the game target holds it, and leave it out with the effects. */
static void glow_in_views() {
    ZrPictureOptions options = {};
    options.glow = 1;
    options.glow_light = 0.0f;
    options.glow_bloom = 1.0f;
    options.picture_rate = 60;
    zr_context_set_picture_options(ctx, &options);
    zr_views_keep_frames(ctx, 1);
    ZrFrame *f = zr_frame_begin(ctx);
    zr_clear(f, 1, 1, rgba(0, 0, 0, 0));
    ZrState state;
    zr_state_default(&state);
    zr_2d_set_state(f, &state);
    sprite(f, 100, 100, 140, 140, 1000, rgba(40, 40, 255, 128));
    zr_target_page_begin(f, 3);
    zr_clear(f, 1, 0, rgba(0, 0, 0, 0));
    sprite(f, 300, 200, 316, 216, 1000, rgba(255, 255, 255, 128));
    zr_target_page_end(f);
    const bool drawn = zr_frame_glow(f, 3);
    zr_frame_submit(f);
    ZTEST_CHECK(drawn);
    std::vector<uint8_t> game(pixels.size());
    ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, game.data()), Z_OK);
    /* The game target has the bloom around the glowing square, which the frame drew nowhere else. */
    const uint8_t *halo = &game[static_cast<size_t>(208 * ZR_GAME_WIDTH + 322) * 4];
    ZTEST_CHECK(halo[0] > 0 && halo[1] > 0 && halo[2] > 0);
    /* A draw limit past the frame's draws: the view draws the whole frame again. The game target
     * is RGBA16F while the view replays into RGBA8, so continuous bloom values can differ by 1 LSB. */
    view(ZR_VIEW_NORMAL, 0, 1000);
    ZTEST_CHECK_EQ(pixels.size(), game.size());
    int max_diff = 0;
    for (size_t i = 0; i < pixels.size(); i++)
        max_diff = std::max(max_diff, std::abs(static_cast<int>(pixels[i]) - static_cast<int>(game[i])));
    ZTEST_CHECK(max_diff <= 1);
    ZTEST_CHECK(near(120, 120, 40, 40, 255));
    view(ZR_VIEW_NORMAL, ZR_VIEW_HIDE_EFFECTS);
    ZTEST_CHECK(black(322, 208));
    ZTEST_CHECK(near(120, 120, 40, 40, 255));
    view(ZR_VIEW_NORMAL);
    options.glow = 0;
    zr_context_set_picture_options(ctx, &options);
}

static bool run_backend(const std::string &backend) {
    ZrContextDesc desc = {};
    desc.backend = backend == "vulkan" ? ZR_GPU_BACKEND_VULKAN : ZR_GPU_BACKEND_DEFAULT;
    desc.window_width = 1280;
    desc.window_height = 720;
    ctx = zr_context_create(&desc);
    if (!ctx)
        return false;
    ZrGpuInfo info;
    zr_gpu_get_info(zr_context_gpu(ctx), &info);
    std::printf("device: %s (%s), triangles as lines: %s\n", info.adapter, info.backend,
                zr_gpu_polygon_lines(zr_context_gpu(ctx)) ? "yes" : "no");
    views(zr_gpu_polygon_lines(zr_context_gpu(ctx)));
    actions();
    layers();
    captures_and_pages();
    glow_in_views();
    zr_context_destroy(ctx);
    return true;
}

int main(int argc, char **argv) {
    zlog_add_console_sink();
    pure_functions();
    std::string backend = argc > 2 ? argv[2] : "default";
    if (!run_backend(backend)) {
        std::printf("no device for backend '%s', skipped\n", backend.c_str());
        return 77;
    }
    /* The edges from the triangles' corners, as on a device without the feature. */
    ztest_setenv("ZOHAR_GPU_POLYGON_LINES", "0");
    ZTEST_CHECK(run_backend(backend));
    ZTEST_END();
}
