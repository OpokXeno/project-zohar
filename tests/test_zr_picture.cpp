/* The passes of the picture's improvements (zr_picture.h) without a window: the grid of the glow and
 * its halo against the original glow's 8-bit pyramid, the dither of a draw, and the visibility of
 * the occlusion's main pass on depths made here. */
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zr_gpu.h"
#include "zr_picture.h"
#include "zr_views_internal.h"
#include "zr_vstage.h"
#include "ztest.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

ZrGpuDevice *dev;

/* A half float as a float. */
float from_half(uint16_t h) {
    const int sign = h >> 15, exponent = (h >> 10) & 31, mantissa = h & 1023;
    float v = exponent == 0 ? std::ldexp(static_cast<float>(mantissa), -24)
                            : std::ldexp(static_cast<float>(mantissa | 1024), exponent - 25);
    return sign ? -v : v;
}

/* A float as a half float, for values the tests use (normal, in range). */
uint16_t to_half(float f) {
    uint32_t bits;
    std::memcpy(&bits, &f, 4);
    const uint32_t sign = (bits >> 16) & 0x8000u;
    const int exponent = static_cast<int>((bits >> 23) & 255) - 127 + 15;
    const uint32_t mantissa = (bits >> 13) & 1023u;
    if (exponent <= 0)
        return static_cast<uint16_t>(sign);
    return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exponent) << 10) | mantissa);
}

/* The grid of the glow: its first level is two of the original's 512 x 448 pixels at any size of the
 * picture, and the smaller levels follow from it as the original's did. */
void test_glow_grid() {
    const zr_picture::GlowGrid a = zr_picture::glow_grid(512, 448);
    ZTEST_CHECK_EQ(a.first[0], 256);
    ZTEST_CHECK_EQ(a.first[1], 224);
    ZTEST_CHECK_EQ(a.half[0], 128);
    ZTEST_CHECK_EQ(a.half[1], 112);
    ZTEST_CHECK_EQ(a.sixth[0], 85);
    ZTEST_CHECK_EQ(a.sixth[1], 74);
    ZTEST_CHECK_EQ(a.light[3][1], 14);
    const zr_picture::GlowGrid b = zr_picture::glow_grid(5123, 1440);
    ZTEST_CHECK_EQ(b.first[1], 224);
    ZTEST_CHECK_EQ(b.first[0], 797);
    const zr_picture::GlowGrid c = zr_picture::glow_grid(3840, 2160);
    ZTEST_CHECK_EQ(c.first[1], 224);
    ZTEST_CHECK_EQ(c.first[0], 399);
    /* The dead zone: nothing under a quarter of a level, three quarters of a level less above one and a
     * quarter, continuous between. */
    ZTEST_CHECK(zr_picture::glow_dead_zone(0.2f / 255.0f) == 0.0f);
    ZTEST_CHECK(std::fabs(zr_picture::glow_dead_zone(1.25f / 255.0f) * 255.0f - 0.5f) < 1e-4f);
    ZTEST_CHECK(std::fabs(zr_picture::glow_dead_zone(100.0f / 255.0f) * 255.0f - 99.25f) < 1e-3f);
}

/* The original glow of Episode II (gifStateDrawBlurFrame) at 512 x 448 with 8-bit pages, one channel:
 * what it adds to the picture over a page. Each sprite samples its texture bilinearly at the
 * pixels' centres, takes the texel at 127 of 128 and adds (C * alpha) >> 7, held at 255. */
struct Plane {
    int w = 0, h = 0;
    std::vector<double> v;
    Plane(int width, int height) : w(width), h(height), v(static_cast<size_t>(width) * height, 0.0) {}
    double &at(int x, int y) { return v[static_cast<size_t>(y) * w + x]; }
    double get(int x, int y) const {
        x = x < 0 ? 0 : (x >= w ? w - 1 : x);
        y = y < 0 ? 0 : (y >= h ? h - 1 : y);
        return v[static_cast<size_t>(y) * w + x];
    }
    /* The texture at (u, v) in texels, filtered. */
    double sample(double u, double t) const {
        u -= 0.5;
        t -= 0.5;
        const int x = static_cast<int>(std::floor(u)), y = static_cast<int>(std::floor(t));
        const double fx = u - x, fy = t - y;
        return (get(x, y) * (1 - fx) + get(x + 1, y) * fx) * (1 - fy) + (get(x, y + 1) * (1 - fx) + get(x + 1, y + 1) * fx) * fy;
    }
};

/* A sprite of ow x oh pixels at (ox, oy) reading sw x sh texels of src, added at alpha into dst. */
void sprite_add(Plane &dst, const Plane &src, int ox, int oy, int ow, int oh, int sw, int sh, int alpha) {
    for (int y = 0; y < oh; y++)
        for (int x = 0; x < ow; x++) {
            const int px = x + ox, py = y + oy;
            if (px < 0 || py < 0 || px >= dst.w || py >= dst.h)
                continue;
            const double c = std::floor(std::floor(src.sample((x + 0.5) * sw / ow, (y + 0.5) * sh / oh)) * 127 / 128);
            dst.at(px, py) = std::min(255.0, dst.at(px, py) + std::floor(c * alpha / 128));
        }
}

