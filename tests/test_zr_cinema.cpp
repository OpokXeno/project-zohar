/* Optional cinematic HDR post-processing (zr_cinema.h): shader section loading, direct GPU pass
 * verification with all 4 effects active (volumetric_light=high, dof=on, lens_flare=on,
 * motion_blur=high), finite non-NaN RGBA16F output, clean resource release when toggled off, and
 * end-to-end ZrContext frame execution keeping ZR_LAYER_INTERFACE UI crisp. */
#include "zr_cinema.h"
#include "zr_views_internal.h"
#include "zr_vstage.h"

#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zr_gpu.h"
#include "zohar/zr_scene.h"
#include "ztest.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

uint16_t float_to_half_bits(float v) {
    uint32_t f = 0;
    std::memcpy(&f, &v, sizeof(f));
    const uint32_t sign = (f >> 16) & 0x8000u;
    const int exp = static_cast<int>((f >> 23) & 0xffu) - 127 + 15;
    const uint32_t mant = f & 0x7fffffu;
    if (exp <= 0)
        return static_cast<uint16_t>(sign);
    if (exp >= 31)
        return static_cast<uint16_t>(sign | 0x7c00u);
    return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exp) << 10) | (mant >> 13));
}

float half_bits_to_float(uint16_t h) {
    const uint32_t sign = static_cast<uint32_t>(h & 0x8000u) << 16;
    const uint32_t exp = (h >> 10) & 0x1fu;
    const uint32_t mant = h & 0x3ffu;
    uint32_t f = 0;
    if (exp == 0) {
        if (mant != 0) {
            float v = std::ldexp(static_cast<float>(mant), -24);
            return sign ? -v : v;
        }
        f = sign;
    } else if (exp == 31) {
        f = sign | 0x7f800000u | (mant << 13);
    } else {
        f = sign | ((exp - 15u + 127u) << 23) | (mant << 13);
    }
    float out = 0.0f;
    std::memcpy(&out, &f, sizeof(out));
    return out;
}

ZrViewParams make_test_view() {
    ZrViewParams view = {};
    view.camera.flags = ZR_VIEW_CAMERA_VALID;
    view.camera.guard = 1.0f;
    view.camera.tan_half_fov = 0.45f;
    view.camera.aspect = 4.0f / 3.0f;
    view.camera.view[0] = view.camera.view[5] = view.camera.view[10] = view.camera.view[15] = 1.0f;
    view.clip_matrix[0] = view.clip_matrix[5] = 1.0f;
    view.clip_matrix[10] = -1.0f;
    view.clip_matrix[11] = -1.0f;
    view.clip_matrix[14] = -2.0f;
    view.screen_scale[0] = 256.0f;
    view.screen_scale[1] = -224.0f;
    view.screen_scale[2] = -8388608.0f;
    view.screen_offset[0] = 256.0f;
    view.screen_offset[1] = 224.0f;
    view.screen_offset[2] = 8388608.0f;
    return view;
}

void test_program_sources() {
    const char *names[] = {"volumetric_shadowed", "cs_volumetric",    "cs_volumetric_temporal", "cs_volumetric_apply",
                           "cs_dof_autofocus",    "cs_dof_coc",       "cs_dof_bokeh",           "cs_dof_composite",
                           "cs_flare_extract",    "cs_flare_streak",  "cs_flare_apply",         "cs_mb_tile",
                           "cs_mb_apply"};
    for (const char *name : names) {
        std::string src = zr_cinema::program_source(name);
        ZTEST_CHECK(!src.empty());
        ZTEST_CHECK(src.find(name) != std::string::npos);
    }
    ZTEST_CHECK(zr_cinema::program_source("volumetric_shadowed").find("shadow_map") != std::string::npos);
    ZTEST_CHECK(zr_cinema::program_source("cs_volumetric").find("shadow_map") == std::string::npos);
    ZTEST_CHECK(zr_cinema::program_source("nonexistent_pass").empty());
}

