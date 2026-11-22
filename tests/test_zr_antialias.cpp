/* The anti-aliasing of the render services (video.antialiasing, zr_picture.h): the meaning of its
 * levels, the size of supersampling's target, and without a window on a graphics device: the area
 * filter that brings a supersampled picture down against the coverage-weighted means computed here,
 * SMAA on a synthetic stair-step edge, and the reset of TAA's history. */
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zr_gpu.h"
#include "zr_picture.h"
#include "ztest.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

ZrGpuDevice *dev;

/* The levels: about as many samples a pixel in every kind. */
void test_levels() {
    ZrAntialiasingLevel l;
    zr_antialiasing_level(ZR_ANTIALIASING_2X, &l);
    ZTEST_CHECK(l.supersample == 1.5f);
    ZTEST_CHECK_EQ(l.smaa_quality, 1);
    ZTEST_CHECK_EQ(l.taa_positions, 2);
    zr_antialiasing_level(ZR_ANTIALIASING_4X, &l);
    ZTEST_CHECK(l.supersample == 2.0f);
    ZTEST_CHECK_EQ(l.smaa_quality, 2);
    ZTEST_CHECK_EQ(l.taa_positions, 4);
    zr_antialiasing_level(ZR_ANTIALIASING_8X, &l);
    ZTEST_CHECK(l.supersample == 3.0f);
    ZTEST_CHECK_EQ(l.smaa_quality, 3);
    ZTEST_CHECK_EQ(l.taa_positions, 8);
    /* A level out of range takes the nearest. */
    zr_antialiasing_level(7, &l);
    ZTEST_CHECK(l.supersample == 3.0f);
    zr_antialiasing_level(-1, &l);
    ZTEST_CHECK(l.supersample == 1.5f);
    /* The presets of the reference: medium without diagonals and corners, ultra with both. */
    float p[4];
    zr_picture::smaa_preset(1, p);
    ZTEST_CHECK(p[0] == 0.1f && p[1] == 8.0f && p[2] == 0.0f && p[3] < 0.0f);
    zr_picture::smaa_preset(3, p);
    ZTEST_CHECK(p[0] == 0.05f && p[1] == 32.0f && p[2] == 16.0f && p[3] == 25.0f);
    /* TAA's offsets: distinct points within a pixel, centred, repeating after the positions. */
    for (int positions : {2, 4, 8}) {
        float sum[2] = {0, 0};
        std::vector<std::pair<float, float>> seen;
        for (int i = 0; i < positions; i++) {
            float o[2];
            zr_picture::taa_jitter(static_cast<uint64_t>(i), positions, o);
            ZTEST_CHECK(o[0] >= -0.5f && o[0] < 0.5f && o[1] >= -0.5f && o[1] < 0.5f);
            for (const auto &s : seen)
                ZTEST_CHECK(s.first != o[0] || s.second != o[1]);
            seen.emplace_back(o[0], o[1]);
            sum[0] += o[0];
            sum[1] += o[1];
            float again[2];
            zr_picture::taa_jitter(static_cast<uint64_t>(i + positions), positions, again);
            ZTEST_CHECK(again[0] == o[0] && again[1] == o[1]);
        }
        ZTEST_CHECK(std::fabs(sum[0] / positions) < 0.13f && std::fabs(sum[1] / positions) < 0.13f);
    }
}

