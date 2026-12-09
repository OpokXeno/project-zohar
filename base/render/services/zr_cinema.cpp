/* Optional cinematic HDR post-processing passes (zr_cinema.h): volumetric light shafts, physical
 * HDR depth-of-field bokeh, anamorphic lens flare, and per-object motion blur. Compute-first
 * pipeline running on the RGBA16F game target before tone mapping and before ZR_LAYER_INTERFACE. */
#include "zr_cinema.h"

#include "zr_picture.h"

#include "zohar/zlog.h"
#include "zohar/zr_views.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

extern const char zr_gpu_shader_cinema[];

namespace zr_cinema {

namespace {

int log_channel() {
    static int channel = zlog_channel("render.cinema");
    return channel;
}

const int kStorageUsage = ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_STORAGE;
const int kTargetStorageUsage = ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_STORAGE;
const int kScratchUsage =
    ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_STORAGE | ZR_GPU_USAGE_COPY_SOURCE | ZR_GPU_USAGE_COPY_DEST;

struct ViewProjection {
    float centre[2] = {}, pixel[2] = {}, half[2] = {};
};

bool compute_view_projection(const ZrViewParams &view, int width, int height, int space_width, ViewProjection *out) {
    const ZrViewCamera &camera = view.camera;
    if (!(camera.flags & ZR_VIEW_CAMERA_VALID) || !(camera.guard > 0.0f) || !(camera.tan_half_fov > 0.0f))
        return false;
    const float to_x = static_cast<float>(width) / static_cast<float>(space_width);
    const float to_y = static_cast<float>(height) / static_cast<float>(ZR_GAME_HEIGHT);
    out->half[0] = std::fabs(view.screen_scale[0]) / camera.guard * to_x;
    out->half[1] = std::fabs(view.screen_scale[1]) / camera.guard * to_y;
    out->centre[0] = (view.screen_offset[0] - view.draw_origin[0]) * to_x;
    out->centre[1] = (view.screen_offset[1] - view.draw_origin[1]) * to_y;
    if (!(out->half[0] > 0.0f && out->half[1] > 0.0f))
        return false;
    out->pixel[0] = camera.tan_half_fov * camera.aspect / out->half[0];
    out->pixel[1] = camera.tan_half_fov / out->half[1];
    return true;
}

bool camera_rows(const ZrViewCamera &now, const ZrViewCamera &before, float to_world[12], float to_before[12]) {
    bool valid = true;
    const float *v = now.view;
    double a[3][3], inverse[3][3];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            a[i][j] = v[j * 4 + i];
    const double det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) -
                       a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) +
                       a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
    if (!(std::fabs(det) > 1e-12)) {
        valid = false;
    } else {
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++) {
                const int i1 = (j + 1) % 3, i2 = (j + 2) % 3, j1 = (i + 1) % 3, j2 = (i + 2) % 3;
                inverse[i][j] = (a[i1][j1] * a[i2][j2] - a[i1][j2] * a[i2][j1]) / det;
            }
        for (int i = 0; i < 3; i++) {
            double t = 0.0;
            for (int j = 0; j < 3; j++) {
                to_world[i * 4 + j] = static_cast<float>(inverse[i][j]);
                t += inverse[i][j] * v[12 + j];
            }
            to_world[i * 4 + 3] = static_cast<float>(-t);
        }
    }
    const float *b = before.view;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++)
            to_before[i * 4 + j] = b[j * 4 + i];
    return valid;
}

void free_texture(ZrGpuDevice *gpu, ZrGpuTexture *&t) {
    zr_gpu_texture_destroy(gpu, t);
    t = nullptr;
}

ZrGpuTexture *sized(ZrGpuDevice *gpu, ZrGpuTexture *&t, int width, int height, int format, int usage) {
    width = std::max(width, 1);
    height = std::max(height, 1);
    if (t) {
        int w = 0, h = 0;
        zr_gpu_texture_size(t, &w, &h);
        if (w == width && h == height && zr_gpu_texture_format(t) == format)
            return t;
        zr_gpu_texture_destroy(gpu, t);
    }
    t = zr_gpu_texture_try_create(gpu, width, height, format, usage);
    return t;
}

ZrGpuImageCompute *make_compute(ZrGpuDevice *gpu, const char *name, std::initializer_list<int> textures) {
    const std::string source = program_source(name);
    const std::vector<int> kinds(textures);
    ZrGpuImageCompute *c =
        source.empty() ? nullptr
                       : zr_gpu_image_compute_create(gpu, source.c_str(), name, kinds.data(),
                                                     static_cast<int>(kinds.size()), ZR_GPU_TIMED_GLOW);
    if (!c)
        zlog_write(log_channel(), ZLOG_WARN, "the cinema compute pass %s cannot be made", name);
    return c;
}

ZrGpuImageProgram *make_shadowed_program(ZrGpuDevice *gpu, const char *name, int format, int blend,
                                         std::initializer_list<int> inputs) {
    const std::string source = program_source(name);
    const std::vector<int> kinds(inputs);
    ZrGpuImageProgram *p =
        source.empty()
            ? nullptr
            : zr_gpu_image_program_create_shadowed(gpu, source.c_str(), name, format, blend, kinds.data(),
                                                   static_cast<int>(kinds.size()), ZR_GPU_TIMED_GLOW);
    if (!p)
        zlog_write(log_channel(), ZLOG_WARN, "the cinema shadowed pass %s cannot be made", name);
    return p;
}

