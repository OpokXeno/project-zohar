/* zspike: the render spike. Draws a scene built from the state census of Episode I
 * through the device layer and reports times. It covers screen-space triangle lists
 * at console counts with per-frame vertex upload, every blend equation of the census,
 * the mask bit cases, a capture in the middle of the frame with a redraw, expanded
 * palette textures and the whole pipeline set with its creation time.
 *
 * Usage: zspike [--backend default|vulkan|gl] [--frames n] [--triangles n] [--out picture.png] [--no-sync] */
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zr_gpu.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

const int kWidth = 512, kHeight = 448;

/* Blend equations of the census, as (A, B, C, D) selectors. */
struct Blend {
    const char *name;
    uint8_t enable, a, b, c, d;
};
const Blend kBlendOff = {"off", 0, 0, 0, 0, 0};
const Blend kNormal = {"normal", 1, ZR_BLEND_CS, ZR_BLEND_CD, ZR_BLEND_AS, ZR_BLEND_CD};
const Blend kAdd = {"add", 1, ZR_BLEND_CS, ZR_BLEND_ZERO, ZR_BLEND_AS, ZR_BLEND_CD};
const Blend kSub = {"sub", 1, ZR_BLEND_ZERO, ZR_BLEND_CS, ZR_BLEND_AS, ZR_BLEND_CD};
const Blend kFixMix = {"fix mix", 1, ZR_BLEND_CS, ZR_BLEND_CD, ZR_BLEND_FIX, ZR_BLEND_CD};
const Blend kFixAdd = {"fix add", 1, ZR_BLEND_CS, ZR_BLEND_ZERO, ZR_BLEND_FIX, ZR_BLEND_CD};
const Blend kFixSub = {"fix sub", 1, ZR_BLEND_ZERO, ZR_BLEND_CS, ZR_BLEND_FIX, ZR_BLEND_CD};
const Blend kDstMul = {"dst mul", 1, ZR_BLEND_CD, ZR_BLEND_ZERO, ZR_BLEND_AS, ZR_BLEND_ZERO};
const Blend kDstMulFix = {"dst mul fix", 1, ZR_BLEND_CD, ZR_BLEND_ZERO, ZR_BLEND_FIX, ZR_BLEND_ZERO};
const Blend kDstFixAdd = {"dst fix add", 1, ZR_BLEND_CD, ZR_BLEND_ZERO, ZR_BLEND_FIX, ZR_BLEND_CS};
const Blend kDiff = {"diff", 1, ZR_BLEND_CS, ZR_BLEND_CD, ZR_BLEND_AS, ZR_BLEND_ZERO};
const Blend kKeepDst = {"keep dst", 1, ZR_BLEND_ZERO, ZR_BLEND_ZERO, ZR_BLEND_AS, ZR_BLEND_CD};
const Blend kZero = {"zero", 1, ZR_BLEND_ZERO, ZR_BLEND_ZERO, ZR_BLEND_AS, ZR_BLEND_ZERO};
const Blend kDstAlphaMix = {"dst alpha mix", 1, ZR_BLEND_CD, ZR_BLEND_CS, ZR_BLEND_AD, ZR_BLEND_CS};
const Blend kPremulAdd = {"premul add", 1, ZR_BLEND_CS, ZR_BLEND_ZERO, ZR_BLEND_ONE, ZR_BLEND_CD};
const Blend kPremulSub = {"premul sub", 1, ZR_BLEND_ZERO, ZR_BLEND_CS, ZR_BLEND_ONE, ZR_BLEND_CD};
const Blend kAllBlends[] = {kBlendOff,  kNormal,    kAdd,  kSub,     kFixMix, kFixAdd,      kFixSub,    kDstMul,
                            kDstMulFix, kDstFixAdd, kDiff, kKeepDst, kZero,   kDstAlphaMix, kPremulAdd, kPremulSub};