void test_cinema_gpu(ZrGpuDevice *dev) {
    const int w = 128, h = 128;
    const int target_usage =
        ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE | ZR_GPU_USAGE_COPY_DEST;
    ZrGpuTexture *target = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RGBA16F, target_usage);
    ZrGpuTexture *depth =
        zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_DEPTH24_STENCIL8, ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED);
    ZrGpuTexture *motion = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RG16F,
                                                 ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_DEST);
    ZrGpuTexture *base =
        zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RGBA8, ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_DEST);
    ZTEST_CHECK(target && depth && motion && base);
    if (!target || !depth || !motion || !base)
        return;

    /* Populate synthetic depth: far background wall (z = 22), closer sharp foreground character at
     * center (z = 4), open sky strip at top (z = 0). */
    ZrGpuClear clear = {};
    clear.clear_color = clear.clear_depth = clear.clear_mask = true;
    clear.r = 0.0f;
    clear.g = 0.0f;
    clear.b = 0.0f;
    clear.a = 1.0f;
    clear.z = 0;
    zr_gpu_pass_begin(dev, target, depth, &clear);
    ZrGpuPipelineDesc pdesc = {};
    pdesc.color_mask = ZR_COLOR_MASK_RGB | ZR_COLOR_MASK_ALPHA;
    pdesc.has_depth = 1;
    pdesc.depth_test = ZR_DEPTH_ALWAYS;
    pdesc.depth_write = 1;
    pdesc.color_format = 1; /* RGBA16F */
    ZrGpuPipeline *pipe = zr_gpu_pipeline_get(dev, &pdesc);
    auto draw_depth_quad = [&](float x0, float y0, float x1, float y1, float dist) {
        const float z = dist > 0.0f ? static_cast<float>(16777216.0 / static_cast<double>(dist)) : 0.0f;
        ZrGpuVertex v[6] = {{x0, y0, z, 1, 0, 0, 100, 100, 100, 128, 1}, {x1, y0, z, 1, 0, 0, 100, 100, 100, 128, 1},
                            {x0, y1, z, 1, 0, 0, 100, 100, 100, 128, 1}, {x0, y1, z, 1, 0, 0, 100, 100, 100, 128, 1},
                            {x1, y0, z, 1, 0, 0, 100, 100, 100, 128, 1}, {x1, y1, z, 1, 0, 0, 100, 100, 100, 128, 1}};
        uint32_t first = zr_gpu_vertices(dev, v, 6);
        ZrGpuDrawParams p = {};
        p.tfx = ZR_TFX_MODULATE;
        p.alpha_test = ZR_ATEST_ALWAYS;
        p.fix = 128;
        zr_gpu_draw(dev, pipe, nullptr, 0, first, 6, &p);
    };
    draw_depth_quad(0, 24, static_cast<float>(w), static_cast<float>(h), 22.0f);
    draw_depth_quad(44, 44, 84, 84, 4.0f);
    zr_gpu_pass_end(dev);
    zr_gpu_flush(dev);

    /* Upload rich HDR RGBA16F image: bright sky at top, mid background, foreground character,
     * intense HDR thruster hotspot (6.0, 4.0, 2.0) at (24, 64), and bright moving bar at x in [96, 108]. */
    std::vector<uint16_t> hdr_pixels(static_cast<size_t>(w) * h * 4, 0);
    std::vector<uint16_t> motion_pixels(static_cast<size_t>(w) * h * 2, 0);
    std::vector<uint8_t> base_pixels(static_cast<size_t>(w) * h * 4, 0);
    const uint16_t vx16 = float_to_half_bits(16.0f);
    const uint16_t v0 = float_to_half_bits(0.0f);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            float r = 0.12f, g = 0.14f, b = 0.18f, a = 1.0f;
            uint8_t ba = 128;
            if (y < 24) {
                r = 1.6f;
                g = 1.7f;
                b = 2.0f;
                ba = 0;
            } else if (x >= 44 && x < 84 && y >= 44 && y < 84) {
                r = 0.65f;
                g = 0.35f;
                b = 0.25f;
                ba = 255; /* character/object pixel for DoF auto-focus */
            } else if (x >= 20 && x < 28 && y >= 60 && y < 68) {
                r = 6.0f;
                g = 4.0f;
                b = 2.0f; /* intense HDR highlight > 1.15 for anamorphic lens flare */
            } else if (x >= 96 && x < 108 && y >= 40 && y < 96) {
                r = 0.9f;
                g = 0.8f;
                b = 0.2f;
            }
            const size_t idx4 = (static_cast<size_t>(y) * w + x) * 4;
            hdr_pixels[idx4 + 0] = float_to_half_bits(r);
            hdr_pixels[idx4 + 1] = float_to_half_bits(g);
            hdr_pixels[idx4 + 2] = float_to_half_bits(b);
            hdr_pixels[idx4 + 3] = float_to_half_bits(a);
            base_pixels[idx4 + 0] = 128;
            base_pixels[idx4 + 1] = 128;
            base_pixels[idx4 + 2] = 128;
            base_pixels[idx4 + 3] = ba;

            const size_t idx2 = (static_cast<size_t>(y) * w + x) * 2;
            const bool moving = (x >= 96 && x < 108 && y >= 40 && y < 96);
            motion_pixels[idx2 + 0] = moving ? vx16 : v0;
            motion_pixels[idx2 + 1] = v0;
        }
    }
    zr_gpu_texture_write_packed(dev, motion, 0, 0, w, h, motion_pixels.data());
    zr_gpu_texture_write(dev, base, 0, 0, w, h, base_pixels.data());

    zr_cinema::State *state = zr_cinema::create();
    ZTEST_CHECK(state != nullptr);
    ZTEST_CHECK(!zr_cinema::has_textures(state));
    const uint64_t errors_before = zr_gpu_error_count(dev);

    /* All 4 off: zero allocations and no work. */
    zr_cinema::Inputs off_in;
    off_in.target = target;
    off_in.depth = depth;
    off_in.width = w;
    off_in.height = h;
    ZTEST_CHECK(!zr_cinema::apply(dev, state, off_in));
    ZTEST_CHECK(!zr_cinema::has_textures(state));

    /* All 4 active at high quality for 2 consecutive frames (exercises temporal reprojection & focus pull). */
    ZrViewParams view = make_test_view();
    for (uint64_t frame = 1; frame <= 2; frame++) {
        zr_gpu_texture_write_packed(dev, target, 0, 0, w, h, hdr_pixels.data());
        zr_cinema::Inputs in;
        in.target = target;
        in.depth = depth;
        in.motion = motion;
        in.base = base;
        in.view = view;
        in.view_valid = true;
        in.width = w;
        in.height = h;
        in.space_width = ZR_GAME_WIDTH;
        in.volumetric_light = ZR_VOLUMETRIC_HIGH;
        in.dof = ZR_DOF_ON;
        in.lens_flare = true;
        in.motion_blur = ZR_MOTION_BLUR_HIGH;
        in.dither = true;
        in.hdr = true;
        in.picture_rate = 60;
        in.frame = frame;
        ZTEST_CHECK(zr_cinema::apply(dev, state, in));
        if (frame == 1)
            zr_gpu_flush(dev);
    }
    ZTEST_CHECK(zr_cinema::has_textures(state));

    std::vector<uint16_t> out_raw(static_cast<size_t>(w) * h * 4, 0);
    ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, target, 0, 0, w, h, out_raw.data()), Z_OK);
    int non_finite = 0;
    for (size_t i = 0; i < out_raw.size(); i++) {
        const float v = half_bits_to_float(out_raw[i]);
        if (!std::isfinite(v) || v < 0.0f)
            non_finite++;
    }
    ZTEST_CHECK_EQ(non_finite, 0);

    auto rgb_at = [&](int x, int y, float out[3]) {
        const size_t idx = (static_cast<size_t>(y) * w + x) * 4;
        out[0] = half_bits_to_float(out_raw[idx + 0]);
        out[1] = half_bits_to_float(out_raw[idx + 1]);
        out[2] = half_bits_to_float(out_raw[idx + 2]);
    };
    float flare_side[3] = {}, quiet_bg[3] = {}, center_fg[3] = {};
    rgb_at(36, 64, flare_side); /* horizontally beside the HDR hotspot at x=20..28, y=60..68 */
    rgb_at(10, 118, quiet_bg);  /* far from hotspot */
    rgb_at(64, 64, center_fg);  /* in-focus foreground character */
    std::printf("cinema gpu: flare_side=(%.3f,%.3f,%.3f) quiet=(%.3f,%.3f,%.3f) fg=(%.3f,%.3f,%.3f)\n", flare_side[0],
                flare_side[1], flare_side[2], quiet_bg[0], quiet_bg[1], quiet_bg[2], center_fg[0], center_fg[1],
                center_fg[2]);
    /* Horizontal anamorphic streak raises blue/cyan energy beside the HDR hotspot (even after DoF). */
    ZTEST_CHECK(flare_side[2] > quiet_bg[2] + 0.01f);
    /* In-focus character retains its distinct warm reddish hue without being washed out. */
    ZTEST_CHECK(center_fg[0] > center_fg[2]);

    auto check_finite = [&](const std::vector<uint16_t> &raw) {
        int bad = 0;
        for (uint16_t bits : raw) {
            const float v = half_bits_to_float(bits);
            if (!std::isfinite(v) || v < 0.0f)
                bad++;
        }
        return bad;
    };

    /* ---- Standalone 1: Unshadowed volumetric_light = HIGH (shadow_active = false) ---- */
    {
        zr_cinema::release(dev, state);
        zr_gpu_texture_write_packed(dev, target, 0, 0, w, h, hdr_pixels.data());
        /* Rotate camera 180 deg around Y so the view looks toward the default directional light
         * (l_view.z < 0), activating the screen-space light-shaft raymarch from the bright sky. */
        ZrViewParams vol_view = view;
        vol_view.camera.view[0] = -1.0f;
        vol_view.camera.view[10] = -1.0f;
        zr_cinema::Inputs vin;
        vin.target = target;
        vin.depth = depth;
        vin.view = vol_view;
        vin.view_valid = true;
        vin.width = w;
        vin.height = h;
        vin.space_width = ZR_GAME_WIDTH;
        vin.volumetric_light = ZR_VOLUMETRIC_HIGH;
        vin.shadow_active = false;
        vin.frame = 10;
        ZTEST_CHECK(zr_cinema::apply(dev, state, vin));
        ZTEST_CHECK_EQ(zr_gpu_error_count(dev), 0u);
        ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, target, 0, 0, w, h, out_raw.data()), Z_OK);
        ZTEST_CHECK_EQ(check_finite(out_raw), 0);
        float vol_px[3] = {};
        rgb_at(64, 28, vol_px); /* background z=22 just below the bright sky strip (input 0.12,0.14,0.18) */
        std::printf("cinema standalone vol(unshadowed): (%.3f,%.3f,%.3f)\n", vol_px[0], vol_px[1], vol_px[2]);
        ZTEST_CHECK(vol_px[0] > 0.14f && vol_px[1] > 0.16f && vol_px[2] > 0.20f);
    }

    /* ---- Standalone 2: Shadowed volumetric_light = HIGH (shadow_active = true) ---- */
    if (zr_gpu_shadows_supported(dev)) {
        ZrGpuShadowMap *smap = zr_gpu_shadow_map_create(dev, 64, 1);
        ZTEST_CHECK(smap != nullptr);
        if (smap) {
            ZrGpuLighting lit = {};
            lit.direction[0][0] = 0.0f;
            lit.direction[0][1] = 0.2f;
            lit.direction[0][2] = -0.9798f;
            lit.color[0][0] = lit.color[0][1] = lit.color[0][2] = 1.0f;
            zr_gpu_lighting(dev, &lit, 1);

            /* Orthographic cascade mapping view rays (x,y in [-13,13], z in [-22,0]) into (0, 1). */
            zr_shadow::Frame sframe;
            sframe.size = 64;
            sframe.cascades = 1;
            sframe.receive.direction[0] = 0.0f;
            sframe.receive.direction[1] = 0.2f;
            sframe.receive.direction[2] = -0.9798f;
            sframe.receive.cascades = 1.0f;
            sframe.receive.size = 64.0f;
            sframe.receive.up = 1.0f;
            sframe.receive.matrix[0][0] = 1.0f / 30.0f;
            sframe.receive.matrix[0][5] = 1.0f / 30.0f;
            sframe.receive.matrix[0][10] = -1.0f / 30.0f;
            sframe.receive.matrix[0][14] = 0.05f;
            sframe.receive.matrix[0][15] = 1.0f;
            sframe.receive.texel[0][2] = 0.001f;
            sframe.light_key = 0;
            sframe.light_color[0][0] = 1.0f;
            sframe.light_color[0][1] = 0.95f;
            sframe.light_color[0][2] = 0.85f;

            /* Run A: empty shadow map (unoccluded volume -> bright forward-scattered shafts). */
            zr_gpu_shadow_pass_begin(dev, smap, 0);
            zr_gpu_pass_end(dev);
            zr_gpu_shadow_tiles(dev, smap, 1);
            zr_gpu_shadow_receive(dev, smap, &sframe.receive);

            zr_cinema::release(dev, state);
            zr_gpu_texture_write_packed(dev, target, 0, 0, w, h, hdr_pixels.data());
            zr_cinema::Inputs sin;
            sin.target = target;
            sin.depth = depth;
            sin.view = view;
            sin.view_valid = true;
            sin.width = w;
            sin.height = h;
            sin.space_width = ZR_GAME_WIDTH;
            sin.shadow = &sframe;
            sin.shadow_active = true;
            sin.volumetric_light = ZR_VOLUMETRIC_HIGH;
            sin.frame = 20;
            ZTEST_CHECK(zr_cinema::apply(dev, state, sin));
            ZTEST_CHECK_EQ(zr_gpu_error_count(dev), 0u);
            ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, target, 0, 0, w, h, out_raw.data()), Z_OK);
            ZTEST_CHECK_EQ(check_finite(out_raw), 0);
            float lit_px[3] = {};
            rgb_at(64, 32, lit_px);

            /* Run B: draw a full-cascade occluder quad at z_world = +1 (shadow depth ~0.017) so
             * every ray sample behind it (q.z >= 0.05) falls in shadow. */
            ZrGpuShadowVertex verts[4] = {};
            const float bx[4] = {-30.0f, 30.0f, -30.0f, 30.0f};
            const float by[4] = {-30.0f, -30.0f, 30.0f, 30.0f};
            for (int i = 0; i < 4; i++) {
                verts[i].position[0] = bx[i];
                verts[i].position[1] = by[i];
                verts[i].position[2] = 1.0f;
                verts[i].joints[0] = verts[i].joints[1] = verts[i].joints[2] = verts[i].joints[3] = 255;
            }
            const uint32_t idxs[12] = {0, 1, 2, 2, 1, 3, 0, 2, 1, 2, 3, 1};
            ZrGpuBuffer *svb = zr_gpu_buffer_create_for(dev, sizeof(verts), ZR_GPU_BUFFER_VERTEX);
            ZrGpuBuffer *sib = zr_gpu_buffer_create_for(dev, sizeof(idxs), ZR_GPU_BUFFER_INDEX);
            ZTEST_CHECK(svb != nullptr && sib != nullptr);
            if (svb && sib) {
                zr_gpu_buffer_write(dev, svb, 0, verts, sizeof(verts));
                zr_gpu_buffer_write(dev, sib, 0, idxs, sizeof(idxs));
                ZrGpuShadowItem item = {};
                item.matrix[0] = item.matrix[5] = item.matrix[10] = item.matrix[15] = 1.0f;
                item.owner = 1;
                ZrGpuShadowDraw sdraw = {};
                sdraw.item = 0;
                sdraw.cascade = 0;
                sdraw.alpha_test = ZR_ATEST_ALWAYS;
                float dummy_bone[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
                zr_gpu_shadow_casters(dev, sframe.receive.matrix[0], 1, &item, 1, dummy_bone, 1, &sdraw, 1);
                zr_gpu_shadow_pass_begin(dev, smap, 0);
                zr_gpu_shadow_draw(dev, svb, sib, 0, 12, 0, 0, nullptr, 0);
                zr_gpu_pass_end(dev);
                zr_gpu_shadow_tiles(dev, smap, 1);
                zr_gpu_lighting(dev, &lit, 1);
                zr_gpu_shadow_receive(dev, smap, &sframe.receive);

                zr_cinema::release(dev, state);
                zr_gpu_texture_write_packed(dev, target, 0, 0, w, h, hdr_pixels.data());
                sin.frame = 30;
                ZTEST_CHECK(zr_cinema::apply(dev, state, sin));
                ZTEST_CHECK_EQ(zr_gpu_error_count(dev), 0u);
                ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, target, 0, 0, w, h, out_raw.data()), Z_OK);
                ZTEST_CHECK_EQ(check_finite(out_raw), 0);
                float occ_px[3] = {};
                rgb_at(64, 32, occ_px);
                std::printf("cinema standalone vol(shadowed): lit=(%.3f,%.3f,%.3f) occluded=(%.3f,%.3f,%.3f)\n",
                            lit_px[0], lit_px[1], lit_px[2], occ_px[0], occ_px[1], occ_px[2]);
                ZTEST_CHECK(lit_px[0] > 0.18f);
                ZTEST_CHECK(lit_px[0] > occ_px[0] + 0.05f);
            }
            zr_gpu_buffer_destroy(dev, svb);
            zr_gpu_buffer_destroy(dev, sib);
            zr_gpu_shadow_receive(dev, nullptr, nullptr);
            zr_gpu_shadow_map_destroy(dev, smap);
        }
    }

    /* ---- Standalone 3: dof = ZR_DOF_ON ---- */
    {
        zr_cinema::release(dev, state);
        zr_gpu_texture_write_packed(dev, target, 0, 0, w, h, hdr_pixels.data());
        zr_cinema::Inputs dof_in;
        dof_in.target = target;
        dof_in.depth = depth;
        dof_in.base = base;
        dof_in.view = view;
        dof_in.view_valid = true;
        dof_in.width = w;
        dof_in.height = h;
        dof_in.space_width = ZR_GAME_WIDTH;
        dof_in.dof = ZR_DOF_ON;
        dof_in.frame = 40;
        ZTEST_CHECK(zr_cinema::apply(dev, state, dof_in));
        ZTEST_CHECK_EQ(zr_gpu_error_count(dev), 0u);
        ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, target, 0, 0, w, h, out_raw.data()), Z_OK);
        ZTEST_CHECK_EQ(check_finite(out_raw), 0);
        float dof_bg[3] = {}, dof_fg[3] = {};
        rgb_at(18, 64, dof_bg); /* z=22 background 2 px beside bright z=22 hotspot (input 0.12,0.14,0.18) */
        rgb_at(64, 64, dof_fg); /* z=4 focused foreground character (input 0.65,0.35,0.25) */
        std::printf("cinema standalone dof(on): bg=(%.3f,%.3f,%.3f) fg=(%.3f,%.3f,%.3f)\n", dof_bg[0], dof_bg[1],
                    dof_bg[2], dof_fg[0], dof_fg[1], dof_fg[2]);
        ZTEST_CHECK(std::fabs(dof_bg[0] - 0.12f) > 0.05f);
        ZTEST_CHECK(std::fabs(dof_fg[0] - 0.65f) < 0.02f && std::fabs(dof_fg[1] - 0.35f) < 0.02f &&
                    std::fabs(dof_fg[2] - 0.25f) < 0.02f);
    }

    /* ---- Standalone 4: dof = ZR_DOF_CUTSCENES (wide gameplay skips, narrow close-up activates) ---- */
    {
        /* Wide FOV (tan_half_fov=0.45 >= 0.34) with distant focus (z=4 >= 2.3): DoF skips. */
        zr_cinema::release(dev, state);
        zr_gpu_texture_write_packed(dev, target, 0, 0, w, h, hdr_pixels.data());
        zr_cinema::Inputs cut_in;
        cut_in.target = target;
        cut_in.depth = depth;
        cut_in.base = base;
        cut_in.view = view;
        cut_in.view_valid = true;
        cut_in.width = w;
        cut_in.height = h;
        cut_in.space_width = ZR_GAME_WIDTH;
        cut_in.dof = ZR_DOF_CUTSCENES;
        cut_in.frame = 50;
        ZTEST_CHECK(zr_cinema::apply(dev, state, cut_in));
        ZTEST_CHECK_EQ(zr_gpu_error_count(dev), 0u);
        ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, target, 0, 0, w, h, out_raw.data()), Z_OK);
        float wide_bg[3] = {};
        rgb_at(18, 64, wide_bg);

        /* Narrow cutscene FOV (tan_half_fov=0.28 < 0.34): DoF activates and blurs background. */
        zr_cinema::release(dev, state);
        zr_gpu_texture_write_packed(dev, target, 0, 0, w, h, hdr_pixels.data());
        cut_in.view.camera.tan_half_fov = 0.28f;
        cut_in.frame = 60;
        ZTEST_CHECK(zr_cinema::apply(dev, state, cut_in));
        ZTEST_CHECK_EQ(zr_gpu_error_count(dev), 0u);
        ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, target, 0, 0, w, h, out_raw.data()), Z_OK);
        float cut_bg[3] = {}, cut_fg[3] = {};
        rgb_at(18, 64, cut_bg);
        rgb_at(64, 64, cut_fg);
        std::printf("cinema standalone dof(cutscenes): wide_bg=(%.3f) cut_bg=(%.3f) cut_fg=(%.3f)\n", wide_bg[0],
                    cut_bg[0], cut_fg[0]);
        ZTEST_CHECK(std::fabs(wide_bg[0] - 0.12f) < 0.005f);
        ZTEST_CHECK(std::fabs(cut_bg[0] - 0.12f) > 0.05f);
        ZTEST_CHECK(std::fabs(cut_fg[0] - 0.65f) < 0.02f);
    }

    /* ---- Standalone 5: lens_flare = true (3D streaks + 2D skip when view_valid = false) ---- */
    {
        zr_cinema::release(dev, state);
        zr_gpu_texture_write_packed(dev, target, 0, 0, w, h, hdr_pixels.data());
        zr_cinema::Inputs flare_in;
        flare_in.target = target;
        flare_in.depth = depth;
        flare_in.view = view;
        flare_in.view_valid = true;
        flare_in.width = w;
        flare_in.height = h;
        flare_in.space_width = ZR_GAME_WIDTH;
        flare_in.lens_flare = true;
        flare_in.frame = 70;
        ZTEST_CHECK(zr_cinema::apply(dev, state, flare_in));
        ZTEST_CHECK_EQ(zr_gpu_error_count(dev), 0u);
        ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, target, 0, 0, w, h, out_raw.data()), Z_OK);
        ZTEST_CHECK_EQ(check_finite(out_raw), 0);
        float f_side[3] = {}, f_quiet[3] = {};
        rgb_at(36, 64, f_side);
        rgb_at(10, 118, f_quiet);
        std::printf("cinema standalone flare: side=(%.3f,%.3f,%.3f) quiet=(%.3f,%.3f,%.3f)\n", f_side[0], f_side[1],
                    f_side[2], f_quiet[0], f_quiet[1], f_quiet[2]);
        ZTEST_CHECK(f_side[2] > f_quiet[2] + 0.02f);

        /* Pure 2D frame (view_valid = false): lens flare skips cleanly (apply() == false). */
        flare_in.view_valid = false;
        flare_in.frame = 71;
        ZTEST_CHECK(!zr_cinema::apply(dev, state, flare_in));
        ZTEST_CHECK_EQ(zr_gpu_error_count(dev), 0u);
    }

    /* ---- Standalone 6: motion_blur = ZR_MOTION_BLUR_HIGH (frame 2 smear + 2D skip) ---- */
    {
        zr_cinema::release(dev, state);
        zr_cinema::Inputs mb_in;
        mb_in.target = target;
        mb_in.depth = depth;
        mb_in.motion = motion;
        mb_in.view = view;
        mb_in.view_valid = true;
        mb_in.width = w;
        mb_in.height = h;
        mb_in.space_width = ZR_GAME_WIDTH;
        mb_in.motion_blur = ZR_MOTION_BLUR_HIGH;

        /* Frame 1 after cut establishes static camera history (skipped on cut frame). */
        zr_gpu_texture_write_packed(dev, target, 0, 0, w, h, hdr_pixels.data());
        mb_in.frame = 80;
        ZTEST_CHECK(!zr_cinema::apply(dev, state, mb_in));
        ZTEST_CHECK_EQ(zr_gpu_error_count(dev), 0u);

        /* Frame 2 with continuous static camera smears moving bar (x=96..108) into adjacent pixels. */
        zr_gpu_texture_write_packed(dev, target, 0, 0, w, h, hdr_pixels.data());
        mb_in.frame = 81;
        ZTEST_CHECK(zr_cinema::apply(dev, state, mb_in));
        ZTEST_CHECK_EQ(zr_gpu_error_count(dev), 0u);
        ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, target, 0, 0, w, h, out_raw.data()), Z_OK);
        ZTEST_CHECK_EQ(check_finite(out_raw), 0);
        float mb_left[3] = {}, mb_right[3] = {}, mb_static[3] = {};
        rgb_at(94, 68, mb_left);    /* 2 px left of moving yellow bar (input 0.12,0.14,0.18) */
        rgb_at(110, 68, mb_right);  /* 2 px right of moving yellow bar */
        rgb_at(10, 118, mb_static); /* static tile far from moving bar */
        std::printf("cinema standalone motion_blur: left=(%.3f,%.3f,%.3f) right=(%.3f,%.3f,%.3f) static=(%.3f)\n",
                    mb_left[0], mb_left[1], mb_left[2], mb_right[0], mb_right[1], mb_right[2], mb_static[0]);
        ZTEST_CHECK(mb_left[0] > 0.20f && mb_left[1] > 0.20f);
        ZTEST_CHECK(mb_right[0] > 0.20f && mb_right[1] > 0.20f);
        ZTEST_CHECK(std::fabs(mb_static[0] - 0.12f) < 0.005f);

        /* Pure 2D frame (view_valid = false): motion blur skips cleanly (apply() == false). */
        mb_in.view_valid = false;
        mb_in.frame = 82;
        ZTEST_CHECK(!zr_cinema::apply(dev, state, mb_in));
        ZTEST_CHECK_EQ(zr_gpu_error_count(dev), 0u);
    }

    /* Toggling all 4 off releases every allocated texture cleanly. */
    ZTEST_CHECK(!zr_cinema::apply(dev, state, off_in));
    ZTEST_CHECK(!zr_cinema::has_textures(state));
    ZTEST_CHECK_EQ(zr_gpu_error_count(dev), errors_before);

    zr_cinema::destroy(dev, state);
    zr_gpu_texture_destroy(dev, target);
    zr_gpu_texture_destroy(dev, depth);
    zr_gpu_texture_destroy(dev, motion);
    zr_gpu_texture_destroy(dev, base);
}

