/* The light the scenery throws on lit surfaces (zr_bounce.h) without a window: the sizes of its levels, the
 * share of its history, and on a graphics device the gather pass on levels and surfaces made here: a lit
 * surface facing a red painted wall takes the wall's red, one turned away takes much less, one beyond the
 * reach nothing, and a surface near the edge of the picture, part of whose surroundings lie off it, no
 * more than in the middle. */
#include "zohar/zlog.h"
#include "zohar/zr_gpu.h"
#include "zr_bounce.h"
#include "ztest.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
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

/* Packs a world unit normal and its 2-bit source marker into RGB10A2Unorm (ZR_GPU_OUTPUT_NORMAL). */
uint32_t pack_normal(float x, float y, float z, uint32_t kind) {
    auto enc = [](float v) -> uint32_t {
        const float u = std::clamp(v * 0.5f + 0.5f, 0.0f, 1.0f);
        return static_cast<uint32_t>(std::lround(u * 1023.0f)) & 1023u;
    };
    return enc(x) | (enc(y) << 10) | (enc(z) << 20) | ((kind & 3u) << 30);
}

void test_levels() {
    const zr_bounce::Levels a = zr_bounce::levels(5120, 1440);
    ZTEST_CHECK_EQ(a.half[0], 1280);
    ZTEST_CHECK_EQ(a.height[0], 360);
    ZTEST_CHECK_EQ(a.half[1], 320);
    ZTEST_CHECK_EQ(a.height[1], 90);
    ZTEST_CHECK_EQ(a.half[2], 80);
    ZTEST_CHECK_EQ(a.height[2], 23);
    ZTEST_CHECK_EQ(a.half[3], 20);
    ZTEST_CHECK_EQ(a.height[3], 6);
    /* A size that is not a multiple of four keeps its last pixels. */
    const zr_bounce::Levels b = zr_bounce::levels(513, 7);
    ZTEST_CHECK_EQ(b.half[0], 129);
    ZTEST_CHECK_EQ(b.height[0], 2);
    ZTEST_CHECK_EQ(b.half[3], 3);
    ZTEST_CHECK_EQ(b.height[3], 1);
    /* About 100 ms of pictures, from 2 to 24. */
    ZTEST_CHECK(std::fabs(zr_bounce::history_share(30) - 1.0f / 3.0f) < 1e-6f);
    ZTEST_CHECK(std::fabs(zr_bounce::history_share(240) - 1.0f / 24.0f) < 1e-6f);
    ZTEST_CHECK(std::fabs(zr_bounce::history_share(10) - 0.5f) < 1e-6f);
    ZTEST_CHECK(std::fabs(zr_bounce::history_share(1000) - 1.0f / 24.0f) < 1e-6f);
}

/* A texture of four half floats with the given texels, made by a pass from two textures of two half floats
 * (zr_gpu_texture_write writes four bytes a texel). */
ZrGpuTexture *half_texture(int width, int height, const std::vector<uint16_t> &texels) {
    static const char kJoin[] = R"(
struct Params { p: array<vec4f, 16>, }
@group(0) @binding(0) var<uniform> u: Params;
@group(0) @binding(1) var linear_clamp: sampler;
@group(0) @binding(2) var first: texture_2d<f32>;
@group(0) @binding(3) var second: texture_2d<f32>;
struct ImageOut { @builtin(position) position: vec4f, }
@vertex
fn vs_image(@builtin(vertex_index) index: u32) -> ImageOut {
    var out: ImageOut;
    let x = f32((index << 1u) & 2u);
    let y = f32(index & 2u);
    out.position = vec4f(x * 2.0 - 1.0, 1.0 - y * 2.0, 0.0, 1.0);
    return out;
}
@fragment
fn join(in: ImageOut) -> @location(0) vec4f {
    let q = vec2i(in.position.xy);
    return vec4f(textureLoad(first, q, 0).rg, textureLoad(second, q, 0).rg);
}
)";
    static ZrGpuImageProgram *program = nullptr;
    if (!program) {
        const int inputs[2] = {ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED};
        program = zr_gpu_image_program_create(dev, kJoin, "join", ZR_GPU_FORMAT_RGBA16F, ZR_GPU_IMAGE_REPLACE, inputs,
                                              2, ZR_GPU_TIMED_FLAT);
    }
    const int usage = ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE | ZR_GPU_USAGE_COPY_DEST;
    ZrGpuTexture *halves[2];
    std::vector<uint16_t> part(static_cast<size_t>(width) * height * 2);
    for (int k = 0; k < 2; k++) {
        halves[k] = zr_gpu_texture_create(dev, width, height, ZR_GPU_FORMAT_RG16F, usage);
        for (size_t i = 0; i < static_cast<size_t>(width) * height; i++) {
            part[i * 2] = texels[i * 4 + 2 * k];
            part[i * 2 + 1] = texels[i * 4 + 2 * k + 1];
        }
        zr_gpu_texture_write(dev, halves[k], 0, 0, width, height, part.data());
    }
    ZrGpuTexture *out = zr_gpu_texture_create(dev, width, height, ZR_GPU_FORMAT_RGBA16F, usage);
    ZTEST_CHECK(program && zr_gpu_image_pass(dev, program, out, halves, nullptr, 0));
    for (ZrGpuTexture *t : halves)
        zr_gpu_texture_destroy(dev, t);
    return out;
}

