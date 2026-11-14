/* World effects: the projection of effect primitives that a game places in the world, in the
 * arithmetic of the original's vector unit, and their draws (zohar/zr_effects.h). */
#include "zohar/zr_effects.h"

#include "zohar/zlog.h"
#include "zohar/zrt.h"

#include <cfloat>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

/* Every multiply and every add below is rounded on its own (this file is compiled without fused
 * multiply-add), and the sums run left to right as the vector unit's code accumulated them. */

struct V4 {
    float x, y, z, w;
};

uint32_t bits(float value) {
    uint32_t b;
    std::memcpy(&b, &value, 4);
    return b;
}

float from_bits(uint32_t b) {
    float value;
    std::memcpy(&value, &b, 4);
    return value;
}

/* m applied to v on all four lanes: row 0 times x, row 1 times y, row 2 times z, row 3 times w. */
V4 apply(const float *m, V4 v) {
    V4 r;
    r.x = m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] * v.w;
    r.y = m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] * v.w;
    r.z = m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w;
    r.w = m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w;
    return r;
}

/* m applied to the point (v.x, v.y, v.z, 1): row 3 is added as it is. */
V4 apply_point(const float *m, V4 v) {
    V4 r;
    r.x = m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12];
    r.y = m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13];
    r.z = m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14];
    r.w = m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15];
    return r;
}

/* The projection of a placement: row i is the clip matrix applied to row i of place. */
void projection(const float *clip, const float *place, float out[16]) {
    for (int row = 0; row < 4; row++) {
        const V4 r = apply(clip, V4{place[row * 4], place[row * 4 + 1], place[row * 4 + 2], place[row * 4 + 3]});
        out[row * 4] = r.x;
        out[row * 4 + 1] = r.y;
        out[row * 4 + 2] = r.z;
        out[row * 4 + 3] = r.w;
    }
}

/* 1 / w, with the largest finite value of the quotient's sign for w = 0. */
float reciprocal(float w) {
    if (w == 0.0f)
        return ((bits(1.0f) ^ bits(w)) & 0x80000000u) ? -FLT_MAX : FLT_MAX;
    return 1.0f / w;
}

/* The value times 2 to the power of fraction_bits, truncated toward zero to 32 bits, saturated at
 * the ends of the range and at the end of its sign when it is not a number. */
int32_t to_fixed(float value, int fraction_bits) {
    const float scaled = value * static_cast<float>(1 << fraction_bits);
    if (scaled >= 2147483648.0f)
        return INT32_MAX;
    if (scaled <= -2147483648.0f)
        return INT32_MIN;
    if (scaled != scaled)
        return (bits(value) & 0x80000000u) ? INT32_MIN : INT32_MAX;
    return static_cast<int32_t>(scaled);
}

/* Whether x, y or z of p exceeds the magnitude of limit. A lane that is not a number does not. */
bool beyond(V4 p, float limit) {
    const float magnitude = from_bits(bits(limit) & 0x7FFFFFFFu);
    const float negative = -magnitude;
    const float lanes[3] = {p.x, p.y, p.z};
    bool out = false;
    for (float lane : lanes)
        out = out || lane > magnitude || lane < negative;
    return out;
}

/* The screen position of a point divided by its w: offset plus the point times the scale, as
 * sixteenths of a pixel for x and y and whole units for z. */
void screen(const ZrViewParams &view, float x, float y, float z, int32_t out[3]) {
    out[0] = to_fixed(view.screen_offset[0] + x * view.screen_scale[0], 4);
    out[1] = to_fixed(view.screen_offset[1] + y * view.screen_scale[1], 4);
    out[2] = to_fixed(view.screen_offset[2] + z * view.screen_scale[2], 0);
}

/* A vertex from its screen position: the drawing space's 16 bits of x and y less the drawing
 * origin, the depth clamped or cut to 24 bits. */
Zr2dVertex vertex(const ZrViewParams &view, const int32_t s[3], bool clamp_depth, const ZrEffectVertex &in, float q) {
    const int32_t origin_x = static_cast<int32_t>(view.draw_origin[0] * 16.0f);
    const int32_t origin_y = static_cast<int32_t>(view.draw_origin[1] * 16.0f);
    Zr2dVertex v = {};
    v.x = static_cast<int32_t>(static_cast<uint32_t>(s[0]) & 0xFFFFu) - origin_x;
    v.y = static_cast<int32_t>(static_cast<uint32_t>(s[1]) & 0xFFFFu) - origin_y;
    if (clamp_depth)
        v.z = s[2] < 0 ? 0u : (s[2] > 0xFFFFFF ? 0xFFFFFFu : static_cast<uint32_t>(s[2]));
    else
        v.z = static_cast<uint32_t>(s[2]) & 0xFFFFFFu;
    v.rgba = in.rgba;
    v.s = in.s;
    v.t = in.t;
    v.q = q;
    v.fog = 255;
    return v;
}