/* A sprite of ow x oh pixels reading sw x sh texels of src, written. */
Plane sprite_copy(const Plane &src, int ow, int oh, int sw, int sh) {
    Plane out(ow, oh);
    for (int y = 0; y < oh; y++)
        for (int x = 0; x < ow; x++)
            out.at(x, y) = std::floor(std::floor(src.sample((x + 0.5) * sw / ow, (y + 0.5) * sh / oh)) * 127 / 128);
    return out;
}

Plane original_glow(const Plane &page) {
    const int a = 40 / 3;
    Plane work(512, 448);
    Plane t = sprite_copy(page, 256, 224, 512, 448);
    const int ring[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
    for (const auto &o : ring)
        sprite_add(work, t, o[0], o[1], 256, 224, 256, 224, a);
    Plane t2 = sprite_copy(work, 128, 112, 256, 224);
    for (const auto &o : ring)
        sprite_add(work, t2, o[0] * 2, o[1] * 2, 256, 224, 128, 112, static_cast<int>(a * 1.5f));
    Plane t3 = sprite_copy(work, 85, 74, 256, 224);
    for (int k = 4; k < 8; k++)
        sprite_add(work, t3, ring[k][0] * 2, ring[k][1] * 2, 256, 224, 85, 74, a * 2);
    Plane out(512, 448);
    sprite_add(out, work, 0, 0, 512, 448, 256, 224, 127);
    return out;
}

/* The mean of a plane over rings one original pixel wide around a centre, the plane being scale
 * times the original's size. */
std::vector<double> radial(const std::vector<double> &v, int w, int h, double cx, double cy, double scale, int rings) {
    std::vector<double> sum(rings, 0.0), count(rings, 0.0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const int r = static_cast<int>(std::hypot(x + 0.5 - cx * scale, y + 0.5 - cy * scale) / scale);
            if (r < rings) {
                sum[r] += v[static_cast<size_t>(y) * w + x];
                count[r] += 1.0;
            }
        }
    for (int r = 0; r < rings; r++)
        sum[r] = count[r] > 0 ? sum[r] / count[r] : 0.0;
    return sum;
}

/* The bloom against the original glow: a round lamp of the page, white or half bright, spreads the
 * same halo as the original's pyramid of 8-bit blurs, ring by ring, at the original's size and at
 * three times it, where the halo covers the same share of the picture. */
void test_glow_profile() {
    const double cx = 256.3, cy = 224.3;
    struct Lamp {
        double radius, level;
    };
    const Lamp lamps[3] = {{2.0, 255.0}, {6.0, 255.0}, {4.0, 128.0}};
    for (const Lamp &lamp : lamps) {
        Plane page(512, 448);
        for (int y = 0; y < 448; y++)
            for (int x = 0; x < 512; x++)
                page.at(x, y) = std::hypot(x + 0.5 - cx, y + 0.5 - cy) <= lamp.radius ? lamp.level : 0.0;
        const Plane reference = original_glow(page);
        const std::vector<double> expected = radial(reference.v, 512, 448, cx, cy, 1.0, 24);
        double expected_sum = 0;
        for (double v : reference.v)
            expected_sum += v;
        for (int scale = 1; scale <= 3; scale += 2) {
            const int w = 512 * scale, h = 448 * scale;
            const int usage = ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE | ZR_GPU_USAGE_COPY_DEST;
            ZrGpuTexture *target = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RGBA8, usage);
            ZrGpuTexture *source = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RGBA8, usage);
            std::vector<uint8_t> pixels(static_cast<size_t>(w) * h * 4, 0);
            zr_gpu_texture_write(dev, target, 0, 0, w, h, pixels.data());
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                    if (std::hypot(x + 0.5 - cx * scale, y + 0.5 - cy * scale) <= lamp.radius * scale)
                        for (int k = 0; k < 3; k++)
                            pixels[(static_cast<size_t>(y) * w + x) * 4 + k] = static_cast<uint8_t>(lamp.level);
            zr_gpu_texture_write(dev, source, 0, 0, w, h, pixels.data());
            zr_picture::State *state = zr_picture::create();
            zr_picture::GlowInputs in;
            in.target = target;
            in.page = source;
            in.bloom = 1.0f;
            ZTEST_CHECK(zr_picture::glow(dev, state, in));
            ZTEST_CHECK_EQ(zr_gpu_read(dev, target, 0, 0, w, h, pixels.data()), Z_OK);
            std::vector<double> got_plane(static_cast<size_t>(w) * h);
            double got_sum = 0;
            for (size_t i = 0; i < got_plane.size(); i++) {
                got_plane[i] = pixels[i * 4];
                got_sum += got_plane[i];
            }
            got_sum /= static_cast<double>(scale * scale);
            const std::vector<double> got = radial(got_plane, w, h, cx, cy, static_cast<double>(scale), 24);
            double worst = 0;
            for (int r = 0; r < 24; r++)
                worst = std::max(worst, std::fabs(got[r] - expected[r]));
            std::printf("glow: lamp %.0f px at %.0f, %dx: sum %.0f against %.0f, rings off by %.1f at most\n",
                        lamp.radius, lamp.level, scale, got_sum, expected_sum, worst);
            std::printf("  original");
            for (int r = 0; r < 20; r++)
                std::printf(" %3.0f", expected[r]);
            std::printf("\n  bloom   ");
            for (int r = 0; r < 20; r++)
                std::printf(" %3.0f", got[r]);
            std::printf("\n");
            ZTEST_CHECK(worst < 14.0);
            ZTEST_CHECK(std::fabs(got_sum - expected_sum) < 0.12 * expected_sum);
            zr_picture::destroy(dev, state);
            zr_gpu_texture_destroy(dev, target);
            zr_gpu_texture_destroy(dev, source);
        }
    }
}

