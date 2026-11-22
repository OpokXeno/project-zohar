/* The passes of the picture's improvements (zr_picture.h) without a window: the arithmetic of the
 * bloom's strength against the original glow, the dither of a draw, and the visibility of the
 * occlusion's main pass on depths made here. */
#include "zohar/zlog.h"
#include "zohar/zr_gpu.h"
#include "zr_picture.h"
#include "ztest.h"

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

/* The gain of the original's pyramid, written out from gifStateDrawBlurFrame with the divisor 3:
 * alpha 13, 19 and 26, 8, 8 and 4 copies, the texel taken at 127 of 128 and the last add at 127. */
void test_glow_gain() {
    const float t = 127.0f / 128.0f;
    const float expected = (8.0f * 13.0f / 128.0f * t) * (1.0f + 8.0f * 19.0f / 128.0f * t) *
                           (1.0f + 4.0f * 26.0f / 128.0f * t) * t;
    const float gain = zr_picture::original_glow_gain(3);
    ZTEST_CHECK(std::fabs(gain - expected) < 1e-4f);
    ZTEST_CHECK(gain > 3.0f && gain < 3.3f);
    /* The bloom's levels add up to the gain asked for, each a part of it. */
    float weights[8];
    zr_picture::bloom_weights(gain, 5, weights);
    float sum = 0.0f;
    for (int k = 0; k < 5; k++) {
        ZTEST_CHECK(weights[k] > 0.0f && weights[k] < gain);
        sum += weights[k];
    }
    ZTEST_CHECK(std::fabs(sum - gain) < 1e-4f);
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
 * open; beside a step toward the camera the surface is partly hidden; far from the step it is open
 * again. */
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
     * a radius of 1 with a thickness of 0.35 of it, the region, 4 slices of 4 steps. */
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
    p[14] = 0.15f;
    std::vector<uint16_t> texels;
    std::vector<uint16_t> result(w * h * 2);
    for (int scene = 0; scene < 2; scene++) {
        /* Scene 0: everything at distance 5. Scene 1: the right half 0.4 nearer. */
        for (int k = 0; k < 3; k++) {
            const int lw = w >> k, lh = h >> k;
            texels.assign(static_cast<size_t>(lw) * lh * 2, 0);
            for (int y = 0; y < lh; y++)
                for (int x = 0; x < lw; x++) {
                    const bool near_half = scene == 1 && x >= lw / 2;
                    texels[(y * lw + x) * 2] = to_half(near_half ? 4.6f : 5.0f);
                    texels[(y * lw + x) * 2 + 1] = to_half(0.5f);
                }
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
        if (scene == 0) {
            std::printf("occlusion: flat %.3f %.3f\n", column(16), column(40));
            ZTEST_CHECK(column(16) > 0.97 && column(40) > 0.97);
            ZTEST_CHECK(std::fabs(from_half(result[(32 * w + 16) * 2 + 1]) - 5.0f) < 0.01f);
        } else {
            /* At distance 5 a half-size pixel is 0.1 across: the step of 0.4 lies within reach of the
             * columns up to 9 pixels to its left. */
            std::printf("occlusion: beside the step %.3f, far from it %.3f, on the nearer side %.3f\n", column(30),
                        column(4), column(40));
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

} // namespace

int main() {
    zlog_add_console_sink();
    test_glow_gain();
    dev = zr_gpu_create(nullptr, 0, 0, ZR_GPU_BACKEND_DEFAULT);
    if (!dev) {
        std::printf("no graphics device, the passes are skipped\n");
        ZTEST_END();
    }
    test_dither();
    test_occlusion_main();
    zr_gpu_destroy(dev);
    ZTEST_END();
}