/* Mid-run resolution changes on a live cinema_state with temporal volumetric + DoF + lens flare +
 * motion blur active must reallocate internal targets cleanly with zero GPU errors and finite output. */
void test_cinema_resize(ZrGpuDevice *dev) {
    struct TargetSet {
        int w = 0, h = 0;
        ZrGpuTexture *target = nullptr, *depth = nullptr, *motion = nullptr, *base = nullptr;
        std::vector<uint16_t> hdr_pixels;
    };
    auto make_set = [&](int w, int h) -> TargetSet {
        TargetSet ts;
        ts.w = w;
        ts.h = h;
        const int target_usage =
            ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE | ZR_GPU_USAGE_COPY_DEST;
        ts.target = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RGBA16F, target_usage);
        ts.depth =
            zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_DEPTH24_STENCIL8, ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED);
        ts.motion = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RG16F,
                                          ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_DEST);
        ts.base = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RGBA8, ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_DEST);
        if (!ts.target || !ts.depth || !ts.motion || !ts.base)
            return ts;

        ZrGpuClear clear = {};
        clear.clear_color = clear.clear_depth = clear.clear_mask = true;
        clear.a = 1.0f;
        zr_gpu_pass_begin(dev, ts.target, ts.depth, &clear);
        ZrGpuPipelineDesc pdesc = {};
        pdesc.color_mask = ZR_COLOR_MASK_RGB | ZR_COLOR_MASK_ALPHA;
        pdesc.has_depth = 1;
        pdesc.depth_test = ZR_DEPTH_ALWAYS;
        pdesc.depth_write = 1;
        pdesc.color_format = 1;
        ZrGpuPipeline *pipe = zr_gpu_pipeline_get(dev, &pdesc);
        auto draw_z = [&](float x0, float y0, float x1, float y1, float dist) {
            const float z = static_cast<float>(16777216.0 / static_cast<double>(dist));
            ZrGpuVertex v[6] = {{x0, y0, z, 1, 0, 0, 100, 100, 100, 128, 1}, {x1, y0, z, 1, 0, 0, 100, 100, 100, 128, 1},
                                {x0, y1, z, 1, 0, 0, 100, 100, 100, 128, 1}, {x0, y1, z, 1, 0, 0, 100, 100, 100, 128, 1},
                                {x1, y0, z, 1, 0, 0, 100, 100, 100, 128, 1}, {x1, y1, z, 1, 0, 0, 100, 100, 100, 128, 1}};
            uint32_t first = zr_gpu_vertices(dev, v, 6);
            ZrGpuDrawParams p = {};
            p.tfx = ZR_TFX_MODULATE;
            p.alpha_test = ZR_ATEST_ALWAYS;
            p.fix = 128;
            zr_gpu_draw(dev, pipe, nullptr, 0, first, 6, &p);
        };
        draw_z(0, static_cast<float>(h / 5), static_cast<float>(w), static_cast<float>(h), 22.0f);
        draw_z(static_cast<float>(w / 3), static_cast<float>(h / 3), static_cast<float>(2 * w / 3),
               static_cast<float>(2 * h / 3), 4.0f);
        zr_gpu_pass_end(dev);
        zr_gpu_flush(dev);

        ts.hdr_pixels.assign(static_cast<size_t>(w) * h * 4, 0);
        std::vector<uint16_t> mot(static_cast<size_t>(w) * h * 2, float_to_half_bits(0.0f));
        std::vector<uint8_t> bas(static_cast<size_t>(w) * h * 4, 128);
        const uint16_t vx12 = float_to_half_bits(12.0f);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                float r = 0.15f, g = 0.16f, b = 0.20f;
                uint8_t ba = 128;
                if (y < h / 5) {
                    r = 1.8f;
                    g = 1.9f;
                    b = 2.2f;
                    ba = 0;
                } else if (x >= w / 3 && x < 2 * w / 3 && y >= h / 3 && y < 2 * h / 3) {
                    r = 0.7f;
                    g = 0.4f;
                    b = 0.3f;
                    ba = 255;
                } else if (x >= 3 * w / 4 && x < 3 * w / 4 + 12 && y >= h / 3 && y < 2 * h / 3) {
                    r = 1.0f;
                    g = 0.85f;
                    b = 0.2f;
                    mot[(static_cast<size_t>(y) * w + x) * 2] = vx12;
                }
                const size_t i4 = (static_cast<size_t>(y) * w + x) * 4;
                ts.hdr_pixels[i4 + 0] = float_to_half_bits(r);
                ts.hdr_pixels[i4 + 1] = float_to_half_bits(g);
                ts.hdr_pixels[i4 + 2] = float_to_half_bits(b);
                ts.hdr_pixels[i4 + 3] = float_to_half_bits(1.0f);
                bas[i4 + 3] = ba;
            }
        }
        zr_gpu_texture_write_packed(dev, ts.motion, 0, 0, w, h, mot.data());
        zr_gpu_texture_write(dev, ts.base, 0, 0, w, h, bas.data());
        return ts;
    };
    auto free_set = [&](TargetSet &ts) {
        zr_gpu_texture_destroy(dev, ts.target);
        zr_gpu_texture_destroy(dev, ts.depth);
        zr_gpu_texture_destroy(dev, ts.motion);
        zr_gpu_texture_destroy(dev, ts.base);
    };

    TargetSet a = make_set(128, 128);
    TargetSet b = make_set(192, 160);
    ZTEST_CHECK(a.target && a.depth && a.motion && a.base);
    ZTEST_CHECK(b.target && b.depth && b.motion && b.base);
    if (!a.target || !a.depth || !a.motion || !a.base || !b.target || !b.depth || !b.motion || !b.base) {
        free_set(a);
        free_set(b);
        return;
    }

    zr_cinema::State *state = zr_cinema::create();
    ZTEST_CHECK(state != nullptr);
    const uint64_t errors_before = zr_gpu_error_count(dev);
    ZrViewParams view = make_test_view();

    auto run_two = [&](TargetSet &ts, uint64_t start_frame) {
        for (uint64_t f = start_frame; f < start_frame + 2; f++) {
            zr_gpu_texture_write_packed(dev, ts.target, 0, 0, ts.w, ts.h, ts.hdr_pixels.data());
            zr_cinema::Inputs in;
            in.target = ts.target;
            in.depth = ts.depth;
            in.motion = ts.motion;
            in.base = ts.base;
            in.view = view;
            in.view_valid = true;
            in.width = ts.w;
            in.height = ts.h;
            in.space_width = ZR_GAME_WIDTH;
            in.volumetric_light = ZR_VOLUMETRIC_HIGH;
            in.dof = ZR_DOF_ON;
            in.lens_flare = true;
            in.motion_blur = ZR_MOTION_BLUR_HIGH;
            in.picture_rate = 60;
            in.frame = f;
            ZTEST_CHECK(zr_cinema::apply(dev, state, in));
            zr_gpu_flush(dev);
        }
        std::vector<uint16_t> out_raw(static_cast<size_t>(ts.w) * ts.h * 4, 0);
        ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, ts.target, 0, 0, ts.w, ts.h, out_raw.data()), Z_OK);
        int bad = 0;
        for (uint16_t bits : out_raw) {
            const float v = half_bits_to_float(bits);
            if (!std::isfinite(v) || v < 0.0f)
                bad++;
        }
        ZTEST_CHECK_EQ(bad, 0);
        ZTEST_CHECK_EQ(zr_gpu_error_count(dev), errors_before);
    };

    /* 128x128 -> grow to 192x160 -> shrink back to 128x128 on the same live cinema_state. */
    run_two(a, 1);
    run_two(b, 3);
    run_two(a, 5);

    zr_cinema::destroy(dev, state);
    free_set(a);
    free_set(b);
    ZTEST_CHECK_EQ(zr_gpu_error_count(dev), errors_before);
}