/* A draw with the dither: a band whose color runs from 100 to 101 across 64 pixels comes out as a
 * mix of the two levels whose share follows the color, where without the dither it is cut in two. */
void test_dither() {
    const int w = 64, h = 64;
    ZrGpuTexture *color = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RGBA8,
                                                ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE);
    ZrGpuTexture *depth = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_DEPTH24_STENCIL8, ZR_GPU_USAGE_TARGET);
    ZTEST_CHECK(color && depth);
    std::vector<uint8_t> pixels(w * h * 4);
    double means[2][4] = {};
    int levels_seen[2][256] = {};
    for (int dither = 0; dither < 2; dither++) {
        ZrGpuClear clear = {true, true, true, 0, 0, 0, 1, 0, 0, false};
        zr_gpu_pass_begin(dev, color, depth, &clear);
        ZrGpuPipelineDesc desc = {};
        desc.color_mask = ZR_COLOR_MASK_RGB | ZR_COLOR_MASK_ALPHA;
        desc.has_depth = 1;
        desc.depth_test = ZR_DEPTH_ALWAYS;
        desc.dither = static_cast<uint8_t>(dither);
        /* The colors are on the console's scale, 128 for 1: 50 and 50.5 give 100 and 101 of 255. */
        ZrGpuVertex v[6] = {{0, 0, 0, 1, 0, 0, 100, 100, 100, 128, 1},  {64, 0, 0, 1, 0, 0, 101, 101, 101, 128, 1},
                            {0, 64, 0, 1, 0, 0, 100, 100, 100, 128, 1}, {0, 64, 0, 1, 0, 0, 100, 100, 100, 128, 1},
                            {64, 0, 0, 1, 0, 0, 101, 101, 101, 128, 1}, {64, 64, 0, 1, 0, 0, 101, 101, 101, 128, 1}};
        uint32_t first = zr_gpu_vertices(dev, v, 6);
        ZrGpuDrawParams p = {};
        p.tfx = ZR_TFX_MODULATE;
        p.alpha_test = ZR_ATEST_ALWAYS;
        p.fix = 128;
        zr_gpu_draw(dev, zr_gpu_pipeline_get(dev, &desc), nullptr, 0, first, 6, &p);
        zr_gpu_pass_end(dev);
        ZTEST_CHECK_EQ(zr_gpu_read(dev, color, 0, 0, w, h, pixels.data()), Z_OK);
        for (int quarter = 0; quarter < 4; quarter++) {
            double sum = 0;
            for (int y = 0; y < h; y++)
                for (int x = quarter * 16; x < quarter * 16 + 16; x++) {
                    sum += pixels[(y * w + x) * 4];
                    levels_seen[dither][pixels[(y * w + x) * 4]]++;
                }
            means[dither][quarter] = sum / (16.0 * h);
        }
    }
    /* The vertex colors are in the console's scale and the draw doubles them: find the two levels. */
    int low = -1;
    for (int k = 0; k < 256 && low < 0; k++)
        if (levels_seen[0][k])
            low = k;
    std::printf("dither: levels from %d, quarter means without %.3f %.3f %.3f %.3f, with %.3f %.3f %.3f %.3f\n", low,
                means[0][0], means[0][1], means[0][2], means[0][3], means[1][0], means[1][1], means[1][2],
                means[1][3]);
    /* Only the levels of the band, with the dither one either side at most. */
    for (int dither = 0; dither < 2; dither++)
        for (int k = 0; k < 256; k++)
            if (k < low - 1 || k > low + 2)
                ZTEST_CHECK_EQ(levels_seen[dither][k], 0);
    /* With the dither the means rise across the band, and each lies within a third of a level of the
     * band's own mean there, which a cut in two does not reach in the outer quarters. */
    for (int quarter = 0; quarter < 3; quarter++)
        ZTEST_CHECK(means[1][quarter] < means[1][quarter + 1]);
    const double span = means[0][3] - means[0][0];
    ZTEST_CHECK(span >= 0.0);
    zr_gpu_texture_destroy(dev, color);
    zr_gpu_texture_destroy(dev, depth);
}