V4 position(const ZrEffectVertex &v) {
    return V4{v.position[0], v.position[1], v.position[2], v.position[3]};
}

/* The draw of projected vertices after their state, as the 2D draw of that shape. Nothing to
 * draw leaves the frame's state as it was. */
enum class Shape { Triangles, Strip, Lines };

void draw(ZrFrame *f, const ZrState *state, Shape shape, const Zr2dVertex *v, int count) {
    if (count <= 0)
        return;
    if (state)
        zr_2d_set_state(f, state);
    switch (shape) {
    case Shape::Triangles: zr_2d_triangles(f, v, count); break;
    case Shape::Strip: zr_2d_strip(f, v, count); break;
    case Shape::Lines: zr_2d_lines(f, v, count); break;
    }
}

} // namespace

int zr_effect_project_quad(const ZrViewParams *view, const float place[16], const ZrEffectVertex corners[4],
                           uint32_t flags, Zr2dVertex out[4]) {
    float m[16];
    projection(view->clip_matrix, place, m);
    V4 p[4];
    bool outside = false;
    for (int i = 0; i < 4; i++) {
        p[i] = apply_point(m, position(corners[i]));
        outside = beyond(p[i], p[i].w) || outside;
    }
    const bool facing = (flags & ZR_EFFECT_FACING) != 0;
    const float first = reciprocal(p[0].w);
    for (int i = 0; i < 4; i++) {
        const float q = facing ? first : reciprocal(p[i].w);
        int32_t s[3];
        screen(*view, p[i].x * q, p[i].y * q, p[i].z * q, s);
        out[i] = vertex(*view, s, true, corners[i], facing ? 1.0f : q);
    }
    return outside ? 0 : 1;
}

int zr_effect_project_strip(const ZrViewParams *view, const ZrEffectVertex *points, int count, Zr2dVertex *out,
                            uint8_t *outside) {
    int out_count = 0;
    for (int i = 0; i < count; i++) {
        const V4 p = apply(view->clip_matrix, position(points[i]));
        const float r = reciprocal(p.w);
        const float x = p.x * r, y = p.y * r, z = p.z * r;
        const bool out_of_view = x > 1.0f || x < -1.0f || y > 1.0f || y < -1.0f || z > 1.0f || z < -1.0f;
        int32_t s[3];
        screen(*view, x, y, z, s);
        out[i] = vertex(*view, s, false, points[i], 1.0f);
        if (outside)
            outside[i] = out_of_view ? 1 : 0;
        out_count += out_of_view ? 1 : 0;
    }
    return out_count;
}

int zr_effect_quad(ZrFrame *f, const ZrViewParams *view, const float place[16], const ZrEffectVertex corners[4],
                   uint32_t flags, const ZrState *state) {
    /* The results are the game's own only in its float mode: round toward zero, denormals
     * flushed. */
    ZDBG_ASSERT(zrt_float_mode_active());
    Zr2dVertex v[4];
    if (!zr_effect_project_quad(view, place, corners, flags, v))
        return 0;
    draw(f, state, Shape::Strip, v, 4);
    return 1;
}

int zr_effect_strip(ZrFrame *f, const ZrViewParams *view, const ZrEffectVertex *points, int count, uint32_t flags,
                    const ZrState *state) {
    ZDBG_ASSERT(zrt_float_mode_active());
    if (count <= 0)
        return 0;
    std::vector<Zr2dVertex> v(static_cast<size_t>(count));
    std::vector<uint8_t> outside(static_cast<size_t>(count));
    const int out_count = zr_effect_project_strip(view, points, count, v.data(), outside.data());
    if (out_count > 0 && (flags & ZR_EFFECT_DROP_ANY))
        return out_count;
    const bool lines = (flags & ZR_EFFECT_LINES) != 0;
    if (!lines && out_count == 0) {
        draw(f, state, Shape::Strip, v.data(), count);
        return 0;
    }
    /* What remains: the segments, or the triangles of three consecutive points, whose points are
     * all inside. */
    const int size = lines ? 2 : 3;
    std::vector<Zr2dVertex> kept;
    for (int last = size - 1; last < count; last++) {
        bool inside = true;
        for (int k = last - size + 1; k <= last; k++)
            inside = inside && !outside[static_cast<size_t>(k)];
        if (!inside)
            continue;
        for (int k = last - size + 1; k <= last; k++)
            kept.push_back(v[static_cast<size_t>(k)]);
    }
    draw(f, state, lines ? Shape::Lines : Shape::Triangles, kept.data(), static_cast<int>(kept.size()));
    return out_count;
}