enum { CM_RGBA = 3, CM_RGB = 1, CM_A = 2, CM_NONE = 0 };

/* One row of the census's pipeline table: every listed blend with every listed mask write and color mask. */
struct Row {
    const char *name;
    std::vector<Blend> blends;
    uint8_t depth_test, depth_write, mask_test;
    std::vector<uint8_t> mask_writes;
    std::vector<uint8_t> color_masks;
};

/* "Source" mask writes of the census are created as keep, set and clear: the layer above picks per draw. */
const std::vector<uint8_t> kSrc = {ZR_MASK_WRITE_KEEP, ZR_MASK_WRITE_SET, ZR_MASK_WRITE_CLEAR};
const std::vector<uint8_t> kKeep = {ZR_MASK_WRITE_KEEP};
const std::vector<uint8_t> kKeepSet = {ZR_MASK_WRITE_KEEP, ZR_MASK_WRITE_SET};
const std::vector<uint8_t> kSetClear = {ZR_MASK_WRITE_SET, ZR_MASK_WRITE_CLEAR};
const std::vector<uint8_t> kKeepClear = {ZR_MASK_WRITE_KEEP, ZR_MASK_WRITE_CLEAR};

std::vector<Row> census_rows() {
    const uint8_t A = ZR_DEPTH_ALWAYS, GE = ZR_DEPTH_GEQUAL, GT = ZR_DEPTH_GREATER;
    const uint8_t OFF = ZR_MASK_TEST_OFF, EQ0 = ZR_MASK_TEST_CLEAR, EQ1 = ZR_MASK_TEST_SET;
    return {
        {"clear all", {kBlendOff}, A, 1, OFF, kSetClear, {CM_RGBA}},
        {"clear z", {kBlendOff}, A, 1, OFF, kKeep, {CM_NONE}},
        {"overlay",
         {kBlendOff, kNormal, kAdd, kFixMix, kFixSub, kFixAdd, kDstFixAdd, kPremulSub},
         A,
         1,
         OFF,
         kSrc,
         {CM_RGBA}},
        {"2d",
         {kBlendOff, kNormal, kAdd, kFixMix, kFixAdd, kFixSub, kZero, kPremulAdd, kPremulSub},
         A,
         0,
         OFF,
         kSrc,
         {CM_RGBA}},
        {"2d alpha only", {kKeepDst}, A, 0, OFF, {ZR_MASK_WRITE_CLEAR}, {CM_A}},
        {"effects no z", {kNormal, kAdd, kSub, kPremulAdd}, A, 0, OFF, kSrc, {CM_RGBA}},
        {"opaque", {kBlendOff}, GE, 1, OFF, kKeepSet, {CM_RGBA}},
        {"alpha depth", {kKeepDst}, GE, 1, OFF, kKeepSet, {CM_RGBA, CM_A}},
        {"alpha color",
         {kNormal, kAdd, kSub, kFixMix, kFixAdd, kFixSub, kPremulAdd, kPremulSub},
         GE,
         0,
         OFF,
         kKeepSet,
         {CM_RGBA}},
        {"effects", {kNormal, kAdd, kSub, kPremulAdd, kPremulSub}, GE, 0, OFF, kSrc, {CM_RGBA}},
        {"interface with z", {kBlendOff, kNormal, kAdd, kFixAdd, kDstMulFix}, GE, 1, OFF, kSrc, {CM_RGBA}},
        {"shadow rgb", {kBlendOff, kNormal}, GE, 0, OFF, kKeep, {CM_RGB}},
        {"volume", {kBlendOff}, GE, 0, OFF, kSetClear, {CM_A}},
        {"projected receivers", {kDstMul}, GE, 0, OFF, kSrc, {CM_RGBA}},
        {"projected receivers masked", {kDstMul}, GE, 0, EQ1, kSrc, {CM_RGBA}},
        {"drop", {kDstMul}, GE, 0, EQ0, {ZR_MASK_WRITE_SET}, {CM_RGBA}},
        {"filter with z", {kFixMix}, GE, 0, EQ1, kKeepClear, {CM_RGB, CM_RGBA}},
        {"filter", {kFixMix}, A, 0, EQ1, kKeepClear, {CM_RGB, CM_RGBA}},
        {"texture fill", {kBlendOff}, A, 0, EQ0, kSrc, {CM_RGBA}},
        {"background", {kBlendOff, kNormal, kAdd, kDstMul, kDiff}, GT, 0, OFF, kSrc, {CM_RGBA}},
        {"mask only", {kBlendOff}, GT, 0, OFF, kSetClear, {CM_NONE, CM_A}},
        {"drop feedback", {kFixMix}, GT, 0, EQ1, {ZR_MASK_WRITE_CLEAR}, {CM_RGBA}},
        {"post rgb", {kFixMix, kFixAdd}, GT, 0, OFF, kKeep, {CM_RGB}},
        {"font", {kBlendOff, kNormal, kDstAlphaMix}, GT, 1, OFF, kSrc, {CM_RGBA}},
        {"post", {kBlendOff, kNormal, kFixMix}, GT, 0, OFF, kSrc, {CM_RGBA}},
    };
}

