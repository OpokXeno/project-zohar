/* zvbench: the cost of the vertex arithmetic of the scene renderer's most common family on the
 * processor and on the graphics card.
 *
 * Per vertex it computes what zr_scene.cpp computes for a strip of the PLAIN family (the map
 * geometry of the fields), in the variants vertex color and light, and what zr_frame.cpp's
 * convert makes of it for the device: the clip matrix product and the clip test, the divide,
 * the screen position in sixteenths, the depth, s and t with the UV scroll and the texture
 * window, the fog byte, the color program with byte colors, and the device vertex. The same
 * expressions in the same order three times:
 *
 *   processor  the processor's float operations in the float mode of the vertex stage, on one
 *              thread as on the game thread (the reference)
 *   integer    a compute pass on the card with the integer float library (soft_float.wgsl)
 *   native     a compute pass on the card with the card's own float operations
 *
 * The operands are synthetic but shaped like a field: positions in and around a perspective
 * view, random unit normals, three lights, byte colors. The integer pass must give the
 * processor's words bit for bit. The native pass is compared with them and its differences are
 * counted. The card's time is measured with timestamp queries around the dispatch, the
 * processor's with the steady clock, each repeated and reported as median and spread.
 *
 *   zvbench [--backend default|vulkan|gl] [--repeat N] [--cpu-repeat N] [--counts LIST]
 *
 * LIST is a comma-separated list of vertex counts (default 50000,100000,250000). */
#include "render/gpu/zr_soft_float.h"
#include "zohar/zlog.h"
#include "zohar/zr_gpu.h"
#include "zohar/zrt.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <immintrin.h>
#include <string>
#include <vector>

namespace {

/* ---- The scene and the vertices ---- */

/* What a strip of the family needs besides its vertices, as stage_positions and
 * vertex_program read it. The layout is the one the compute passes read (words). */
struct Params {
    float clip[16];
    float screen_scale[4], screen_offset[4];
    int32_t origin[2];          /* the draw origin in sixteenths */
    uint32_t count, light;      /* vertices, and 1 for the light variant */
    float uv_scroll[2], u_scale, u_offset, v_scale, v_offset, pad0[2];
    float fog[4];               /* min, max, offset, slope */
    float multiply[4], material[4];
    float direction[3][4], color[3][4], ambient[4];
};
static_assert(sizeof(Params) % 16 == 0, "the parameters are read as words");

struct Vertices {
    std::vector<float> positions; /* x, y, z, s */
    std::vector<float> tex_t;
    std::vector<float> normals; /* 3 per vertex */
    std::vector<uint32_t> colors; /* r, g, b, a bytes */
};

/* The device vertex (ZrGpuVertex) as words: x, y, z, q, u, v, the color bytes, fog. */
const int kWords = 8;

uint32_t rng_state = 0x12345678u;
float uniform01() {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return static_cast<float>(rng_state >> 8) * (1.0f / 16777216.0f);
}

Params make_params(uint32_t count, bool light) {
    Params p = {};
    /* A perspective view of 60 degrees, turned a little about two axes so that every lane of
     * the matrix takes part. Rows are applied first: clip = (x, y, z, 1) M. */
    const double f = 1.0 / std::tan(30.0 * 3.14159265358979 / 180.0), aspect = 640.0 / 448.0;
    const double near_plane = 10.0, far_plane = 12000.0;
    double proj[16] = {f / aspect, 0, 0, 0, 0, f, 0, 0, 0, 0, (far_plane + near_plane) / (far_plane - near_plane), 1,
                       0, 0, -2.0 * far_plane * near_plane / (far_plane - near_plane), 0};
    const double a = 0.3, b = 0.2;
    double turn[16] = {std::cos(a), std::sin(a) * std::sin(b), -std::sin(a) * std::cos(b), 0, 0, std::cos(b),
                       std::sin(b), 0, std::sin(a), -std::cos(a) * std::sin(b), std::cos(a) * std::cos(b), 0,
                       30, -45, 200, 1};
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            double sum = 0;
            for (int k = 0; k < 4; k++)
                sum += turn[i * 4 + k] * proj[k * 4 + j];
            p.clip[i * 4 + j] = static_cast<float>(sum);
        }
    p.screen_scale[0] = 320.0f;
    p.screen_scale[1] = -224.0f;
    p.screen_scale[2] = -8388000.0f;
    p.screen_offset[0] = 2048.0f;
    p.screen_offset[1] = 2048.0f;
    p.screen_offset[2] = 8388600.0f;
    p.origin[0] = static_cast<int32_t>(1728.0f * 16.0f);
    p.origin[1] = static_cast<int32_t>(1824.0f * 16.0f);
    p.count = count;
    p.light = light ? 1u : 0u;
    p.uv_scroll[0] = 0.125f;
    p.uv_scroll[1] = -0.0625f;
    p.u_scale = 0.4375f;
    p.u_offset = 0.03125f;
    p.v_scale = 0.875f;
    p.v_offset = 0.0625f;
    p.fog[0] = 32.0f;
    p.fog[1] = 255.0f;
    p.fog[2] = 300.0f;
    p.fog[3] = -9000.0f;
    for (int k = 0; k < 4; k++)
        p.multiply[k] = k == 3 ? 1.0f : 0.875f + 0.0625f * static_cast<float>(k);
    p.material[0] = 0.9f;
    p.material[1] = 0.85f;
    p.material[2] = 0.8f;
    p.material[3] = 1.0f;
    const float dirs[3][3] = {{0.3f, -0.8f, 0.52f}, {-0.6f, -0.2f, -0.77f}, {0.1f, 0.95f, -0.3f}};
    for (int l = 0; l < 3; l++) {
        float len = std::sqrt(dirs[l][0] * dirs[l][0] + dirs[l][1] * dirs[l][1] + dirs[l][2] * dirs[l][2]);
        for (int k = 0; k < 3; k++) {
            p.direction[l][k] = dirs[l][k] / len;
            p.color[l][k] = 0.25f + 0.1f * static_cast<float>(l) + 0.05f * static_cast<float>(k);
        }
    }
    for (int k = 0; k < 3; k++)
        p.ambient[k] = 0.3f;
    p.ambient[3] = 1.0f;
    return p;
}

