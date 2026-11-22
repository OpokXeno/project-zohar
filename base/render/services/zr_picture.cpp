/* The picture's improvements beyond the original: the ambient occlusion and the light of the glowing
 * parts with their bloom (zr_picture.h). Each pass is an image pass of the device layer (zr_gpu.h)
 * with its program from picture.wgsl. */
#include "zr_picture.h"

#include "zohar/zlog.h"
#include "zohar/zr_views.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

extern const char zr_gpu_shader_picture[];

namespace zr_picture {

namespace {

int log_channel() {
    static int channel = zlog_channel("render.picture");
    return channel;
}

} // namespace

std::string program_source(const char *name) {
    const std::string all = zr_gpu_shader_picture;
    const std::string marker = "// ---- program ";
    const size_t first = all.find(marker);
    const size_t at = all.find(marker + name + "\n");
    if (first == std::string::npos || at == std::string::npos)
        return std::string();
    size_t end = all.find(marker, at + marker.size());
    if (end == std::string::npos)
        end = all.size();
    return all.substr(0, first) + all.substr(at, end - at);
}

namespace {

ZrGpuImageProgram *make_program(ZrGpuDevice *gpu, const char *name, int format, int blend,
                                std::initializer_list<int> inputs, int timed) {
    const std::string source = program_source(name);
    const std::vector<int> kinds(inputs);
    ZrGpuImageProgram *p = source.empty() ? nullptr
                                          : zr_gpu_image_program_create(gpu, source.c_str(), name, format, blend,
                                                                        kinds.data(), static_cast<int>(kinds.size()),
                                                                        timed);
    if (!p)
        zlog_write(log_channel(), ZLOG_WARN, "the pass %s of the picture cannot be made", name);
    return p;
}

/* A texture of the passes, made again when its size changes. */
ZrGpuTexture *sized(ZrGpuDevice *gpu, ZrGpuTexture *&t, int width, int height, int format) {
    width = std::max(width, 1);
    height = std::max(height, 1);
    if (t) {
        int w = 0, h = 0;
        zr_gpu_texture_size(t, &w, &h);
        if (w == width && h == height)
            return t;
        zr_gpu_texture_destroy(gpu, t);
    }
    t = zr_gpu_texture_try_create(gpu, width, height, format, ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED);
    return t;
}

void free_texture(ZrGpuDevice *gpu, ZrGpuTexture *&t) {
    zr_gpu_texture_destroy(gpu, t);
    t = nullptr;
}

/* The glow's textures: the page at the size of the original's first level, the three levels of
 * its pyramid of blurs, the two smaller levels they spread, and the four levels of the light. */
enum { kGlowPage, kGlowFirst, kGlowSecond, kGlowThird, kGlowHalf, kGlowSixth, kGlowLight0, kGlowTextures = kGlowLight0 + 4 };

} // namespace

struct State {
    /* The occlusion: its programs (made once, kept while the context lives), the half-size depth
     * and its two smaller levels, the raw occlusion, the history (two, in turn) and the factor. */
    bool occlusion_tried = false;
    ZrGpuImageProgram *occ_depth = nullptr, *occ_reduce = nullptr, *occ_main = nullptr, *occ_resolve = nullptr,
                      *occ_factor = nullptr, *occ_apply = nullptr;
    ZrGpuTexture *levels[3] = {}, *raw = nullptr, *history[2] = {}, *factor = nullptr;
    int history_now = 0;
    bool history_valid = false;
    /* The main view of the frame before: its camera, to drop the history at a cut, and its centre
     * and pixel size in the target, to find the history of a point. */
    ZrViewCamera camera_before = {};
    float projection_before[4] = {};
    uint32_t frame = 0;
    /* The glow: its programs and its textures. */
    bool glow_tried = false;
    ZrGpuImageProgram *glow_down = nullptr, *glow_spread = nullptr, *glow_apply = nullptr, *glow_light = nullptr;
    ZrGpuTexture *glow[kGlowTextures] = {};
    /* The copies of zr_fx_add_copies: their program. */
    bool copies_tried = false;
    ZrGpuImageProgram *copies = nullptr;
};

State *create() {
    return new State();
}

void release_occlusion(ZrGpuDevice *gpu, State *s) {
    if (!s)
        return;
    for (ZrGpuTexture *&t : s->levels)
        free_texture(gpu, t);
    free_texture(gpu, s->raw);
    free_texture(gpu, s->history[0]);
    free_texture(gpu, s->history[1]);
    free_texture(gpu, s->factor);
    s->history_valid = false;
}

void release_glow(ZrGpuDevice *gpu, State *s) {
    if (!s)
        return;
    for (ZrGpuTexture *&t : s->glow)
        free_texture(gpu, t);
}

void destroy(ZrGpuDevice *gpu, State *s) {
    if (!s)
        return;
    release_occlusion(gpu, s);
    release_glow(gpu, s);
    for (ZrGpuImageProgram *p : {s->occ_depth, s->occ_reduce, s->occ_main, s->occ_resolve, s->occ_factor,
                                 s->occ_apply, s->glow_down, s->glow_spread, s->glow_apply, s->glow_light, s->copies})
        zr_gpu_image_program_destroy(gpu, p);
    delete s;
}

namespace {

/* Whether the camera of this frame's main view follows on from the one before: the same camera
 * and count of cuts, a turn of less than 60 degrees and a field of view within a factor of 1.25. */
bool camera_continues(const ZrViewCamera &before, const ZrViewCamera &now) {
    if (before.id != now.id || before.cut != now.cut || !(before.flags & ZR_VIEW_CAMERA_VALID))
        return false;
    /* The direction the camera looks along: the third row of the view matrix, negated. */
    const float a[3] = {before.view[2], before.view[6], before.view[10]};
    const float b[3] = {now.view[2], now.view[6], now.view[10]};
    const float la = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    const float lb = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    if (!(la > 0.0f && lb > 0.0f) || (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb) < 0.5f)
        return false;
    const float ratio = before.tan_half_fov > 0.0f ? now.tan_half_fov / before.tan_half_fov : 0.0f;
    return ratio > 0.8f && ratio < 1.25f;
}

} // namespace

bool occlusion(ZrGpuDevice *gpu, State *s, const OcclusionInputs &in) {
    if (!gpu || !s || !in.target || !in.depth || !in.base || in.width <= 0 || in.height <= 0)
        return false;
    const ZrViewParams &view = in.view;
    const ZrViewCamera &camera = view.camera;
    ZrViewDepthMapping mapping;
    if (!(camera.flags & ZR_VIEW_CAMERA_VALID) || !(camera.guard > 0.0f) || !(camera.tan_half_fov > 0.0f) ||
        !zr_views_depth_mapping(view.clip_matrix, view.screen_scale[2], view.screen_offset[2], &mapping) ||
        !mapping.linear)
        return false;
    if (!s->occlusion_tried) {
        s->occlusion_tried = true;
        const int T = ZR_GPU_TIMED_OCCLUSION;
        s->occ_depth = make_program(gpu, "occlusion_depth", ZR_GPU_FORMAT_RGBA16F, ZR_GPU_IMAGE_REPLACE,
                                    {ZR_GPU_IMAGE_DEPTH, ZR_GPU_IMAGE_UNFILTERED}, T);
        s->occ_reduce =
            make_program(gpu, "occlusion_reduce", ZR_GPU_FORMAT_RGBA16F, ZR_GPU_IMAGE_REPLACE, {ZR_GPU_IMAGE_UNFILTERED}, T);
        s->occ_main = make_program(gpu, "occlusion_main", ZR_GPU_FORMAT_RG16F, ZR_GPU_IMAGE_REPLACE,
                                   {ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED}, T);
        s->occ_resolve = make_program(gpu, "occlusion_resolve", ZR_GPU_FORMAT_RGBA16F, ZR_GPU_IMAGE_REPLACE,
                                      {ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED}, T);
        s->occ_factor = make_program(gpu, "occlusion_factor", ZR_GPU_FORMAT_RGBA16F, ZR_GPU_IMAGE_REPLACE,
                                     {ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_FLOAT}, T);
        s->occ_apply = make_program(gpu, "occlusion_apply", ZR_GPU_FORMAT_RGBA8, ZR_GPU_IMAGE_MULTIPLY,
                                    {ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_DEPTH,
                                     ZR_GPU_IMAGE_UNFILTERED},
                                    T);
    }
    if (!s->occ_depth || !s->occ_reduce || !s->occ_main || !s->occ_resolve || !s->occ_factor || !s->occ_apply)
        return false;
    const int hw = (in.width + 1) / 2, hh = (in.height + 1) / 2;
    ZrGpuTexture *l0 = sized(gpu, s->levels[0], hw, hh, ZR_GPU_FORMAT_RGBA16F);
    ZrGpuTexture *l1 = sized(gpu, s->levels[1], (hw + 1) / 2, (hh + 1) / 2, ZR_GPU_FORMAT_RGBA16F);
    ZrGpuTexture *l2 = sized(gpu, s->levels[2], (hw + 3) / 4, (hh + 3) / 4, ZR_GPU_FORMAT_RGBA16F);
    ZrGpuTexture *raw = sized(gpu, s->raw, hw, hh, ZR_GPU_FORMAT_RG16F);
    int hist_w = 0, hist_h = 0;
    if (s->history[0])
        zr_gpu_texture_size(s->history[0], &hist_w, &hist_h);
    const bool resized = hist_w != hw || hist_h != hh;
    ZrGpuTexture *h0 = sized(gpu, s->history[0], hw, hh, ZR_GPU_FORMAT_RGBA16F);
    ZrGpuTexture *h1 = sized(gpu, s->history[1], hw, hh, ZR_GPU_FORMAT_RGBA16F);
    ZrGpuTexture *factor = sized(gpu, s->factor, hw, hh, ZR_GPU_FORMAT_RGBA16F);
    if (!l0 || !l1 || !l2 || !raw || !h0 || !h1 || !factor)
        return false;
    const bool cut = resized || !s->history_valid || !camera_continues(s->camera_before, camera);
    const ZrViewCamera before_camera = s->camera_before;
    s->camera_before = camera;
    s->frame++;

    /* The view's projection in pixels of the target: its centre and the size of a pixel at distance 1
     * along each axis, from the visible window in the drawing space. */
    const float to_x = static_cast<float>(in.width) / static_cast<float>(in.space_width);
    const float to_y = static_cast<float>(in.height) / static_cast<float>(ZR_GAME_HEIGHT);
    const float half_x = std::fabs(view.screen_scale[0]) / camera.guard * to_x;
    const float half_y = std::fabs(view.screen_scale[1]) / camera.guard * to_y;
    const float centre_x = (view.screen_offset[0] - view.draw_origin[0]) * to_x;
    const float centre_y = (view.screen_offset[1] - view.draw_origin[1]) * to_y;
    if (!(half_x > 0.0f && half_y > 0.0f))
        return false;
    const float pixel_x = camera.tan_half_fov * camera.aspect / half_x;
    const float pixel_y = camera.tan_half_fov / half_y;
    /* The region of the view in half-size pixels: its visible window within the target and its
     * scissor. */
    float region[4] = {(centre_x - half_x) * 0.5f, (centre_y - half_y) * 0.5f, (centre_x + half_x) * 0.5f,
                       (centre_y + half_y) * 0.5f};
    if (view.scissor[2] > 0 && view.scissor[3] > 0) {
        region[0] = std::max(region[0], view.scissor[0] * to_x * 0.5f);
        region[1] = std::max(region[1], view.scissor[1] * to_y * 0.5f);
        region[2] = std::min(region[2], (view.scissor[0] + view.scissor[2]) * to_x * 0.5f);
        region[3] = std::min(region[3], (view.scissor[1] + view.scissor[3]) * to_y * 0.5f);
    }
    float p[32] = {};
    /* The half-size depth and its levels. */
    p[0] = mapping.k;
    p[1] = mapping.c;
    p[2] = static_cast<float>(in.width);
    p[3] = static_cast<float>(in.height);
    ZrGpuTexture *depth_inputs[2] = {in.depth, in.base};
    zr_gpu_image_pass(gpu, s->occ_depth, l0, depth_inputs, p, sizeof(p));
    zr_gpu_image_pass(gpu, s->occ_reduce, l1, &l0, p, sizeof(p));
    zr_gpu_image_pass(gpu, s->occ_reduce, l2, &l1, p, sizeof(p));
    /* The occlusion at two scales: the small radius, whose reach on the screen is held to 6 % of the
     * picture's height, and the large one, six times it, held to 30 %. */
    float m[32] = {};
    m[0] = centre_x;
    m[1] = centre_y;
    m[2] = pixel_x;
    m[3] = pixel_y;
    m[4] = in.radius;
    m[5] = 0.35f;
    m[6] = 0.03f * static_cast<float>(in.height);
    m[7] = static_cast<float>(s->frame % 64u);
    for (int k = 0; k < 4; k++)
        m[8 + k] = region[k];
    m[12] = 2.0f; /* slices */
    m[13] = 3.0f; /* steps on each side */
    m[14] = 1.0f; /* the share of the small radius within which a character darkens the place under it */
    m[15] = 1.0f; /* the weight of the large scale */
    m[16] = 6.0f * in.radius;
    m[17] = 0.25f;
    m[18] = 0.15f * static_cast<float>(in.height);
    m[19] = 3.0f; /* large steps on each side */
    m[20] = std::fabs(mapping.k);    ZrGpuTexture *main_inputs[3] = {l0, l1, l2};
    zr_gpu_image_pass(gpu, s->occ_main, raw, main_inputs, m, sizeof(m));
    /* The history: as many pictures as 50 ms hold, from 4 to 12, found through the cameras: the
     * matrix from the camera now to the world (the inverse of its view matrix, whose element of row i
     * and column j is view[4 j + i]) and the view matrix of the camera before. */
    float r[64] = {};
    r[0] = static_cast<float>(std::clamp(static_cast<int>(std::lround(in.picture_rate * 0.05)), 4, 12));
    r[1] = cut ? 1.0f : 0.0f;
    const float projection[4] = {centre_x, centre_y, pixel_x, pixel_y};
    for (int k = 0; k < 4; k++) {
        r[4 + k] = projection[k];
        r[8 + k] = s->projection_before[k];
        s->projection_before[k] = projection[k];
    }
    {
        const float *v = camera.view;
        double a[3][3], inverse[3][3];
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++)
                a[i][j] = v[j * 4 + i];
        const double det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) -
                           a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) +
                           a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
        if (!(std::fabs(det) > 1e-12))
            r[1] = 1.0f;
        else {
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++) {
                    const int i1 = (j + 1) % 3, i2 = (j + 2) % 3, j1 = (i + 1) % 3, j2 = (i + 2) % 3;
                    inverse[i][j] = (a[i1][j1] * a[i2][j2] - a[i1][j2] * a[i2][j1]) / det;
                }
            for (int i = 0; i < 3; i++) {
                double t = 0.0;
                for (int j = 0; j < 3; j++) {
                    r[12 + i * 4 + j] = static_cast<float>(inverse[i][j]);
                    t += inverse[i][j] * v[12 + j];
                }
                r[12 + i * 4 + 3] = static_cast<float>(-t);
            }
        }
        const float *b = before_camera.view;
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 4; j++)
                r[24 + i * 4 + j] = b[j * 4 + i];
    }
    ZrGpuTexture *before = s->history[s->history_now];
    ZrGpuTexture *now = s->history[s->history_now ^ 1];
    ZrGpuTexture *resolve_inputs[3] = {raw, l0, before};
    zr_gpu_image_pass(gpu, s->occ_resolve, now, resolve_inputs, r, sizeof(r));
    s->history_now ^= 1;
    s->history_valid = true;
    /* The factor and its application. */
    float f[32] = {};
    f[0] = std::clamp(in.strength_map, 0.0f, 1.0f);
    f[1] = std::clamp(in.strength_object, 0.0f, 1.0f);
    f[2] = 2.0f;
    f[3] = 2.0f;
    {
        /* A debug view of the factor pass (ZOHAR_PICTURE_VIEW): 1 the visibility, 2 the class, 3 the
         * distance in steps of 10 units. */
        static const char *view_env = std::getenv("ZOHAR_PICTURE_VIEW");
        f[4] = view_env ? static_cast<float>(std::atoi(view_env)) : 0.0f;
    }
    ZrGpuTexture *factor_inputs[2] = {now, in.target};
    zr_gpu_image_pass(gpu, s->occ_factor, factor, factor_inputs, f, sizeof(f));
    float a[32] = {};
    a[0] = mapping.k;
    a[1] = mapping.c;
    a[2] = in.dither ? 1.0f : 0.0f;
    ZrGpuTexture *apply_inputs[4] = {factor, now, in.depth, in.base};
    zr_gpu_image_pass(gpu, s->occ_apply, in.target, apply_inputs, a, sizeof(a));
    return true;
}