ZrGpuPipelineDesc make_desc(const Blend &blend, uint8_t depth_test, uint8_t depth_write, uint8_t mask_test,
                            uint8_t mask_write, uint8_t color_mask) {
    ZrGpuPipelineDesc d = {};
    d.blend_enable = blend.enable;
    d.blend_a = blend.a;
    d.blend_b = blend.b;
    d.blend_c = blend.c;
    d.blend_d = blend.d;
    d.depth_test = depth_test;
    d.depth_write = depth_write;
    d.mask_test = mask_test;
    d.mask_write = mask_write;
    d.color_mask = color_mask;
    d.has_depth = 1;
    return d;
}

uint32_t rng_state = 12345;
uint32_t rng() {
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state >> 8;
}
float rngf() {
    return static_cast<float>(rng() & 0xFFFF) / 65535.0f;
}

void quad(std::vector<ZrGpuVertex> &out, float x0, float y0, float x1, float y1, float z, uint8_t r, uint8_t g,
          uint8_t b, uint8_t a, float u0 = 0, float v0 = 0, float u1 = 1, float v1 = 1) {
    ZrGpuVertex v[4] = {{x0, y0, z, 1, u0, v0, r, g, b, a, 1},
                        {x1, y0, z, 1, u1, v0, r, g, b, a, 1},
                        {x0, y1, z, 1, u0, v1, r, g, b, a, 1},
                        {x1, y1, z, 1, u1, v1, r, g, b, a, 1}};
    for (int i : {0, 1, 2, 2, 1, 3})
        out.push_back(v[i]);
}

/* A 256 x 256 picture made from a 256-entry palette, as the converter will produce from the game's images. */
ZrGpuTexture *palette_texture(ZrGpuDevice *gpu, uint32_t seed) {
    uint8_t palette[256][4];
    for (int i = 0; i < 256; i++) {
        palette[i][0] = static_cast<uint8_t>((i * 3 + seed * 40) & 255);
        palette[i][1] = static_cast<uint8_t>((i * 5 + seed * 90) & 255);
        palette[i][2] = static_cast<uint8_t>((i * 7 + seed * 150) & 255);
        palette[i][3] = static_cast<uint8_t>(i < 16 ? 0 : 128); /* the first entries are cut out */
    }
    std::vector<uint8_t> pixels(256 * 256 * 4);
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++) {
            int index = ((x ^ y) + ((x * y) >> 6) + static_cast<int>(seed) * 17) & 255;
            std::memcpy(&pixels[static_cast<size_t>(y * 256 + x) * 4], palette[index], 4);
        }
    ZrGpuTexture *t =
        zr_gpu_texture_create(gpu, 256, 256, ZR_GPU_FORMAT_RGBA8, ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_DEST);
    zr_gpu_texture_write(gpu, t, 0, 0, 256, 256, pixels.data());
    return t;
}