/* The gather pass over a picture of 64 x 64 filled by a red wall that faces the camera at distance 5,
 * painted and without fog, and one lit surface in front of it, as its levels and the outputs give them. */
struct Scene {
    float receiver_z = 4.0f;
    float normal[3] = {0.0f, 0.0f, -1.0f};
    int receiver[2] = {32, 32};
};

/* The light gathered at the receiver's quarter texel: red, green, blue and the distance. */
void gather(ZrGpuImageProgram *program, const Scene &scene, float out[4]) {
    const int w = 64, h = 64;
    const int usage = ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE | ZR_GPU_USAGE_COPY_DEST;
    /* The levels of 16, 64 and 256 pixels a texel: the wall's colour and distance, its weight and its
     * direction across the view (none: it faces the camera). */
    const int sizes[3][2] = {{4, 4}, {1, 1}, {1, 1}};
    ZrGpuTexture *levels[3];
    for (int k = 0; k < 3; k++) {
        const int half = sizes[k][0], lh = sizes[k][1];
        std::vector<uint16_t> texels(static_cast<size_t>(2 * half) * lh * 4, 0);
        for (int y = 0; y < lh; y++)
            for (int x = 0; x < half; x++) {
                uint16_t *left = &texels[(static_cast<size_t>(y) * 2 * half + x) * 4];
                uint16_t *right = &texels[(static_cast<size_t>(y) * 2 * half + half + x) * 4];
                left[0] = to_half(0.8f);
                left[1] = to_half(0.0f);
                left[2] = to_half(0.0f);
                left[3] = to_half(5.0f);
                right[0] = to_half(1.0f);
            }
        levels[k] = half_texture(2 * half, lh, texels);
    }
    /* The outputs at full size: the stored depth (D / 2^24) of the receiver, k / (D - c) with c = 0, so that
     * the depths of the test are exact in a half float; its normal; its class. */
    const float k_depth = 5.0f * 8388608.0f;
    ZrGpuTexture *base = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RGBA8, usage);
    std::vector<uint16_t> d(static_cast<size_t>(w) * h * 4, 0);
    std::vector<uint32_t> n(static_cast<size_t>(w) * h, 0);
    std::vector<uint8_t> b(static_cast<size_t>(w) * h * 4, 0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const size_t i = static_cast<size_t>(y) * w + x;
            const bool here = x / 4 == scene.receiver[0] / 4 && y / 4 == scene.receiver[1] / 4;
            const float z = here ? scene.receiver_z : 5.0f;
            d[i * 4] = to_half(k_depth / z / 16777216.0f);
            b[i * 4 + 3] = here ? 255 : 128;
            if (here) {
                n[i] = pack_normal(scene.normal[0], scene.normal[1], scene.normal[2], 3u);
                b[i * 4] = b[i * 4 + 1] = b[i * 4 + 2] = 200;
            }
        }
    ZrGpuTexture *depth = half_texture(w, h, d);
    ZrGpuTexture *normal = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RGB10A2, usage);
    zr_gpu_texture_write_packed(dev, normal, 0, 0, w, h, n.data());
    zr_gpu_texture_write(dev, base, 0, 0, w, h, b.data());
    ZrGpuTexture *target = zr_gpu_texture_create(dev, w / 4, h / 4, ZR_GPU_FORMAT_RGBA16F, usage);
    /* The parameters of bounce_gather: the view's centre and a pixel's size at distance 1, k and c, the
     * size, the region (the whole picture), the reach of 3 with the screen's radius held to 1000 pixels,
     * the fade at the edges over 4 pixels, and the camera's rows (the world is the camera's space). */
    float p[64] = {};
    p[0] = 32.0f;
    p[1] = 32.0f;
    p[2] = p[3] = 0.01f;
    p[4] = k_depth;
    p[5] = 0.0f;
    p[6] = static_cast<float>(w);
    p[7] = static_cast<float>(h);
    p[10] = static_cast<float>(w);
    p[11] = static_cast<float>(h);
    p[12] = 3.0f;
    p[13] = 1000.0f;
    p[14] = 0.35f;
    p[15] = 4.0f;
    p[16] = 1.0f;
    p[21] = 1.0f;
    p[26] = 1.0f;
    p[29] = 1.0f; /* the grid is the target's */
    ZrGpuTexture *inputs[6] = {levels[0], levels[1], levels[2], depth, normal, base};
    ZTEST_CHECK(zr_gpu_image_pass(dev, program, target, inputs, p, sizeof(p)));
    std::vector<uint16_t> result(static_cast<size_t>(w / 4) * (h / 4) * 4);
    ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, target, 0, 0, w / 4, h / 4, result.data()), Z_OK);
    const size_t at = static_cast<size_t>(scene.receiver[1] / 4) * (w / 4) + scene.receiver[0] / 4;
    for (int c = 0; c < 4; c++)
        out[c] = from_half(result[at * 4 + c]);
    for (ZrGpuTexture *t : levels)
        zr_gpu_texture_destroy(dev, t);
    for (ZrGpuTexture *t : {depth, normal, base, target})
        zr_gpu_texture_destroy(dev, t);
}