GlowGrid glow_grid(int width, int height) {
    GlowGrid g;
    const double scale = static_cast<double>(std::max(height, 1)) / static_cast<double>(ZR_GAME_HEIGHT);
    g.first[0] = std::max(1, static_cast<int>(std::ceil(width / (2.0 * scale) - 1e-6)));
    g.first[1] = std::max(1, static_cast<int>(std::ceil(height / (2.0 * scale) - 1e-6)));
    g.half[0] = (g.first[0] + 1) / 2;
    g.half[1] = (g.first[1] + 1) / 2;
    /* The original shrank its 256 x 224 level to 85 x 74. */
    g.sixth[0] = std::max(1, static_cast<int>(std::ceil(g.first[0] * 85.0 / 256.0 - 1e-6)));
    g.sixth[1] = std::max(1, static_cast<int>(std::ceil(g.first[1] * 74.0 / 224.0 - 1e-6)));
    int w = g.first[0], h = g.first[1];
    for (int k = 0; k < 4; k++) {
        w = (w + 1) / 2;
        h = (h + 1) / 2;
        g.light[k][0] = w;
        g.light[k][1] = h;
    }
    return g;
}

float glow_dead_zone(float c) {
    const float y = c * 255.0f;
    if (y < 0.25f)
        return 0.0f;
    if (y < 1.25f)
        return (y - 0.25f) * (y - 0.25f) * 0.5f / 255.0f;
    return (y - 0.75f) / 255.0f;
}

