/* The screen-space reflections (zr_reflect.h) without a window: the mirror of a view ray and the
 * projection of a view on the processor, and on a graphics device the rays of
 * reflect_trace and the last pass reflect_apply over a scene made here: a polished floor in front of
 * a red wall. */
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zr_gpu.h"
#include "zr_reflect.h"
#include "ztest.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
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

/* The mirror of a view ray: a ray down onto a floor goes up as far, and a normal that faces away
 * from the camera is turned first. */
void test_mirror_ray() {
    const float point[3] = {0.0f, -1.0f, -2.0f};
    const float up[3] = {0.0f, 1.0f, 0.0f};
    float r[3];
    zr_reflect::mirror_ray(point, up, r);
    const float s = 1.0f / std::sqrt(5.0f);
    ZTEST_CHECK(std::fabs(r[0]) < 1e-6f);
    ZTEST_CHECK(std::fabs(r[1] - s) < 1e-6f);
    ZTEST_CHECK(std::fabs(r[2] + 2.0f * s) < 1e-6f);
    const float down[3] = {0.0f, -3.0f, 0.0f};
    float r2[3];
    zr_reflect::mirror_ray(point, down, r2);
    for (int k = 0; k < 3; k++)
        ZTEST_CHECK(std::fabs(r2[k] - r[k]) < 1e-6f);
    /* A wall facing the camera sends the ray straight back. */
    const float ahead[3] = {0.0f, 0.0f, -4.0f};
    const float wall[3] = {0.0f, 0.0f, 1.0f};
    zr_reflect::mirror_ray(ahead, wall, r);
    ZTEST_CHECK(std::fabs(r[2] - 1.0f) < 1e-6f);
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    zr_reflect::mirror_ray(zero, up, r);
    ZTEST_CHECK(r[0] == 0.0f && r[1] == 0.0f && r[2] == 0.0f);
}

/* The projection of a view: its centre and a pixel's size at distance 1 in pixels of a target twice
 * the drawing space, from the camera's field of view and its visible window. */
void test_view_projection() {
    ZrViewParams view = {};
    view.camera.flags = ZR_VIEW_CAMERA_VALID;
    view.camera.guard = 1.0f;
    view.camera.tan_half_fov = 0.5f;
    view.camera.aspect = 4.0f / 3.0f;
    view.screen_scale[0] = 256.0f;
    view.screen_scale[1] = -224.0f;
    view.screen_offset[0] = 2048.0f + 256.0f;
    view.screen_offset[1] = 2048.0f + 224.0f;
    view.draw_origin[0] = view.draw_origin[1] = 2048.0f;
    zr_reflect::Projection p;
    ZTEST_CHECK(zr_reflect::view_projection(view, 1024, 896, ZR_GAME_WIDTH, &p));
    ZTEST_CHECK(std::fabs(p.centre[0] - 512.0f) < 1e-3f);
    ZTEST_CHECK(std::fabs(p.centre[1] - 448.0f) < 1e-3f);
    ZTEST_CHECK(std::fabs(p.half[0] - 512.0f) < 1e-3f);
    ZTEST_CHECK(std::fabs(p.pixel[1] - 0.5f / 448.0f) < 1e-7f);
    ZTEST_CHECK(std::fabs(p.pixel[0] - 0.5f * (4.0f / 3.0f) / 512.0f) < 1e-7f);
    view.camera.flags = 0;
    ZTEST_CHECK(!zr_reflect::view_projection(view, 1024, 896, ZR_GAME_WIDTH, &p));
    zr_reflect::Inputs defaults;
    ZTEST_CHECK(std::fabs(defaults.strength - 0.3f) < 1e-6f);
}

/* The scene of the passes: a camera at the origin looking along -z with a pixel of 0.02 at distance
 * 1 and its centre in the middle of a 128 x 96 target; a floor one unit under it, which mirrors
 * (share 1, painted), and a red wall facing it 10 units away from y -1 to 5, which does not; above
 * the wall nothing. */
const int kW = 128, kH = 96;
const float kPixel = 0.02f, kWallZ = 10.0f, kWallTop = 5.0f;

/* The depth as two half floats (the stored depth in red), the reflect output and the picture as
 * bytes. The passes take the surfaces' planes from the depth. */
struct Scene {
    std::vector<uint16_t> depth;
    std::vector<uint8_t> reflect, picture;
};

