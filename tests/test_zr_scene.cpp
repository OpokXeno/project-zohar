/* The scene renderer without a window: a model twin and a texture set twin are built here
 * from their documented layouts, read by the renderer and drawn with known matrices. The
 * checks read pixels back: positions, the snap to sixteenths of a pixel, depth order, the
 * rejection of whole triangles at the clip volume, perspective-correct texturing, texture
 * windows, the UV scroll, vertex colors, the lit variant, fog and the counters.
 * The backend comes from the second argument: default, vulkan or gl. */
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zr_scene.h"
#include "ztest.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

ZrContext *ctx;
std::vector<uint8_t> pixels(ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4);

const uint32_t kNone = 0xFFFFFFFFu;
const int kBackground[3] = {10, 20, 30};

/* ---- Writers of the twin layouts ---- */

void put_u16(std::vector<uint8_t> &out, size_t at, uint32_t v) {
    out[at] = static_cast<uint8_t>(v);
    out[at + 1] = static_cast<uint8_t>(v >> 8);
}
void put_u32(std::vector<uint8_t> &out, size_t at, uint32_t v) {
    for (int i = 0; i < 4; i++)
        out[at + i] = static_cast<uint8_t>(v >> (i * 8));
}
void put_u64(std::vector<uint8_t> &out, size_t at, uint64_t v) {
    put_u32(out, at, static_cast<uint32_t>(v));
    put_u32(out, at + 4, static_cast<uint32_t>(v >> 32));
}
void put_f32(std::vector<uint8_t> &out, size_t at, float v) {
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    put_u32(out, at, bits);
}

struct TestImage {
    uint32_t width, height;
    /* The window the image was read from. */
    uint32_t base_block, buffer_width, pixel_format, x, y, palette_block;
    std::vector<uint8_t> rgba;
};

/* A texture set twin, version 1: a header of 32 bytes, records of 48 bytes, the pixels. */
std::vector<uint8_t> build_texture_twin(const uint8_t key[16], const std::vector<TestImage> &images) {
    size_t size = 32 + images.size() * 48;
    std::vector<size_t> offsets;
    for (const TestImage &image : images) {
        offsets.push_back(size);
        size += image.rgba.size();
    }
    std::vector<uint8_t> out(size);
    put_u32(out, 0, 0x3158545Au); /* "ZTX1" */
    put_u32(out, 4, 1);
    std::memcpy(&out[8], key, 16);
    put_u32(out, 24, static_cast<uint32_t>(size));
    put_u32(out, 28, static_cast<uint32_t>(images.size()));
    for (size_t i = 0; i < images.size(); i++) {
        const TestImage &image = images[i];
        size_t r = 32 + i * 48;
        put_u16(out, r + 0, image.width);
        put_u16(out, r + 2, image.height);
        put_u32(out, r + 4, 3); /* RGBA */
        put_u32(out, r + 8, 0);
        put_u32(out, r + 12, 2);
        put_u64(out, r + 16, offsets[i]);
        put_u64(out, r + 24, 0);
        put_u32(out, r + 32, image.base_block);
        put_u16(out, r + 36, image.buffer_width);
        put_u16(out, r + 38, image.pixel_format);
        put_u16(out, r + 40, image.x);
        put_u16(out, r + 42, image.y);
        put_u32(out, r + 44, image.palette_block);
        std::memcpy(&out[offsets[i]], image.rgba.data(), image.rgba.size());
    }
    return out;
}

struct TestVertex {
    float x, y, z, s, t;
    float normal[3];
    float color[4]; /* written as floats or as bytes, by the block's layout */
};

struct TestMaterial {
    bool textured = false;
    uint32_t base_block = 0, buffer_width = 1, log2_width = 0, log2_height = 0;
    uint32_t wrap = 1; /* both directions: 0 repeat, 1 clamp, 2 clamp to a region, 3 repeat a region */
    uint32_t x = 0, y = 0, width = 0, height = 0;
    uint32_t filter = 0;
    float color[4] = {1, 1, 1, 0};
    float alpha_scale = 1;
    uint32_t bound_image = kNone; /* the image of the test set, for the binding */
};

struct TestBlock {
    const char *name;
    bool float_layout; /* normals and float colors, else byte colors */
    bool signed_bytes;
    uint32_t family, variant;
    std::vector<std::pair<uint32_t, std::vector<TestVertex>>> runs; /* material and strip */
    float uv_scroll[4] = {0, 0, 0, 0};
    float multiply_color[4] = {1, 1, 1, 1};
};