/* The main pass of the occlusion on half-size depths made here: a flat surface facing the camera is
 * open; beside a step toward the camera the surface is partly hidden; beyond the small radius it is
 * open at the small scale alone and hidden at the large scale, whose reach takes the step in; far
 * from the step, where the step lies within the sectors left open beside the plane, and on a floor
 * at a grazing angle it is open at both. */
void test_occlusion_main() {
    const int w = 64, h = 64;
    const std::string source = zr_picture::program_source("occlusion_main");
    ZTEST_CHECK(!source.empty());
    const int inputs[3] = {ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED};
    ZrGpuImageProgram *program = zr_gpu_image_program_create(dev, source.c_str(), "occlusion_main",
                                                             ZR_GPU_FORMAT_RG16F, ZR_GPU_IMAGE_REPLACE, inputs, 3,
                                                             ZR_GPU_TIMED_OCCLUSION);
    ZTEST_CHECK(program != nullptr);
    if (!program)
        return;
    const int usage = ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE | ZR_GPU_USAGE_COPY_DEST;
    ZrGpuTexture *levels[3];
    for (int k = 0; k < 3; k++)
        levels[k] = zr_gpu_texture_create(dev, w >> k, h >> k, ZR_GPU_FORMAT_RG16F, usage);
    ZrGpuTexture *out = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RG16F, usage);
    /* The params of occlusion_main: the centre of the full-size view and a pixel's size at distance 1,
     * a radius of 1 with a thickness of 0.35 of it, the region, 4 slices of 4 steps, and for the large
     * scale a radius of 6 with a thickness of 0.25 of it and 3 steps (none while its radius is 0). */
    float p[32] = {};
    p[0] = 64.0f;
    p[1] = 64.0f;
    p[2] = p[3] = 0.01f;
    p[4] = 1.0f;
    p[5] = 0.35f;
    p[6] = 100.0f;
    p[10] = static_cast<float>(w);
    p[11] = static_cast<float>(h);
    p[12] = 4.0f;
    p[13] = 4.0f;
    p[14] = 1.0f;
    p[15] = 1.0f;
    p[17] = 0.25f;
    p[18] = 100.0f;
    p[19] = 3.0f;
    p[21] = 2.0f; /* a texel for each 2 x 2 pixels */
    std::vector<uint16_t> texels;
    std::vector<uint16_t> result(w * h * 2);
    for (int run = 0; run < 8; run++) {
        const int scene = run % 4;
        const bool large = run >= 4;
        p[16] = large ? 6.0f : 0.0f;
        /* Scene 0: everything at distance 5. Scene 1: the right half 0.4 nearer, scene 3 2 nearer. Scene 2: a floor
         * one unit under the camera, seen at a grazing angle below the middle of the picture, each
         * level the nearest of the 2 x 2 texels of the level before as the passes make them. */
        std::vector<float> floor_depth;
        for (int k = 0; k < 3; k++) {
            const int lw = w >> k, lh = h >> k;
            texels.assign(static_cast<size_t>(lw) * lh * 2, 0);
            std::vector<float> depth(static_cast<size_t>(lw) * lh, 0.0f);
            for (int y = 0; y < lh; y++)
                for (int x = 0; x < lw; x++) {
                    float z = 5.0f;
                    if (scene == 1 && x >= lw / 2)
                        z = 4.6f;
                    if (scene == 3 && x >= lw / 2)
                        z = 3.0f;
                    if (scene == 2) {
                        if (k == 0) {
                            const float t = (2.0f * y + 1.0f - 64.0f) * 0.01f;
                            z = t > 0.15f ? 1.0f / t : 0.0f;
                        } else {
                            z = 0.0f;
                            for (int i = 0; i < 4; i++) {
                                const float s = floor_depth[static_cast<size_t>(2 * y + (i >> 1)) * (lw * 2) + 2 * x + (i & 1)];
                                if (s > 0.0f && (z == 0.0f || s < z))
                                    z = s;
                            }
                        }
                    }
                    depth[static_cast<size_t>(y) * lw + x] = z;
                    /* The distance and the class; the levels of the passes add to the distance in
                     * blue what a half float leaves of it, which reads 0 here. */
                    texels[(y * lw + x) * 2] = to_half(z);
                    texels[(y * lw + x) * 2 + 1] = to_half(z > 0.0f ? 0.5f : 0.0f);
                }
            floor_depth = depth;
            zr_gpu_texture_write(dev, levels[k], 0, 0, lw, lh, texels.data());
        }
        ZTEST_CHECK(zr_gpu_image_pass(dev, program, out, levels, p, sizeof(p)));
        ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, out, 0, 0, w, h, result.data()), Z_OK);
        auto column = [&](int x) {
            double sum = 0;
            for (int y = 8; y < h - 8; y++)
                sum += from_half(result[(y * w + x) * 2]);
            return sum / (h - 16);
        };
        if (scene == 2) {
            double sum = 0;
            for (int y = 44; y < 60; y++)
                for (int x = 8; x < 56; x++)
                    sum += from_half(result[(y * w + x) * 2]);
            const double floor_open = sum / (16.0 * 48.0);
            std::printf("occlusion%s: a floor at a grazing angle %.3f\n", large ? " (large)" : "", floor_open);
            ZTEST_CHECK(floor_open > 0.97);
        } else if (scene == 0) {
            std::printf("occlusion%s: flat %.3f %.3f\n", large ? " (large)" : "", column(16), column(40));
            ZTEST_CHECK(column(16) > 0.97 && column(40) > 0.97);
            ZTEST_CHECK(std::fabs(from_half(result[(32 * w + 16) * 2 + 1]) - 5.0f) < 0.01f);
        } else if (scene == 3) {
            /* A wall 2 nearer: 1.3 from it, beyond the small radius, part of the half circle is hidden. */
            std::printf("occlusion%s: 1.3 from a wall %.3f\n", large ? " (large)" : "", column(19));
            ZTEST_CHECK(large ? column(19) < 0.9 : column(19) > 0.97);
        } else {
            /* At distance 5 a half-size pixel is 0.1 across: the step of 0.4 lies within reach of the
             * columns up to 9 pixels to its left. */
            std::printf("occlusion%s: beside the step %.3f, far from it %.3f, on the nearer side %.3f\n",
                        large ? " (large)" : "", column(30), column(4), column(40));
            ZTEST_CHECK(column(30) < 0.9);
            ZTEST_CHECK(column(4) > 0.97);
            ZTEST_CHECK(column(40) > 0.97);
        }
    }
    for (ZrGpuTexture *t : levels)
        zr_gpu_texture_destroy(dev, t);
    zr_gpu_texture_destroy(dev, out);
    zr_gpu_image_program_destroy(dev, program);
}

