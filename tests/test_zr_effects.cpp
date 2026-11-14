/* World effects through the frame services (zohar/zr_effects.h): the draws a quad and a strip
 * leave in the frame with the rules of dropping (whole quad, triangles and segments whose points
 * are not all inside), their kind, layer and tag as 2D draws of the frame's state, the state left
 * as it was by a primitive that draws nothing, the positions of the frame before kept in the
 * frame's motion stream with the camera of the same id from the frame before, and none across a
 * cut or a frame without that camera. The backend comes from the second argument. */
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zr_effects.h"
#include "zohar/zr_views.h"
#include "zohar/zrt.h"
#include "render/services/zr_effects_internal.h"
#include "ztest.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

/* A view looking down -z from (x, 0, 0): a frustum with near 1 and far 100, the screen of the
 * game's picture, and the camera id and cut given. */
ZrViewParams make_view(float x, uint32_t id, uint32_t cut) {
    ZrViewParams v = {};
    const float n = 1.0f, f = 100.0f;
    float m[16] = {};
    m[0] = 1.0f;
    m[5] = 1.0f;
    m[10] = -(f + n) / (f - n);
    m[11] = -1.0f;
    m[14] = -2.0f * f * n / (f - n);
    /* The translation of the view by -x comes first. */
    m[12] = -x * m[0];
    std::memcpy(v.clip_matrix, m, sizeof(m));
    v.screen_scale[0] = 256.0f;
    v.screen_scale[1] = -224.0f;
    v.screen_scale[2] = -8388607.5f;
    v.screen_offset[0] = 2048.0f;
    v.screen_offset[1] = 2048.0f;
    v.screen_offset[2] = 8388607.5f;
    v.draw_origin[0] = 1792.0f;
    v.draw_origin[1] = 1824.0f;
    v.camera.id = id;
    v.camera.cut = cut;
    return v;
}

const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

/* A placement at (x, y, z). */
void place_at(float out[16], float x, float y, float z) {
    std::memcpy(out, kIdentity, sizeof(kIdentity));
    out[12] = x;
    out[13] = y;
    out[14] = z;
}

void corners(ZrEffectVertex out[4], float half) {
    for (int i = 0; i < 4; i++) {
        out[i] = ZrEffectVertex{};
        out[i].position[0] = (i & 1) ? half : -half;
        out[i].position[1] = (i & 2) ? -half : half;
        out[i].position[3] = 1.0f;
        out[i].s = static_cast<float>(i & 1);
        out[i].t = static_cast<float>(i >> 1);
        out[i].rgba = 0x80808080u;
    }
}

ZrEffectVertex point(float x, float y, float z) {
    ZrEffectVertex v = {};
    v.position[0] = x;
    v.position[1] = y;
    v.position[2] = z;
    v.position[3] = 1.0f;
    v.rgba = 0x80FFFFFFu;
    return v;
}

ZrState effect_state(int blend) {
    ZrState s;
    zr_state_default(&s);
    s.depth_test = ZR_DEPTH_GEQUAL;
    s.depth_write = 0;
    s.blend = static_cast<uint8_t>(blend);
    return s;
}

/* The motion entries of the frame from first on. */
std::vector<ZrGpuMotion> motion_from(ZrFrame *f, size_t first) {
    size_t count = 0;
    const ZrGpuSurface *m = zr_frame_surface(f, &count);
    std::vector<ZrGpuMotion> out;
    for (size_t i = first; i < count; i++)
        out.push_back(m[i].previous);
    return out;
}

size_t motion_size(ZrFrame *f) {
    size_t count = 0;
    zr_frame_surface(f, &count);
    return count;
}

} // namespace