/* A model twin, version 2: a header of 0x108 bytes with a table of 16 sections. */
std::vector<uint8_t> build_model_twin(const uint8_t key[16], const std::vector<TestBlock> &blocks,
                                      const std::vector<TestMaterial> &materials, const uint8_t set_key[16],
                                      uint32_t version = 2) {
    std::vector<uint8_t> section[16];
    uint32_t count[16] = {};
    uint32_t vertex_total = 0, run_total = 0;
    auto grow = [&](int s, size_t bytes) {
        size_t at = section[s].size();
        section[s].resize(at + bytes);
        return at;
    };
    for (const TestBlock &block : blocks) {
        uint32_t block_vertices = 0;
        for (const auto &run : block.runs)
            block_vertices += static_cast<uint32_t>(run.second.size());
        size_t b = grow(0, 0x148);
        std::vector<uint8_t> &out = section[0];
        std::snprintf(reinterpret_cast<char *>(&out[b]), 32, "%s", block.name);
        put_u32(out, b + 0x40, run_total);
        put_u32(out, b + 0x44, static_cast<uint32_t>(block.runs.size()));
        put_u32(out, b + 0x50, vertex_total);
        put_u32(out, b + 0x54, block_vertices);
        /* Array bits: normals 0x1, float colors 0x2, byte colors 0x4, signed 0x8. */
        put_u32(out, b + 0x58, block.float_layout ? 0x3u : block.signed_bytes ? 0xCu : 0x4u);
        for (int k = 0; k < 8; k++)
            put_u32(out, b + 0x5C + k * 4, kNone);
        if (block.float_layout) {
            put_u32(out, b + 0x5C, count[6]);
            put_u32(out, b + 0x60, count[7]);
        } else {
            put_u32(out, b + 0x64, count[8]);
        }
        put_u32(out, b + 0x80, block.family);
        put_u32(out, b + 0x84, 5);
        put_u32(out, b + 0x88, block.variant);
        put_u32(out, b + 0x9C, block.float_layout ? 0x81u : 0x11u);
        put_u32(out, b + 0xA0, 1);
        put_u16(out, b + 0xA4, 1);
        for (int k = 0; k < 4; k++) {
            put_f32(out, b + 0x124 + k * 4, block.uv_scroll[k]);
            put_f32(out, b + 0x134 + k * 4, block.multiply_color[k]);
        }
        count[0]++;
        for (const auto &run : block.runs) {
            size_t r = grow(1, 12);
            put_u32(section[1], r, run.first);
            put_u32(section[1], r + 4, vertex_total);
            put_u32(section[1], r + 8, static_cast<uint32_t>(run.second.size()));
            count[1]++;
            run_total++;
            for (const TestVertex &v : run.second) {
                size_t p = grow(4, 16);
                put_f32(section[4], p, v.x);
                put_f32(section[4], p + 4, v.y);
                put_f32(section[4], p + 8, v.z);
                put_f32(section[4], p + 12, v.s);
                put_f32(section[5], grow(5, 4), v.t);
                count[4]++;
                count[5]++;
                vertex_total++;
                if (block.float_layout) {
                    size_t n = grow(6, 12);
                    for (int k = 0; k < 3; k++)
                        put_f32(section[6], n + k * 4, v.normal[k]);
                    size_t c = grow(7, 16);
                    for (int k = 0; k < 4; k++)
                        put_f32(section[7], c + k * 4, v.color[k]);
                    count[6]++;
                    count[7]++;
                } else {
                    size_t c = grow(8, 4);
                    for (int k = 0; k < 4; k++)
                        section[8][c + k] = static_cast<uint8_t>(v.color[k]);
                    count[8]++;
                }
            }
        }
    }
    for (const TestMaterial &m : materials) {
        size_t at = grow(2, 0x100);
        std::vector<uint8_t> &out = section[2];
        put_u32(out, at + 4, kNone);
        put_u32(out, at + 20, kNone);
        put_u32(out, at + 0x68 + 4, kNone);
        put_u32(out, at + 0x68 + 20, kNone);
        if (m.textured) {
            put_u32(out, at + 0, 1);
            put_u32(out, at + 4, m.bound_image);
            put_u32(out, at + 8, m.base_block);
            put_u32(out, at + 12, m.buffer_width);
            put_u32(out, at + 16, 0); /* 32-bit pixels */
            put_u32(out, at + 24, m.log2_width);
            put_u32(out, at + 28, m.log2_height);
            put_u32(out, at + 32, m.wrap);
            put_u32(out, at + 36, m.wrap);
            put_u32(out, at + 56, m.x);
            put_u32(out, at + 60, m.y);
            put_u32(out, at + 64, m.width);
            put_u32(out, at + 68, m.height);
            put_u32(out, at + 72, m.filter);
            put_u32(out, at + 76, 1); /* the texture's alpha takes part */
            put_u32(out, at + 80, 0); /* modulate */
            put_u32(out, at + 100, 1);
        }
        put_u32(out, at + 0xD0, m.textured ? 1 : 0);
        for (int k = 0; k < 4; k++)
            put_f32(out, at + 0xD8 + k * 4, m.color[k]);
        put_f32(out, at + 0xFC, m.alpha_scale);
        count[2]++;
    }
    /* One part: the matrices A and B, both the identity. */
    for (int i = 0; i < 2; i++) {
        size_t at = grow(3, 64);
        for (int k = 0; k < 4; k++)
            put_f32(section[3], at + k * 20, 1.0f);
        count[3]++;
    }
    /* One binding with a pair of images per material. */
    if (set_key) {
        size_t at = grow(14, 24);
        std::memcpy(&section[14][at], set_key, 16);
        put_u32(section[14], at + 16, 1);
        put_u32(section[14], at + 20, 0);
        count[14]++;
        for (const TestMaterial &m : materials) {
            size_t pair = grow(15, 8);
            put_u32(section[15], pair, m.textured ? m.bound_image : kNone);
            put_u32(section[15], pair + 4, kNone);
            count[15]++;
        }
    }

    std::vector<uint8_t> out(0x108);
    put_u32(out, 0, 0x31444D5Au); /* "ZMD1" */
    put_u32(out, 4, version);
    std::memcpy(&out[8], key, 16);
    put_u32(out, 0x1C, count[0]);
    put_u32(out, 0x20, count[1]);
    put_u32(out, 0x24, count[2]);
    put_u32(out, 0x28, vertex_total);
    put_u32(out, 0x2C, 1);
    put_u32(out, 0x30, 0);
    put_f32(out, 0x58 + 12, 1.0f);
    std::snprintf(reinterpret_cast<char *>(&out[0x68]), 32, "/test");
    for (int s = 0; s < 16; s++) {
        while (out.size() % 4)
            out.push_back(0);
        put_u32(out, 0x88 + s * 8, static_cast<uint32_t>(out.size()));
        put_u32(out, 0x88 + s * 8 + 4, count[s]);
        out.insert(out.end(), section[s].begin(), section[s].end());
    }
    while (out.size() % 4)
        out.push_back(0);
    put_u32(out, 0x18, static_cast<uint32_t>(out.size()));
    return out;
}

/* ---- Views and pixels ---- */