Vertices make_vertices(uint32_t count) {
    Vertices v;
    v.positions.resize(count * 4ull);
    v.tex_t.resize(count);
    v.normals.resize(count * 3ull);
    v.colors.resize(count);
    for (uint32_t i = 0; i < count; i++) {
        /* In the view's space before the turn: depth from 5 to 13000, some vertices outside. */
        float z = 5.0f + 13000.0f * uniform01() * uniform01();
        float x = (uniform01() * 2.0f - 1.0f) * z * 0.6f;
        float y = (uniform01() * 2.0f - 1.0f) * z * 0.4f;
        v.positions[i * 4 + 0] = x;
        v.positions[i * 4 + 1] = y;
        v.positions[i * 4 + 2] = z;
        v.positions[i * 4 + 3] = uniform01() * 4.0f - 1.0f;
        v.tex_t[i] = uniform01() * 4.0f - 1.0f;
        float n[3] = {uniform01() * 2 - 1, uniform01() * 2 - 1, uniform01() * 2 - 1};
        float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) + 1e-6f;
        for (int k = 0; k < 3; k++)
            v.normals[i * 3 + k] = n[k] / len;
        uint32_t c = 0;
        for (int k = 0; k < 3; k++)
            c |= static_cast<uint32_t>(uniform01() * 255.0f) << (k * 8);
        c |= static_cast<uint32_t>(96 + uniform01() * 64.0f) << 24;
        v.colors[i] = c;
    }
    return v;
}

/* ---- The processor ---- */

/* The processor's float operations, and the same with a count of every operation. */
struct Real {
    static float add(float a, float b) { return a + b; }
    static float mul(float a, float b) { return a * b; }
    static float div(float a, float b) { return a / b; }
    static bool lt(float a, float b) { return a < b; }
    static bool gt(float a, float b) { return a > b; }
    static bool le(float a, float b) { return a <= b; }
    static bool ge(float a, float b) { return a >= b; }
    static float abs(float a) { return std::fabs(a); }
    static int32_t to_i32(float a) { return static_cast<int32_t>(a); }
    static uint32_t to_u32(float a) { return static_cast<uint32_t>(a); }
    static float from_i32(int32_t a) { return static_cast<float>(a); }
};

struct Counts {
    uint64_t add, mul, div, cmp, abs, to_int, from_int;
};
Counts g_counts;

struct Counting {
    static float add(float a, float b) { return g_counts.add++, a + b; }
    static float mul(float a, float b) { return g_counts.mul++, a * b; }
    static float div(float a, float b) { return g_counts.div++, a / b; }
    static bool lt(float a, float b) { return g_counts.cmp++, a < b; }
    static bool gt(float a, float b) { return g_counts.cmp++, a > b; }
    static bool le(float a, float b) { return g_counts.cmp++, a <= b; }
    static bool ge(float a, float b) { return g_counts.cmp++, a >= b; }
    static float abs(float a) { return g_counts.abs++, std::fabs(a); }
    static int32_t to_i32(float a) { return g_counts.to_int++, static_cast<int32_t>(a); }
    static uint32_t to_u32(float a) { return g_counts.to_int++, static_cast<uint32_t>(a); }
    static float from_i32(int32_t a) { return g_counts.from_int++, static_cast<float>(a); }
};

template <class O> uint32_t color_byte(float value, float limit) {
    if (!O::lt(value, limit))
        value = limit;
    if (O::lt(value, -2147483520.0f))
        value = -2147483520.0f;
    return static_cast<uint32_t>(O::to_i32(value)) & 0xFFu;
}

template <class O> uint32_t clamp_byte(float value) {
    if (!O::gt(value, 0.0f))
        return 0;
    return O::ge(value, 255.0f) ? 255 : static_cast<uint8_t>(O::to_i32(value));
}

uint32_t bits(float f) {
    uint32_t b;
    std::memcpy(&b, &f, 4);
    return b;
}