void test_cinema_frame() {
    ZrContextDesc cdesc = {};
    ZrContext *ctx = zr_context_create(&cdesc);
    ZTEST_CHECK(ctx != nullptr);
    if (!ctx)
        return;

    ZrPictureOptions opt = {};
    opt.volumetric_light = ZR_VOLUMETRIC_HIGH;
    opt.dof = ZR_DOF_ON;
    opt.lens_flare = 1;
    opt.motion_blur = ZR_MOTION_BLUR_HIGH;
    opt.tone_mapping = ZR_TONE_MAPPING_AGX;
    opt.picture_rate = 60;
    zr_context_set_picture_options(ctx, &opt);

    ZrViewParams view = make_test_view();
    auto draw_quad = [](ZrFrame *f, int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        const uint32_t rgba = static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) |
                              (static_cast<uint32_t>(b) << 16) | (static_cast<uint32_t>(a) << 24);
        Zr2dVertex corners[2] = {{x0 * 16, y0 * 16, 0, rgba, 0, 0, 1.0f, 255},
                                 {x1 * 16, y1 * 16, 0, rgba, 1, 1, 1.0f, 255}};
        zr_2d_sprite(f, corners);
    };
    auto draw_scene_quad = [](ZrFrame *f, int x0, int y0, int x1, int y1, float dist, uint8_t r, uint8_t g, uint8_t b,
                              uint8_t base_a) {
        const uint32_t z = static_cast<uint32_t>(std::lround(16777216.0 / static_cast<double>(dist)));
        const uint32_t rgba = static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) |
                              (static_cast<uint32_t>(b) << 16) | (128u << 24);
        Zr2dVertex v[4] = {{x0 * 16, y0 * 16, z, rgba, 0, 0, 1.0f, 255},
                           {x1 * 16, y0 * 16, z, rgba, 1, 0, 1.0f, 255},
                           {x0 * 16, y1 * 16, z, rgba, 0, 1, 1.0f, 255},
                           {x1 * 16, y1 * 16, z, rgba, 1, 1, 1.0f, 255}};
        ZrGpuSurface s[4] = {};
        for (ZrGpuSurface &sv : s) {
            sv.normal[2] = 32767;
            sv.normal[3] = ZR_GPU_NORMAL_VERTEX;
            sv.base_color[0] = r;
            sv.base_color[1] = g;
            sv.base_color[2] = b;
            sv.base_color[3] = base_a;
        }
        const uint32_t idx[6] = {0, 1, 2, 2, 1, 3};
        zr_frame_scene_indexed(f, v, 4, idx, 6, nullptr, s);
    };

    std::vector<uint8_t> pixels(static_cast<size_t>(ZR_GAME_WIDTH) * ZR_GAME_HEIGHT * 4);
    auto pixel_at = [&](int x, int y) { return &pixels[(static_cast<size_t>(y) * ZR_GAME_WIDTH + x) * 4]; };

    for (int i = 0; i < 2; i++) {
        ZrFrame *f = zr_frame_begin(ctx);
        zr_clear(f, true, true, 0xff000000u);
        zr_frame_note_view(f, &view);
        zr_frame_scene_surface_outputs(f, true);

        ZrState opaque = {};
        zr_state_default(&opaque);
        opaque.depth_test = ZR_DEPTH_GEQUAL;
        opaque.depth_write = 1;
        opaque.color_mask = ZR_WRITE_RGB | ZR_WRITE_A;
        zr_frame_scene_state(f, &opaque);
        /* Far background + near centered foreground character. */
        draw_scene_quad(f, 0, 64, 512, 448, 20.0f, 60, 70, 90, 0);
        draw_scene_quad(f, 200, 160, 312, 300, 4.5f, 180, 110, 80, 255);

        /* HDR additive highlight in scene layer. */
        ZrState add = {};
        zr_state_default(&add);
        add.blend = ZR_BLEND_ADD;
        zr_2d_set_state(f, &add);
        draw_quad(f, 80, 200, 120, 240, 255, 255, 255, 128);
        draw_quad(f, 80, 200, 120, 240, 255, 255, 255, 128);
        draw_quad(f, 80, 200, 120, 240, 255, 255, 255, 128);

        /* Interface layer UI quad: MUST remain completely crisp and untouched by all 4 cinema passes & tonemap. */
        zr_frame_layer_begin(f, ZR_LAYER_INTERFACE);
        ZrState ui_state = {};
        zr_state_default(&ui_state);
        zr_2d_set_state(f, &ui_state);
        draw_quad(f, 384, 24, 496, 88, 190, 80, 50, 128);
        zr_frame_layer_end(f);

        zr_frame_submit(f);
    }

    ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels.data()), Z_OK);
    const uint8_t *ui = pixel_at(440, 56);
    std::printf("cinema frame UI pixel: (%u, %u, %u)\n", ui[0], ui[1], ui[2]);
    ZTEST_CHECK(std::abs(static_cast<int>(ui[0]) - 190) <= 1);
    ZTEST_CHECK(std::abs(static_cast<int>(ui[1]) - 80) <= 1);
    ZTEST_CHECK(std::abs(static_cast<int>(ui[2]) - 50) <= 1);

    /* Toggle everything off and verify classic baseline frame runs cleanly with zero errors. */
    ZrPictureOptions off = {};
    zr_context_set_picture_options(ctx, &off);
    ZrFrame *f = zr_frame_begin(ctx);
    zr_clear(f, true, true, 0xff000000u);
    ZrState plain = {};
    zr_state_default(&plain);
    zr_2d_set_state(f, &plain);
    draw_quad(f, 0, 0, 128, 128, 120, 60, 30, 128);
    zr_frame_submit(f);
    ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels.data()), Z_OK);
    const uint8_t *p0 = pixel_at(64, 64);
    ZTEST_CHECK(std::abs(static_cast<int>(p0[0]) - 120) <= 1);
    ZTEST_CHECK(std::abs(static_cast<int>(p0[1]) - 60) <= 1);
    ZTEST_CHECK(std::abs(static_cast<int>(p0[2]) - 30) <= 1);

    ZTEST_CHECK_EQ(zr_gpu_error_count(zr_context_gpu(ctx)), 0u);
    zr_context_destroy(ctx);
}

} // namespace

int main() {
    zlog_add_console_sink();
    test_program_sources();
    ZrGpuDevice *dev = zr_gpu_create(nullptr, 0, 0, ZR_GPU_BACKEND_DEFAULT);
    if (!dev) {
        std::printf("no graphics device, the cinema passes are skipped\n");
        return ztest_failures == 0 ? 77 : 1;
    }
    test_cinema_gpu(dev);
    test_cinema_resize(dev);
    zr_gpu_destroy(dev);
    test_cinema_frame();
    ZTEST_END();
}