Scene make_scene() {
    Scene s;
    s.depth.assign(kW * kH * 2, 0);
    s.reflect.assign(kW * kH * 2, 0);
    s.picture.assign(kW * kH * 4, 0);
    for (int y = 0; y < kH; y++)
        for (int x = 0; x < kW; x++) {
            const size_t px = static_cast<size_t>(y * kW + x);
            const size_t i = px * 4;
            const float dy = -(y + 0.5f - kH / 2) * kPixel;
            float z = 0.0f;
            bool floor = false;
            if (dy < 0.0f && -1.0f / dy < kWallZ) {
                z = -1.0f / dy;
                floor = true;
            } else if (dy * kWallZ <= kWallTop) {
                z = kWallZ;
            }
            s.picture[i + 3] = 255;
            if (z <= 0.0f)
                continue;
            /* The stored depth is 1 / z: the mapping of the passes is then k = 2^24, c = 0. */
            s.depth[px * 2] = to_half(1.0f / z);
            s.reflect[px * 2] = floor ? 255 : 0;
            s.reflect[px * 2 + 1] = 128;
            s.picture[i] = floor ? 64 : 255;
            s.picture[i + 1] = floor ? 64 : 0;
            s.picture[i + 2] = floor ? 64 : 0;
        }
    return s;
}

ZrGpuImageProgram *program(const char *name, int format, const std::vector<int> &inputs) {
    const std::string source = zr_reflect::program_source(name);
    ZTEST_CHECK(!source.empty());
    return zr_gpu_image_program_create(dev, source.c_str(), name, format, ZR_GPU_IMAGE_REPLACE, inputs.data(),
                                       static_cast<int>(inputs.size()), ZR_GPU_TIMED_REFLECT);
}

/* The rays of the floor find the wall: the floor in front of it mirrors it red with a confidence
 * near 1 until the mirrored ray passes over the wall's top (both with a zero normal texture using
 * the depth fallback and with smooth world normals), the wall itself sends no ray, the filter and
 * shadowed apply programs build cleanly, and the last pass screens the reflection over the floor
 * and leaves the wall's bytes as they were. */