/* One vertex: stage_positions, the color program, convert. Writes 8 words and the clip flag. */
template <class O>
void plain_vertex(const Params &P, const Vertices &V, const float *fog_table, uint32_t i, uint32_t *out,
                  uint32_t *clip) {
    const float *m = P.clip;
    const float *p = &V.positions[i * 4ull];
    float x = O::add(O::add(O::add(O::mul(m[0], p[0]), O::mul(m[4], p[1])), O::mul(m[8], p[2])), m[12]);
    float y = O::add(O::add(O::add(O::mul(m[1], p[0]), O::mul(m[5], p[1])), O::mul(m[9], p[2])), m[13]);
    float z = O::add(O::add(O::add(O::mul(m[2], p[0]), O::mul(m[6], p[1])), O::mul(m[10], p[2])), m[14]);
    float w = O::add(O::add(O::add(O::mul(m[3], p[0]), O::mul(m[7], p[1])), O::mul(m[11], p[2])), m[15]);
    float limit = O::abs(w);
    bool inside = O::le(O::abs(x), limit) && O::le(O::abs(y), limit) && O::le(O::abs(z), limit) && O::gt(limit, 0.0f);
    uint32_t *o = out + i * static_cast<uint64_t>(kWords);
    if (!inside) {
        clip[i] = 1;
        for (int k = 0; k < kWords; k++)
            o[k] = 0;
        return;
    }
    clip[i] = 0;
    float q = O::div(1.0f, w);
    float sx = O::add(O::mul(O::mul(x, q), P.screen_scale[0]), P.screen_offset[0]);
    float sy = O::add(O::mul(O::mul(y, q), P.screen_scale[1]), P.screen_offset[1]);
    float sz = O::add(O::mul(O::mul(z, q), P.screen_scale[2]), P.screen_offset[2]);
    if (!O::gt(sx, -1.0e6f))
        sx = -1.0e6f;
    if (O::gt(sx, 1.0e6f))
        sx = 1.0e6f;
    if (!O::gt(sy, -1.0e6f))
        sy = -1.0e6f;
    if (O::gt(sy, 1.0e6f))
        sy = 1.0e6f;
    int32_t vx = O::to_i32(O::mul(sx, 16.0f)) - P.origin[0];
    int32_t vy = O::to_i32(O::mul(sy, 16.0f)) - P.origin[1];
    uint32_t vz = !O::gt(sz, 0.0f) ? 0u : O::ge(sz, 16777215.0f) ? 0xFFFFFFu : O::to_u32(sz);
    float s = O::add(p[3], P.uv_scroll[0]);
    float t = O::add(V.tex_t[i], P.uv_scroll[1]);
    float u = O::add(O::mul(s, P.u_scale), P.u_offset);
    float v = O::add(O::mul(t, P.v_scale), P.v_offset);
    float fog = O::add(P.fog[2], O::mul(P.fog[3], q));
    if (O::lt(fog, P.fog[0]))
        fog = P.fog[0];
    if (O::gt(fog, P.fog[1]))
        fog = P.fog[1];
    uint32_t fog_byte = clamp_byte<O>(fog);

    float c[4];
    for (int k = 0; k < 4; k++)
        c[k] = O::from_i32(static_cast<int32_t>((V.colors[i] >> (k * 8)) & 0xFFu));
    uint32_t rgba = 0;
    if (!P.light) {
        const float points = 0.0f;
        for (int k = 0; k < 3; k++)
            rgba |= color_byte<O>(O::add(O::mul(c[k], P.multiply[k]), points), 255.0f) << (k * 8);
        rgba |= color_byte<O>(O::mul(c[3], P.multiply[3]), 255.0f) << 24;
    } else {
        const float *n = &V.normals[i * 3ull];
        float weight[3];
        for (int k = 0; k < 3; k++) {
            const float *L = P.direction[k];
            float d = O::add(O::add(O::mul(n[0], L[0]), O::mul(n[1], L[1])), O::mul(n[2], L[2]));
            weight[k] = O::gt(d, 0.0f) ? d : 0.0f;
        }
        float diffuse[4];
        for (int k = 0; k < 3; k++) {
            float sum = O::add(O::add(O::mul(weight[0], P.color[0][k]), O::mul(weight[1], P.color[1][k])),
                               O::mul(weight[2], P.color[2][k]));
            diffuse[k] = O::add(O::mul(sum, P.material[k]), P.ambient[k]);
        }
        diffuse[3] = P.material[3];
        const float points = 0.0f;
        for (int k = 0; k < 3; k++)
            rgba |= color_byte<O>(O::add(points, O::mul(diffuse[k], c[k])), 255.0f) << (k * 8);
        rgba |= color_byte<O>(O::mul(diffuse[3], c[3]), 128.0f) << 24;
    }
    /* convert: x / 16 and y / 16 as floats, z as a float, the fog byte through its table. */
    o[0] = bits(O::div(O::from_i32(vx), 16.0f));
    o[1] = bits(O::div(O::from_i32(vy), 16.0f));
    o[2] = bits(O::from_i32(static_cast<int32_t>(vz & 0xFFFFFFu)));
    o[3] = bits(q);
    o[4] = bits(u);
    o[5] = bits(v);
    o[6] = rgba;
    o[7] = bits(fog_table[fog_byte]);
}