/* A view in which a position is a pixel position: clip space spans the 512 pixels of the
 * picture's width in both directions, so a vertex beyond the left or right edge is outside
 * the clip volume. z runs from -1, the nearest, to 1. */
ZrViewParams pixel_view() {
    ZrViewParams view = {};
    view.clip_matrix[0] = 1.0f / 256;
    view.clip_matrix[5] = 1.0f / 256;
    view.clip_matrix[10] = 1;
    view.clip_matrix[12] = -1;
    view.clip_matrix[13] = -224.0f / 256;
    view.clip_matrix[15] = 1;
    for (int i = 0; i < 4; i++)
        view.view_matrix[i * 5] = 1;
    view.screen_scale[0] = 256;
    view.screen_scale[1] = 256;
    view.screen_scale[2] = -8000000;
    view.screen_offset[0] = 2048;
    view.screen_offset[1] = 2048;
    view.screen_offset[2] = 8000000;
    view.draw_origin[0] = 1792;
    view.draw_origin[1] = 1824;
    view.fog_params[1] = 255;
    view.fog_params[2] = 255;
    return view;
}

void read() {
    ZTEST_CHECK_EQ(zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels.data()), Z_OK);
}

bool near(int x, int y, double r, double g, double b, int tolerance = 2) {
    const uint8_t *p = &pixels[(y * ZR_GAME_WIDTH + x) * 4];
    bool ok = std::fabs(p[0] - r) <= tolerance && std::fabs(p[1] - g) <= tolerance && std::fabs(p[2] - b) <= tolerance;
    if (!ok)
        std::fprintf(stderr, "  pixel (%d,%d) is %d %d %d, expected %.1f %.1f %.1f\n", x, y, p[0], p[1], p[2], r, g, b);
    return ok;
}

bool background(int x, int y) {
    return near(x, y, kBackground[0], kBackground[1], kBackground[2], 0);
}

ZrFrame *begin_frame() {
    ZrFrame *f = zr_frame_begin(ctx);
    zr_clear(f, 1, 1, 10u | 20u << 8 | 30u << 16);
    return f;
}

TestVertex vertex(float x, float y, float z, float r, float g, float b, float a = 128, float s = 0, float t = 0) {
    return TestVertex{x, y, z, s, t, {0, 0, 1}, {r, g, b, a}};
}

/* Blocks of the test model, by index. */
enum {
    kBlockTriangle, /* one flat triangle with byte colors */
    kBlockSnap,     /* a triangle whose left edge lies a fraction of a sixteenth right of a pixel */
    kBlockNear,     /* two overlapping triangles at different depths */
    kBlockFar,
    kBlockStrip,        /* a strip with one vertex outside the clip volume */
    kBlockPerspective,  /* a textured quad for a view with a varying w */
    kBlockWindow,       /* a quad textured from a clamped region */
    kBlockScroll,       /* a quad with a repeated texture */
    kBlockSigned,       /* byte colors that the original widens with their sign */
    kBlockLit,          /* float layout with normals */
    kBlockTwoMaterials, /* two runs with different materials */
    kBlockCount
};

void quad(std::vector<TestVertex> &out, float x0, float y0, float x1, float y1, float s0, float s1) {
    out.push_back(vertex(x0, y0, 0, 128, 128, 128, 128, s0, 0));
    out.push_back(vertex(x0, y1, 0, 128, 128, 128, 128, s0, 1));
    out.push_back(vertex(x1, y0, 0, 128, 128, 128, 128, s1, 0));
    out.push_back(vertex(x1, y1, 0, 128, 128, 128, 128, s1, 1));
}

} // namespace