void test_trace_and_apply() {
    const int usage = ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE | ZR_GPU_USAGE_COPY_DEST;
    ZrGpuImageProgram *trace =
        program("reflect_trace", ZR_GPU_FORMAT_RGBA16F,
                {ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_FLOAT, ZR_GPU_IMAGE_UNFILTERED});
    ZrGpuImageProgram *filter =
        program("reflect_filter", ZR_GPU_FORMAT_RGBA16F,
                {ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED});
    ZrGpuImageProgram *apply = program("reflect_apply", ZR_GPU_FORMAT_RGBA8,
                                       {ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED,
                                        ZR_GPU_IMAGE_UNFILTERED});
    ZTEST_CHECK(trace != nullptr && filter != nullptr && apply != nullptr);
    if (!trace || !filter || !apply)
        return;
    if (zr_gpu_shadows_supported(dev)) {
        const std::string shadowed_src = zr_reflect::program_source("reflect_apply_shadowed");
        ZTEST_CHECK(!shadowed_src.empty());
        const int shadowed_inputs[5] = {ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED,
                                        ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UNFILTERED};
        ZrGpuImageProgram *apply_shadowed = zr_gpu_image_program_create_shadowed(
            dev, shadowed_src.c_str(), "reflect_apply_shadowed", ZR_GPU_FORMAT_RGBA8, ZR_GPU_IMAGE_REPLACE,
            shadowed_inputs, 5, ZR_GPU_TIMED_REFLECT);
        ZTEST_CHECK(apply_shadowed != nullptr);
        zr_gpu_image_program_destroy(dev, apply_shadowed);
    }
    const Scene scene = make_scene();
    ZrGpuTexture *depth = zr_gpu_texture_create(dev, kW, kH, ZR_GPU_FORMAT_RG16F, usage);
    ZrGpuTexture *reflect = zr_gpu_texture_create(dev, kW, kH, ZR_GPU_FORMAT_RG8, usage);
    ZrGpuTexture *normal = zr_gpu_texture_create(dev, kW, kH, ZR_GPU_FORMAT_RGB10A2, usage);
    ZrGpuTexture *picture = zr_gpu_texture_create(dev, kW, kH, ZR_GPU_FORMAT_RGBA8, usage);
    ZrGpuTexture *target = zr_gpu_texture_create(dev, kW, kH, ZR_GPU_FORMAT_RGBA8, usage);
    ZrGpuTexture *traced = zr_gpu_texture_create(dev, kW / 2, kH / 2, ZR_GPU_FORMAT_RGBA16F, usage);
    ZrGpuTexture *filtered = zr_gpu_texture_create(dev, kW / 2, kH / 2, ZR_GPU_FORMAT_RGBA16F, usage);
    std::vector<uint32_t> zero_normal(static_cast<size_t>(kW) * kH, 0);
    zr_gpu_texture_write(dev, depth, 0, 0, kW, kH, scene.depth.data());
    zr_gpu_texture_write_packed(dev, reflect, 0, 0, kW, kH, scene.reflect.data());
    zr_gpu_texture_write_packed(dev, normal, 0, 0, kW, kH, zero_normal.data());
    zr_gpu_texture_write(dev, picture, 0, 0, kW, kH, scene.picture.data());
    zr_gpu_texture_write(dev, target, 0, 0, kW, kH, scene.picture.data());
    float t[32] = {};
    t[0] = 16777216.0f;
    t[1] = 0.0f;
    t[2] = static_cast<float>(kW);
    t[3] = static_cast<float>(kH);
    t[4] = kW / 2;
    t[5] = kH / 2;
    t[6] = t[7] = kPixel;
    t[10] = static_cast<float>(kW);
    t[11] = static_cast<float>(kH);
    /* Identity world-to-camera rotation. */
    t[12] = 1.0f;
    t[17] = 1.0f;
    t[22] = 1.0f;
    t[24] = zr_reflect::kReach;
    t[25] = 0.15f;
    t[26] = 0.02f;
    t[27] = static_cast<float>(zr_reflect::kSteps);
    t[28] = 0.0f; /* no spread of the colour */
    t[29] = 0.0f; /* no fade at the edges */
    ZrGpuTexture *trace_inputs[4] = {depth, reflect, picture, normal};
    ZTEST_CHECK(zr_gpu_image_pass(dev, trace, traced, trace_inputs, t, sizeof(t)));
    std::vector<uint16_t> out(static_cast<size_t>(kW / 2) * (kH / 2) * 4);
    ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, traced, 0, 0, kW / 2, kH / 2, out.data()), Z_OK);
    auto at = [&](int x, int y, int lane) { return from_half(out[(static_cast<size_t>(y) * (kW / 2) + x) * 4 + lane]); };
    /* A floor row of half-size pixels at full-size row 2 y: its distance and where its mirrored ray
     * meets the plane of the wall. */
    int red = 0, rows = 0;
    for (int y = 30; y < 40; y++) {
        const float z = 1.0f / ((2 * y + 0.5f - kH / 2) * kPixel);
        const float height = -1.0f + (kWallZ - z) / z;
        if (height > kWallTop - 0.5f)
            continue;
        rows++;
        const int x = kW / 4;
        if (at(x, y, 3) > 0.5f && at(x, y, 0) > 0.8f && at(x, y, 1) < 0.2f)
            red++;
        else
            std::printf("reflect: row %d (distance %.2f, mirrored height %.2f): %.2f %.2f %.2f, confidence %.2f\n",
                        y, z, height, at(x, y, 0), at(x, y, 1), at(x, y, 2), at(x, y, 3));
    }
    std::printf("reflect: %d of %d floor rows mirror the wall (depth fallback)\n", red, rows);
    ZTEST_CHECK(rows >= 8);
    ZTEST_CHECK_EQ(red, rows);
    /* The wall mirrors nothing: no ray. */
    ZTEST_CHECK(at(kW / 4, 10, 3) < 0.0f);
    /* Now populate world normals (with slight alternating tilt across adjacent floor columns to
     * exercise normal-buffer lookup and 3x3 seam smoothing) and trace again. */
    std::vector<uint32_t> smooth_normal(static_cast<size_t>(kW) * kH, 0);
    for (int y = 0; y < kH; y++)
        for (int x = 0; x < kW; x++) {
            const size_t px = static_cast<size_t>(y * kW + x);
            if (scene.depth[px * 2] == 0)
                continue;
            if (scene.reflect[px * 2] != 0) {
                const float tilt = (x & 1) ? 0.05f : -0.05f;
                smooth_normal[px] = pack_normal(tilt, 0.9987f, 0.0f, 3u);
            } else {
                smooth_normal[px] = pack_normal(0.0f, 0.0f, 1.0f, 3u);
            }
        }
    zr_gpu_texture_write_packed(dev, normal, 0, 0, kW, kH, smooth_normal.data());
    ZTEST_CHECK(zr_gpu_image_pass(dev, trace, traced, trace_inputs, t, sizeof(t)));
    ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, traced, 0, 0, kW / 2, kH / 2, out.data()), Z_OK);
    int smooth_red = 0;
    for (int y = 30; y < 40; y++) {
        const float z = 1.0f / ((2 * y + 0.5f - kH / 2) * kPixel);
        const float height = -1.0f + (kWallZ - z) / z;
        if (height > kWallTop - 0.5f)
            continue;
        const int x = kW / 4;
        if (at(x, y, 3) > 0.5f && at(x, y, 0) > 0.8f && at(x, y, 1) < 0.2f)
            smooth_red++;
    }
    std::printf("reflect: %d of %d floor rows mirror the wall (world normals)\n", smooth_red, rows);
    ZTEST_CHECK_EQ(smooth_red, rows);
    /* Filter pass. */
    float f[8] = {16777216.0f, 0.0f};
    ZrGpuTexture *filter_inputs[3] = {traced, depth, reflect};
    ZTEST_CHECK(zr_gpu_image_pass(dev, filter, filtered, filter_inputs, f, sizeof(f)));
    /* The last pass: the floor lightened toward red, the wall's bytes kept. */
    float a[32] = {};
    a[0] = 16777216.0f;
    a[2] = 1.0f;
    ZrGpuTexture *apply_inputs[4] = {filtered, depth, reflect, picture};
    ZTEST_CHECK(zr_gpu_image_pass(dev, apply, target, apply_inputs, a, sizeof(a)));
    std::vector<uint8_t> result(static_cast<size_t>(kW) * kH * 4);
    ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, target, 0, 0, kW, kH, result.data()), Z_OK);
    int kept = 0, walls = 0;
    for (int y = 0; y < kH; y++)
        for (int x = 0; x < kW; x++) {
            const size_t px = static_cast<size_t>(y * kW + x);
            const size_t i = px * 4;
            if (scene.reflect[px * 2] != 0)
                continue;
            walls++;
            kept += std::memcmp(&result[i], &scene.picture[i], 4) == 0 ? 1 : 0;
        }
    ZTEST_CHECK_EQ(kept, walls);
    const size_t floor = static_cast<size_t>(70 * kW + kW / 2) * 4;
    std::printf("reflect: a floor pixel %d %d %d over %d\n", result[floor], result[floor + 1], result[floor + 2],
                scene.picture[floor]);
    ZTEST_CHECK(result[floor] > scene.picture[floor] + 64);
    ZTEST_CHECK(result[floor + 1] < scene.picture[floor + 1] + 8);
    ZTEST_CHECK_EQ(result[floor + 3], 255);
    for (ZrGpuTexture *x : {depth, reflect, normal, picture, target, traced, filtered})
        zr_gpu_texture_destroy(dev, x);
    zr_gpu_image_program_destroy(dev, trace);
    zr_gpu_image_program_destroy(dev, filter);
    zr_gpu_image_program_destroy(dev, apply);
}