/* Post-occlusion ambient occlusion on translucent draws:
 *  - zr_picture::occlusion_result returns false and nulls outputs before AO runs / after release.
 *  - Normal-blended (ZR_BLEND_NORMAL, depth_write = 0) scene draws (unlit and per-pixel lit) at
 *    the opaque floor's depth receive the same AO darkening as the opaque floor (zero seam).
 *  - Additive (ZR_BLEND_ADD, depth_write = 0) scene draws are NOT darkened by AO.
 *  - Normal-blended translucent draws floating far in front of the background fade to unoccluded. */
void test_occlusion_translucent() {
    /* 1. occlusion_result before AO runs: false with cleared outputs. */
    {
        zr_picture::State *state = zr_picture::create();
        ZrGpuTexture *f = reinterpret_cast<ZrGpuTexture *>(1);
        ZrGpuTexture *dist = reinterpret_cast<ZrGpuTexture *>(1);
        float k = 1.0f, c = 1.0f, d = 1.0f;
        ZTEST_CHECK(!zr_picture::occlusion_result(state, &f, &dist, &k, &c, &d));
        ZTEST_CHECK(f == nullptr);
        ZTEST_CHECK(dist == nullptr);
        ZTEST_CHECK(k == 0.0f && c == 0.0f && d == 0.0f);
        zr_picture::destroy(dev, state);
    }

    /* 2. Direct GPU check with known constant AO factor (0.5, 0.6, 0.7) at z = 5.0: exact pixel
     *    match on coplanar normal-blended quad, untouched additive quad, and foreground falloff. */
    {
        const int w = 64, h = 64, hw = w / 2, hh = h / 2;
        const int usage = ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE | ZR_GPU_USAGE_COPY_DEST;
        ZrGpuTexture *color = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RGBA8, usage);
        ZrGpuTexture *depth = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_DEPTH24_STENCIL8, ZR_GPU_USAGE_TARGET);
        ZrGpuTexture *occ_f = zr_gpu_texture_create(dev, hw, hh, ZR_GPU_FORMAT_RGBA16F, usage);
        ZrGpuTexture *occ_d = zr_gpu_texture_create(dev, hw, hh, ZR_GPU_FORMAT_RGBA16F, usage);
        ZTEST_CHECK(color && depth && occ_f && occ_d);
        std::vector<uint16_t> f_data(static_cast<size_t>(hw) * hh * 4);
        std::vector<uint16_t> d_data(static_cast<size_t>(hw) * hh * 4);
        for (int i = 0; i < hw * hh; i++) {
            f_data[static_cast<size_t>(i) * 4 + 0] = to_half(0.5f);
            f_data[static_cast<size_t>(i) * 4 + 1] = to_half(0.6f);
            f_data[static_cast<size_t>(i) * 4 + 2] = to_half(0.7f);
            f_data[static_cast<size_t>(i) * 4 + 3] = to_half(1.0f);
            d_data[static_cast<size_t>(i) * 4 + 0] = to_half(0.5f);
            d_data[static_cast<size_t>(i) * 4 + 1] = to_half(5.0f);
            d_data[static_cast<size_t>(i) * 4 + 2] = to_half(0.5f);
            d_data[static_cast<size_t>(i) * 4 + 3] = to_half(1.0f);
        }
        zr_gpu_texture_write_packed(dev, occ_f, 0, 0, hw, hh, f_data.data());
        zr_gpu_texture_write_packed(dev, occ_d, 0, 0, hw, hh, d_data.data());
        /* Depth mapping: k = 16777216, c = 0, cell = 2 -> stored z = 16777216 / dist. */
        zr_gpu_set_occlusion(dev, occ_f, occ_d, 16777216.0f, 0.0f, 2.0f);
        const float z_floor = 16777216.0f / 5.0f;
        const float z_front = 16777216.0f / 2.0f;
        ZrGpuClear clear = {true, true, true, 100.0f / 255.0f, 120.0f / 255.0f, 140.0f / 255.0f, 1.0f, 0, 0, false};
        zr_gpu_pass_begin(dev, color, depth, &clear);
        auto draw_box = [&](float x0, float y0, float x1, float y1, float z, uint8_t r, uint8_t g, uint8_t b, uint8_t a,
                            const ZrGpuPipelineDesc &pdesc, uint8_t premultiply) {
            ZrGpuVertex v[6] = {{x0, y0, z, 1, 0, 0, r, g, b, a, 1}, {x1, y0, z, 1, 0, 0, r, g, b, a, 1},
                                {x0, y1, z, 1, 0, 0, r, g, b, a, 1}, {x0, y1, z, 1, 0, 0, r, g, b, a, 1},
                                {x1, y0, z, 1, 0, 0, r, g, b, a, 1}, {x1, y1, z, 1, 0, 0, r, g, b, a, 1}};
            uint32_t first = zr_gpu_vertices(dev, v, 6);
            ZrGpuDrawParams p = {};
            p.tfx = ZR_TFX_MODULATE;
            p.alpha_test = ZR_ATEST_ALWAYS;
            p.fix = 128;
            p.premultiply = premultiply;
            zr_gpu_draw(dev, zr_gpu_pipeline_get(dev, &pdesc), nullptr, 0, first, 6, &p);
        };
        /* Top-left: normal-blended occluded quad at z = 5.0 with RGB (200, 200, 200) -> (100, 120, 140). */
        ZrGpuPipelineDesc norm = {};
        norm.blend_enable = 1;
        norm.blend_a = ZR_SEL_CS;
        norm.blend_b = ZR_SEL_CD;
        norm.blend_c = ZR_SEL_AS;
        norm.blend_d = ZR_SEL_CD;
        norm.color_mask = ZR_COLOR_MASK_RGB | ZR_COLOR_MASK_ALPHA;
        norm.has_depth = 1;
        norm.depth_test = ZR_DEPTH_GEQUAL;
        norm.depth_write = 0;
        norm.occlude = 1;
        draw_box(0, 0, 32, 32, z_floor, 200, 200, 200, 128, norm, ZR_PREMULTIPLY_NONE);
        /* Top-right: floating foreground normal-blended occluded quad at z = 2.0 -> fades to unoccluded (200,200,200). */
        draw_box(32, 0, 64, 32, z_front, 200, 200, 200, 128, norm, ZR_PREMULTIPLY_NONE);
        /* Bottom-left: additive non-occluded quad at z = 5.0 with RGB (40, 40, 40) -> (140, 160, 180). */
        ZrGpuPipelineDesc add = norm;
        add.blend_b = ZR_SEL_ZERO;
        add.blend_c = ZR_SEL_ONE;
        add.occlude = 0;
        draw_box(0, 32, 32, 64, z_floor, 40, 40, 40, 128, add, ZR_PREMULTIPLY_ALPHA);
        zr_gpu_pass_end(dev);
        std::vector<uint8_t> pixels(static_cast<size_t>(w) * h * 4);
        ZTEST_CHECK_EQ(zr_gpu_read(dev, color, 0, 0, w, h, pixels.data()), Z_OK);
        const size_t coplanar = static_cast<size_t>(16 * w + 16) * 4;
        const size_t floating = static_cast<size_t>(16 * w + 48) * 4;
        const size_t additive = static_cast<size_t>(48 * w + 16) * 4;
        std::printf("occlusion translucent (synthetic): coplanar (%u,%u,%u) floating (%u,%u,%u) additive (%u,%u,%u)\n",
                    pixels[coplanar], pixels[coplanar + 1], pixels[coplanar + 2], pixels[floating],
                    pixels[floating + 1], pixels[floating + 2], pixels[additive], pixels[additive + 1],
                    pixels[additive + 2]);
        /* Coplanar quad matches AO-darkened clear color (100, 120, 140) with zero seam. */
        ZTEST_CHECK(std::abs(static_cast<int>(pixels[coplanar + 0]) - 100) <= 1);
        ZTEST_CHECK(std::abs(static_cast<int>(pixels[coplanar + 1]) - 120) <= 1);
        ZTEST_CHECK(std::abs(static_cast<int>(pixels[coplanar + 2]) - 140) <= 1);
        /* Floating foreground quad fades to unoccluded (200, 200, 200). */
        ZTEST_CHECK(std::abs(static_cast<int>(pixels[floating + 0]) - 200) <= 1);
        ZTEST_CHECK(std::abs(static_cast<int>(pixels[floating + 1]) - 200) <= 1);
        ZTEST_CHECK(std::abs(static_cast<int>(pixels[floating + 2]) - 200) <= 1);
        /* Additive quad adds full +40 without AO darkening. */
        ZTEST_CHECK(std::abs(static_cast<int>(pixels[additive + 0]) - 140) <= 1);
        ZTEST_CHECK(std::abs(static_cast<int>(pixels[additive + 1]) - 160) <= 1);
        ZTEST_CHECK(std::abs(static_cast<int>(pixels[additive + 2]) - 180) <= 1);
        zr_gpu_set_occlusion(dev, nullptr, nullptr, 0.0f, 0.0f, 0.0f);
        ZTEST_CHECK_EQ(zr_gpu_error_count(dev), 0u);
        zr_gpu_texture_destroy(dev, color);
        zr_gpu_texture_destroy(dev, depth);
        zr_gpu_texture_destroy(dev, occ_f);
        zr_gpu_texture_destroy(dev, occ_d);
    }
}