int main(int argc, char **argv) {
    zlog_add_console_sink();
    std::string backend = argc > 2 ? argv[2] : "default";
    ZrContextDesc desc = {};
    desc.backend = backend == "gl"       ? ZR_GPU_BACKEND_GL
                   : backend == "vulkan" ? ZR_GPU_BACKEND_VULKAN
                                         : ZR_GPU_BACKEND_DEFAULT;
    desc.window_width = 1920;
    desc.window_height = 1080;
    ctx = zr_context_create(&desc);
    if (!ctx) {
        std::printf("no device for backend '%s', skipped\n", backend.c_str());
        return 77;
    }

    /* ---- The texture set: a red ramp, and a sheet with a green ramp in a region ---- */
    uint8_t set_key[16], other_key[16], model_key[16];
    for (int i = 0; i < 16; i++) {
        set_key[i] = static_cast<uint8_t>(0xA0 + i);
        other_key[i] = static_cast<uint8_t>(0x50 + i);
        model_key[i] = static_cast<uint8_t>(i + 1);
    }
    std::vector<TestImage> images(2);
    /* Image 0: a whole texture of 64 x 16, red = 4 * column. */
    images[0] = TestImage{64, 16, 0, 1, 0, 0, 0, kNone, std::vector<uint8_t>(64 * 16 * 4)};
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 64; x++) {
            uint8_t *p = &images[0].rgba[(y * 64 + x) * 4];
            p[0] = static_cast<uint8_t>(x * 4);
            p[3] = 128;
        }
    /* Image 1: the region at (32, 0) of 16 x 16 inside a texture of 64 x 16 at block 8,
     * green = 16 * column. */
    images[1] = TestImage{16, 16, 8, 1, 0, 32, 0, kNone, std::vector<uint8_t>(16 * 16 * 4)};
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            uint8_t *p = &images[1].rgba[(y * 16 + x) * 4];
            p[1] = static_cast<uint8_t>(x * 16);
            p[3] = 128;
        }
    std::vector<uint8_t> set_twin = build_texture_twin(set_key, images);

    /* ---- The model ---- */
    std::vector<TestMaterial> materials(5);
    /* 0: no texture. */
    /* 1: the red ramp, clamped. */
    materials[1].textured = true;
    materials[1].log2_width = 6;
    materials[1].log2_height = 4;
    materials[1].width = 64;
    materials[1].height = 16;
    materials[1].bound_image = 0;
    /* 2: the green region, clamped to the region. */
    materials[2] = materials[1];
    materials[2].base_block = 8;
    materials[2].wrap = 2;
    materials[2].x = 32;
    materials[2].width = 16;
    materials[2].bound_image = 1;
    /* 3: the red ramp, repeated. */
    materials[3] = materials[1];
    materials[3].wrap = 0;
    /* 4: no texture, with a material color for the lit block. */
    materials[4].color[0] = 1.0f;
    materials[4].color[1] = 0.8f;
    materials[4].color[2] = 0.5f;

    std::vector<TestBlock> blocks(kBlockCount);
    blocks[kBlockTriangle] = {
        "triangle",
        false,
        false,
        ZR_FAMILY_PLAIN,
        ZR_VARIANT_VERTEX_COLOR,
        {{0,
          {vertex(100, 100, 0, 64, 128, 200), vertex(200, 100, 0, 64, 128, 200), vertex(100, 200, 0, 64, 128, 200)}}}};
    /* The left edge at 300.03: cut to sixteenths it lies on the centre of pixel column 300. */
    blocks[kBlockSnap] = {"snap",
                          false,
                          false,
                          ZR_FAMILY_PLAIN,
                          ZR_VARIANT_VERTEX_COLOR,
                          {{0,
                            {vertex(300.03f, 100, 0, 128, 128, 128), vertex(340, 100, 0, 128, 128, 128),
                             vertex(300.03f, 140, 0, 128, 128, 128), vertex(340, 140, 0, 128, 128, 128)}}}};
    blocks[kBlockNear] = {"near",
                          false,
                          false,
                          ZR_FAMILY_PLAIN,
                          ZR_VARIANT_VERTEX_COLOR,
                          {{0,
                            {vertex(100, 250, -0.5f, 200, 0, 0), vertex(180, 250, -0.5f, 200, 0, 0),
                             vertex(100, 330, -0.5f, 200, 0, 0), vertex(180, 330, -0.5f, 200, 0, 0)}}}};
    blocks[kBlockFar] = {"far",
                         false,
                         false,
                         ZR_FAMILY_PLAIN,
                         ZR_VARIANT_VERTEX_COLOR,
                         {{0,
                           {vertex(140, 290, 0.5f, 0, 200, 0), vertex(220, 290, 0.5f, 0, 200, 0),
                            vertex(140, 370, 0.5f, 0, 200, 0), vertex(220, 370, 0.5f, 0, 200, 0)}}}};
    /* Nine vertices in a zigzag, seven triangles. Vertex 4 lies right of the picture, which
     * is outside this view's clip volume, so the triangles 2, 3 and 4 must be missing. */
    blocks[kBlockStrip] = {
        "strip",
        false,
        false,
        ZR_FAMILY_PLAIN,
        ZR_VARIANT_VERTEX_COLOR,
        {{0,
          {vertex(50, 300, 0, 128, 128, 0), vertex(50, 400, 0, 128, 128, 0), vertex(150, 300, 0, 128, 128, 0),
           vertex(150, 400, 0, 128, 128, 0), vertex(563, 300, 0, 128, 128, 0), vertex(250, 400, 0, 128, 128, 0),
           vertex(350, 300, 0, 128, 128, 0), vertex(350, 400, 0, 128, 128, 0), vertex(450, 300, 0, 128, 128, 0)}}}};
    /* For the perspective view below: x is also w, y is the pixel row times w. */
    {
        std::vector<TestVertex> v;
        v.push_back(vertex(1, (100 - 224) / 256.0f * 1, 0, 128, 128, 128, 128, 0, 0));
        v.push_back(vertex(1, (200 - 224) / 256.0f * 1, 0, 128, 128, 128, 128, 0, 1));
        v.push_back(vertex(4, (100 - 224) / 256.0f * 4, 0, 128, 128, 128, 128, 1, 0));
        v.push_back(vertex(4, (200 - 224) / 256.0f * 4, 0, 128, 128, 128, 128, 1, 1));
        blocks[kBlockPerspective] = {"perspective", false, false, ZR_FAMILY_PLAIN, ZR_VARIANT_VERTEX_COLOR, {{1, v}}};
    }
    {
        /* s from 0.5 to 0.75 of the texture is the region from its left to its right edge. */
        std::vector<TestVertex> v;
        quad(v, 100, 100, 260, 200, 0.5f, 0.75f);
        blocks[kBlockWindow] = {"window", false, false, ZR_FAMILY_PLAIN, ZR_VARIANT_VERTEX_COLOR, {{2, v}}};
    }
    {
        std::vector<TestVertex> v;
        quad(v, 100, 100, 356, 200, 0, 1);
        blocks[kBlockScroll] = {"scroll", false, false, ZR_FAMILY_PLAIN, ZR_VARIANT_VERTEX_COLOR, {{3, v}}};
    }
    blocks[kBlockSigned] = {
        "signed",
        false,
        true,
        ZR_FAMILY_PLAIN,
        ZR_VARIANT_VERTEX_COLOR,
        {{0,
          {vertex(100, 100, 0, 200, 128, 64), vertex(200, 100, 0, 200, 128, 64), vertex(100, 200, 0, 200, 128, 64)}}}};
    {
        /* Two triangles: the second has a red vertex color that drives the result past 255. */
        std::vector<TestVertex> a = {vertex(100, 100, 0, 128, 100, 64), vertex(200, 100, 0, 128, 100, 64),
                                     vertex(100, 200, 0, 128, 100, 64)};
        std::vector<TestVertex> b = {vertex(300, 100, 0, 400, 100, 64), vertex(400, 100, 0, 400, 100, 64),
                                     vertex(300, 200, 0, 400, 100, 64)};
        blocks[kBlockLit] = {"lit", true, false, ZR_FAMILY_PLAIN, ZR_VARIANT_LIGHT, {{4, a}, {4, b}}};
    }
    {
        std::vector<TestVertex> a, b;
        quad(a, 100, 300, 164, 364, 0, 1);
        quad(b, 200, 300, 264, 364, 0.5f, 0.75f);
        blocks[kBlockTwoMaterials] = {"two", false, false, ZR_FAMILY_PLAIN, ZR_VARIANT_VERTEX_COLOR, {{1, a}, {2, b}}};
    }
    std::vector<uint8_t> model_twin = build_model_twin(model_key, blocks, materials, set_key);

    /* ---- The readers ---- */
    ZrModel *model = zr_model_open_memory(ctx, model_twin.data(), model_twin.size());
    ZrTextureSet *set = zr_texture_set_open_memory(ctx, set_twin.data(), set_twin.size());
    ZTEST_CHECK(model != nullptr);
    ZTEST_CHECK(set != nullptr);
    if (!model || !set)
        ZTEST_END();
    {
        ZrModelInfo info;
        zr_model_info(model, &info);
        ZTEST_CHECK_EQ(info.block_count, kBlockCount);
        ZTEST_CHECK_EQ(info.material_count, 5);
        ZTEST_CHECK_EQ(info.part_count, 1);
        ZTEST_CHECK_EQ(info.binding_count, 1);
        ZTEST_CHECK_STR(info.name, "/test");
        ZTEST_CHECK(std::memcmp(info.key, model_key, 16) == 0);
        ZrModelBlockInfo block;
        ZTEST_CHECK_EQ(zr_model_block(model, kBlockLit, &block), Z_OK);
        ZTEST_CHECK_STR(block.name, "lit");
        ZTEST_CHECK_EQ(block.run_count, 2);
        ZTEST_CHECK_EQ(block.vertex_count, 6);
        ZTEST_CHECK_EQ(block.variant, ZR_VARIANT_LIGHT);
        ZTEST_CHECK_EQ(block.arrays, ZR_ARRAY_NORMALS | ZR_ARRAY_FLOAT_COLORS);
        ZTEST_CHECK_EQ(block.first_material, 4);
        ZTEST_CHECK_EQ(zr_model_block(model, kBlockCount, &block), Z_ERROR_RANGE);
        ZrModelMaterialInfo material;
        ZTEST_CHECK_EQ(zr_model_material(model, 4, &material), Z_OK);
        ZTEST_CHECK(material.color[1] == 0.8f && material.alpha_scale == 1.0f && !material.textured);
        const float *matrix = zr_model_matrix(model, 1);
        ZTEST_CHECK(matrix && matrix[0] == 1.0f && matrix[5] == 1.0f && matrix[1] == 0.0f);
        ZTEST_CHECK(zr_model_matrix(model, 2) == nullptr);
        uint8_t key[16];
        uint32_t pairing = 0;
        ZTEST_CHECK_EQ(zr_model_binding(model, 0, key, &pairing), Z_OK);
        ZTEST_CHECK(std::memcmp(key, set_key, 16) == 0 && pairing == 1);
        ZTEST_CHECK_EQ(zr_texture_set_image_count(set), 2);
        zr_texture_set_key(set, key);
        ZTEST_CHECK(std::memcmp(key, set_key, 16) == 0);
        int width = 0, height = 0;
        ZrImage *image = zr_texture_set_image(set, 1);
        ZTEST_CHECK(image != nullptr);
        if (image)
            zr_image_size(image, &width, &height);
        ZTEST_CHECK(width == 16 && height == 16);
        ZTEST_CHECK(zr_texture_set_image(set, 2) == nullptr);
        /* The set of the twin's binding resolves every window. */
        ZTEST_CHECK_EQ(zr_model_bind(model, set), 0);

        /* Twins that must be refused: a wrong magic, another version, a cut file. */
        std::vector<uint8_t> bad = model_twin;
        bad[0] ^= 1;
        ZTEST_CHECK(zr_model_open_memory(ctx, bad.data(), bad.size()) == nullptr);
        bad = build_model_twin(model_key, blocks, materials, set_key, 1);
        ZTEST_CHECK(zr_model_open_memory(ctx, bad.data(), bad.size()) == nullptr);
        ZTEST_CHECK(zr_model_open_memory(ctx, model_twin.data(), model_twin.size() - 8) == nullptr);
        bad = model_twin;
        put_u32(bad, 0x88 + 4 * 8, static_cast<uint32_t>(bad.size())); /* positions past the end */
        ZTEST_CHECK(zr_model_open_memory(ctx, bad.data(), bad.size()) == nullptr);
        bad = set_twin;
        bad[4] = 9;
        ZTEST_CHECK(zr_texture_set_open_memory(ctx, bad.data(), bad.size()) == nullptr);
        ZTEST_CHECK(zr_texture_set_open_memory(ctx, set_twin.data(), set_twin.size() - 1) == nullptr);
    }

    ZrViewParams view = pixel_view();
    ZrDrawItem item;
    ZrSceneStats stats;

    /* ---- A transformed triangle, the part matrix and the vertex colors ---- */
    {
        ZrFrame *f = begin_frame();
        zr_scene_begin_view(f, &view);
        zr_draw_item_default(&item, model, set, kBlockTriangle);
        ZTEST_CHECK_EQ(item.family, ZR_FAMILY_PLAIN);
        ZTEST_CHECK_EQ(item.variant, ZR_VARIANT_VERTEX_COLOR);
        zr_scene_draw(f, &item, 1);
        /* The same block again, moved by 200 pixels to the right and 30 down, and with a
         * multiply color: 64 * 1, 128 * 0.5 and 200 * 2, which is clamped to 255. */
        float moved[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 200, 30, 0, 1};
        item.part_matrix = moved;
        item.multiply_color[1] = 0.5f;
        item.multiply_color[2] = 2.0f;
        zr_scene_draw(f, &item, 1);
        zr_scene_end_view(f);
        zr_scene_stats(f, &stats);
        zr_frame_submit(f);
        read();
        /* The triangle (100,100) (200,100) (100,200) in the vertex color. */
        ZTEST_CHECK(near(100, 100, 64, 128, 200));
        ZTEST_CHECK(near(110, 110, 64, 128, 200));
        ZTEST_CHECK(near(190, 105, 64, 128, 200));
        ZTEST_CHECK(near(105, 190, 64, 128, 200));
        ZTEST_CHECK(background(99, 150));
        ZTEST_CHECK(background(150, 99));
        ZTEST_CHECK(background(160, 160)); /* beyond the slanted edge */
        ZTEST_CHECK(background(205, 100));
        /* The moved copy. */
        ZTEST_CHECK(near(300, 130, 64, 64, 255));
        ZTEST_CHECK(near(310, 140, 64, 64, 255));
        ZTEST_CHECK(background(299, 180));
        ZTEST_CHECK(background(350, 129));
        ZTEST_CHECK(background(360, 190));
        ZTEST_CHECK_EQ(stats.views, 1);
        ZTEST_CHECK_EQ(stats.items, 2);
        ZTEST_CHECK_EQ(stats.items_skipped, 0);
        ZTEST_CHECK_EQ(stats.runs, 2);
        ZTEST_CHECK_EQ(stats.vertices_in, 6);
        ZTEST_CHECK_EQ(stats.triangles_in, 2);
        ZTEST_CHECK_EQ(stats.triangles_out, 2);
        ZTEST_CHECK_EQ(stats.triangles_rejected, 0);
        ZTEST_CHECK_EQ(stats.items_by_family[ZR_FAMILY_PLAIN], 2);
    }

    /* ---- The snap: positions are cut to sixteenths of a pixel ---- */
    {
        ZrFrame *f = begin_frame();
        zr_scene_begin_view(f, &view);
        zr_draw_item_default(&item, model, set, kBlockSnap);
        zr_scene_draw(f, &item, 1);
        /* The same quad a hair to the left of column 300: 299.97 is cut to 299 + 15/16. */
        float moved[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -0.06f, 100, 0, 1};
        item.part_matrix = moved;
        zr_scene_draw(f, &item, 1);
        zr_scene_end_view(f);
        zr_frame_submit(f);
        read();
        /* An edge at 300.03 would leave the pixel centre at 300 outside. Cut to 300.0 the
         * edge passes through the centre, and a left edge owns the pixels it passes through. */
        ZTEST_CHECK(near(300, 120, 128, 128, 128));
        ZTEST_CHECK(background(299, 120));
        ZTEST_CHECK(near(339, 120, 128, 128, 128));
        ZTEST_CHECK(background(340, 120));
        ZTEST_CHECK(near(300, 220, 128, 128, 128));
        ZTEST_CHECK(background(299, 220));
    }

    /* ---- Depth: larger values are nearer, in either drawing order ---- */
    for (int order = 0; order < 2; order++) {
        ZrFrame *f = begin_frame();
        zr_scene_begin_view(f, &view);
        ZrDrawItem pair[2];
        zr_draw_item_default(&pair[0], model, set, order == 0 ? kBlockNear : kBlockFar);
        zr_draw_item_default(&pair[1], model, set, order == 0 ? kBlockFar : kBlockNear);
        for (ZrDrawItem &p : pair) {
            p.state.depth_test = ZR_DEPTH_GEQUAL;
            p.state.depth_write = 1;
        }
        zr_scene_draw(f, pair, 2);
        zr_scene_end_view(f);
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(120, 270, 200, 0, 0));
        ZTEST_CHECK(near(160, 310, 200, 0, 0)); /* the overlap shows the near quad */
        ZTEST_CHECK(near(200, 350, 0, 200, 0));
    }

    /* ---- The rejection of whole triangles ---- */
    {
        ZrFrame *f = begin_frame();
        zr_scene_begin_view(f, &view);
        zr_draw_item_default(&item, model, set, kBlockStrip);
        zr_scene_draw(f, &item, 1);
        zr_scene_end_view(f);
        zr_scene_stats(f, &stats);
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(70, 320, 128, 128, 0));  /* triangle 0 */
        ZTEST_CHECK(near(130, 380, 128, 128, 0)); /* triangle 1 */
        ZTEST_CHECK(background(200, 320));        /* triangle 2 has the outside vertex */
        ZTEST_CHECK(background(200, 392));        /* triangle 3 too */
        ZTEST_CHECK(background(300, 340));        /* and triangle 4 */
        ZTEST_CHECK(background(450, 310));        /* nothing is cut at the edge and drawn */
        ZTEST_CHECK(near(330, 380, 128, 128, 0)); /* triangle 5 */
        ZTEST_CHECK(near(370, 320, 128, 128, 0)); /* triangle 6 */
        ZTEST_CHECK_EQ(stats.vertices_in, 9);
        ZTEST_CHECK_EQ(stats.triangles_in, 7);
        ZTEST_CHECK_EQ(stats.triangles_out, 4);
        ZTEST_CHECK_EQ(stats.triangles_rejected, 3);
    }

    /* ---- Perspective-correct texturing ---- */
    {
        /* Clip x = a * x + b and w = x, chosen so that x = 1 lands on pixel column 100 and
         * x = 4 on column 300. The quad's s runs from 0 at w = 1 to 1 at w = 4. */
        ZrViewParams perspective = view;
        std::memset(perspective.clip_matrix, 0, sizeof(perspective.clip_matrix));
        float left = (100 - 256) / 256.0f, right = (300 - 256) / 256.0f * 4;
        float a = (right - left) / 3, b = left - a;
        perspective.clip_matrix[0] = a;
        perspective.clip_matrix[12] = b;
        perspective.clip_matrix[3] = 1;
        perspective.clip_matrix[5] = 1;
        ZrFrame *f = begin_frame();
        zr_scene_begin_view(f, &perspective);
        zr_draw_item_default(&item, model, set, kBlockPerspective);
        zr_scene_draw(f, &item, 1);
        zr_scene_end_view(f);
        zr_frame_submit(f);
        read();
        /* At the fraction p of the way across the screen, s = (p / 4) / (1 - p + p / 4).
         * Red is 4 * column of a 64 texel ramp, drawn at full intensity. */
        for (int x : {120, 200, 240, 260}) {
            double p = (x - 100) / 200.0;
            double s = (p / 4) / (1 - p + p / 4);
            double red = std::floor(s * 64) * 4;
            ZTEST_CHECK(near(x, 150, red, 0, 0, 5));
        }
        /* Without the perspective term the middle of the quad would show s = 0.5: red 128. */
        ZTEST_CHECK(near(200, 150, 48, 0, 0, 5));
        ZTEST_CHECK(background(98, 150));
        ZTEST_CHECK(background(302, 150));
    }

    /* ---- A texture window, the UV scroll and a material change inside a block ---- */
    {
        ZrFrame *f = begin_frame();
        zr_scene_begin_view(f, &view);
        zr_draw_item_default(&item, model, set, kBlockWindow);
        zr_scene_draw(f, &item, 1);
        zr_draw_item_default(&item, model, set, kBlockTwoMaterials);
        zr_scene_draw(f, &item, 1);
        zr_scene_end_view(f);
        zr_scene_stats(f, &stats);
        zr_frame_submit(f);
        read();
        /* 160 pixels across the 16 texels of the region: green = 16 * texel. */
        ZTEST_CHECK(near(105, 150, 0, 0, 0, 3));
        ZTEST_CHECK(near(185, 150, 0, 128, 0, 3));
        ZTEST_CHECK(near(255, 150, 0, 240, 0, 3));
        /* The first run shows the red ramp over 64 pixels, the second the green region. */
        ZTEST_CHECK(near(132, 330, 128, 0, 0, 5));
        ZTEST_CHECK(near(232, 330, 0, 128, 0, 5));
        ZTEST_CHECK_EQ(stats.runs, 3);
        ZTEST_CHECK_EQ(stats.draws, 3);
        ZTEST_CHECK_EQ(stats.untextured_runs, 0);

        f = begin_frame();
        zr_scene_begin_view(f, &view);
        zr_draw_item_default(&item, model, set, kBlockScroll);
        zr_scene_draw(f, &item, 1);
        float lower[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 150, 0, 1};
        item.part_matrix = lower;
        item.uv_scroll[0] = 0.75f;
        zr_scene_draw(f, &item, 1);
        zr_scene_end_view(f);
        zr_frame_submit(f);
        read();
        /* 256 pixels for 64 texels. Unscrolled, pixel 100 + 4 * c shows texel c. */
        ZTEST_CHECK(near(166, 150, 64, 0, 0, 5));
        ZTEST_CHECK(near(230, 150, 128, 0, 0, 5));
        /* Scrolled by 0.75 the ramp starts at texel 48 and wraps after 64 pixels. */
        ZTEST_CHECK(near(134, 300, 224, 0, 0, 5));
        ZTEST_CHECK(near(230, 300, 64, 0, 0, 5));
        ZTEST_CHECK(near(294, 300, 128, 0, 0, 5));
    }

    /* ---- Byte colors widened with their sign keep their low 8 bits ---- */
    {
        ZrFrame *f = begin_frame();
        zr_scene_begin_view(f, &view);
        zr_draw_item_default(&item, model, set, kBlockSigned);
        zr_scene_draw(f, &item, 1);
        zr_scene_end_view(f);
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(110, 110, 200, 128, 64));
    }

    /* ---- The lit variant ---- */
    {
        ZrLightParams lights = {};
        const float directions[3][3] = {{0, 0, 1}, {0, 0.6f, 0.8f}, {0, 0, -1}};
        const float colors[3][3] = {{0.5f, 0.25f, 1.0f}, {0.25f, 0.25f, 0.25f}, {1, 1, 1}};
        const float ambient[3] = {0.1f, 0.2f, 0.3f};
        for (int i = 0; i < 3; i++)
            for (int k = 0; k < 3; k++) {
                lights.direction[i][k] = directions[i][k];
                lights.color[i][k] = colors[i][k];
                lights.ambient[k] = ambient[k];
            }
        ZrFrame *f = begin_frame();
        zr_scene_begin_view(f, &view);
        zr_draw_item_default(&item, model, set, kBlockLit);
        ZTEST_CHECK_EQ(item.variant, ZR_VARIANT_LIGHT);
        item.lights = &lights;
        item.multiply_color[2] = 0.5f;
        zr_scene_draw(f, &item, 1);
        zr_scene_end_view(f);
        zr_frame_submit(f);
        read();
        /* By hand, for the normal (0, 0, 1): the weights of the lights are 1, 0.8 and 0 (the
         * third faces away). The material color is (1, 0.8, 0.5) times the multiply color
         * (1, 1, 0.5). Per lane: (weighted light colors * material + ambient) * vertex color.
         *   red   (1 * 0.5  + 0.8 * 0.25) * 1.0  + 0.1 = 0.80, times 128 = 102.4
         *   green (1 * 0.25 + 0.8 * 0.25) * 0.8  + 0.2 = 0.56, times 100 = 56.0
         *   blue  (1 * 1.0  + 0.8 * 0.25) * 0.25 + 0.3 = 0.60, times 64  = 38.4
         * The fractions are cut off. */
        ZTEST_CHECK(near(110, 110, 102, 56, 38, 1));
        /* The second triangle's red vertex color of 400 gives 320, clamped to 255. */
        ZTEST_CHECK(near(310, 110, 255, 56, 38, 1));

        /* Alpha is the material alpha, here the transparency of 0.5, times the vertex
         * alpha of 128: 64, which blends the triangle half over the background. */
        f = begin_frame();
        zr_scene_begin_view(f, &view);
        item.transparency = 0.5f;
        item.state.blend = ZR_BLEND_NORMAL;
        zr_scene_draw(f, &item, 1);
        zr_scene_end_view(f);
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(
            near(110, 110, (102 + kBackground[0]) / 2.0, (56 + kBackground[1]) / 2.0, (38 + kBackground[2]) / 2.0, 2));

        /* Without light parameters the variant shows the vertex color under an ambient of 1. */
        f = begin_frame();
        zr_scene_begin_view(f, &view);
        zr_draw_item_default(&item, model, set, kBlockLit);
        zr_scene_draw(f, &item, 1);
        zr_scene_end_view(f);
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(110, 110, 128, 100, 64, 1));
    }

    /* ---- Fog ---- */
    {
        /* Fog value = clamp(z + w * Q, x, y). Q is 1 in this view. The fog color is blue. */
        ZrViewParams foggy = view;
        foggy.fog_color[2] = 255;
        foggy.fog_params[0] = 0;
        foggy.fog_params[1] = 255;
        foggy.fog_params[2] = 55;
        foggy.fog_params[3] = 100;
        ZrFrame *f = begin_frame();
        zr_scene_begin_view(f, &foggy);
        zr_draw_item_default(&item, model, set, kBlockSnap);
        item.state.fog = 1;
        zr_scene_draw(f, &item, 1);
        /* Below it the same block with fog parameters of its own, whose upper limit of 100
         * holds the value of 155 back. */
        ZrFogParams own = {{0, 255, 0, 0}, {0, 100, 55, 100}};
        float lower[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 100, 0, 1};
        item.part_matrix = lower;
        item.fog = &own;
        zr_scene_draw(f, &item, 1);
        /* And once with the fog switch off. */
        float lowest[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 200, 0, 1};
        item.part_matrix = lowest;
        item.state.fog = 0;
        zr_scene_draw(f, &item, 1);
        zr_scene_end_view(f);
        zr_frame_submit(f);
        read();
        /* A value of 155 keeps 155/255 of the grey 128 and adds 100/255 of the fog color. */
        ZTEST_CHECK(near(320, 120, 128 * 155 / 255.0, 128 * 155 / 255.0, 128 * 155 / 255.0 + 100, 2));
        ZTEST_CHECK(near(320, 220, 128 * 100 / 255.0, 128 * 100 / 255.0 + 155, 128 * 100 / 255.0, 2));
        ZTEST_CHECK(near(320, 320, 128, 128, 128, 1));
    }

    /* ---- Texture sets the twin does not know, and families that are not drawn ---- */
    {
        /* The same images under another key: found by their window values. */
        std::vector<uint8_t> other_twin = build_texture_twin(other_key, images);
        ZrTextureSet *other = zr_texture_set_open_memory(ctx, other_twin.data(), other_twin.size());
        ZTEST_CHECK(other != nullptr);
        ZTEST_CHECK_EQ(zr_model_bind(model, other), 0);
        /* A set whose only image is another window: the three textured materials stay bare. */
        std::vector<TestImage> strange(1, images[1]);
        strange[0].base_block = 99;
        other_key[0] ^= 0xFF;
        std::vector<uint8_t> strange_twin = build_texture_twin(other_key, strange);
        ZrTextureSet *bare = zr_texture_set_open_memory(ctx, strange_twin.data(), strange_twin.size());
        ZTEST_CHECK(bare != nullptr);
        ZTEST_CHECK_EQ(zr_model_bind(model, bare), 3);

        ZrFrame *f = begin_frame();
        zr_scene_begin_view(f, &view);
        zr_draw_item_default(&item, model, other, kBlockWindow);
        zr_scene_draw(f, &item, 1);
        float lower[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 150, 0, 1};
        zr_draw_item_default(&item, model, bare, kBlockWindow);
        item.part_matrix = lower;
        zr_scene_draw(f, &item, 1);
        /* A family this renderer does not draw, and a block the model does not have. */
        zr_draw_item_default(&item, model, set, kBlockTriangle);
        item.family = ZR_FAMILY_DROP;
        zr_scene_draw(f, &item, 1);
        zr_draw_item_default(&item, model, set, kBlockTriangle);
        item.block = kBlockCount;
        zr_scene_draw(f, &item, 1);
        zr_scene_end_view(f);
        zr_scene_stats(f, &stats);
        /* Outside a view nothing is drawn or counted. */
        zr_scene_draw(f, &item, 1);
        ZrSceneStats after;
        zr_scene_stats(f, &after);
        ZTEST_CHECK_EQ(after.items, stats.items);
        zr_frame_submit(f);
        read();
        ZTEST_CHECK(near(185, 150, 0, 128, 0, 3));     /* textured through the window values */
        ZTEST_CHECK(near(185, 300, 128, 128, 128, 1)); /* untextured: the vertex color */
        ZTEST_CHECK(background(400, 50));              /* the skipped items left nothing */
        ZTEST_CHECK_EQ(stats.items, 4);
        ZTEST_CHECK_EQ(stats.items_skipped, 2);
        ZTEST_CHECK_EQ(stats.untextured_runs, 1);
        ZTEST_CHECK_EQ(stats.items_by_family[ZR_FAMILY_DROP], 1);
        ZTEST_CHECK_EQ(stats.triangles_out, 4);
        zr_texture_set_close(other);
        zr_texture_set_close(bare);
    }

    zr_model_close(model);
    zr_texture_set_close(set);
    /* A frame after the close destroys the images. */
    zr_frame_submit(begin_frame());
    zr_context_destroy(ctx);
    ZTEST_END();
}