/* Only a frame whose game asks for the reflections draws the reflect and normal outputs: with the
 * option on, a frame without zr_frame_reflections (Episode I's) has neither, and one with it has
 * both; with the option off the call does nothing. */
void test_frame_asks() {
    ZrContextDesc desc = {};
    ZrContext *c = zr_context_create(&desc);
    ZTEST_CHECK(c != nullptr);
    if (!c)
        return;
    ZrPictureOptions options = {};
    options.reflections = 1;
    options.reflection_strength = 0.3f;
    zr_context_set_picture_options(c, &options);
    struct AskResult {
        bool asked = false;
        int reflect_rc = Z_ERROR_UNSUPPORTED;
        int normal_rc = Z_ERROR_UNSUPPORTED;
    };
    auto frame = [&](bool ask) {
        ZrFrame *f = zr_frame_begin(c);
        AskResult r;
        r.asked = ask && zr_frame_reflections(f);
        zr_clear(f, true, true, 0xff000000u);
        zr_frame_submit(f);
        int w = 0, h = 0;
        r.reflect_rc = zr_target_read_output(c, ZR_GPU_OUTPUT_REFLECT, &w, &h, nullptr);
        r.normal_rc = zr_target_read_output(c, ZR_GPU_OUTPUT_NORMAL, &w, &h, nullptr);
        return r;
    };
    const auto without = frame(false);
    ZTEST_CHECK(!without.asked);
    ZTEST_CHECK(without.reflect_rc != Z_OK);
    ZTEST_CHECK(without.normal_rc != Z_OK);
    const auto with = frame(true);
    ZTEST_CHECK(with.asked);
    ZTEST_CHECK_EQ(with.reflect_rc, Z_OK);
    ZTEST_CHECK_EQ(with.normal_rc, Z_OK);
    options.reflections = 0;
    zr_context_set_picture_options(c, &options);
    const auto off = frame(true);
    ZTEST_CHECK(!off.asked);
    ZTEST_CHECK(off.reflect_rc != Z_OK);
    ZTEST_CHECK(off.normal_rc != Z_OK);
    zr_context_destroy(c);
}

} // namespace

int main() {
    zlog_add_console_sink();
    test_mirror_ray();
    test_view_projection();
    dev = zr_gpu_create(nullptr, 0, 0, ZR_GPU_BACKEND_DEFAULT);
    if (!dev) {
        std::printf("no graphics device, the passes are skipped\n");
        ZTEST_END();
    }
    test_trace_and_apply();
    zr_gpu_destroy(dev);
    test_frame_asks();
    ZTEST_END();
}