/* Supersampling's target: the factor on each side, then the limits of a side and of all pixels. */
void test_supersample_size() {
    int out[2];
    ZTEST_CHECK_EQ(zr_supersample_size(512, 448, 2.0f, 16384, out), 0);
    ZTEST_CHECK(out[0] == 1024 && out[1] == 896);
    ZTEST_CHECK_EQ(zr_supersample_size(512, 448, 1.5f, 16384, out), 0);
    ZTEST_CHECK(out[0] == 768 && out[1] == 672);
    ZTEST_CHECK_EQ(zr_supersample_size(1920, 1080, 3.0f, 16384, out), 0);
    ZTEST_CHECK(out[0] == 5760 && out[1] == 3240);
    /* 5120 x 1440 three times is 15360 x 4320, 66.4 million pixels, within 8192 x 8192. */
    ZTEST_CHECK_EQ(zr_supersample_size(5120, 1440, 3.0f, 16384, out), 0);
    ZTEST_CHECK(out[0] == 15360 && out[1] == 4320);
    /* 4096 x 2400 three times is 12288 x 7200, 88.5 million: reduced in proportion. */
    ZTEST_CHECK_EQ(zr_supersample_size(4096, 2400, 3.0f, 16384, out), 1);
    ZTEST_CHECK(static_cast<long long>(out[0]) * out[1] <= ZR_SUPERSAMPLE_MAX_PIXELS);
    ZTEST_CHECK(out[0] > 4096 * 2 && std::abs(out[0] * 2400 - out[1] * 4096) <= 4096);
    /* A side the device does not take. */
    ZTEST_CHECK_EQ(zr_supersample_size(3840, 2160, 3.0f, 8192, out), 1);
    ZTEST_CHECK(out[0] == 8192 && out[1] == 4608);
    /* Never below the size given. */
    ZTEST_CHECK_EQ(zr_supersample_size(8192, 100, 2.0f, 8192, out), 1);
    ZTEST_CHECK(out[0] == 8192 && out[1] == 100);
}

double to_linear(double c) {
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

double to_srgb(double c) {
    c = std::clamp(c, 0.0, 1.0);
    return c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055;
}

ZrGpuTexture *picture(int w, int h, const std::vector<uint8_t> &rgba) {
    ZrGpuTexture *t = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RGBA8,
                                            ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE |
                                                ZR_GPU_USAGE_COPY_DEST);
    if (t)
        zr_gpu_texture_write(dev, t, 0, 0, w, h, rgba.data());
    return t;
}

/* The area filter at 1.5, 2 and 3 source pixels a pixel: each pixel is the mean of the source pixels
 * under it weighted by the share of each it covers, in linear light, and the alpha's plain mean. */
void test_area_resolve() {
    const int sw = 36, sh = 24;
    std::vector<uint8_t> src(static_cast<size_t>(sw) * sh * 4);
    for (int y = 0; y < sh; y++)
        for (int x = 0; x < sw; x++) {
            uint8_t *p = &src[(static_cast<size_t>(y) * sw + x) * 4];
            /* A checkerboard of single pixels, a thin bright line and a ramp. */
            p[0] = ((x + y) & 1) ? 255 : 0;
            p[1] = x == 7 ? 255 : 20;
            p[2] = static_cast<uint8_t>(x * 7);
            p[3] = static_cast<uint8_t>(y * 10);
        }
    ZrGpuTexture *source = picture(sw, sh, src);
    zr_picture::State *state = zr_picture::create();
    for (double ratio : {1.5, 2.0, 3.0}) {
        const int dw = static_cast<int>(sw / ratio), dh = static_cast<int>(sh / ratio);
        ZrGpuTexture *down = zr_picture::area_resolve(dev, state, source, dw, dh);
        ZTEST_CHECK(down != nullptr);
        if (!down)
            continue;
        std::vector<uint8_t> got(static_cast<size_t>(dw) * dh * 4);
        ZTEST_CHECK_EQ(zr_gpu_read(dev, down, 0, 0, dw, dh, got.data()), Z_OK);
        int worst = 0;
        for (int y = 0; y < dh; y++)
            for (int x = 0; x < dw; x++) {
                double sum[4] = {}, total = 0;
                for (int j = 0; j < sh; j++)
                    for (int i = 0; i < sw; i++) {
                        const double wx =
                            std::max(0.0, std::min((x + 1) * ratio, i + 1.0) - std::max(x * ratio, double(i)));
                        const double wy =
                            std::max(0.0, std::min((y + 1) * ratio, j + 1.0) - std::max(y * ratio, double(j)));
                        const double w = wx * wy;
                        if (w <= 0)
                            continue;
                        const uint8_t *p = &src[(static_cast<size_t>(j) * sw + i) * 4];
                        for (int k = 0; k < 3; k++)
                            sum[k] += to_linear(p[k] / 255.0) * w;
                        sum[3] += p[3] / 255.0 * w;
                        total += w;
                    }
                for (int k = 0; k < 4; k++) {
                    const double v = k < 3 ? to_srgb(sum[k] / total) : sum[k] / total;
                    const int expected = static_cast<int>(std::lround(v * 255.0));
                    worst = std::max(worst, std::abs(expected - got[(static_cast<size_t>(y) * dw + x) * 4 + k]));
                }
            }
        std::printf("area filter at %.1f: largest difference %d\n", ratio, worst);
        ZTEST_CHECK(worst <= 1);
    }
    zr_picture::destroy(dev, state);
    zr_gpu_texture_destroy(dev, source);
}