bool glow(ZrGpuDevice *gpu, State *s, const GlowInputs &in) {
    if (!gpu || !s || !in.target || !in.page)
        return false;
    if (!s->glow_tried) {
        s->glow_tried = true;
        const int T = ZR_GPU_TIMED_GLOW;
        s->glow_down = make_program(gpu, "glow_down", ZR_GPU_FORMAT_RGBA16F, ZR_GPU_IMAGE_REPLACE, {ZR_GPU_IMAGE_FLOAT}, T);
        s->glow_spread = make_program(gpu, "glow_spread", ZR_GPU_FORMAT_RGBA16F, ZR_GPU_IMAGE_REPLACE,
                                      {ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_FLOAT}, T);
        s->glow_apply = make_program(gpu, "glow_apply", ZR_GPU_FORMAT_RGBA8, ZR_GPU_IMAGE_ADD, {ZR_GPU_IMAGE_FLOAT}, T);
        s->glow_light = make_program(gpu, "glow_light", ZR_GPU_FORMAT_RGBA8, ZR_GPU_IMAGE_SCREEN,
                                     {ZR_GPU_IMAGE_FLOAT, ZR_GPU_IMAGE_FLOAT, ZR_GPU_IMAGE_UNFILTERED}, T);
    }
    if (!s->glow_down || !s->glow_spread || !s->glow_apply || !s->glow_light)
        return false;
    int width = 0, height = 0;
    zr_gpu_texture_size(in.target, &width, &height);
    const GlowGrid grid = glow_grid(width, height);
    const int sizes[kGlowTextures][2] = {
        {grid.first[0], grid.first[1]},       {grid.first[0], grid.first[1]},       {grid.first[0], grid.first[1]},
        {grid.first[0], grid.first[1]},       {grid.half[0], grid.half[1]},         {grid.sixth[0], grid.sixth[1]},
        {grid.light[0][0], grid.light[0][1]}, {grid.light[1][0], grid.light[1][1]}, {grid.light[2][0], grid.light[2][1]},
        {grid.light[3][0], grid.light[3][1]}};
    for (int k = 0; k < kGlowTextures; k++)
        if (!sized(gpu, s->glow[k], sizes[k][0], sizes[k][1], ZR_GPU_FORMAT_RGBA16F))
            return false;
    ZrGpuTexture **t = s->glow;
    /* gifStateDrawBlurFrame of Episode II, at the same share of the picture at every size: its
     * levels are a fixed number of the original's 512 x 448 pixels a texel, two for the first.
     * Every copy of the original took the texel at 127 of 128 (the color of its sprites) and its
     * fixed alpha of 128; the divisor of 3 makes the alphas 13, 19 and 26. */
    const float texel = 127.0f / 128.0f;
    float p[32] = {};
    auto down = [&](ZrGpuTexture *from, ZrGpuTexture *to, float factor) {
        int sw = 0, sh = 0, dw = 0, dh = 0;
        zr_gpu_texture_size(from, &sw, &sh);
        zr_gpu_texture_size(to, &dw, &dh);
        std::memset(p, 0, sizeof(p));
        p[0] = static_cast<float>(sw);
        p[1] = static_cast<float>(sh);
        p[2] = static_cast<float>(dw);
        p[3] = static_cast<float>(dh);
        p[4] = factor;
        zr_gpu_image_pass(gpu, s->glow_down, to, &from, p, sizeof(p));
    };
    auto spread = [&](ZrGpuTexture *before, ZrGpuTexture *copies, ZrGpuTexture *to, int alpha, float offset,
                      int count) {
        int cw = 0, ch = 0;
        zr_gpu_texture_size(copies, &cw, &ch);
        std::memset(p, 0, sizeof(p));
        p[0] = before ? 1.0f : 0.0f;
        p[1] = texel * static_cast<float>(alpha) / 128.0f;
        p[2] = offset;
        p[3] = static_cast<float>(count);
        p[4] = static_cast<float>(cw) / static_cast<float>(grid.first[0]);
        p[5] = static_cast<float>(ch) / static_cast<float>(grid.first[1]);
        ZrGpuTexture *inputs[2] = {before ? before : copies, copies};
        zr_gpu_image_pass(gpu, s->glow_spread, to, inputs, p, sizeof(p));
    };
    /* The page halved, and added back 8 times one texel around its place. */
    down(in.page, t[kGlowPage], texel);
    spread(nullptr, t[kGlowPage], t[kGlowFirst], 13, 1.0f, 8);
    /* Halved again, and added 8 times two texels of the first level around. */
    down(t[kGlowFirst], t[kGlowHalf], texel);
    spread(t[kGlowFirst], t[kGlowHalf], t[kGlowSecond], 19, 2.0f, 8);
    /* Shrunk to 85 of 256, and added 4 times on the diagonals two texels away. */
    down(t[kGlowSecond], t[kGlowSixth], texel);
    spread(t[kGlowSecond], t[kGlowSixth], t[kGlowThird], 26, 2.0f, 4);
    /* The pyramid added to the picture. */
    std::memset(p, 0, sizeof(p));
    p[0] = std::clamp(in.bloom, 0.0f, 2.0f);
    p[1] = in.dither ? 1.0f : 0.0f;
    p[4] = static_cast<float>(width);
    p[5] = static_cast<float>(height);
    bool ok = true;
    if (p[0] > 0.0f)
        ok = zr_gpu_image_pass(gpu, s->glow_apply, in.target, &t[kGlowThird], p, sizeof(p));
    /* The light: the page's mean at 4, 8, 16 and 32 of the original's pixels, the last two cast on
     * the surfaces. */
    const float light = std::clamp(in.light, 0.0f, 2.0f);
    if (light > 0.0f && in.base) {
        down(t[kGlowPage], t[kGlowLight0], 1.0f);
        for (int k = 1; k < 4; k++)
            down(t[kGlowLight0 + k - 1], t[kGlowLight0 + k], 1.0f);
        std::memset(p, 0, sizeof(p));
        p[0] = light;
        p[1] = in.dither ? 1.0f : 0.0f;
        p[4] = static_cast<float>(width);
        p[5] = static_cast<float>(height);
        ZrGpuTexture *inputs[3] = {t[kGlowLight0 + 2], t[kGlowLight0 + 3], in.base};
        ok = zr_gpu_image_pass(gpu, s->glow_light, in.target, inputs, p, sizeof(p)) && ok;
    }
    return ok;
}