/* ---- The card ---- */

/* The bindings of both passes. */
const char kBindings[] = R"wgsl(
struct Params {
    clip: array<vec4<u32>, 4>,
    screen_scale: vec4<u32>,
    screen_offset: vec4<u32>,
    origin: vec2<i32>,
    count: u32,
    light: u32,
    uv: vec4<u32>,
    uv2: vec4<u32>,
    fog: vec4<u32>,
    multiply: vec4<u32>,
    material: vec4<u32>,
    direction: array<vec4<u32>, 3>,
    color: array<vec4<u32>, 3>,
    ambient: vec4<u32>,
};
@group(0) @binding(0) var<storage, read> P: Params;
@group(0) @binding(1) var<storage, read> fog_table: array<u32, 256>;
@group(0) @binding(2) var<storage, read> positions: array<vec4<u32>>;
@group(0) @binding(3) var<storage, read> tex_t: array<u32>;
@group(0) @binding(4) var<storage, read> normals: array<u32>;
@group(0) @binding(5) var<storage, read> colors: array<u32>;
@group(0) @binding(6) var<storage, read_write> out_words: array<u32>;
@group(0) @binding(7) var<storage, read_write> clip_flags: array<u32>;

fn m_at(i: u32) -> u32 {
    return P.clip[i / 4u][i % 4u];
}
)wgsl";

/* The pass with the integer float library: every float operation is a library call, in the
 * order of plain_vertex. */
const char kIntegerPass[] = R"wgsl(
fn i_dot(a: u32, b: u32, c: u32, d: u32, e: u32, f: u32) -> u32 {
    return sf_add(sf_add(sf_mul(a, d), sf_mul(b, e)), sf_mul(c, f));
}

fn i_row(j: u32, p: vec4<u32>) -> u32 {
    return sf_add(sf_add(sf_add(sf_mul(m_at(j), p.x), sf_mul(m_at(4u + j), p.y)), sf_mul(m_at(8u + j), p.z)), m_at(12u + j));
}

@compute @workgroup_size(64)
fn plain(@builtin(global_invocation_id) gid: vec3<u32>) {
    let i = gid.x;
    if (i >= P.count) {
        return;
    }
    let p = positions[i];
    let x = i_row(0u, p);
    let y = i_row(1u, p);
    let z = i_row(2u, p);
    let w = i_row(3u, p);
    let limit = sf_abs(w);
    let inside = sf_le(sf_abs(x), limit) && sf_le(sf_abs(y), limit) && sf_le(sf_abs(z), limit) && sf_gt(limit, 0u);
    let o = i * 8u;
    if (!inside) {
        clip_flags[i] = 1u;
        for (var k = 0u; k < 8u; k = k + 1u) {
            out_words[o + k] = 0u;
        }
        return;
    }
    clip_flags[i] = 0u;
    let q = sf_div(SF_ONE, w);
    var sx = sf_add(sf_mul(sf_mul(x, q), P.screen_scale.x), P.screen_offset.x);
    var sy = sf_add(sf_mul(sf_mul(y, q), P.screen_scale.y), P.screen_offset.y);
    let sz = sf_add(sf_mul(sf_mul(z, q), P.screen_scale.z), P.screen_offset.z);
    let lo = 0xc9742400u; // -1.0e6
    let hi = 0x49742400u; // 1.0e6
    if (!sf_gt(sx, lo)) {
        sx = lo;
    }
    if (sf_gt(sx, hi)) {
        sx = hi;
    }
    if (!sf_gt(sy, lo)) {
        sy = lo;
    }
    if (sf_gt(sy, hi)) {
        sy = hi;
    }
    let sixteen = 0x41800000u;
    let vx = sf_to_i32(sf_mul(sx, sixteen)) - u32(P.origin.x);
    let vy = sf_to_i32(sf_mul(sy, sixteen)) - u32(P.origin.y);
    let vz = sf_depth(sz);
    let s = sf_add(p.w, P.uv.x);
    let t = sf_add(tex_t[i], P.uv.y);
    let u = sf_add(sf_mul(s, P.uv.z), P.uv.w);
    let v = sf_add(sf_mul(t, P.uv2.x), P.uv2.y);
    var fog = sf_add(P.fog.z, sf_mul(P.fog.w, q));
    if (sf_lt(fog, P.fog.x)) {
        fog = P.fog.x;
    }
    if (sf_gt(fog, P.fog.y)) {
        fog = P.fog.y;
    }
    let fog_byte = sf_clamp_byte(fog);

    let packed = colors[i];
    var c: array<u32, 4>;
    for (var k = 0u; k < 4u; k = k + 1u) {
        c[k] = sf_from_i32((packed >> (k * 8u)) & 0xffu);
    }
    var rgba = 0u;
    if (P.light == 0u) {
        for (var k = 0u; k < 3u; k = k + 1u) {
            rgba = rgba | (sf_color_byte(sf_add(sf_mul(c[k], P.multiply[k]), 0u), 0x437f0000u) << (k * 8u));
        }
        rgba = rgba | (sf_color_byte(sf_mul(c[3], P.multiply.w), 0x437f0000u) << 24u);
    } else {
        let n0 = normals[i * 3u];
        let n1 = normals[i * 3u + 1u];
        let n2 = normals[i * 3u + 2u];
        var weight: array<u32, 3>;
        for (var k = 0u; k < 3u; k = k + 1u) {
            let L = P.direction[k];
            weight[k] = sf_positive_or_zero(i_dot(n0, n1, n2, L.x, L.y, L.z));
        }
        for (var k = 0u; k < 3u; k = k + 1u) {
            let sum = sf_add(sf_add(sf_mul(weight[0], P.color[0][k]), sf_mul(weight[1], P.color[1][k])), sf_mul(weight[2], P.color[2][k]));
            let diffuse = sf_add(sf_mul(sum, P.material[k]), P.ambient[k]);
            rgba = rgba | (sf_color_byte(sf_add(0u, sf_mul(diffuse, c[k])), 0x437f0000u) << (k * 8u));
        }
        rgba = rgba | (sf_color_byte(sf_mul(P.material.w, c[3]), 0x43000000u) << 24u);
    }
    out_words[o] = sf_div(sf_from_i32(vx), sixteen);
    out_words[o + 1u] = sf_div(sf_from_i32(vy), sixteen);
    out_words[o + 2u] = sf_from_i32(vz & 0xffffffu);
    out_words[o + 3u] = q;
    out_words[o + 4u] = u;
    out_words[o + 5u] = v;
    out_words[o + 6u] = rgba;
    out_words[o + 7u] = fog_table[fog_byte];
}
)wgsl";

