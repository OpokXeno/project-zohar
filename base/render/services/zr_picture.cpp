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

/* The glow's levels: each half the size of the one before. */
const int kGlowLevels = 7;
/* The share of the original pyramid's gain that reaches the picture: its pages hold 8 bits and
 * clamp at each step, which the arithmetic of original_glow_gain leaves out. Measured on the first
 * field of Episode II at night (frames 6950 and 8450 of its recording): the bloom at the full gain
 * added 1.45 and 1.49 times the mean the original's blurs add. With the soft limit of glow_apply
 * the bloom at this share adds 0.91 times the original's mean there and 1.14 times in place 5010,
 * whose glow is dense. */
const float kGlowClampShare = 0.68f;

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
    /* The glow: its programs, the levels down and the levels up. */
    bool glow_tried = false;
    ZrGpuImageProgram *glow_down = nullptr, *glow_up = nullptr, *glow_apply = nullptr;
    ZrGpuTexture *down[kGlowLevels] = {}, *up[kGlowLevels] = {};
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
    for (int k = 0; k < kGlowLevels; k++) {
        free_texture(gpu, s->down[k]);
        free_texture(gpu, s->up[k]);
    }
}

void destroy(ZrGpuDevice *gpu, State *s) {
    if (!s)
        return;
    release_occlusion(gpu, s);
    release_glow(gpu, s);
    for (ZrGpuImageProgram *p : {s->occ_depth, s->occ_reduce, s->occ_main, s->occ_resolve, s->occ_factor,
                                 s->occ_apply, s->glow_down, s->glow_up, s->glow_apply})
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
        s->occ_depth = make_program(gpu, "occlusion_depth", ZR_GPU_FORMAT_RG16F, ZR_GPU_IMAGE_REPLACE,
                                    {ZR_GPU_IMAGE_DEPTH, ZR_GPU_IMAGE_UNFILTERED}, T);
        s->occ_reduce =
            make_program(gpu, "occlusion_reduce", ZR_GPU_FORMAT_RG16F, ZR_GPU_IMAGE_REPLACE, {ZR_GPU_IMAGE_UNFILTERED}, T);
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
    ZrGpuTexture *l0 = sized(gpu, s->levels[0], hw, hh, ZR_GPU_FORMAT_RG16F);
    ZrGpuTexture *l1 = sized(gpu, s->levels[1], (hw + 1) / 2, (hh + 1) / 2, ZR_GPU_FORMAT_RG16F);
    ZrGpuTexture *l2 = sized(gpu, s->levels[2], (hw + 3) / 4, (hh + 3) / 4, ZR_GPU_FORMAT_RG16F);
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
    /* The occlusion. Its reach on the screen is held to 6 % of the picture's height. */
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
    m[12] = 2.0f;  /* slices */
    m[13] = 3.0f;  /* steps on each side */
    m[14] = 0.15f; /* the share of the radius within which a character darkens the place under it */
    ZrGpuTexture *main_inputs[3] = {l0, l1, l2};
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
    f[2] = 1.0f;
    f[3] = 1.5f;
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

float original_glow_gain(int divisor) {
    /* gifStateDrawBlurFrame: the page halved and copied 8 times at alpha a = 40 / divisor into the
     * cleared work page, the result shrunk to a quarter and added 8 times at 1.5 a, shrunk to a sixth
     * and added 4 times at 2 a, and the work page added to the picture at 127. The copies take
     * the color 127 of 128, as the texture function multiplies the texel by it. */
    if (divisor <= 0)
        divisor = 1;
    const float a = static_cast<float>(40 / divisor);
    const float texel = 127.0f / 128.0f;
    const float first = 8.0f * a / 128.0f * texel;
    const float second = 8.0f * static_cast<float>(static_cast<int>(a * 1.5f)) / 128.0f * texel;
    const float third = 4.0f * static_cast<float>(static_cast<int>(a * 2.0f)) / 128.0f * texel;
    return first * (1.0f + second) * (1.0f + third) * (127.0f / 128.0f);
}

void bloom_weights(float gain, int levels, float *out) {
    /* The original's three levels hold about a quarter, a third and the rest of its light at
     * spreads of about 3, 8 and 16 picture pixels, the finest drawn crisp around its source: the
     * bloom's five levels, from about one picture pixel to twenty, take shares that keep a bright
     * core near the source and a soft tail. */
    static const float kShares[8] = {0.22f, 0.24f, 0.22f, 0.18f, 0.14f, 0.0f, 0.0f, 0.0f};
    levels = std::clamp(levels, 1, 8);
    float sum = 0.0f;
    for (int k = 0; k < levels; k++)
        sum += kShares[k];
    for (int k = 0; k < levels; k++)
        out[k] = sum > 0.0f ? gain * kShares[k] / sum : 0.0f;
}

bool glow(ZrGpuDevice *gpu, State *s, const GlowInputs &in) {
    if (!gpu || !s || !in.target || !in.page)
        return false;
    if (!s->glow_tried) {
        s->glow_tried = true;
        const int T = ZR_GPU_TIMED_GLOW;
        s->glow_down = make_program(gpu, "glow_down", ZR_GPU_FORMAT_RGBA16F, ZR_GPU_IMAGE_REPLACE, {ZR_GPU_IMAGE_FLOAT}, T);
        s->glow_up = make_program(gpu, "glow_up", ZR_GPU_FORMAT_RGBA16F, ZR_GPU_IMAGE_REPLACE,
                                  {ZR_GPU_IMAGE_FLOAT, ZR_GPU_IMAGE_FLOAT}, T);
        s->glow_apply = make_program(gpu, "glow_apply", ZR_GPU_FORMAT_RGBA8, ZR_GPU_IMAGE_ADD,
                                     {ZR_GPU_IMAGE_FLOAT, ZR_GPU_IMAGE_FLOAT, ZR_GPU_IMAGE_FLOAT, ZR_GPU_IMAGE_UNFILTERED},
                                     T);
    }
    if (!s->glow_down || !s->glow_up || !s->glow_apply)
        return false;
    int width = 0, height = 0;
    zr_gpu_texture_size(in.target, &width, &height);
    /* The levels: the first whose texel is about two picture pixels, and six more. */
    const float scale = static_cast<float>(height) / static_cast<float>(ZR_GAME_HEIGHT);
    const int skip = std::max(0, static_cast<int>(std::floor(std::log2(std::max(scale, 1.0f)))));
    int w = width, h = height;
    ZrGpuTexture *source = in.page;
    float block[32] = {};
    int made = 0;
    for (int k = 0; k < skip + kGlowLevels && made < kGlowLevels; k++) {
        w = std::max(1, (w + 1) / 2);
        h = std::max(1, (h + 1) / 2);
        if (k < skip) {
            /* The levels finer than two picture pixels are not kept: the first kept level averages
             * the page over its own texel in one pass. */
            continue;
        }
        ZrGpuTexture *level = sized(gpu, s->down[made], w, h, ZR_GPU_FORMAT_RGBA16F);
        if (!level)
            return false;
        int sw = 0, sh = 0;
        zr_gpu_texture_size(source, &sw, &sh);
        block[0] = static_cast<float>(sw);
        block[1] = static_cast<float>(sh);
        block[2] = static_cast<float>(made == 0 ? (1 << (skip + 1)) : 2);
        zr_gpu_image_pass(gpu, s->glow_down, level, &source, block, sizeof(block));
        source = level;
        made++;
    }
    if (made < 5)
        return false;
    /* Up again, each level adding its share of the bloom to the wider ones below it. */
    float weights[8];
    bloom_weights(original_glow_gain(3) * kGlowClampShare * std::clamp(in.bloom, 0.0f, 2.0f), 5, weights);
    ZrGpuTexture *wider = nullptr;
    for (int k = made - 1; k >= 0; k--) {
        int lw = 0, lh = 0;
        zr_gpu_texture_size(s->down[k], &lw, &lh);
        ZrGpuTexture *up = sized(gpu, s->up[k], lw, lh, ZR_GPU_FORMAT_RGBA16F);
        if (!up)
            return false;
        std::memset(block, 0, sizeof(block));
        block[0] = k < 5 ? weights[k] : 0.0f;
        block[1] = wider ? 1.0f : 0.0f;
        ZrGpuTexture *inputs[2] = {s->down[k], wider ? wider : s->down[k]};
        zr_gpu_image_pass(gpu, s->glow_up, up, inputs, block, sizeof(block));
        wider = up;
    }
    /* The bloom and the light on the surfaces, added to the picture. */
    std::memset(block, 0, sizeof(block));
    block[0] = std::clamp(in.light, 0.0f, 2.0f);
    block[1] = in.dither ? 1.0f : 0.0f;
    block[2] = in.base ? 1.0f : 0.0f;
    ZrGpuTexture *inputs[4] = {s->up[0], s->down[std::min(made - 1, 4)], s->down[std::min(made - 1, 5)],
                               in.base ? in.base : s->down[0]};
    return zr_gpu_image_pass(gpu, s->glow_apply, in.target, inputs, block, sizeof(block));
}

} // namespace zr_picture