bool copies(ZrGpuDevice *gpu, State *s, const CopiesInputs &in) {
    if (!s->copies_tried) {
        s->copies_tried = true;
        s->copies = make_program(gpu, "glow_copies", ZR_GPU_FORMAT_RGBA8, ZR_GPU_IMAGE_ADD, {ZR_GPU_IMAGE_FLOAT},
                                 ZR_GPU_TIMED_FLAT);
    }
    if (!s->copies || !in.target || !in.source)
        return false;
    /* The pixels the copies can reach: the union of their rectangles. */
    const int count = std::clamp(static_cast<int>(in.params[8]), 0, static_cast<int>(ZR_FX_COPIES_MAX));
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    for (int i = 0; i < count; i++) {
        const float *r = &in.params[4 * (3 + i)];
        x0 = i ? std::min(x0, r[0]) : r[0];
        x1 = i ? std::max(x1, r[1]) : r[1];
        y0 = i ? std::min(y0, r[2]) : r[2];
        y1 = i ? std::max(y1, r[3]) : r[3];
    }
    const int rect[4] = {static_cast<int>(std::floor(x0)), static_cast<int>(std::floor(y0)),
                         static_cast<int>(std::ceil(x1)) - static_cast<int>(std::floor(x0)),
                         static_cast<int>(std::ceil(y1)) - static_cast<int>(std::floor(y0))};
    ZrGpuTexture *inputs[1] = {in.source};
    return zr_gpu_image_pass_rect(gpu, s->copies, in.target, inputs, in.params, sizeof(in.params), rect);
}

} // namespace zr_picture