void test_gather() {
    const std::string source = zr_bounce::program_source("bounce_gather");
    ZTEST_CHECK(!source.empty());
    ZTEST_CHECK(zr_bounce::program_source("no_such_pass").empty());
    const int U = ZR_GPU_IMAGE_UNFILTERED, F = ZR_GPU_IMAGE_FLOAT;
    const int inputs[6] = {F, F, F, U, U, U};
    ZrGpuImageProgram *program = zr_gpu_image_program_create(dev, source.c_str(), "bounce_gather",
                                                             ZR_GPU_FORMAT_RGBA16F, ZR_GPU_IMAGE_REPLACE, inputs, 6,
                                                             ZR_GPU_TIMED_BOUNCE);
    ZTEST_CHECK(program != nullptr);
    if (!program)
        return;
    float facing[4], away[4], far[4], edge[4];
    /* One unit in front of the wall, turned toward it: the wall's colour (0.8 red) times how much of its
     * surroundings the wall fills, none of green or blue, and its own distance. */
    Scene s;
    gather(program, s, facing);
    /* Turned toward the camera, away from the wall: the wrapped weight leaves a little. */
    s.normal[2] = 1.0f;
    gather(program, s, away);
    /* Four units in front of the wall, beyond the reach of 3: nothing. */
    s.normal[2] = -1.0f;
    s.receiver_z = 1.0f;
    gather(program, s, far);
    /* At the picture's edge, where more of the disc lies off the screen, whose points give nothing: no more
     * than in the middle, but still the wall's colour. */
    s.receiver_z = 4.0f;
    s.receiver[0] = 2;
    s.receiver[1] = 33;
    gather(program, s, edge);
    std::printf("bounce: facing the wall %.3f %.3f %.3f at %.2f, turned away %.3f, beyond the reach %.3f, at the "
                "edge %.3f\n",
                facing[0], facing[1], facing[2], facing[3], away[0], far[0], edge[0]);
    ZTEST_CHECK(facing[0] > 0.4f && facing[0] <= 0.81f);
    ZTEST_CHECK(facing[1] < 1e-3f && facing[2] < 1e-3f);
    ZTEST_CHECK(std::fabs(facing[3] - 4.0f) < 0.01f);
    ZTEST_CHECK(away[0] < 0.5f * facing[0]);
    ZTEST_CHECK(far[0] < 1e-3f);
    ZTEST_CHECK(edge[0] <= 1.05f * facing[0] && edge[0] > 0.3f * facing[0]);
    zr_gpu_image_program_destroy(dev, program);
}

} // namespace

int main() {
    zlog_add_console_sink();
    test_levels();
    dev = zr_gpu_create(nullptr, 0, 0, ZR_GPU_BACKEND_DEFAULT);
    if (!dev) {
        std::printf("no graphics device, the passes are skipped\n");
        ZTEST_END();
    }
    test_gather();
    zr_gpu_destroy(dev);
    ZTEST_END();
}