int main(int argc, char **argv) {
    zlog_add_console_sink();
    zrt_float_mode_enter();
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
    zr_views_keep_frames(c, 4);

    /* ---- Frame 1: the draws and their rules ---- */
    const ZrViewParams view1 = make_view(0.0f, 7, 0);
    ZrEffectVertex quad[4];
    corners(quad, 0.5f);
    float place[16];
    {
        ZrFrame *f = zr_frame_begin(c);
        zr_scene_begin_view(f, &view1);
        zr_scene_end_view(f);
        /* The frame's first previous positions: none, the camera has no frame before. */
        ZrViewParams before;
        ZTEST_CHECK_EQ(zr_effect_previous_view(f, &view1, &before), 0);

        zr_frame_layer_begin(f, ZR_LAYER_EFFECTS);
        zr_frame_set_tag(f, 0x51u);
        const ZrState add = effect_state(ZR_BLEND_ADD), normal = effect_state(ZR_BLEND_NORMAL);
        /* 0: a quad in view. */
        place_at(place, 0.0f, 0.0f, -10.0f);
        ZTEST_CHECK_EQ(zr_effect_quad(f, &view1, place, quad, ZR_EFFECT_FACING, &add), 1);
        /* A quad with a corner beside the view is dropped whole and leaves the state as it was. */
        place_at(place, 9.7f, 0.0f, -10.0f);
        ZTEST_CHECK_EQ(zr_effect_quad(f, &view1, place, quad, 0, &normal), 0);
        /* 1: a strip of six points whose fifth is behind the camera: the triangles 0-1-2 and
         * 1-2-3 remain. */
        const ZrEffectVertex strip[6] = {point(-1, 0, -5), point(-1, 1, -5), point(0, 0, -5),
                                         point(0, 1, -5),  point(1, 0, 5),   point(1, 1, -5)};
        ZTEST_CHECK_EQ(zr_effect_strip(f, &view1, strip, 6, 0, &normal), 1);
        /* The same with every point inside is one strip of four triangles. */
        ZrEffectVertex inside[6];
        std::memcpy(inside, strip, sizeof(strip));
        inside[4].position[2] = -5.0f;
        ZTEST_CHECK_EQ(zr_effect_strip(f, &view1, inside, 6, 0, &add), 0);
        /* With a point outside, a strip that must be whole is dropped. */
        ZTEST_CHECK_EQ(zr_effect_strip(f, &view1, strip, 6, ZR_EFFECT_DROP_ANY, &normal), 1);
        /* A line strip: the segments 0-1, 1-2, 2-3 and none that touches the point behind. */
        const size_t before_lines = motion_size(f);
        ZTEST_CHECK_EQ(zr_effect_strip(f, &view1, strip, 6, ZR_EFFECT_LINES, &add), 1);
        ZTEST_CHECK_EQ(motion_size(f) - before_lines, static_cast<size_t>(6));
        zr_frame_layer_end(f);
        zr_frame_submit(f);
        zr_context_finish(c);

        ZrViewStatus status;
        zr_views_status(c, &status);
        ZTEST_CHECK(status.frame_kept);
        ZTEST_CHECK_EQ(status.draws, 4);
        ZTEST_CHECK_EQ(status.draws_by_kind[ZR_DRAW_KIND_2D], 4);
        const uint32_t counts[4] = {6, 6, 12, 6};
        const int classes[4] = {ZR_VIEW_CLASS_ADD, ZR_VIEW_CLASS_BLEND, ZR_VIEW_CLASS_ADD, ZR_VIEW_CLASS_ADD};
        for (int i = 0; i < 4; i++) {
            ZrViewDrawInfo info;
            ZTEST_CHECK_EQ(zr_views_draw_info(c, i, &info), Z_OK);
            ZTEST_CHECK_EQ(info.kind, ZR_DRAW_KIND_2D);
            ZTEST_CHECK_EQ(info.layer, ZR_LAYER_EFFECTS);
            ZTEST_CHECK_EQ(info.tag, 0x51u);
            ZTEST_CHECK_EQ(info.count, counts[i]);
            ZTEST_CHECK_EQ(info.view_class, classes[i]);
            ZTEST_CHECK_EQ(info.depth_write, 0);
        }
    }

    /* ---- Frame 2: the camera moved, the positions of the frame before come from frame 1 ---- */
    {
        const ZrViewParams view2 = make_view(0.5f, 7, 0);
        ZrFrame *f = zr_frame_begin(c);
        zr_scene_begin_view(f, &view2);
        zr_scene_end_view(f);
        ZrViewParams before;
        ZTEST_CHECK_EQ(zr_effect_previous_view(f, &view2, &before), 1);
        ZTEST_CHECK(std::memcmp(before.clip_matrix, view1.clip_matrix, sizeof(view1.clip_matrix)) == 0);
        const ZrState add = effect_state(ZR_BLEND_ADD);
        place_at(place, 0.0f, 0.0f, -10.0f);
        const size_t first = motion_size(f);
        ZTEST_CHECK_EQ(zr_effect_quad(f, &view2, place, quad, 0, &add), 1);
        const std::vector<ZrGpuMotion> m = motion_from(f, first);
        ZTEST_CHECK_EQ(m.size(), static_cast<size_t>(6));
        /* The device vertices of the strip of four are 0 1 2, 1 2 3: each has its corner's
         * position through frame 1's camera, which sees the quad 0.5 to the right of frame 2's. */
        ZrGpuMotion expected[4];
        zr_effect_previous_quad(&view1, place, quad, 0, expected);
        const int from[6] = {0, 1, 2, 1, 2, 3};
        Zr2dVertex now[4];
        zr_effect_project_quad(&view2, place, quad, 0, now);
        for (size_t k = 0; k < m.size() && k < 6; k++) {
            const ZrGpuMotion &e = expected[from[k]];
            ZTEST_CHECK(m[k].x == e.x && m[k].y == e.y && m[k].q == e.q);
            ZTEST_CHECK(m[k].q > 0.0f);
            /* 0.5 units at a distance of 10 through a focal length of 1, at 256 pixels a unit. */
            ZTEST_CHECK(std::fabs((m[k].x - now[from[k]].x / 16.0f) - 12.8f) < 0.1f);
        }
        zr_frame_submit(f);
    }

    /* ---- Frame 3: a cut, frame 4: no view of the camera, frame 5: none before ---- */
    {
        const ZrViewParams view3 = make_view(0.5f, 7, 1);
        ZrFrame *f = zr_frame_begin(c);
        zr_scene_begin_view(f, &view3);
        zr_scene_end_view(f);
        ZrViewParams before;
        ZTEST_CHECK_EQ(zr_effect_previous_view(f, &view3, &before), 0);
        const ZrState add = effect_state(ZR_BLEND_ADD);
        const size_t first = motion_size(f);
        ZTEST_CHECK_EQ(zr_effect_quad(f, &view3, place, quad, 0, &add), 1);
        for (const ZrGpuMotion &e : motion_from(f, first))
            ZTEST_CHECK(e.q == 0.0f);
        zr_frame_submit(f);

        f = zr_frame_begin(c);
        zr_frame_submit(f);

        f = zr_frame_begin(c);
        zr_scene_begin_view(f, &view3);
        zr_scene_end_view(f);
        ZTEST_CHECK_EQ(zr_effect_previous_view(f, &view3, &before), 0);
        zr_frame_submit(f);

        /* And the frame after that has it again. */
        f = zr_frame_begin(c);
        ZTEST_CHECK_EQ(zr_effect_previous_view(f, &view3, &before), 1);
        zr_frame_submit(f);
    }
    /* ---- At a raised internal resolution a line is a band of six device vertices, each with the
     * position of its end ---- */
    {
        zr_context_set_resolution(c, ZR_GAME_WIDTH * 2, ZR_GAME_HEIGHT * 2);
        const ZrViewParams before = make_view(0.0f, 7, 1), now = make_view(0.25f, 7, 1);
        ZrFrame *f = zr_frame_begin(c);
        zr_scene_begin_view(f, &before);
        zr_scene_end_view(f);
        zr_frame_submit(f);
        f = zr_frame_begin(c);
        zr_scene_begin_view(f, &now);
        zr_scene_end_view(f);
        const ZrEffectVertex line[3] = {point(-1, 0, -5), point(0, 1, -5), point(1, 0, -5)};
        const ZrState add = effect_state(ZR_BLEND_ADD);
        const size_t first = motion_size(f);
        ZTEST_CHECK_EQ(zr_effect_strip(f, &now, line, 3, ZR_EFFECT_LINES, &add), 0);
        const std::vector<ZrGpuMotion> m = motion_from(f, first);
        ZTEST_CHECK_EQ(m.size(), static_cast<size_t>(12));
        ZrGpuMotion expected[3];
        zr_effect_previous_strip(&before, line, 3, expected);
        const int from[12] = {0, 1, 0, 0, 1, 1, 1, 2, 1, 1, 2, 2};
        for (size_t k = 0; k < m.size() && k < 12; k++) {
            const ZrGpuMotion &e = expected[from[k]];
            ZTEST_CHECK(m[k].x == e.x && m[k].y == e.y && m[k].q == 1.0f);
        }
        zr_frame_submit(f);
        zr_context_set_resolution(c, 0, 0);
    }
    zr_context_destroy(c);
    ZTEST_END();
}