/* SMAA on a stair-step edge of gentle slope: the pixels away from the edge keep their bytes, the
 * alpha is kept everywhere, and along the edge each column's sum comes nearer the coverage of the
 * true line than the stair-step's whole pixels: on average less than half as far. */
void test_smaa_edge() {
    const int w = 96, h = 48;
    std::vector<uint8_t> src(static_cast<size_t>(w) * h * 4);
    /* White above the line y = 16 + (x - 4) / 8, black below: steps of 8 pixels whose edges meet the
     * line at their middles. */
    auto line_at = [](double x) { return 16.0 + (x - 4.0) / 8.0; };
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t *p = &src[(static_cast<size_t>(y) * w + x) * 4];
            const bool white = y < line_at(std::floor(x / 8.0) * 8.0 + 4.0);
            p[0] = p[1] = p[2] = white ? 255 : 0;
            p[3] = static_cast<uint8_t>(x + y);
        }
    ZrGpuTexture *target = picture(w, h, src);
    zr_picture::State *state = zr_picture::create();
    for (int level = 0; level < ZR_ANTIALIASING_LEVELS; level++) {
        zr_gpu_texture_write(dev, target, 0, 0, w, h, src.data());
        zr_picture::AntialiasInputs in;
        in.target = target;
        in.kind = ZR_ANTIALIASING_SMAA;
        in.level = level;
        ZTEST_CHECK(zr_picture::antialias(dev, state, in));
        std::vector<uint8_t> got(src.size());
        ZTEST_CHECK_EQ(zr_gpu_read(dev, target, 0, 0, w, h, got.data()), Z_OK);
        int alpha_changed = 0, far_changed = 0, blended_columns = 0;
        double error = 0.0, error_before = 0.0;
        for (int x = 8; x < w - 8; x++) {
            double coverage = 0.0, sum = 0.0, sum_before = 0.0;
            bool blended = false;
            for (int y = 0; y < h; y++) {
                const size_t at = (static_cast<size_t>(y) * w + x) * 4;
                alpha_changed += got[at + 3] != src[at + 3];
                const double edge = line_at(x + 0.5);
                if (std::fabs(y + 0.5 - edge) > 3.0)
                    far_changed += got[at] != src[at];
                if (got[at] != 0 && got[at] != 255)
                    blended = true;
                sum += got[at] / 255.0;
                sum_before += src[at] / 255.0;
                coverage += std::clamp(edge - y, 0.0, 1.0);
            }
            blended_columns += blended;
            error += std::fabs(sum - coverage) / (w - 16);
            error_before += std::fabs(sum_before - coverage) / (w - 16);
        }
        std::printf("smaa level %d: %d of %d columns blended, mean error of a column %.3f pixels, %.3f before\n", level,
                    blended_columns, w - 16, error, error_before);
        ZTEST_CHECK_EQ(alpha_changed, 0);
        ZTEST_CHECK_EQ(far_changed, 0);
        ZTEST_CHECK(blended_columns >= (w - 16) * 3 / 4);
        ZTEST_CHECK(error < 0.5 * error_before);
    }
    zr_picture::destroy(dev, state);
    zr_gpu_texture_destroy(dev, target);
}