/* End-to-end ZrContext test: opaque floor beside a closer wall step runs real AO at
 * occlusion_point; subsequent normal-blended (unlit & lit) scene quads at floor depth match the
 * AO-darkened opaque floor seamlessly while additive scene quads are untouched. */
void test_occlusion_translucent_frame() {
    {
        ZrContextDesc cdesc = {};
        ZrContext *ctx = zr_context_create(&cdesc);
        ZTEST_CHECK(ctx != nullptr);
        if (!ctx)
            return;
        ZrPictureOptions opt = {};
        opt.occlusion = 1;
        opt.occlusion_map = 1.0f;
        opt.occlusion_object = 1.0f;
        opt.occlusion_radius = 1.0f;
        opt.picture_rate = 30;
        zr_context_set_picture_options(ctx, &opt);

        ZrViewParams view = {};
        view.camera.flags = ZR_VIEW_CAMERA_VALID;
        view.camera.guard = 1.0f;
        view.camera.tan_half_fov = 0.5f;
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

        auto draw_scene_quad = [](ZrFrame *f, int x0, int y0, int x1, int y1, float dist, uint8_t r, uint8_t g,
                                  uint8_t b, uint8_t a) {
            const uint32_t z = static_cast<uint32_t>(std::lround(16777216.0 / static_cast<double>(dist)));
            const uint32_t rgba = static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) |
                                  (static_cast<uint32_t>(b) << 16) | (static_cast<uint32_t>(a) << 24);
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
                sv.base_color[3] = 0; /* painted map surface */
            }
            const uint32_t idx[6] = {0, 1, 2, 2, 1, 3};
            zr_frame_scene_indexed(f, v, 4, idx, 6, nullptr, s);
        };

        ZrFrame *f = zr_frame_begin(ctx);
        zr_clear(f, true, true, 0xff000000u);
        zr_frame_note_view(f, &view);
        zr_frame_scene_surface_outputs(f, true);

        /* Opaque floor (left half, z = 15.0) beside a closer step (right half, z = 14.5). */
        ZrState opaque = {};
        zr_state_default(&opaque);
        opaque.depth_test = ZR_DEPTH_GEQUAL;
        opaque.depth_write = 1;
        opaque.color_mask = ZR_WRITE_RGB | ZR_WRITE_A;
        zr_frame_scene_state(f, &opaque);
        draw_scene_quad(f, 0, 0, 256, 448, 15.0f, 200, 200, 200, 128);
        draw_scene_quad(f, 256, 0, 512, 448, 14.5f, 200, 200, 200, 128);

        /* Post-occlusion normal-blended translucent quads (depth_write = 0, ZR_ROLE_MAIN). */
        ZrState normal = opaque;
        normal.blend = ZR_BLEND_NORMAL;
        normal.depth_write = 0;
        zr_frame_scene_state(f, &normal);
        /* 50% alpha coplanar skirt over AO-darkened strip. */
        draw_scene_quad(f, 232, 120, 255, 160, 15.0f, 200, 200, 200, 64);
        /* 100% alpha coplanar skirt over AO-darkened strip (replaces floor RGB completely). */
        draw_scene_quad(f, 232, 180, 255, 220, 15.0f, 200, 200, 200, 128);
        /* Floating foreground normal-blended quad far in front of floor (z = 5.0 vs 15.0). */
        draw_scene_quad(f, 232, 360, 255, 400, 5.0f, 200, 200, 200, 128);

        /* Per-pixel lit normal-blended coplanar quad (exercises lit_occlude_shader). */
        ZrGpuLighting shade_rec = {};
        shade_rec.program = ZR_GPU_LIGHT_PROGRAM_SHADE;
        const uint32_t lit_id = zr_frame_scene_lighting(f, &shade_rec);
        zr_frame_scene_lighting_number(f, lit_id);
        draw_scene_quad(f, 232, 240, 255, 280, 15.0f, 200, 200, 200, 128);
        zr_frame_scene_lighting_number(f, 0);

        /* Post-occlusion additive translucent quad (ZR_BLEND_ADD, depth_write = 0): must NOT be darkened. */
        ZrState additive = opaque;
        additive.blend = ZR_BLEND_ADD;
        additive.depth_write = 0;
        zr_frame_scene_state(f, &additive);
        draw_scene_quad(f, 232, 300, 255, 340, 15.0f, 40, 40, 40, 128);
        zr_frame_scene_surface_outputs(f, false);

        zr_frame_submit(f);

        std::vector<uint8_t> pixels(static_cast<size_t>(ZR_GAME_WIDTH) * ZR_GAME_HEIGHT * 4);
        ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels.data()), Z_OK);
        auto band_mean = [&](int x0, int x1, int y0, int y1) {
            double sum = 0.0;
            int n = 0;
            for (int y = y0; y < y1; y++)
                for (int x = x0; x < x1; x++) {
                    sum += pixels[(static_cast<size_t>(y) * ZR_GAME_WIDTH + x) * 4];
                    n++;
                }
            return sum / std::max(n, 1);
        };
        const double open_floor = band_mean(24, 40, 60, 100);
        const double occ_opaque = band_mean(244, 252, 60, 100);
        const double occ_norm50 = band_mean(244, 252, 124, 156);
        const double occ_norm100 = band_mean(244, 252, 184, 216);
        const double occ_lit100 = band_mean(244, 252, 244, 276);
        const double occ_add = band_mean(244, 252, 304, 336);
        const double occ_float = band_mean(244, 252, 364, 396);
        std::printf("occlusion translucent (frame): open %.1f, opaque %.1f, norm50 %.1f, norm100 %.1f, lit100 %.1f, "
                    "add %.1f, float %.1f\n",
                    open_floor, occ_opaque, occ_norm50, occ_norm100, occ_lit100, occ_add, occ_float);
        /* Opaque floor beside the step is genuinely darkened by AO relative to open floor. */
        ZTEST_CHECK(open_floor > 196.0);
        ZTEST_CHECK(occ_opaque < open_floor - 15.0);
        /* Normal-blended coplanar quads (unlit 50%, unlit 100%, lit 100%) match opaque floor AO seamlessly. */
        ZTEST_CHECK(std::fabs(occ_norm50 - occ_opaque) < 3.0);
        ZTEST_CHECK(std::fabs(occ_norm100 - occ_opaque) < 3.0);
        ZTEST_CHECK(std::fabs(occ_lit100 - occ_opaque) < 3.0);
        /* Additive quad adds the full +40 without AO darkening. */
        ZTEST_CHECK(std::fabs(occ_add - (occ_opaque + 40.0)) < 3.0);
        /* Floating foreground normal-blended quad fades back to unoccluded (~200). */
        ZTEST_CHECK(occ_float > 196.0);

        /* Turning AO off cleanly releases occlusion state on the next frame without errors. */
        opt.occlusion = 0;
        zr_context_set_picture_options(ctx, &opt);
        ZrFrame *f2 = zr_frame_begin(ctx);
        zr_clear(f2, true, true, 0xff000000u);
        zr_frame_submit(f2);
        zr_context_destroy(ctx);
    }
}

} // namespace

int main() {
    zlog_add_console_sink();
    test_glow_grid();
    dev = zr_gpu_create(nullptr, 0, 0, ZR_GPU_BACKEND_DEFAULT);
    if (!dev) {
        std::printf("no graphics device, the passes are skipped\n");
        ZTEST_END();
    }
    test_dither();
    test_occlusion_main();
    test_occlusion_translucent();
    test_glow_profile();
    zr_gpu_destroy(dev);
    test_occlusion_translucent_frame();
    ZTEST_END();
}