/* The pass with the card's own float operations, in the same order. */
const char kNativePass[] = R"wgsl(
fn f(b: u32) -> f32 {
    return bitcast<f32>(b);
}

fn n_row(j: u32, p: vec4<f32>) -> f32 {
    return ((f(m_at(j)) * p.x + f(m_at(4u + j)) * p.y) + f(m_at(8u + j)) * p.z) + f(m_at(12u + j));
}

fn n_color_byte(value: f32, limit: f32) -> u32 {
    var v = value;
    if (!(v < limit)) {
        v = limit;
    }
    if (v < -2147483520.0) {
        v = -2147483520.0;
    }
    return u32(i32(v)) & 0xffu;
}

fn n_clamp_byte(value: f32) -> u32 {
    if (!(value > 0.0)) {
        return 0u;
    }
    if (value >= 255.0) {
        return 255u;
    }
    return u32(i32(value)) & 0xffu;
}

@compute @workgroup_size(64)
fn plain(@builtin(global_invocation_id) gid: vec3<u32>) {
    let i = gid.x;
    if (i >= P.count) {
        return;
    }
    let p = bitcast<vec4<f32>>(positions[i]);
    let x = n_row(0u, p);
    let y = n_row(1u, p);
    let z = n_row(2u, p);
    let w = n_row(3u, p);
    let limit = abs(w);
    let inside = abs(x) <= limit && abs(y) <= limit && abs(z) <= limit && limit > 0.0;
    let o = i * 8u;
    if (!inside) {
        clip_flags[i] = 1u;
        for (var k = 0u; k < 8u; k = k + 1u) {
            out_words[o + k] = 0u;
        }
        return;
    }
    clip_flags[i] = 0u;
    let q = 1.0 / w;
    var sx = x * q * f(P.screen_scale.x) + f(P.screen_offset.x);
    var sy = y * q * f(P.screen_scale.y) + f(P.screen_offset.y);
    let sz = z * q * f(P.screen_scale.z) + f(P.screen_offset.z);
    if (!(sx > -1.0e6)) {
        sx = -1.0e6;
    }
    if (sx > 1.0e6) {
        sx = 1.0e6;
    }
    if (!(sy > -1.0e6)) {
        sy = -1.0e6;
    }
    if (sy > 1.0e6) {
        sy = 1.0e6;
    }
    let vx = i32(sx * 16.0) - P.origin.x;
    let vy = i32(sy * 16.0) - P.origin.y;
    var vz = 0u;
    if (sz > 0.0) {
        vz = select(u32(sz), 0xffffffu, sz >= 16777215.0);
    }
    let s = p.w + f(P.uv.x);
    let t = f(tex_t[i]) + f(P.uv.y);
    let u = s * f(P.uv.z) + f(P.uv.w);
    let v = t * f(P.uv2.x) + f(P.uv2.y);
    var fog = f(P.fog.z) + f(P.fog.w) * q;
    if (fog < f(P.fog.x)) {
        fog = f(P.fog.x);
    }
    if (fog > f(P.fog.y)) {
        fog = f(P.fog.y);
    }
    let fog_byte = n_clamp_byte(fog);

    let packed = colors[i];
    var c: array<f32, 4>;
    for (var k = 0u; k < 4u; k = k + 1u) {
        c[k] = f32(i32((packed >> (k * 8u)) & 0xffu));
    }
    var rgba = 0u;
    if (P.light == 0u) {
        for (var k = 0u; k < 3u; k = k + 1u) {
            rgba = rgba | (n_color_byte(c[k] * f(P.multiply[k]) + 0.0, 255.0) << (k * 8u));
        }
        rgba = rgba | (n_color_byte(c[3] * f(P.multiply.w), 255.0) << 24u);
    } else {
        let n = vec3<f32>(f(normals[i * 3u]), f(normals[i * 3u + 1u]), f(normals[i * 3u + 2u]));
        var weight: array<f32, 3>;
        for (var k = 0u; k < 3u; k = k + 1u) {
            let L = bitcast<vec4<f32>>(P.direction[k]);
            let d = (n.x * L.x + n.y * L.y) + n.z * L.z;
            weight[k] = select(0.0, d, d > 0.0);
        }
        for (var k = 0u; k < 3u; k = k + 1u) {
            let sum = (weight[0] * f(P.color[0][k]) + weight[1] * f(P.color[1][k])) + weight[2] * f(P.color[2][k]);
            let diffuse = sum * f(P.material[k]) + f(P.ambient[k]);
            rgba = rgba | (n_color_byte(0.0 + diffuse * c[k], 255.0) << (k * 8u));
        }
        rgba = rgba | (n_color_byte(f(P.material.w) * c[3], 128.0) << 24u);
    }
    out_words[o] = bitcast<u32>(f32(vx) / 16.0);
    out_words[o + 1u] = bitcast<u32>(f32(vy) / 16.0);
    out_words[o + 2u] = bitcast<u32>(f32(i32(vz & 0xffffffu)));
    out_words[o + 3u] = bitcast<u32>(q);
    out_words[o + 4u] = bitcast<u32>(u);
    out_words[o + 5u] = bitcast<u32>(v);
    out_words[o + 6u] = rgba;
    out_words[o + 7u] = fog_table[fog_byte];
}
)wgsl";