/* TAA's history: a picture that follows the one before is mixed with it, one after a gap of frames
 * starts the history again and is kept as it is. */
void test_taa_reset() {
    const int w = 16, h = 16;
    auto filled = [&](bool checker, uint8_t a, uint8_t b) {
        std::vector<uint8_t> p(static_cast<size_t>(w) * h * 4);
        for (int i = 0; i < w * h; i++) {
            const uint8_t v = checker && ((i % w + i / w) & 1) ? b : a;
            p[static_cast<size_t>(i) * 4] = p[static_cast<size_t>(i) * 4 + 1] = p[static_cast<size_t>(i) * 4 + 2] = v;
            p[static_cast<size_t>(i) * 4 + 3] = 77;
        }
        return p;
    };
    const std::vector<uint8_t> first = filled(false, 150, 150), second = filled(true, 100, 200);
    ZrGpuTexture *target = picture(w, h, first);
    ZrGpuTexture *motion =
        zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RG16F, ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_DEST);
    const std::vector<uint8_t> zeros(static_cast<size_t>(w) * h * 4, 0);
    zr_gpu_texture_write(dev, motion, 0, 0, w, h, zeros.data());
    ZrGpuTexture *depth =
        zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_DEPTH24_STENCIL8, ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED);
    ZrGpuClear clear = {};
    clear.clear_depth = clear.clear_mask = true;
    zr_gpu_pass_begin(dev, target, depth, &clear);
    zr_gpu_pass_end(dev);
    zr_picture::State *state = zr_picture::create();
    zr_picture::AntialiasInputs in;
    in.target = target;
    in.depth = depth;
    in.motion = motion;
    in.kind = ZR_ANTIALIASING_TAA;
    in.level = ZR_ANTIALIASING_2X; /* two positions, no sharpening: the mix is half and half */
    auto run = [&](uint64_t frame, const std::vector<uint8_t> &pixels) {
        zr_gpu_texture_write(dev, target, 0, 0, w, h, pixels.data());
        in.frame = frame;
        ZTEST_CHECK(zr_picture::antialias(dev, state, in));
        std::vector<uint8_t> got(pixels.size());
        ZTEST_CHECK_EQ(zr_gpu_read(dev, target, 0, 0, w, h, got.data()), Z_OK);
        return got;
    };
    /* The first picture: no history, kept as it is. */
    std::vector<uint8_t> got = run(1, first);
    ZTEST_CHECK(got == first);
    /* The next frame: half of each, the history within the neighbourhood's range. */
    got = run(2, second);
    int off = 0;
    for (int i = 0; i < w * h; i++) {
        const int expected = (second[static_cast<size_t>(i) * 4] + 150) / 2;
        off = std::max(off, std::abs(got[static_cast<size_t>(i) * 4] - expected));
        ZTEST_CHECK_EQ(got[static_cast<size_t>(i) * 4 + 3], 77);
    }
    std::printf("taa: largest difference from the mix %d\n", off);
    ZTEST_CHECK(off <= 1);
    /* A frame that does not follow: the history is dropped. */
    run(3, first);
    got = run(9, second);
    ZTEST_CHECK(got == second);
    zr_picture::destroy(dev, state);
    zr_gpu_texture_destroy(dev, target);
    zr_gpu_texture_destroy(dev, motion);
    zr_gpu_texture_destroy(dev, depth);
}

} // namespace

int main() {
    zlog_add_console_sink();
    test_levels();
    test_supersample_size();
    dev = zr_gpu_create(nullptr, 0, 0, ZR_GPU_BACKEND_DEFAULT);
    if (!dev) {
        std::printf("no graphics device, the passes are skipped\n");
        ZTEST_END();
    }
    test_area_resolve();
    test_smaa_edge();
    test_taa_reset();
    zr_gpu_destroy(dev);
    ZTEST_END();
}