struct Scene {
    ZrGpuDevice *gpu;
    ZrGpuTexture *target, *depth, *capture;
    ZrGpuTexture *textures[8];
    int triangles;
};

ZrGpuDrawParams params_default() {
    ZrGpuDrawParams p = {};
    p.tcc = 1;
    p.alpha_test = ZR_ATEST_ALWAYS;
    p.fix = 128;
    return p;
}

void submit(Scene &s, const ZrGpuPipelineDesc &desc, std::vector<ZrGpuVertex> &v, ZrGpuTexture *texture, int sampler,
            const ZrGpuDrawParams &params) {
    if (v.empty())
        return;
    uint32_t first = zr_gpu_vertices(s.gpu, v.data(), static_cast<uint32_t>(v.size()));
    zr_gpu_draw(s.gpu, zr_gpu_pipeline_get(s.gpu, &desc), texture, sampler, first, static_cast<uint32_t>(v.size()),
                &params);
    v.clear();
}

void draw_frame(Scene &s, int frame) {
    rng_state = 12345; /* the same scene every frame, moved by the frame number */
    const float t = static_cast<float>(frame);
    std::vector<ZrGpuVertex> v;
    ZrGpuClear clear = {true, true, true, 0.05f, 0.05f, 0.1f, 0.0f, 0, 0};
    zr_gpu_pass_begin(s.gpu, s.target, s.depth, &clear);

    /* 1. Opaque models: depth-tested textured triangles in batches per texture, some with a cutout test. */
    const int batches = 64;
    const int per_batch = std::max(1, s.triangles / batches / 2);
    for (int batch = 0; batch < batches; batch++) {
        float cx = rngf() * kWidth, cy = rngf() * kHeight;
        float depth_base = 100000.0f + rngf() * 8000000.0f;
        for (int i = 0; i < per_batch; i++) {
            float x = cx + (rngf() - 0.5f) * 160.0f + std::sin(t * 0.02f + static_cast<float>(batch)) * 20.0f;
            float y = cy + (rngf() - 0.5f) * 160.0f;
            float size = 3.0f + rngf() * 10.0f;
            float u = rngf() * 0.9f, w = rngf() * 0.9f;
            uint8_t shade = static_cast<uint8_t>(64 + (rng() & 63));
            quad(v, x, y, x + size, y + size, depth_base + static_cast<float>(i), shade, shade, shade, 128, u, w,
                 u + 0.1f, w + 0.1f);
        }
        ZrGpuDrawParams params = params_default();
        bool cutout = batch % 4 == 3;
        if (cutout) {
            params.alpha_test = ZR_ATEST_GEQUAL;
            params.alpha_ref = 117;
        }
        params.fog_enable = batch % 8 == 0;
        params.fog_r = 40;
        params.fog_g = 60;
        params.fog_b = 90;
        if (params.fog_enable)
            for (ZrGpuVertex &vertex : v)
                vertex.fog = 0.6f;
        /* Every third batch marks its pixels in the mask. */
        uint8_t mask_write = batch % 3 == 0 ? ZR_MASK_WRITE_SET : ZR_MASK_WRITE_KEEP;
        submit(s, make_desc(kBlendOff, ZR_DEPTH_GEQUAL, 1, ZR_MASK_TEST_OFF, mask_write, CM_RGBA), v,
               s.textures[batch % 8], ZR_SAMPLER_LINEAR, params);
    }

    /* 2. A drop shadow: darkens where the mask is clear and marks, so overlapping parts darken once. */
    for (int i = 0; i < 6; i++) {
        float x = 60.0f + static_cast<float>(i) * 50.0f + std::sin(t * 0.05f) * 10.0f;
        quad(v, x, 300, x + 90, 380, 9000000.0f, 128, 128, 128, 64);
    }
    submit(s, make_desc(kDstMul, ZR_DEPTH_GEQUAL, 0, ZR_MASK_TEST_CLEAR, ZR_MASK_WRITE_SET, CM_RGBA), v, nullptr, 0,
           params_default());

    /* 3. Transparent pass: every blend equation of the census, each as a column of quads. */
    const int blend_count = static_cast<int>(sizeof(kAllBlends) / sizeof(kAllBlends[0]));
    for (int i = 1; i < blend_count; i++) {
        float x = 8.0f + static_cast<float>(i - 1) * 33.0f;
        for (int k = 0; k < 6; k++) {
            float y = 20.0f + static_cast<float>(k) * 30.0f + std::sin(t * 0.03f + static_cast<float>(i)) * 6.0f;
            quad(v, x, y, x + 28, y + 24, 12000000.0f, static_cast<uint8_t>(40 + k * 40),
                 static_cast<uint8_t>(200 - k * 30), static_cast<uint8_t>(90 + i * 9),
                 static_cast<uint8_t>(40 + k * 40));
        }
        ZrGpuDrawParams params = params_default();
        params.fix = static_cast<uint8_t>(40 + i * 12);
        if (kAllBlends[i].c == ZR_BLEND_ONE)
            params.premultiply = ZR_PREMULTIPLY_ALPHA;
        submit(s, make_desc(kAllBlends[i], ZR_DEPTH_GEQUAL, 0, ZR_MASK_TEST_OFF, ZR_MASK_WRITE_KEEP, CM_RGBA), v,
               i % 2 ? s.textures[i % 8] : nullptr, ZR_SAMPLER_LINEAR, params);
    }

    /* 4. Capture in the middle of the frame, then a filter: the captured picture mixed back where the mask is set. */
    zr_gpu_copy(s.gpu, s.target, s.capture);
    zr_gpu_pass_begin(s.gpu, s.target, s.depth, nullptr);
    {
        float shift = 4.0f / kWidth * std::sin(t * 0.1f);
        quad(v, 0, 0, kWidth, kHeight, 0, 128, 128, 128, 128, shift, 0, 1 + shift, 1);
        ZrGpuDrawParams params = params_default();
        params.tcc = 0;
        params.fix = 64;
        submit(s, make_desc(kFixMix, ZR_DEPTH_ALWAYS, 0, ZR_MASK_TEST_SET, ZR_MASK_WRITE_KEEP, CM_RGB), v, s.capture,
               ZR_SAMPLER_LINEAR | ZR_SAMPLER_CLAMP_U | ZR_SAMPLER_CLAMP_V, params);
        /* The capture redrawn small, as the menus do with the saved picture. */
        /* One texel per pixel: a scaled redraw with nearest sampling would put the sample points
         * exactly on texel borders, where the choice of texel is not defined. */
        quad(v, 380, 320, 380 + 128, 320 + 112, 0, 128, 128, 128, 128, 0.25f, 0.25f, 0.5f, 0.5f);
        submit(s, make_desc(kBlendOff, ZR_DEPTH_ALWAYS, 0, ZR_MASK_TEST_OFF, ZR_MASK_WRITE_KEEP, CM_RGBA), v, s.capture,
               ZR_SAMPLER_CLAMP_U | ZR_SAMPLER_CLAMP_V, params);
    }

    /* 5. Interface: sprites with a cutout test and nearest sampling, text-like small quads, lines. */
    for (int i = 0; i < 1500; i++) {
        float x = static_cast<float>((i * 37) % (kWidth - 12)), y = 400.0f + static_cast<float>((i * 11) % 40);
        float u = static_cast<float>(i % 16) / 16.0f, w = static_cast<float>((i / 16) % 16) / 16.0f;
        quad(v, x, y, x + 12, y + 12, 0, 128, 128, 128, 128, u, w, u + 1.0f / 16.0f, w + 1.0f / 16.0f);
    }
    {
        ZrGpuDrawParams params = params_default();
        params.alpha_test = ZR_ATEST_GREATER;
        params.alpha_ref = 0;
        submit(s, make_desc(kNormal, ZR_DEPTH_GREATER, 1, ZR_MASK_TEST_OFF, ZR_MASK_WRITE_KEEP, CM_RGBA), v,
               s.textures[1], 0, params);
    }
    std::vector<ZrGpuVertex> lines;
    for (int i = 0; i < 64; i++) {
        float y = 392.0f + static_cast<float>(i % 4);
        lines.push_back({static_cast<float>(i * 8), y, 0, 1, 0, 0, 255, 255, 0, 128, 1});
        lines.push_back({static_cast<float>(i * 8 + 6), y, 0, 1, 0, 0, 0, 255, 255, 128, 1});
    }
    ZrGpuPipelineDesc line_desc =
        make_desc(kBlendOff, ZR_DEPTH_ALWAYS, 0, ZR_MASK_TEST_OFF, ZR_MASK_WRITE_KEEP, CM_RGBA);
    line_desc.topology = ZR_TOPOLOGY_LINES;
    submit(s, line_desc, lines, nullptr, 0, params_default());

    /* 6. A fade over everything with a factor above 1.0 (the game-over screen subtracts with FIX up to 255). */
    quad(v, 0, 0, 96, 24, 0, 30, 30, 30, 128);
    ZrGpuDrawParams fade = params_default();
    fade.fix = 255;
    fade.premultiply = ZR_PREMULTIPLY_FIX;
    submit(s, make_desc(kPremulSub, ZR_DEPTH_ALWAYS, 0, ZR_MASK_TEST_OFF, ZR_MASK_WRITE_KEEP, CM_RGBA), v, nullptr, 0,
           fade);
    zr_gpu_pass_end(s.gpu);
}