uint32_t groups_of(int dim, int size) {
    return static_cast<uint32_t>((std::max(dim, 1) + size - 1) / size);
}

void normalize3(float v[3]) {
    const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (len > 1e-6f) {
        v[0] /= len;
        v[1] /= len;
        v[2] /= len;
    } else {
        v[0] = 0.0f;
        v[1] = 1.0f;
        v[2] = 0.0f;
    }
}

} // namespace

std::string program_source(const char *name) {
    if (!name || !name[0])
        return std::string();
    const std::string all = zr_gpu_shader_cinema;
    const std::string marker = "// ---- program ";
    const std::string shared_marker = "// ---- shared ";
    auto next_section = [&](size_t from) {
        const size_t a = all.find(marker, from);
        const size_t b = all.find(shared_marker, from);
        return std::min(a, b);
    };
    const size_t first = next_section(0);
    const size_t at = all.find(marker + name + "\n");
    if (first == std::string::npos || at == std::string::npos)
        return std::string();
    size_t end = next_section(at + marker.size());
    if (end == std::string::npos)
        end = all.size();
    std::string out = all.substr(0, first);
    if (std::strcmp(name, "volumetric_shadowed") == 0) {
        const size_t shared = all.find(shared_marker + "cinema_shadow\n");
        if (shared != std::string::npos) {
            size_t shared_end = next_section(shared + shared_marker.size());
            if (shared_end == std::string::npos)
                shared_end = all.size();
            out += all.substr(shared, shared_end - shared);
        }
    }
    out += all.substr(at, end - at);
    return out;
}

struct State {
    /* Volumetric light pipelines and quarter-res textures. */
    bool vol_tried = false;
    bool vol_shadow_tried = false;
    ZrGpuImageProgram *vol_shadowed = nullptr;
    ZrGpuImageCompute *cs_volumetric = nullptr;
    ZrGpuImageCompute *cs_volumetric_temporal = nullptr;
    ZrGpuImageCompute *cs_volumetric_apply = nullptr;
    ZrGpuTexture *vol_raw = nullptr;
    ZrGpuTexture *vol_hist[2] = {};
    int vol_hist_idx = 0;
    bool vol_hist_valid = false;

    /* Depth-of-field bokeh pipelines and half-res + 1x1 focus textures. */
    bool dof_tried = false;
    ZrGpuImageCompute *cs_dof_autofocus = nullptr;
    ZrGpuImageCompute *cs_dof_coc = nullptr;
    ZrGpuImageCompute *cs_dof_bokeh = nullptr;
    ZrGpuImageCompute *cs_dof_composite = nullptr;
    ZrGpuTexture *dof_coc = nullptr;
    ZrGpuTexture *dof_bokeh = nullptr;
    ZrGpuTexture *dof_focus[2] = {};
    ZrGpuTexture *dummy_base = nullptr;
    int dof_focus_idx = 0;
    bool dof_focus_valid = false;

    /* Anamorphic lens flare pipelines and quarter-res textures. */
    bool flare_tried = false;
    ZrGpuImageCompute *cs_flare_extract = nullptr;
    ZrGpuImageCompute *cs_flare_streak = nullptr;
    ZrGpuImageCompute *cs_flare_apply = nullptr;
    ZrGpuTexture *flare_a = nullptr;
    ZrGpuTexture *flare_b = nullptr;

    /* Per-object motion blur pipelines and tile-max texture. */
    bool mb_tried = false;
    ZrGpuImageCompute *cs_mb_tile = nullptr;
    ZrGpuImageCompute *cs_mb_apply = nullptr;
    ZrGpuTexture *mb_tile = nullptr;

    /* Full-res RGBA16F ping-pong scratch targets (at most 2, allocated lazily). */
    ZrGpuTexture *scratch[2] = {};
    uint32_t scratch_idle[2] = {};

    /* Temporal camera history for reprojection, smooth focus pull, and cut detection. */
    bool camera_valid = false;
    ZrViewCamera camera_before = {};
    float projection_before[4] = {};
    uint64_t last_frame = 0;
    uint32_t frame_counter = 0;
};

namespace {

void release_volumetric(ZrGpuDevice *gpu, State *s) {
    free_texture(gpu, s->vol_raw);
    free_texture(gpu, s->vol_hist[0]);
    free_texture(gpu, s->vol_hist[1]);
    s->vol_hist_idx = 0;
    s->vol_hist_valid = false;
}

void release_dof(ZrGpuDevice *gpu, State *s) {
    free_texture(gpu, s->dof_coc);
    free_texture(gpu, s->dof_bokeh);
    free_texture(gpu, s->dof_focus[0]);
    free_texture(gpu, s->dof_focus[1]);
    free_texture(gpu, s->dummy_base);
    s->dof_focus_idx = 0;
    s->dof_focus_valid = false;
}

void release_flare(ZrGpuDevice *gpu, State *s) {
    free_texture(gpu, s->flare_a);
    free_texture(gpu, s->flare_b);
}

void release_motion_blur(ZrGpuDevice *gpu, State *s) {
    free_texture(gpu, s->mb_tile);
}

} // namespace