struct Stats {
    double median, p10, p90, min, max;
    int runs;
};

Stats stats_of(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    Stats s = {};
    s.runs = static_cast<int>(v.size());
    if (v.empty())
        return s;
    auto at = [&](double q) { return v[static_cast<size_t>(q * static_cast<double>(v.size() - 1) + 0.5)]; };
    s.median = at(0.5);
    s.p10 = at(0.1);
    s.p90 = at(0.9);
    s.min = v.front();
    s.max = v.back();
    return s;
}

std::string load_now() {
    std::ifstream f("/proc/loadavg");
    std::string a, b, c;
    f >> a >> b >> c;
    return a + " " + b + " " + c;
}

void print_stats(const char *what, uint32_t count, const char *variant, const Stats &s, const char *unit_note) {
    std::printf("%-30s %7u %-12s median %8.4f ms  p10 %8.4f  p90 %8.4f  min %8.4f  max %8.4f  (%d runs%s)  load %s\n",
                what, count, variant, s.median, s.p10, s.p90, s.min, s.max, s.runs, unit_note, load_now().c_str());
    std::fflush(stdout);
}

struct Pass {
    ZrGpuCompute *kernel = nullptr;
};

} // namespace

int main(int argc, char **argv) {
    zlog_add_console_sink();
    zrt_float_mode_enter();
    std::string backend = "default";
    int repeat = 200, cpu_repeat = 40;
    std::vector<uint32_t> counts = {50000, 100000, 250000};
    for (int i = 1; i + 1 < argc; i += 2) {
        std::string key = argv[i], value = argv[i + 1];
        if (key == "--backend")
            backend = value;
        else if (key == "--repeat")
            repeat = std::max(1, std::atoi(value.c_str()));
        else if (key == "--cpu-repeat")
            cpu_repeat = std::max(1, std::atoi(value.c_str()));
        else if (key == "--counts") {
            counts.clear();
            size_t at = 0;
            while (at < value.size()) {
                counts.push_back(static_cast<uint32_t>(std::strtoul(value.c_str() + at, nullptr, 10)));
                size_t comma = value.find(',', at);
                at = comma == std::string::npos ? value.size() : comma + 1;
            }
        } else {
            std::fprintf(stderr, "usage: zvbench [--backend default|vulkan|gl] [--repeat N] [--cpu-repeat N] "
                                 "[--counts LIST]\n");
            return 2;
        }
    }

    ZrGpuDevice *d = zr_gpu_create(nullptr, 0, 0,
                                   backend == "gl"       ? ZR_GPU_BACKEND_GL
                                   : backend == "vulkan" ? ZR_GPU_BACKEND_VULKAN
                                                         : ZR_GPU_BACKEND_DEFAULT);
    if (!d) {
        std::fprintf(stderr, "no graphics device\n");
        return 1;
    }
    ZrGpuComputeCaps caps;
    zr_gpu_compute_caps(d, &caps);
    ZrGpuInfo info;
    zr_gpu_get_info(d, &info);
    std::printf("adapter %s (%s), compute %s, timestamps %s\n", info.adapter, info.backend, caps.compute ? "yes" : "no",
                caps.timestamps ? "yes" : "no");
    if (!caps.compute) {
        zr_gpu_destroy(d);
        return 1;
    }
    const std::string integer_source = std::string(zr_gpu_shader_soft_float) + kBindings + kIntegerPass;
    const std::string native_source = std::string(kBindings) + kNativePass;
    Pass passes[2];
    auto compile_start = std::chrono::steady_clock::now();
    passes[0].kernel = zr_gpu_compute_create(d, integer_source.c_str(), "plain");
    double compile_integer =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - compile_start).count();
    compile_start = std::chrono::steady_clock::now();
    passes[1].kernel = zr_gpu_compute_create(d, native_source.c_str(), "plain");
    double compile_native =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - compile_start).count();
    if (!passes[0].kernel || !passes[1].kernel) {
        std::fprintf(stderr, "a pass could not be created\n");
        zr_gpu_destroy(d);
        return 1;
    }
    std::printf("pipeline creation: integer %.1f ms, native %.1f ms\n", compile_integer, compile_native);

    /* The fog table: convert's fog / 255 in the float mode, by the byte. */
    float fog_table[256];
    uint32_t fog_words[256];
    for (int k = 0; k < 256; k++) {
        fog_table[k] = static_cast<float>(k) / 255.0f;
        fog_words[k] = bits(fog_table[k]);
    }

    int failures = 0;
    const uint32_t largest = *std::max_element(counts.begin(), counts.end());
    const Vertices all = make_vertices(largest);

    /* Operations per vertex, counted on the processor path. */
    for (int light = 0; light < 2; light++) {
        Params P = make_params(largest, light != 0);
        std::vector<uint32_t> out(largest * static_cast<size_t>(kWords)), clip(largest);
        g_counts = {};
        Counts in_view = {};
        uint64_t inside = 0;
        for (uint32_t i = 0; i < largest; i++) {
            const Counts before = g_counts;
            plain_vertex<Counting>(P, all, fog_table, i, out.data(), clip.data());
            if (clip[i] == 0) {
                inside++;
                in_view.add += g_counts.add - before.add;
                in_view.mul += g_counts.mul - before.mul;
                in_view.div += g_counts.div - before.div;
                in_view.cmp += g_counts.cmp - before.cmp;
                in_view.abs += g_counts.abs - before.abs;
                in_view.to_int += g_counts.to_int - before.to_int;
                in_view.from_int += g_counts.from_int - before.from_int;
            }
        }
        for (int which = 0; which < 2; which++) {
            const Counts c = which == 0 ? g_counts : in_view;
            const double n = static_cast<double>(which == 0 ? largest : inside);
            auto per = [&](uint64_t v) { return static_cast<double>(v) / n; };
            std::printf("operations per %s, %s (%.1f %% of the vertices inside): add %.2f, mul %.2f, div %.2f, "
                        "compare %.2f, abs %.2f, to-integer %.2f, from-integer %.2f\n",
                        which == 0 ? "vertex" : "vertex inside the view", light ? "light" : "vertex color",
                        100.0 * static_cast<double>(inside) / largest, per(c.add), per(c.mul), per(c.div),
                        per(c.cmp), per(c.abs), per(c.to_int), per(c.from_int));
        }
    }

    for (uint32_t count : counts) {
        Vertices v;
        v.positions.assign(all.positions.begin(), all.positions.begin() + count * 4ll);
        v.tex_t.assign(all.tex_t.begin(), all.tex_t.begin() + count);
        v.normals.assign(all.normals.begin(), all.normals.begin() + count * 3ll);
        v.colors.assign(all.colors.begin(), all.colors.begin() + count);

        ZrGpuBuffer *params = zr_gpu_buffer_create(d, sizeof(Params));
        ZrGpuBuffer *table = zr_gpu_buffer_create(d, sizeof(fog_words));
        ZrGpuBuffer *positions = zr_gpu_buffer_create(d, count * 16ull);
        ZrGpuBuffer *tex_t = zr_gpu_buffer_create(d, count * 4ull);
        ZrGpuBuffer *normals = zr_gpu_buffer_create(d, count * 12ull);
        ZrGpuBuffer *colors = zr_gpu_buffer_create(d, count * 4ull);
        ZrGpuBuffer *out_words = zr_gpu_buffer_create(d, count * 4ull * kWords);
        ZrGpuBuffer *clip_flags = zr_gpu_buffer_create(d, count * 4ull);
        zr_gpu_buffer_write(d, table, 0, fog_words, sizeof(fog_words));
        zr_gpu_buffer_write(d, positions, 0, v.positions.data(), count * 16ull);
        zr_gpu_buffer_write(d, tex_t, 0, v.tex_t.data(), count * 4ull);
        zr_gpu_buffer_write(d, normals, 0, v.normals.data(), count * 12ull);
        zr_gpu_buffer_write(d, colors, 0, v.colors.data(), count * 4ull);
        ZrGpuBuffer *bindings[8] = {params, table, positions, tex_t, normals, colors, out_words, clip_flags};
        const uint32_t groups = (count + 63) / 64;

        for (int light = 0; light < 2; light++) {
            const char *variant = light ? "light" : "vertex-color";
            const Params P = make_params(count, light != 0);
            zr_gpu_buffer_write(d, params, 0, &P, sizeof(P));

            /* The processor: the reference words and its time. */
            std::vector<uint32_t> ref(count * static_cast<size_t>(kWords)), ref_clip(count);
            std::vector<double> cpu_ms;
            for (int r = 0; r < cpu_repeat + 3; r++) {
                auto start = std::chrono::steady_clock::now();
                for (uint32_t i = 0; i < count; i++)
                    plain_vertex<Real>(P, v, fog_table, i, ref.data(), ref_clip.data());
                double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
                if (r >= 3)
                    cpu_ms.push_back(ms);
            }
            print_stats("processor reference", count, variant, stats_of(cpu_ms), ", one thread");

            for (int pass = 0; pass < 2; pass++) {
                const char *name = pass == 0 ? "card integer library" : "card native float";
                std::vector<double> device_ms, wall_ms;
                for (int r = 0; r < repeat + 10; r++) {
                    uint64_t ns = 0;
                    auto start = std::chrono::steady_clock::now();
                    if (zr_gpu_compute_run(d, passes[pass].kernel, bindings, 8, groups, 1, 1, &ns) != Z_OK) {
                        std::fprintf(stderr, "%s: the run failed\n", name);
                        failures++;
                        break;
                    }
                    double wall =
                        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
                    if (r >= 10) {
                        device_ms.push_back(static_cast<double>(ns) * 1e-6);
                        wall_ms.push_back(wall);
                    }
                }
                print_stats(name, count, variant, stats_of(device_ms), ", device time");
                print_stats(name, count, variant, stats_of(wall_ms), ", submit and wait");

                std::vector<uint32_t> got(count * static_cast<size_t>(kWords)), got_clip(count);
                zr_gpu_buffer_read(d, out_words, 0, got.size() * 4ull, got.data());
                zr_gpu_buffer_read(d, clip_flags, 0, got_clip.size() * 4ull, got_clip.data());
                uint64_t vertices_differ = 0, clip_differ = 0, field_differ[kWords] = {};
                int64_t largest_x = 0, largest_z = 0;
                for (uint32_t i = 0; i < count; i++) {
                    bool any = got_clip[i] != ref_clip[i];
                    clip_differ += got_clip[i] != ref_clip[i];
                    for (int k = 0; k < kWords; k++) {
                        uint32_t a = got[i * kWords + k], b = ref[i * kWords + k];
                        if (a != b) {
                            field_differ[k]++;
                            any = true;
                        }
                    }
                    if (got_clip[i] == 0 && ref_clip[i] == 0) {
                        float gx, rx, gz, rz;
                        std::memcpy(&gx, &got[i * kWords + 0], 4);
                        std::memcpy(&rx, &ref[i * kWords + 0], 4);
                        std::memcpy(&gz, &got[i * kWords + 2], 4);
                        std::memcpy(&rz, &ref[i * kWords + 2], 4);
                        largest_x = std::max<int64_t>(largest_x, std::llabs(std::llround((gx - rx) * 16.0)));
                        largest_z = std::max<int64_t>(largest_z, std::llabs(std::llround(gz - rz)));
                    }
                    vertices_differ += any;
                }
                std::printf("  %s %u %s: %llu of %u vertices differ from the processor (clip flag %llu, x %llu, y "
                            "%llu, z %llu, q %llu, u %llu, v %llu, color %llu, fog %llu; largest x step %lld "
                            "sixteenths, largest depth %lld)\n",
                            name, count, variant, static_cast<unsigned long long>(vertices_differ), count,
                            static_cast<unsigned long long>(clip_differ),
                            static_cast<unsigned long long>(field_differ[0]),
                            static_cast<unsigned long long>(field_differ[1]),
                            static_cast<unsigned long long>(field_differ[2]),
                            static_cast<unsigned long long>(field_differ[3]),
                            static_cast<unsigned long long>(field_differ[4]),
                            static_cast<unsigned long long>(field_differ[5]),
                            static_cast<unsigned long long>(field_differ[6]),
                            static_cast<unsigned long long>(field_differ[7]), static_cast<long long>(largest_x),
                            static_cast<long long>(largest_z));
                std::fflush(stdout);
                if (pass == 0 && vertices_differ)
                    failures++;
            }
        }
        for (ZrGpuBuffer *b : bindings)
            zr_gpu_buffer_destroy(d, b);
    }
    std::printf("device errors %llu\n", static_cast<unsigned long long>(zr_gpu_error_count(d)));
    if (zr_gpu_error_count(d))
        failures++;
    for (Pass &p : passes)
        zr_gpu_compute_destroy(d, p.kernel);
    zr_gpu_destroy(d);
    std::printf("%s\n", failures ? "FAILED" : "done");
    return failures ? 1 : 0;
}