double ms(uint64_t ns) {
    return static_cast<double>(ns) / 1e6;
}

} // namespace

int main(int argc, char **argv) {
    zlog_add_console_sink();
    std::string backend = "default", out_path;
    int frames = 300, triangles = 40000;
    bool sync_every_frame = true;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--no-sync"))
            sync_every_frame = false;
    }
    for (int i = 1; i + 1 < argc; i++) {
        if (!std::strcmp(argv[i], "--backend"))
            backend = argv[i + 1];
        else if (!std::strcmp(argv[i], "--frames"))
            frames = std::atoi(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--triangles"))
            triangles = std::atoi(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--out"))
            out_path = argv[i + 1];
    }
    zp_init("zspike");
    uint64_t start = zp_time_ns();
    int preference = backend == "gl"       ? ZR_GPU_BACKEND_GL
                     : backend == "vulkan" ? ZR_GPU_BACKEND_VULKAN
                                           : ZR_GPU_BACKEND_DEFAULT;
    Scene s = {};
    s.gpu = zr_gpu_create(nullptr, 0, 0, preference);
    if (!s.gpu) {
        std::fprintf(stderr, "zspike: no device for backend '%s'\n", backend.c_str());
        return 77;
    }
    uint64_t device_ready = zp_time_ns();
    s.triangles = triangles;
    s.target = zr_gpu_texture_create(s.gpu, kWidth, kHeight, ZR_GPU_FORMAT_RGBA8,
                                     ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE);
    s.depth = zr_gpu_texture_create(s.gpu, kWidth, kHeight, ZR_GPU_FORMAT_DEPTH24_STENCIL8, ZR_GPU_USAGE_TARGET);
    s.capture = zr_gpu_texture_create(s.gpu, kWidth, kHeight, ZR_GPU_FORMAT_RGBA8,
                                      ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_DEST);
    for (uint32_t i = 0; i < 8; i++)
        s.textures[i] = palette_texture(s.gpu, i);

    /* The whole pipeline set of the census, created up front as a game session will. */
    uint64_t pipelines_start = zp_time_ns();
    for (const Row &row : census_rows())
        for (const Blend &blend : row.blends)
            for (uint8_t mask_write : row.mask_writes)
                for (uint8_t color_mask : row.color_masks) {
                    ZrGpuPipelineDesc d =
                        make_desc(blend, row.depth_test, row.depth_write, row.mask_test, mask_write, color_mask);
                    zr_gpu_pipeline_get(s.gpu, &d);
                }
    int census_pipelines = zr_gpu_pipeline_count(s.gpu);
    /* One draw and a read force the driver to finish its own work on the pipelines and the first frame. */
    std::vector<uint8_t> pixels(static_cast<size_t>(kWidth) * kHeight * 4);
    draw_frame(s, 0);
    zr_gpu_read(s.gpu, s.target, 0, 0, kWidth, kHeight, pixels.data());
    uint64_t first_frame_done = zp_time_ns();

    uint64_t loop_start = zp_time_ns();
    std::vector<double> times;
    for (int frame = 1; frame <= frames; frame++) {
        uint64_t a = zp_time_ns();
        draw_frame(s, frame);
        zr_gpu_flush(s.gpu);
        /* A small read makes the measured time include the GPU's work. Without it the time is
         * what the CPU spends recording and submitting. */
        if (sync_every_frame) {
            uint8_t pixel[4];
            zr_gpu_read(s.gpu, s.target, 0, 0, 1, 1, pixel);
        }
        times.push_back(ms(zp_time_ns() - a));
    }
    uint64_t loop_end = zp_time_ns();
    draw_frame(s, 100); /* a fixed frame for the picture comparison between paths */
    zr_gpu_read(s.gpu, s.target, 0, 0, kWidth, kHeight, pixels.data());

    std::sort(times.begin(), times.end());
    double sum = 0;
    for (double x : times)
        sum += x;
    ZrGpuInfo info;
    zr_gpu_get_info(s.gpu, &info);
    std::printf("adapter:              %s (%s)\n", info.adapter, info.backend);
    std::printf("triangles per frame:  about %d, per-frame vertex upload\n", triangles + 3200);
    std::printf("device creation:      %.1f ms\n", ms(device_ready - start));
    std::printf("pipelines:            %d from the census, %d after the scene\n", census_pipelines,
                zr_gpu_pipeline_count(s.gpu));
    std::printf("pipelines + frame 1:  %.1f ms\n", ms(first_frame_done - pipelines_start));
    std::printf("cold start total:     %.1f ms\n", ms(first_frame_done - start));
    if (!times.empty())
        std::printf("frame time:           mean %.3f ms, median %.3f ms, 99%% %.3f ms, worst %.3f ms over %d frames\n",
                    sum / static_cast<double>(times.size()), times[times.size() / 2], times[times.size() * 99 / 100],
                    times.back(), frames);
    std::printf("whole loop:           %.3f ms per frame\n", ms(loop_end - loop_start) / frames);
    std::printf("graphics errors:      %llu\n", static_cast<unsigned long long>(zr_gpu_error_count(s.gpu)));
    if (!out_path.empty()) {
        std::vector<uint8_t> rgb(static_cast<size_t>(kWidth) * kHeight * 3);
        for (size_t i = 0; i < static_cast<size_t>(kWidth) * kHeight; i++)
            std::memcpy(&rgb[i * 3], &pixels[i * 4], 3);
        stbi_write_png(out_path.c_str(), kWidth, kHeight, 3, rgb.data(), kWidth * 3);
    }
    int status = zr_gpu_error_count(s.gpu) == 0 ? 0 : 1;
    zr_gpu_destroy(s.gpu);
    return status;
}