State *create() {
    return new State();
}

void release(ZrGpuDevice *gpu, State *s) {
    if (!s)
        return;
    release_volumetric(gpu, s);
    release_dof(gpu, s);
    release_flare(gpu, s);
    release_motion_blur(gpu, s);
    free_texture(gpu, s->scratch[0]);
    free_texture(gpu, s->scratch[1]);
    s->scratch_idle[0] = 0;
    s->scratch_idle[1] = 0;
    s->camera_valid = false;
    s->last_frame = 0;
}

void destroy(ZrGpuDevice *gpu, State *s) {
    if (!s)
        return;
    release(gpu, s);
    zr_gpu_image_program_destroy(gpu, s->vol_shadowed);
    for (ZrGpuImageCompute *c :
         {s->cs_volumetric, s->cs_volumetric_temporal, s->cs_volumetric_apply, s->cs_dof_autofocus, s->cs_dof_coc,
          s->cs_dof_bokeh, s->cs_dof_composite, s->cs_flare_extract, s->cs_flare_streak, s->cs_flare_apply,
          s->cs_mb_tile, s->cs_mb_apply})
        zr_gpu_image_compute_destroy(gpu, c);
    delete s;
}

bool has_textures(const State *s) {
    if (!s)
        return false;
    const ZrGpuTexture *all[] = {s->vol_raw,  s->vol_hist[0], s->vol_hist[1], s->dof_coc,     s->dof_bokeh,
                                 s->dof_focus[0], s->dof_focus[1], s->dummy_base, s->flare_a, s->flare_b,
                                 s->mb_tile,  s->scratch[0],  s->scratch[1]};
    for (const ZrGpuTexture *t : all) {
        if (t)
            return true;
    }
    return false;
}

bool apply(ZrGpuDevice *gpu, State *s, const Inputs &in) {
    if (!gpu || !s || !in.target)
        return false;
    const bool vol_on = in.volumetric_light != ZR_VOLUMETRIC_OFF;
    const bool dof_on = in.dof != ZR_DOF_OFF;
    const bool flare_on = in.lens_flare;
    const bool mb_on = in.motion_blur != ZR_MOTION_BLUR_OFF;
    if (!vol_on && !dof_on && !flare_on && !mb_on) {
        release(gpu, s);
        return false;
    }
    if (zr_gpu_texture_format(in.target) != ZR_GPU_FORMAT_RGBA16F)
        return false;

    int w = in.width, h = in.height;
    if (w <= 0 || h <= 0)
        zr_gpu_texture_size(in.target, &w, &h);
    if (w <= 0 || h <= 0)
        return false;
    const int space_w = in.space_width > 0 ? in.space_width : ZR_GAME_WIDTH;

    /* Release textures of any sub-effect that was turned off. */
    if (!vol_on)
        release_volumetric(gpu, s);
    if (!dof_on)
        release_dof(gpu, s);
    if (!flare_on)
        release_flare(gpu, s);
    if (!mb_on)
        release_motion_blur(gpu, s);

    /* Extract 3D view depth mapping, projection, active region and camera continuity when available. */
    ZrViewDepthMapping mapping = {};
    ViewProjection proj = {};
    bool view_ok = false;
    float region[4] = {0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h)};
    bool letterbox = false;
    if (in.view_valid && in.depth) {
        if (compute_view_projection(in.view, w, h, space_w, &proj) &&
            zr_views_depth_mapping(in.view.clip_matrix, in.view.screen_scale[2], in.view.screen_offset[2], &mapping) &&
            mapping.linear) {
            view_ok = true;
            const float to_x = static_cast<float>(w) / static_cast<float>(space_w);
            const float to_y = static_cast<float>(h) / static_cast<float>(ZR_GAME_HEIGHT);
            region[0] = std::clamp(proj.centre[0] - proj.half[0], 0.0f, static_cast<float>(w));
            region[1] = std::clamp(proj.centre[1] - proj.half[1], 0.0f, static_cast<float>(h));
            region[2] = std::clamp(proj.centre[0] + proj.half[0], 0.0f, static_cast<float>(w));
            region[3] = std::clamp(proj.centre[1] + proj.half[1], 0.0f, static_cast<float>(h));
            if (in.view.scissor[2] > 0 && in.view.scissor[3] > 0) {
                region[0] = std::max(region[0], in.view.scissor[0] * to_x);
                region[1] = std::max(region[1], in.view.scissor[1] * to_y);
                region[2] = std::min(region[2], (in.view.scissor[0] + in.view.scissor[2]) * to_x);
                region[3] = std::min(region[3], (in.view.scissor[1] + in.view.scissor[3]) * to_y);
            }
            const float reg_h = std::max(region[3] - region[1], 0.0f);
            letterbox = reg_h > 1.0f && reg_h < static_cast<float>(h) * 0.88f;
        }
    }

    const bool frame_skipped = in.frame != 0 && s->last_frame != 0 && in.frame != s->last_frame + 1;
    const bool cut_from_prev =
        view_ok && s->camera_valid && (frame_skipped || !zr_picture::camera_continues(s->camera_before, in.view.camera));
    const bool history_cut = !view_ok || !s->camera_valid || cut_from_prev;

    float to_world[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    float to_before[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    const bool matrices_ok = view_ok && camera_rows(in.view.camera, s->camera_before, to_world, to_before);

    const float prev_proj[4] = {s->projection_before[0], s->projection_before[1], s->projection_before[2],
                                s->projection_before[3]};
    s->frame_counter++;
    const float frame_phase = std::fmod(static_cast<float>(s->frame_counter & 63u) * 0.61803399f, 1.0f);
    const float dt = 1.0f / static_cast<float>(std::clamp(in.picture_rate > 0 ? in.picture_rate : 30, 15, 240));

    ZrGpuTexture *cur = in.target;
    int scratch_slot = 0;
    int writes = 0;
    auto next_dst = [&]() -> ZrGpuTexture * {
        ZrGpuTexture *t = sized(gpu, s->scratch[scratch_slot], w, h, ZR_GPU_FORMAT_RGBA16F, kScratchUsage);
        if (t) {
            scratch_slot ^= 1;
            writes++;
        }
        return t;
    };

    const int F = ZR_GPU_IMAGE_FLOAT;
    const int U = ZR_GPU_IMAGE_UNFILTERED;
    const int D = ZR_GPU_IMAGE_DEPTH;
    const int S16 = ZR_GPU_IMAGE_STORAGE_RGBA16F;

    /* ---- 1. Volumetric Light Shafts (#7) ---- */
    if (vol_on && view_ok && in.depth) {
        if (!s->vol_tried) {
            s->vol_tried = true;
            s->cs_volumetric = make_compute(gpu, "cs_volumetric", {F, D, S16});
            s->cs_volumetric_temporal = make_compute(gpu, "cs_volumetric_temporal", {F, F, S16});
            s->cs_volumetric_apply = make_compute(gpu, "cs_volumetric_apply", {U, D, U, S16});
        }
        const bool want_shadow = in.shadow_active && in.shadow && in.shadow->cascades > 0 && matrices_ok;
        if (want_shadow && !s->vol_shadow_tried) {
            s->vol_shadow_tried = true;
            s->vol_shadowed = make_shadowed_program(gpu, "volumetric_shadowed", ZR_GPU_FORMAT_RGBA16F,
                                                    ZR_GPU_IMAGE_REPLACE, {F, D});
        }
        const bool use_shadow = want_shadow && s->vol_shadowed != nullptr;
        if ((use_shadow || s->cs_volumetric) && s->cs_volumetric_temporal && s->cs_volumetric_apply) {
            const int qw = std::max(1, (w + 3) / 4);
            const int qh = std::max(1, (h + 3) / 4);
            int prev_qw = 0, prev_qh = 0;
            if (s->vol_hist[0])
                zr_gpu_texture_size(s->vol_hist[0], &prev_qw, &prev_qh);
            const bool vol_resized = prev_qw != qw || prev_qh != qh;
            ZrGpuTexture *vol_raw = sized(gpu, s->vol_raw, qw, qh, ZR_GPU_FORMAT_RGBA16F, kTargetStorageUsage);
            ZrGpuTexture *h0 = sized(gpu, s->vol_hist[0], qw, qh, ZR_GPU_FORMAT_RGBA16F, kStorageUsage);
            ZrGpuTexture *h1 = sized(gpu, s->vol_hist[1], qw, qh, ZR_GPU_FORMAT_RGBA16F, kStorageUsage);
            if (vol_raw && h0 && h1) {
                /* Primary directional light direction and tint in world space, then view space. */
                float l_world[3] = {0.25f, 0.85f, 0.45f};
                float l_color[3] = {0.88f, 0.92f, 1.00f};
                if (in.shadow && in.shadow->cascades > 0) {
                    l_world[0] = in.shadow->receive.direction[0];
                    l_world[1] = in.shadow->receive.direction[1];
                    l_world[2] = in.shadow->receive.direction[2];
                    const int key = std::clamp(in.shadow->light_key, 0, 2);
                    const float *lc = in.shadow->light_color[key];
                    const float peak = std::max({lc[0], lc[1], lc[2], 0.0f});
                    if (peak > 0.05f) {
                        const float norm = peak > 1.0f ? (1.0f / peak) : 1.0f;
                        l_color[0] = std::max(lc[0] * norm, 0.35f);
                        l_color[1] = std::max(lc[1] * norm, 0.35f);
                        l_color[2] = std::max(lc[2] * norm, 0.35f);
                    }
                }
                normalize3(l_world);
                const float *vm = in.view.camera.view;
                float l_view[3] = {vm[0] * l_world[0] + vm[4] * l_world[1] + vm[8] * l_world[2],
                                   vm[1] * l_world[0] + vm[5] * l_world[1] + vm[9] * l_world[2],
                                   vm[2] * l_world[0] + vm[6] * l_world[1] + vm[10] * l_world[2]};
                normalize3(l_view);

                const float steps = in.volumetric_light >= ZR_VOLUMETRIC_HIGH ? 24.0f : 12.0f;
                float p[64] = {};
                p[0] = mapping.k;
                p[1] = mapping.c;
                p[2] = static_cast<float>(w);
                p[3] = static_cast<float>(h);
                p[4] = proj.centre[0];
                p[5] = proj.centre[1];
                p[6] = proj.pixel[0];
                p[7] = proj.pixel[1];
                p[8] = region[0];
                p[9] = region[1];
                p[10] = region[2];
                p[11] = region[3];
                p[12] = l_view[0];
                p[13] = l_view[1];
                p[14] = l_view[2];
                p[15] = steps;
                p[16] = l_color[0];
                p[17] = l_color[1];
                p[18] = l_color[2];
                p[19] = frame_phase;
                p[32] = 48.0f;                                          /* max_dist */
                p[33] = use_shadow ? 0.075f : 0.12f;                    /* intensity (linear light) */
                p[34] = 0.76f;                                          /* anisotropy g */

                if (use_shadow) {
                    std::memcpy(&p[20], to_world, sizeof(to_world));
                    ZrGpuTexture *inputs[2] = {cur, in.depth};
                    zr_gpu_image_pass(gpu, s->vol_shadowed, vol_raw, inputs, p, sizeof(p));
                } else {
                    const float reg_u0 = std::clamp(region[0] / static_cast<float>(w), 0.0f, 1.0f);
                    const float reg_v0 = std::clamp(region[1] / static_cast<float>(h), 0.0f, 1.0f);
                    const float reg_u1 = std::clamp(region[2] / static_cast<float>(w), reg_u0, 1.0f);
                    const float reg_v1 = std::clamp(region[3] / static_cast<float>(h), reg_v0, 1.0f);
                    const float t_front = std::clamp((-l_view[2]) / 0.25f, 0.0f, 1.0f);
                    const float light_front_fade = t_front * t_front * (3.0f - 2.0f * t_front);
                    float light_uv[2] = {
                        std::clamp(0.5f * (reg_u0 + reg_u1), reg_u0, reg_u1),
                        std::clamp(reg_v0 + 0.08f * (reg_v1 - reg_v0), reg_v0, reg_v1),
                    };
                    if (l_view[2] < -1e-4f) {
                        const float inv_z = 1.0f / std::max(-l_view[2], 0.05f);
                        const float px = l_view[0] * inv_z / proj.pixel[0] + proj.centre[0];
                        const float py = -l_view[1] * inv_z / proj.pixel[1] + proj.centre[1];
                        light_uv[0] = std::clamp(px / static_cast<float>(w), reg_u0 - 0.35f, reg_u1 + 0.35f);
                        light_uv[1] = std::clamp(py / static_cast<float>(h), reg_v0 - 0.35f, reg_v1 + 0.35f);
                    }
                    p[20] = light_uv[0];
                    p[21] = light_uv[1];
                    p[22] = light_front_fade;
                    ZrGpuTexture *tex[3] = {cur, in.depth, vol_raw};
                    zr_gpu_image_compute_dispatch(gpu, s->cs_volumetric, tex, p, sizeof(p), groups_of(qw, 8),
                                                  groups_of(qh, 8), 1);
                }

                /* Temporal reprojection + variance-clamped accumulation. */
                const int prev_idx = s->vol_hist_idx;
                const int curr_idx = prev_idx ^ 1;
                const bool vol_cut = history_cut || vol_resized || !s->vol_hist_valid || !matrices_ok;
                float tp[64] = {};
                tp[0] = static_cast<float>(qw);
                tp[1] = static_cast<float>(qh);
                tp[2] = static_cast<float>(w);
                tp[3] = static_cast<float>(h);
                tp[4] = proj.centre[0];
                tp[5] = proj.centre[1];
                tp[6] = proj.pixel[0];
                tp[7] = proj.pixel[1];
                tp[8] = prev_proj[0];
                tp[9] = prev_proj[1];
                tp[10] = prev_proj[2];
                tp[11] = prev_proj[3];
                std::memcpy(&tp[12], to_world, sizeof(to_world));
                std::memcpy(&tp[24], to_before, sizeof(to_before));
                tp[36] = vol_cut ? 1.0f : 0.0f;
                tp[37] = 0.18f;
                ZrGpuTexture *t_tex[3] = {vol_raw, s->vol_hist[prev_idx], s->vol_hist[curr_idx]};
                zr_gpu_image_compute_dispatch(gpu, s->cs_volumetric_temporal, t_tex, tp, sizeof(tp), groups_of(qw, 8),
                                              groups_of(qh, 8), 1);
                s->vol_hist_idx = curr_idx;
                s->vol_hist_valid = true;

                /* Bilateral depth-aware upsample and additive composite. */
                if (ZrGpuTexture *dst = next_dst()) {
                    float ap[64] = {};
                    ap[0] = mapping.k;
                    ap[1] = mapping.c;
                    ap[2] = static_cast<float>(w);
                    ap[3] = static_cast<float>(h);
                    ap[4] = region[0];
                    ap[5] = region[1];
                    ap[6] = region[2];
                    ap[7] = region[3];
                    ap[8] = in.dither ? 1.0f : 0.0f;
                    ZrGpuTexture *a_tex[4] = {cur, in.depth, s->vol_hist[curr_idx], dst};
                    zr_gpu_image_compute_dispatch(gpu, s->cs_volumetric_apply, a_tex, ap, sizeof(ap), groups_of(w, 8),
                                                  groups_of(h, 8), 1);
                    cur = dst;
                }
            }
        }
    }

    /* ---- 2. Per-Object Motion Blur (#10) ---- */
    if (mb_on && view_ok && in.motion && in.depth && !history_cut) {
        if (!s->mb_tried) {
            s->mb_tried = true;
            s->cs_mb_tile = make_compute(gpu, "cs_mb_tile", {U, S16});
            s->cs_mb_apply = make_compute(gpu, "cs_mb_apply", {F, D, U, U, S16});
        }
        if (s->cs_mb_tile && s->cs_mb_apply) {
            const int tw = std::max(1, (w + 15) / 16);
            const int th = std::max(1, (h + 15) / 16);
            ZrGpuTexture *tile = sized(gpu, s->mb_tile, tw, th, ZR_GPU_FORMAT_RGBA16F, kStorageUsage);
            if (tile) {
                const float shutter = 0.5f;
                const float max_radius = 16.0f;
                float tp[64] = {};
                tp[0] = static_cast<float>(w);
                tp[1] = static_cast<float>(h);
                tp[2] = shutter;
                tp[3] = max_radius;
                tp[4] = region[0];
                tp[5] = region[1];
                tp[6] = region[2];
                tp[7] = region[3];
                ZrGpuTexture *t_tex[2] = {in.motion, tile};
                zr_gpu_image_compute_dispatch(gpu, s->cs_mb_tile, t_tex, tp, sizeof(tp), static_cast<uint32_t>(tw),
                                              static_cast<uint32_t>(th), 1);

                if (ZrGpuTexture *dst = next_dst()) {
                    float ap[64] = {};
                    ap[0] = static_cast<float>(w);
                    ap[1] = static_cast<float>(h);
                    ap[2] = shutter;
                    ap[3] = max_radius;
                    ap[4] = in.motion_blur >= ZR_MOTION_BLUR_HIGH ? 13.0f : 7.0f;
                    ap[5] = frame_phase;
                    ap[8] = region[0];
                    ap[9] = region[1];
                    ap[10] = region[2];
                    ap[11] = region[3];
                    ZrGpuTexture *a_tex[5] = {cur, in.depth, in.motion, tile, dst};
                    zr_gpu_image_compute_dispatch(gpu, s->cs_mb_apply, a_tex, ap, sizeof(ap), groups_of(w, 8),
                                                  groups_of(h, 8), 1);
                    cur = dst;
                }
            }
        }
    }

    /* ---- 3. Depth of Field Bokeh HDR (#8) ---- */
    if (dof_on && view_ok && in.depth) {
        if (!s->dof_tried) {
            s->dof_tried = true;
            s->cs_dof_autofocus = make_compute(gpu, "cs_dof_autofocus", {D, U, U, S16});
            s->cs_dof_coc = make_compute(gpu, "cs_dof_coc", {U, D, U, S16});
            s->cs_dof_bokeh = make_compute(gpu, "cs_dof_bokeh", {F, U, S16});
            s->cs_dof_composite = make_compute(gpu, "cs_dof_composite", {U, D, F, U, S16});
        }
        if (s->cs_dof_autofocus && s->cs_dof_coc && s->cs_dof_bokeh && s->cs_dof_composite) {
            const int hw = std::max(1, (w + 1) / 2);
            const int hh = std::max(1, (h + 1) / 2);
            ZrGpuTexture *coc = sized(gpu, s->dof_coc, hw, hh, ZR_GPU_FORMAT_RGBA16F, kStorageUsage);
            ZrGpuTexture *bokeh = sized(gpu, s->dof_bokeh, hw, hh, ZR_GPU_FORMAT_RGBA16F, kStorageUsage);
            ZrGpuTexture *f0 = sized(gpu, s->dof_focus[0], 1, 1, ZR_GPU_FORMAT_RGBA16F, kStorageUsage);
            ZrGpuTexture *f1 = sized(gpu, s->dof_focus[1], 1, 1, ZR_GPU_FORMAT_RGBA16F, kStorageUsage);
            ZrGpuTexture *base_tex = in.base;
            if (!base_tex) {
                if (!s->dummy_base) {
                    s->dummy_base = zr_gpu_texture_try_create(gpu, 1, 1, ZR_GPU_FORMAT_RGBA8,
                                                              ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_DEST);
                    if (s->dummy_base) {
                        const uint8_t zero[4] = {0, 0, 0, 0};
                        zr_gpu_texture_write(gpu, s->dummy_base, 0, 0, 1, 1, zero);
                    }
                }
                base_tex = s->dummy_base;
            }
            if (coc && bokeh && f0 && f1 && base_tex) {
                const int prev_f = s->dof_focus_idx;
                const int curr_f = prev_f ^ 1;
                const bool narrow_fov = in.view.camera.tan_half_fov > 0.0f && in.view.camera.tan_half_fov < 0.34f;
                const float cutscene_hint = (letterbox || narrow_fov) ? 1.0f : 0.0f;
                const bool dof_cut = history_cut || !s->dof_focus_valid;

                /* Smart auto-focus (single 8x8 workgroup). */
                float af[64] = {};
                af[0] = mapping.k;
                af[1] = mapping.c;
                af[2] = static_cast<float>(w);
                af[3] = static_cast<float>(h);
                af[4] = region[0];
                af[5] = region[1];
                af[6] = region[2];
                af[7] = region[3];
                af[8] = dof_cut ? 1.0f : 0.0f;
                af[9] = dt;
                af[10] = static_cast<float>(in.dof);
                af[11] = cutscene_hint;
                ZrGpuTexture *af_tex[4] = {in.depth, base_tex, s->dof_focus[prev_f], s->dof_focus[curr_f]};
                zr_gpu_image_compute_dispatch(gpu, s->cs_dof_autofocus, af_tex, af, sizeof(af), 1, 1, 1);
                s->dof_focus_idx = curr_f;
                s->dof_focus_valid = true;

                /* Scale bokeh gently with resolution (480p through 4K) for subtle, cinematic depth. */
                const float res_scale = std::clamp(static_cast<float>(h) / 720.0f, 0.75f, 3.0f);
                const float max_coc = 4.5f * res_scale;
                const float aperture = 5.2f * res_scale;

                /* Half-res CoC + foreground-safe HDR color preparation. */
                float cp[64] = {};
                cp[0] = mapping.k;
                cp[1] = mapping.c;
                cp[2] = static_cast<float>(w);
                cp[3] = static_cast<float>(h);
                cp[4] = region[0];
                cp[5] = region[1];
                cp[6] = region[2];
                cp[7] = region[3];
                cp[8] = max_coc;
                cp[9] = aperture;
                ZrGpuTexture *c_tex[4] = {cur, in.depth, s->dof_focus[curr_f], coc};
                zr_gpu_image_compute_dispatch(gpu, s->cs_dof_coc, c_tex, cp, sizeof(cp), groups_of(hw, 8),
                                              groups_of(hh, 8), 1);

                /* Half-res physical circular bokeh gather (UV bounds inset to valid coc_tex centers). */
                const int q_min_x = std::clamp(static_cast<int>(std::ceil((region[0] - 1.0f) * 0.5f)), 0, hw - 1);
                const int q_min_y = std::clamp(static_cast<int>(std::ceil((region[1] - 1.0f) * 0.5f)), 0, hh - 1);
                const int q_max_x = std::clamp(static_cast<int>(std::floor((region[2] - 1.0f) * 0.5f)), q_min_x, hw - 1);
                const int q_max_y = std::clamp(static_cast<int>(std::floor((region[3] - 1.0f) * 0.5f)), q_min_y, hh - 1);
                const float inv_hw = 1.0f / static_cast<float>(hw);
                const float inv_hh = 1.0f / static_cast<float>(hh);
                float bp[64] = {};
                bp[0] = static_cast<float>(hw);
                bp[1] = static_cast<float>(hh);
                bp[2] = max_coc;
                bp[4] = (static_cast<float>(q_min_x) + 0.5f) * inv_hw;
                bp[5] = (static_cast<float>(q_min_y) + 0.5f) * inv_hh;
                bp[6] = (static_cast<float>(q_max_x) + 0.5f) * inv_hw;
                bp[7] = (static_cast<float>(q_max_y) + 0.5f) * inv_hh;
                ZrGpuTexture *b_tex[3] = {coc, s->dof_focus[curr_f], bokeh};
                zr_gpu_image_compute_dispatch(gpu, s->cs_dof_bokeh, b_tex, bp, sizeof(bp), groups_of(hw, 8),
                                              groups_of(hh, 8), 1);

                /* Full-res silhouette-protected composite. */
                if (ZrGpuTexture *dst = next_dst()) {
                    ZrGpuTexture *comp_tex[5] = {cur, in.depth, bokeh, s->dof_focus[curr_f], dst};
                    zr_gpu_image_compute_dispatch(gpu, s->cs_dof_composite, comp_tex, cp, sizeof(cp), groups_of(w, 8),
                                                  groups_of(h, 8), 1);
                    cur = dst;
                }
            }
        }
    }

    /* ---- 4. Anamorphic Lens Flare (#9) ---- */
    if (flare_on && view_ok) {
        if (!s->flare_tried) {
            s->flare_tried = true;
            s->cs_flare_extract = make_compute(gpu, "cs_flare_extract", {F, S16});
            s->cs_flare_streak = make_compute(gpu, "cs_flare_streak", {F, S16});
            s->cs_flare_apply = make_compute(gpu, "cs_flare_apply", {U, F, S16});
        }
        if (s->cs_flare_extract && s->cs_flare_streak && s->cs_flare_apply) {
            const int qw = std::max(1, (w + 3) / 4);
            const int qh = std::max(1, (h + 3) / 4);
            ZrGpuTexture *fa = sized(gpu, s->flare_a, qw, qh, ZR_GPU_FORMAT_RGBA16F, kStorageUsage);
            ZrGpuTexture *fb = sized(gpu, s->flare_b, qw, qh, ZR_GPU_FORMAT_RGBA16F, kStorageUsage);
            if (fa && fb) {
                const float reg_u0 = std::clamp(region[0] / static_cast<float>(w), 0.0f, 1.0f);
                const float reg_v0 = std::clamp(region[1] / static_cast<float>(h), 0.0f, 1.0f);
                const float reg_u1 = std::clamp(region[2] / static_cast<float>(w), reg_u0, 1.0f);
                const float reg_v1 = std::clamp(region[3] / static_cast<float>(h), reg_v0, 1.0f);

                /* Extract only intense HDR highlight hotspots (luma_lin > 1.35) so normal bright signs,
                 * walls and floors never flare while blazing energy beams, thrusters and explosions glint subtly. */
                float ep[64] = {};
                ep[0] = static_cast<float>(qw);
                ep[1] = static_cast<float>(qh);
                ep[2] = 1.35f;
                ep[3] = 3.0f;
                ep[4] = reg_u0;
                ep[5] = reg_v0;
                ep[6] = reg_u1;
                ep[7] = reg_v1;
                ZrGpuTexture *e_tex[2] = {cur, fa};
                zr_gpu_image_compute_dispatch(gpu, s->cs_flare_extract, e_tex, ep, sizeof(ep), groups_of(qw, 8),
                                              groups_of(qh, 8), 1);

                /* Pass 1: continuous overlapping tight horizontal streak (21 taps, gap-free). */
                const float f_scale = std::clamp(static_cast<float>(qw) / 480.0f, 0.75f, 2.0f);
                float sp1[64] = {};
                sp1[0] = static_cast<float>(qw);
                sp1[1] = static_cast<float>(qh);
                sp1[2] = 1.1f * f_scale;
                sp1[3] = 0.0f;
                sp1[4] = reg_u0;
                sp1[5] = reg_v0;
                sp1[6] = reg_u1;
                sp1[7] = reg_v1;
                ZrGpuTexture *s1_tex[2] = {fa, fb};
                zr_gpu_image_compute_dispatch(gpu, s->cs_flare_streak, s1_tex, sp1, sizeof(sp1), groups_of(qw, 8),
                                              groups_of(qh, 8), 1);

                /* Pass 2: wide gap-free horizontal stretch (25 taps overlapping pass 1) + 2 subtle ghosts. */
                float sp2[64] = {};
                sp2[0] = static_cast<float>(qw);
                sp2[1] = static_cast<float>(qh);
                sp2[2] = 3.6f * f_scale;
                sp2[3] = 1.0f;
                sp2[4] = reg_u0;
                sp2[5] = reg_v0;
                sp2[6] = reg_u1;
                sp2[7] = reg_v1;
                ZrGpuTexture *s2_tex[2] = {fb, fa};
                zr_gpu_image_compute_dispatch(gpu, s->cs_flare_streak, s2_tex, sp2, sizeof(sp2), groups_of(qw, 8),
                                              groups_of(qh, 8), 1);

                /* Full-res linear-light additive HDR composite (subtle, non-blinding cinema glint). */
                if (ZrGpuTexture *dst = next_dst()) {
                    float ap[64] = {};
                    ap[0] = static_cast<float>(w);
                    ap[1] = static_cast<float>(h);
                    ap[2] = 0.09f;
                    ap[4] = region[0];
                    ap[5] = region[1];
                    ap[6] = region[2];
                    ap[7] = region[3];
                    ZrGpuTexture *a_tex[3] = {cur, fa, dst};
                    zr_gpu_image_compute_dispatch(gpu, s->cs_flare_apply, a_tex, ap, sizeof(ap), groups_of(w, 8),
                                                  groups_of(h, 8), 1);
                    cur = dst;
                }
            }
        }
    }

    /* Hysteresis-gated release of idle ping-pong scratch slots to avoid VRAM thrashing on brief
     * single-frame drops (camera cuts / 2D screens); immediate release remains in release(). */
    constexpr uint32_t kScratchIdleFrames = 90;
    for (int slot = 0; slot < 2; slot++) {
        if (writes > slot) {
            s->scratch_idle[slot] = 0;
        } else if (s->scratch[slot]) {
            if (++s->scratch_idle[slot] >= kScratchIdleFrames) {
                free_texture(gpu, s->scratch[slot]);
                s->scratch_idle[slot] = 0;
            }
        } else {
            s->scratch_idle[slot] = 0;
        }
    }
    if (cur != in.target)
        zr_gpu_copy(gpu, cur, in.target);

    if (view_ok) {
        s->camera_before = in.view.camera;
        s->projection_before[0] = proj.centre[0];
        s->projection_before[1] = proj.centre[1];
        s->projection_before[2] = proj.pixel[0];
        s->projection_before[3] = proj.pixel[1];
        s->camera_valid = true;
    } else {
        s->camera_valid = false;
    }
    s->last_frame = in.frame;
    return writes > 0;
}

} // namespace zr_cinema
