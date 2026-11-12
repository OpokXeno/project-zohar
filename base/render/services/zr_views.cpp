/* The debug views of the picture and the debug geometry tested against its depth (zohar/zr_views.h).
 *
 * A kept frame is the list of what its execution gave to the device. A view draws that list again
 * into targets of its own, changing what each draw writes but not which pixels it covers (except
 * the wireframe, which draws the edges). */
#include "zr_views_internal.h"

#include <algorithm>
#include <atomic>
#include <climits>
#include <cmath>
#include <cstring>
#include <mutex>

namespace {

uint32_t pack(int r, int g, int b) {
    return static_cast<uint32_t>(r) | static_cast<uint32_t>(g) << 8 | static_cast<uint32_t>(b) << 16 | 0xFF000000u;
}

/* The tints of ZR_VIEW_STATES, by ZR_VIEW_CLASS_. */
const uint32_t kClassColors[ZR_VIEW_CLASSES] = {
    pack(150, 150, 150), /* opaque */
    pack(230, 210, 40),  /* no depth write */
    pack(40, 200, 60),   /* alpha test */
    pack(50, 110, 240),  /* blend */
    pack(240, 60, 40),   /* add */
    pack(150, 60, 210),  /* subtract */
    pack(240, 60, 220),  /* other */
};

/* The wireframe's colors: the 2D interface, effects, and scene draws by family. */
const uint32_t kWire2d = pack(255, 230, 120);
const uint32_t kWireEffect = pack(80, 230, 255);
const uint32_t kWireFamily[ZR_FAMILY_COUNT] = {
    pack(200, 200, 200), pack(255, 140, 60),  pack(120, 255, 120), pack(255, 80, 200),
    pack(255, 200, 80),  pack(80, 200, 255),  pack(200, 120, 255), pack(160, 160, 160),
};
const uint32_t kMark = pack(255, 0, 255);

int class_of(const ZrGpuPipelineDesc &desc, const ZrGpuDrawParams &params) {
    if (!desc.blend_enable) {
        if (params.alpha_test != ZR_ATEST_ALWAYS)
            return ZR_VIEW_CLASS_ALPHA_TEST;
        return desc.depth_write ? ZR_VIEW_CLASS_OPAQUE : ZR_VIEW_CLASS_NO_DEPTH_WRITE;
    }
    if (desc.blend_d == ZR_SEL_CD) {
        if (desc.blend_a == ZR_SEL_CS && desc.blend_b == ZR_SEL_CD)
            return ZR_VIEW_CLASS_BLEND;
        if (desc.blend_a == ZR_SEL_CS && desc.blend_b == ZR_SEL_ZERO)
            return ZR_VIEW_CLASS_ADD;
        if (desc.blend_a == ZR_SEL_ZERO && desc.blend_b == ZR_SEL_CS)
            return ZR_VIEW_CLASS_SUBTRACT;
    }
    return ZR_VIEW_CLASS_OTHER;
}

void set_color(ZrGpuDrawParams &p, uint32_t rgba) {
    p.fog_r = static_cast<uint8_t>(rgba);
    p.fog_g = static_cast<uint8_t>(rgba >> 8);
    p.fog_b = static_cast<uint8_t>(rgba >> 16);
    p.fog_enable = 0;
}

} // namespace

namespace zr_views {

struct Geometry {
    std::vector<ZrDebugVertex> lines, triangles;
    float view_matrix[16] = {};
    bool depth_test = false;
};

struct State {
    ZrGpuDevice *gpu = nullptr;
    std::atomic<int> level{kNone};
    /* Executed frames still to keep with every view off (zr_views_keep_frames). */
    std::atomic<int> lease{0};

    /* The settings, from any thread. */
    std::mutex settings_mutex;
    ZrViewSettings settings = {};
    std::atomic<uint64_t> settings_generation{1};

    /* The kept frame, replaced by the executing thread under the lock; the panels read it. */
    std::mutex kept_mutex;
    Kept kept, building;
    bool has_kept = false;
    std::atomic<bool> anything_kept{false}; /* a frame or the views of one are kept (drop has work) */
    uint64_t kept_generation = 0;
    std::vector<ZrViewParams> shown_views; /* the scene views of the frame executed last */

    /* The view as drawn last: for which kept frame and settings, and its picture. */
    uint64_t drawn_kept = 0, drawn_settings = 0;
    ZrGpuTexture *shown = nullptr;

    /* The debug geometry. */
    std::mutex geometry_mutex;
    Geometry geometry;
    bool geometry_set = false;
    std::atomic<bool> geometry_depth{false};
    std::vector<ZrGpuVertex> geometry_vertices;

    /* The targets of the views, made on first use. */
    ZrGpuTexture *start = nullptr, *work = nullptr, *out = nullptr, *depth = nullptr, *compose = nullptr;
    ZrGpuTexture *captures[ZR_CAPTURE_SLOTS] = {};
    std::vector<uint32_t> scratch, lines;
    std::vector<uint8_t> readback;
    float depth_near = 0, depth_far = 0; /* of the depth view drawn last, under the kept lock */
    bool unavailable = false; /* the device could not draw the last view (its pass is missing) */

    void update_level() {
        bool on;
        {
            std::lock_guard<std::mutex> lock(settings_mutex);
            on = zr_views_settings_on(&settings);
        }
        bool geometry_on;
        {
            std::lock_guard<std::mutex> lock(geometry_mutex);
            geometry_on = geometry_set;
        }
        level.store(on || lease.load() > 0 ? kFrame : geometry_on ? kViews : kNone);
    }
};

State *create(ZrGpuDevice *gpu) {
    State *s = new State();
    s->gpu = gpu;
    zr_views_default(&s->settings);
    return s;
}

void destroy(State *s) {
    if (!s)
        return;
    for (ZrGpuTexture *t : {s->start, s->work, s->out, s->depth, s->compose})
        zr_gpu_texture_destroy(s->gpu, t);
    for (ZrGpuTexture *t : s->captures)
        zr_gpu_texture_destroy(s->gpu, t);
    delete s;
}

Level level(const State *s) {
    return s ? static_cast<Level>(s->level.load(std::memory_order_relaxed)) : kNone;
}

namespace {

ZrGpuTexture *color_target(ZrGpuDevice *d, ZrGpuTexture *&t) {
    if (!t)
        t = zr_gpu_texture_create(d, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, ZR_GPU_FORMAT_RGBA8,
                                  ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE |
                                      ZR_GPU_USAGE_COPY_DEST);
    return t;
}

bool targets_ready(State &s) {
    color_target(s.gpu, s.work);
    color_target(s.gpu, s.out);
    if (!s.depth)
        s.depth = zr_gpu_texture_create(s.gpu, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, ZR_GPU_FORMAT_DEPTH24_STENCIL8,
                                        ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED);
    return s.work && s.out && s.depth;
}

} // namespace

Kept *begin_keep(State *s) {
    Kept &k = s->building;
    k.records.clear();
    k.vertices.clear();
    k.indices.clear();
    k.items.clear();
    k.views.clear();
    k.card_vertices = k.card_indices = nullptr;
    k.start_black = false;
    return &k;
}

void keep_start_picture(State *s, ZrGpuTexture *target) {
    if (color_target(s->gpu, s->start))
        zr_gpu_copy(s->gpu, target, s->start);
}

void end_keep(State *s, uint64_t frame) {
    std::lock_guard<std::mutex> lock(s->kept_mutex);
    s->building.frame = frame;
    std::swap(s->kept, s->building);
    s->shown_views = s->kept.views;
    s->has_kept = true;
    s->anything_kept.store(true);
    s->kept_generation++;
}

void frame_executed(State *s) {
    if (s && s->lease.load(std::memory_order_relaxed) > 0 && s->lease.fetch_sub(1) == 1)
        s->update_level();
}

void keep_views(State *s, const std::vector<ZrViewParams> &views, uint64_t) {
    std::lock_guard<std::mutex> lock(s->kept_mutex);
    s->shown_views = views;
    s->anything_kept.store(true);
    if (s->has_kept) {
        s->has_kept = false;
        s->kept_generation++;
    }
}

void drop(State *s) {
    /* The normal case, every frame: nothing was kept. */
    if (!s || !s->anything_kept.load(std::memory_order_relaxed))
        return;
    std::lock_guard<std::mutex> lock(s->kept_mutex);
    s->anything_kept.store(false);
    if (s->has_kept || !s->shown_views.empty()) {
        s->has_kept = false;
        s->kept = Kept{};
        s->shown_views.clear();
        s->kept_generation++;
    }
}

namespace {

/* Whether a view leaves a draw out. */
bool hidden(const Record &r, const ZrViewSettings &st) {
    switch (r.kind) {
    case ZR_DRAW_KIND_2D:
        if (st.hide & ZR_VIEW_HIDE_2D)
            return true;
        break;
    case ZR_DRAW_KIND_EFFECT:
        if (st.hide & ZR_VIEW_HIDE_EFFECTS)
            return true;
        break;
    default:
        if (st.hide & ZR_VIEW_HIDE_SCENE)
            return true;
        if (r.family >= 0 && r.family < 24 && (st.hide & (1u << (ZR_VIEW_HIDE_FAMILY_SHIFT + r.family))))
            return true;
        break;
    }
    return false;
}

uint32_t wire_color(const Record &r) {
    if (r.kind == ZR_DRAW_KIND_2D)
        return kWire2d;
    if (r.kind == ZR_DRAW_KIND_EFFECT)
        return kWireEffect;
    return r.family >= 0 && r.family < ZR_FAMILY_COUNT ? kWireFamily[r.family] : kWire2d;
}

/* The draw state of the edges of a draw in one color, over whatever is there. */
void as_lines(ZrGpuPipelineDesc &desc, ZrGpuDrawParams &p, uint32_t color) {
    desc.view = ZR_GPU_VIEW_FLAT;
    desc.blend_enable = 0;
    desc.depth_test = ZR_DEPTH_ALWAYS;
    desc.depth_write = 0;
    desc.mask_test = ZR_MASK_TEST_OFF;
    desc.mask_write = ZR_MASK_WRITE_KEEP;
    desc.color_mask = ZR_COLOR_MASK_RGB;
    p.alpha_test = ZR_ATEST_ALWAYS;
    p.alpha_test_invert = 0;
    p.premultiply = ZR_PREMULTIPLY_NONE;
    set_color(p, color);
}

struct Replay {
    State &s;
    ZrGpuDevice *d;
    const Kept &k;
    const ZrViewSettings &st;
    uint32_t base = 0, index_base = 0;
    bool captured[ZR_CAPTURE_SLOTS] = {};
    bool has_scene = false; /* the kept frame has scene draws */

    ZrGpuTexture *texture_of(const Record &r) const {
        if (r.texture_kind == ZR_TEXTURE_CAPTURE && r.capture_slot >= 0 && r.capture_slot < ZR_CAPTURE_SLOTS &&
            captured[r.capture_slot])
            return s.captures[r.capture_slot];
        return r.texture;
    }

    /* Issues one draw of a record with a state of the view's. lines: the record's triangles are
     * drawn as their edges. */
    void issue(const Record &r, ZrGpuPipelineDesc desc, ZrGpuDrawParams p, ZrGpuTexture *texture, bool lines) {
        if (lines && desc.topology == ZR_TOPOLOGY_TRIANGLES) {
            if (zr_gpu_polygon_lines(d)) {
                desc.polygon_lines = 1;
            } else if (r.card) {
                return; /* the card's indices are not known here (ZrViewStatus.card_lines_missing) */
            } else {
                /* The edges as a list of lines, from the kept vertices or indices. */
                s.scratch.resize(r.count);
                const uint32_t *corners = nullptr;
                if (r.indexed) {
                    if (static_cast<size_t>(r.first) + r.count > k.indices.size())
                        return;
                    corners = k.indices.data() + r.first;
                } else {
                    for (uint32_t i = 0; i < r.count; i++)
                        s.scratch[i] = r.first + i;
                    corners = s.scratch.data();
                }
                s.lines.resize(static_cast<size_t>(r.count) * 2);
                int n = zr_views_line_indices(corners, static_cast<int>(r.count), s.lines.data());
                if (n <= 0)
                    return;
                uint32_t at = zr_gpu_indices(d, s.lines.data(), static_cast<uint32_t>(n), base);
                desc.topology = ZR_TOPOLOGY_LINES;
                ZrGpuPipeline *lines = zr_gpu_pipeline_get(d, &desc);
                if (zr_gpu_pipeline_valid(lines))
                    zr_gpu_draw_indexed(d, lines, texture, r.sampler, at, static_cast<uint32_t>(n), &p);
                return;
            }
        }
        ZrGpuPipeline *pipeline = zr_gpu_pipeline_get(d, &desc);
        if (!zr_gpu_pipeline_valid(pipeline))
            return;
        if (r.card)
            zr_gpu_draw_indexed_from(d, pipeline, texture, r.sampler, k.card_vertices, k.card_indices, r.first,
                                     r.count, r.base_vertex, &p);
        else if (r.indexed)
            zr_gpu_draw_indexed(d, pipeline, texture, r.sampler, index_base + r.first, r.count, &p);
        else
            zr_gpu_draw(d, pipeline, texture, r.sampler, base + r.first, r.count, &p);
    }

    /* A draw of the frame under the view's mode. */
    void draw(const Record &r) {
        if (r.card && (!k.card_vertices || !k.card_indices))
            return;
        ZrGpuPipelineDesc desc = r.desc;
        ZrGpuDrawParams p = r.params;
        ZrGpuTexture *texture = texture_of(r);
        if (st.hide & ZR_VIEW_HIDE_FOG)
            p.fog_enable = 0;
        switch (st.mode) {
        case ZR_VIEW_WIREFRAME:
            as_lines(desc, p, wire_color(r));
            issue(r, desc, p, texture, true);
            return;
        case ZR_VIEW_DEPTH:
            /* The depth of the 3D scene alone, when the picture has one. */
            if (has_scene && r.kind != ZR_DRAW_KIND_SCENE)
                desc.depth_write = 0;
            break;
        case ZR_VIEW_NO_TEXTURES:
            texture = nullptr;
            p.texture_is_target = 0;
            break;
        case ZR_VIEW_TEXTURES_ONLY: desc.view = ZR_GPU_VIEW_TEXTURE_ONLY; break;
        case ZR_VIEW_STATES:
            desc.view = ZR_GPU_VIEW_TINT;
            set_color(p, kClassColors[class_of(r.desc, r.params)]);
            break;
        case ZR_VIEW_OVERDRAW:
            if (!(desc.color_mask & ZR_COLOR_MASK_RGB))
                return; /* writes no color */
            desc.view = ZR_GPU_VIEW_COUNT;
            desc.blend_enable = 1;
            desc.blend_a = ZR_SEL_CS;
            desc.blend_b = ZR_SEL_ZERO;
            desc.blend_c = ZR_SEL_ONE;
            desc.blend_d = ZR_SEL_CD;
            desc.color_mask = ZR_COLOR_MASK_RGB;
            p.premultiply = ZR_PREMULTIPLY_NONE;
            break;
        default: break;
        }
        issue(r, desc, p, texture, false);
    }

    /* The marked draw of a draw limit: half magenta over the picture, edges in white. */
    void mark(const Record &r) {
        if (r.card && (!k.card_vertices || !k.card_indices))
            return;
        ZrGpuPipelineDesc desc = r.desc;
        ZrGpuDrawParams p = r.params;
        as_lines(desc, p, kMark);
        desc.blend_enable = 1;
        desc.blend_a = ZR_SEL_CS;
        desc.blend_b = ZR_SEL_CD;
        desc.blend_c = ZR_SEL_FIX;
        desc.blend_d = ZR_SEL_CD;
        p.fix = 80;
        issue(r, desc, p, texture_of(r), false);
        ZrGpuPipelineDesc edges = r.desc;
        ZrGpuDrawParams q = r.params;
        as_lines(edges, q, pack(255, 255, 255));
        issue(r, edges, q, texture_of(r), true);
    }
};

/* The best scene view of a frame for the depth: the first with a perspective projection, else the
 * first with a depth scale. */
bool frame_mapping(const std::vector<ZrViewParams> &views, ZrViewDepthMapping *out) {
    bool found = false;
    for (const ZrViewParams &v : views) {
        ZrViewDepthMapping m;
        if (!zr_views_depth_mapping(v.clip_matrix, v.screen_scale[2], v.screen_offset[2], &m))
            continue;
        if (m.linear) {
            *out = m;
            return true;
        }
        if (!found) {
            *out = m;
            found = true;
        }
    }
    return found;
}

void whole_range(ZrViewDepthMapping *m) {
    *m = ZrViewDepthMapping{};
    m->raw_near = 16777215.0f;
    m->raw_far = 0.0f;
}

/* Draws the view of the kept frame. */
void render(State &s, const ZrViewSettings &st) {
    ZrGpuDevice *d = s.gpu;
    const Kept &k = s.kept;
    if (!targets_ready(s)) {
        s.shown = nullptr;
        return;
    }
    Replay replay{s, d, k, st};
    for (const Record &r : k.records)
        replay.has_scene = replay.has_scene || (r.op == Op::Draw && r.kind == ZR_DRAW_KIND_SCENE);
    if (!k.vertices.empty())
        replay.base = zr_gpu_vertices(d, k.vertices.data(), static_cast<uint32_t>(k.vertices.size()));
    if (!k.indices.empty())
        replay.index_base =
            zr_gpu_indices(d, k.indices.data(), static_cast<uint32_t>(k.indices.size()), replay.base);
    const bool lines_only = st.mode == ZR_VIEW_WIREFRAME, counting = st.mode == ZR_VIEW_OVERDRAW;
    ZrGpuClear clear = {};
    clear.clear_depth = clear.clear_mask = true;
    clear.a = 1.0f;
    /* With kinds of drawing left out, the picture starts from black: the frame's starting picture
     * would show the left-out kinds as the frame before drew them. */
    if (lines_only || counting || k.start_black || !s.start || st.hide != 0)
        clear.clear_color = true;
    else
        zr_gpu_copy(d, s.start, s.work);
    zr_gpu_pass_begin(d, s.work, s.depth, &clear);
    const int limit = st.step > 0 ? st.step : INT_MAX;
    int drawn = 0;
    const Record *marked = nullptr;
    bool in_aux = false;
    size_t end = k.records.size();
    for (size_t i = 0; i < k.records.size(); i++) {
        const Record &r = k.records[i];
        switch (r.op) {
        case Op::Draw: {
            if (drawn >= limit) {
                end = i;
                i = k.records.size();
                break;
            }
            drawn++;
            if (drawn == limit)
                marked = &r;
            if (!in_aux && !hidden(r, st))
                replay.draw(r);
            break;
        }
        case Op::Clear: {
            if (in_aux)
                break;
            ZrGpuClear c = {};
            c.clear_color = r.clear_color && !lines_only;
            c.clear_depth = r.clear_depth;
            c.clear_mask = r.clear_color;
            const uint8_t alpha = static_cast<uint8_t>(r.rgba >> 24);
            if (!counting) {
                c.r = static_cast<float>(r.rgba & 0xFF) / 255.0f;
                c.g = static_cast<float>((r.rgba >> 8) & 0xFF) / 255.0f;
                c.b = static_cast<float>((r.rgba >> 16) & 0xFF) / 255.0f;
            }
            c.a = static_cast<float>(std::min<int>(alpha, 128)) / 128.0f;
            c.mask = alpha >= 128 ? 1 : 0;
            zr_gpu_pass_begin(d, s.work, s.depth, &c);
            break;
        }
        case Op::Capture:
            if (in_aux || r.capture_slot < 0 || r.capture_slot >= ZR_CAPTURE_SLOTS)
                break;
            if (color_target(d, s.captures[r.capture_slot])) {
                zr_gpu_copy(d, s.work, s.captures[r.capture_slot]);
                replay.captured[r.capture_slot] = true;
            }
            zr_gpu_pass_begin(d, s.work, s.depth, nullptr);
            break;
        case Op::AuxBegin: in_aux = true; break;
        case Op::AuxEnd: in_aux = false; break;
        }
    }
    if (st.mode == ZR_VIEW_WIREFRAME_OVER) {
        in_aux = false;
        for (size_t i = 0; i < end; i++) {
            const Record &r = k.records[i];
            if (r.op == Op::AuxBegin)
                in_aux = true;
            else if (r.op == Op::AuxEnd)
                in_aux = false;
            if (r.op != Op::Draw || in_aux || hidden(r, st))
                continue;
            ZrGpuPipelineDesc desc = r.desc;
            ZrGpuDrawParams p = r.params;
            as_lines(desc, p, wire_color(r));
            replay.issue(r, desc, p, replay.texture_of(r), true);
        }
    }
    if (marked)
        replay.mark(*marked);
    zr_gpu_pass_end(d);
    s.shown = s.work;
    s.unavailable = false;
    if (st.mode == ZR_VIEW_DEPTH) {
        ZrViewDepthMapping m;
        if (!frame_mapping(k.views, &m))
            whole_range(&m);
        /* The picture's own nearest and farthest depth, from a read back of the depth packed in
         * the color channels. */
        float params[8] = {2.0f};
        if (!zr_gpu_resolve(d, s.out, s.depth, ZR_GPU_RESOLVE_DEPTH, params)) {
            s.unavailable = true;
            return;
        }
        s.readback.resize(static_cast<size_t>(ZR_GAME_WIDTH) * ZR_GAME_HEIGHT * 4);
        uint32_t nearest = 16777215, farthest = 0;
        if (zr_gpu_read(d, s.out, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, s.readback.data()) != Z_OK ||
            !zr_views_depth_extent(s.readback.data(), ZR_GAME_WIDTH * ZR_GAME_HEIGHT, &nearest, &farthest)) {
            nearest = 16777215;
            farthest = 0;
        }
        const bool linear = st.depth_mapping == ZR_VIEW_DEPTH_LINEAR && m.linear;
        params[0] = linear ? 1.0f : 0.0f;
        params[1] = m.k;
        params[2] = m.c;
        zr_views_depth_ramp(&m, st.depth_mapping, st.depth_range, nearest, farthest, &params[4], &params[5]);
        zr_gpu_resolve(d, s.out, s.depth, ZR_GPU_RESOLVE_DEPTH, params);
        s.shown = s.out;
        std::lock_guard<std::mutex> lock(s.kept_mutex);
        s.depth_near = m.linear ? zr_views_depth_distance(&m, static_cast<float>(nearest)) : static_cast<float>(nearest);
        s.depth_far = m.linear ? zr_views_depth_distance(&m, static_cast<float>(farthest)) : static_cast<float>(farthest);
    } else if (counting) {
        float params[8] = {static_cast<float>(std::clamp(st.heat_max, 2, 255))};
        if (zr_gpu_resolve(d, s.out, s.work, ZR_GPU_RESOLVE_HEAT, params))
            s.shown = s.out;
        else
            s.unavailable = true;
    }
}

/* The view's picture, drawn again when needed. Null when no view is on or nothing is kept. */
ZrGpuTexture *current_view(State &s) {
    ZrViewSettings st;
    {
        std::lock_guard<std::mutex> lock(s.settings_mutex);
        st = s.settings;
    }
    if (!zr_views_settings_on(&st) || !s.has_kept)
        return nullptr;
    const uint64_t settings = s.settings_generation.load();
    if (!s.shown || s.drawn_kept != s.kept_generation || s.drawn_settings != settings) {
        render(s, st);
        s.drawn_kept = s.kept_generation;
        s.drawn_settings = settings;
    }
    return s.shown;
}

bool same_matrix(const float a[16], const float b[16]) {
    return std::memcmp(a, b, sizeof(float) * 16) == 0;
}

/* Draws the debug geometry over picture into the compose target. */
ZrGpuTexture *compose(State &s, ZrGpuTexture *picture, ZrGpuTexture *game_depth) {
    std::lock_guard<std::mutex> lock(s.geometry_mutex);
    const Geometry &g = s.geometry;
    if (!s.geometry_set || (g.lines.empty() && g.triangles.empty()) || !game_depth)
        return picture;
    ZrGpuDevice *d = s.gpu;
    if (!color_target(d, s.compose))
        return picture;
    /* The depth scale and offset of the scene view that drew with the same projection. */
    float scale = 0.0f, offset = 0.0f;
    bool matched = false;
    for (const ZrViewParams &v : s.shown_views) {
        if (same_matrix(v.view_matrix, g.view_matrix) || same_matrix(v.clip_matrix, g.view_matrix)) {
            scale = v.screen_scale[2];
            offset = v.screen_offset[2];
            matched = scale != 0.0f;
            if (matched)
                break;
        }
    }
    s.geometry_depth.store(matched);
    const bool tested = g.depth_test && matched;
    /* Shapes lie on the surfaces they mark (the walk floor on the ground): they win against those
     * surfaces by a little depth, a thousandth of the depth range. */
    const float bias = 16777.0f;
    auto convert = [&](const std::vector<ZrDebugVertex> &in) {
        s.geometry_vertices.resize(in.size());
        for (size_t i = 0; i < in.size(); i++) {
            const ZrDebugVertex &v = in[i];
            ZrGpuVertex &o = s.geometry_vertices[i];
            o = ZrGpuVertex{};
            o.x = v.x;
            o.y = v.y;
            const float depth = tested ? v.z * scale + offset + bias : 16777215.0f;
            o.z = std::clamp(std::floor(depth), 1.0f, 16777215.0f);
            o.q = 1.0f;
            o.r = static_cast<uint8_t>(v.rgba);
            o.g = static_cast<uint8_t>(v.rgba >> 8);
            o.b = static_cast<uint8_t>(v.rgba >> 16);
            o.a = static_cast<uint8_t>(((v.rgba >> 24) * 128 + 127) / 255);
            o.fog = 1.0f;
        }
        return zr_gpu_vertices(d, s.geometry_vertices.data(), static_cast<uint32_t>(in.size()));
    };
    zr_gpu_copy(d, picture, s.compose);
    zr_gpu_pass_begin(d, s.compose, game_depth, nullptr);
    ZrGpuPipelineDesc desc = {};
    desc.blend_enable = 1;
    desc.blend_a = ZR_SEL_CS;
    desc.blend_b = ZR_SEL_CD;
    desc.blend_c = ZR_SEL_AS;
    desc.blend_d = ZR_SEL_CD;
    desc.depth_test = tested ? ZR_DEPTH_GEQUAL : ZR_DEPTH_ALWAYS;
    desc.color_mask = ZR_COLOR_MASK_RGB;
    desc.has_depth = 1;
    ZrGpuDrawParams p = {};
    p.alpha_test = ZR_ATEST_ALWAYS;
    p.fix = 128;
    p.tcc = 1;
    if (!g.triangles.empty()) {
        desc.topology = ZR_TOPOLOGY_TRIANGLES;
        uint32_t first = convert(g.triangles);
        zr_gpu_draw(d, zr_gpu_pipeline_get(d, &desc), nullptr, 0, first, static_cast<uint32_t>(g.triangles.size()), &p);
    }
    if (!g.lines.empty()) {
        desc.topology = ZR_TOPOLOGY_LINES;
        uint32_t first = convert(g.lines);
        zr_gpu_draw(d, zr_gpu_pipeline_get(d, &desc), nullptr, 0, first, static_cast<uint32_t>(g.lines.size()), &p);
    }
    zr_gpu_pass_end(d);
    return s.compose;
}

} // namespace

ZrGpuTexture *view_picture(State *s, ZrGpuTexture *game_picture) {
    if (!s || level(s) != kFrame)
        return game_picture;
    ZrGpuTexture *view = current_view(*s);
    return view ? view : game_picture;
}

ZrGpuTexture *picture(State *s, ZrGpuTexture *game_picture, ZrGpuTexture *game_depth) {
    if (!s || level(s) == kNone)
        return game_picture;
    return compose(*s, view_picture(s, game_picture), game_depth);
}

} // namespace zr_views

/* ---- Public calls ---- */

uint32_t zr_view_class_color(int view_class) {
    return view_class >= 0 && view_class < ZR_VIEW_CLASSES ? kClassColors[view_class] : 0;
}

void zr_views_default(ZrViewSettings *out) {
    *out = ZrViewSettings{};
    out->mode = ZR_VIEW_NORMAL;
    out->depth_mapping = ZR_VIEW_DEPTH_LINEAR;
    out->depth_range = 1.0f;
    out->heat_max = 8;
}

bool zr_views_settings_on(const ZrViewSettings *settings) {
    return settings &&
           (settings->mode != ZR_VIEW_NORMAL || settings->hide != 0 || settings->step > 0);
}

void zr_views_set(ZrContext *c, const ZrViewSettings *settings) {
    zr_views::State *s = zr_frame_views(c);
    if (!s || !settings)
        return;
    {
        std::lock_guard<std::mutex> lock(s->settings_mutex);
        if (std::memcmp(&s->settings, settings, sizeof(*settings)) == 0)
            return;
        s->settings = *settings;
        s->settings.mode = std::clamp(s->settings.mode, 0, ZR_VIEW_MODES - 1);
        s->settings.step = std::max(s->settings.step, 0);
        s->settings.depth_range = std::clamp(s->settings.depth_range, 0.001f, 1.0f);
        s->settings.heat_max = std::clamp(s->settings.heat_max, 2, 255);
    }
    s->settings_generation.fetch_add(1);
    s->update_level();
}

void zr_views_keep_frames(ZrContext *c, int frames) {
    zr_views::State *s = zr_frame_views(c);
    if (!s || frames <= 0)
        return;
    const int before = s->lease.exchange(frames);
    if (before <= 0)
        s->update_level();
}

void zr_views_get(ZrContext *c, ZrViewSettings *out) {
    zr_views::State *s = zr_frame_views(c);
    if (!s) {
        zr_views_default(out);
        return;
    }
    std::lock_guard<std::mutex> lock(s->settings_mutex);
    *out = s->settings;
}

void zr_views_status(ZrContext *c, ZrViewStatus *out) {
    *out = ZrViewStatus{};
    zr_views::State *s = zr_frame_views(c);
    if (!s)
        return;
    {
        std::lock_guard<std::mutex> lock(s->settings_mutex);
        out->on = zr_views_settings_on(&s->settings);
    }
    out->polygon_lines = zr_gpu_polygon_lines(s->gpu);
    std::lock_guard<std::mutex> lock(s->kept_mutex);
    out->frame_kept = s->has_kept;
    if (!s->has_kept)
        return;
    const zr_views::Kept &k = s->kept;
    out->frame = k.frame;
    for (const zr_views::Record &r : k.records) {
        if (r.op != zr_views::Op::Draw)
            continue;
        out->draws++;
        out->draws_by_kind[r.kind < ZR_DRAW_KINDS ? r.kind : 0]++;
        if (r.card)
            out->card_draws++;
    }
    out->card_lines_missing = out->card_draws > 0 && !out->polygon_lines;
    ZrViewDepthMapping m;
    out->depth_from_view = zr_views::frame_mapping(k.views, &m);
    if (!out->depth_from_view)
        zr_views::whole_range(&m);
    out->depth_linear = m.linear;
    out->unavailable = s->unavailable;
    out->depth_near = s->depth_near;
    out->depth_far = s->depth_far;
}

int zr_views_draw_info(ZrContext *c, int index, ZrViewDrawInfo *out) {
    zr_views::State *s = zr_frame_views(c);
    if (!s || index < 0)
        return Z_ERROR_RANGE;
    std::lock_guard<std::mutex> lock(s->kept_mutex);
    if (!s->has_kept)
        return Z_ERROR_RANGE;
    const zr_views::Kept &k = s->kept;
    int n = 0;
    for (const zr_views::Record &r : k.records) {
        if (r.op != zr_views::Op::Draw)
            continue;
        if (n++ != index)
            continue;
        *out = ZrViewDrawInfo{};
        out->kind = r.kind;
        out->family = r.family;
        out->view_class = class_of(r.desc, r.params);
        out->topology = r.desc.topology;
        out->count = r.count;
        out->card = r.card;
        out->indexed = r.indexed || r.card;
        out->texture_kind = r.texture ? r.texture_kind : ZR_TEXTURE_NONE;
        out->texture_slot = r.capture_slot;
        if (r.texture)
            zr_gpu_texture_size(r.texture, &out->texture_width, &out->texture_height);
        out->blend_enable = r.desc.blend_enable;
        out->blend_a = r.desc.blend_a;
        out->blend_b = r.desc.blend_b;
        out->blend_c = r.desc.blend_c;
        out->blend_d = r.desc.blend_d;
        out->depth_test = r.desc.depth_test;
        out->depth_write = r.desc.depth_write;
        out->mask_test = r.desc.mask_test;
        out->mask_write = r.desc.mask_write;
        out->color_mask = r.desc.color_mask;
        out->alpha_test = r.params.alpha_test;
        out->alpha_ref = r.params.alpha_ref;
        out->alpha_test_invert = r.params.alpha_test_invert;
        out->tfx = r.params.tfx;
        out->fog = r.params.fog_enable;
        out->scissor = r.params.scissor_enable;
        out->scissor_rect[0] = r.params.scissor_x;
        out->scissor_rect[1] = r.params.scissor_y;
        out->scissor_rect[2] = r.params.scissor_w;
        out->scissor_rect[3] = r.params.scissor_h;
        if (r.item >= 0 && static_cast<size_t>(r.item) < k.items.size()) {
            out->has_item = true;
            out->item = k.items[static_cast<size_t>(r.item)];
        }
        return Z_OK;
    }
    return Z_ERROR_RANGE;
}

void zr_context_set_debug_geometry(ZrContext *c, const ZrDebugGeometry *geometry) {
    zr_views::State *s = zr_frame_views(c);
    if (!s)
        return;
    const bool on = geometry && (geometry->line_vertices > 0 || geometry->triangle_vertices > 0);
    {
        std::lock_guard<std::mutex> lock(s->geometry_mutex);
        if (!on && !s->geometry_set)
            return;
    }
    /* The executing thread reads the geometry while it presents. */
    zr_context_finish(c);
    {
        std::lock_guard<std::mutex> lock(s->geometry_mutex);
        s->geometry_set = on;
        zr_views::Geometry &g = s->geometry;
        if (on) {
            g.lines.assign(geometry->lines, geometry->lines + std::max(geometry->line_vertices, 0) / 2 * 2);
            g.triangles.assign(geometry->triangles,
                               geometry->triangles + std::max(geometry->triangle_vertices, 0) / 3 * 3);
            std::memcpy(g.view_matrix, geometry->view_matrix, sizeof(g.view_matrix));
            g.depth_test = geometry->depth_test;
        } else {
            g.lines.clear();
            g.triangles.clear();
        }
    }
    s->update_level();
}

bool zr_context_debug_geometry_depth(ZrContext *c) {
    zr_views::State *s = zr_frame_views(c);
    return s && s->geometry_depth.load();
}

int zr_views_line_indices(const uint32_t *triangles, int count, uint32_t *out) {
    if (!triangles || !out || count < 3)
        return 0;
    count -= count % 3;
    for (int t = 0; t < count; t += 3) {
        const uint32_t a = triangles[t], b = triangles[t + 1], c = triangles[t + 2];
        uint32_t *o = out + t * 2;
        o[0] = a;
        o[1] = b;
        o[2] = b;
        o[3] = c;
        o[4] = c;
        o[5] = a;
    }
    return count * 2;
}

bool zr_views_depth_mapping(const float m[16], float depth_scale, float depth_offset, ZrViewDepthMapping *out) {
    *out = ZrViewDepthMapping{};
    if (!m || !(std::fabs(depth_scale) > 1.0f) || !std::isfinite(depth_scale) || !std::isfinite(depth_offset))
        return false;
    /* The stored depth of the planes z / w = -1 and 1: larger is nearer. */
    const float d_minus = depth_offset - depth_scale, d_plus = depth_offset + depth_scale;
    out->raw_near = std::max(d_minus, d_plus);
    out->raw_far = std::min(d_minus, d_plus);
    /* clip z and clip w as functions of the world point: the third and fourth columns. For a
     * perspective projection the z column is a times the w column plus b in the constant term,
     * so that z / w = a + b / w. */
    const double zx = m[2], zy = m[6], zz = m[10], zw = m[14];
    const double wx = m[3], wy = m[7], wz = m[11], ww = m[15];
    const double w2 = wx * wx + wy * wy + wz * wz;
    if (w2 < 1e-20)
        return true; /* orthographic: the stored depth is already even */
    const double a = (zx * wx + zy * wy + zz * wz) / w2;
    const double rx = zx - a * wx, ry = zy - a * wy, rz = zz - a * wz;
    if (rx * rx + ry * ry + rz * rz > 1e-8 * (zx * zx + zy * zy + zz * zz + w2))
        return true; /* not of that form: no distance */
    const double b = zw - a * ww;
    /* D = scale * (a + b / w) + offset, so w = scale * b / (D - offset - scale * a). */
    const double k = depth_scale * b, c = depth_offset + depth_scale * a;
    /* The near plane must lie in front of the camera, and nearer must mean a larger depth. */
    const double near_distance = k / (out->raw_near - c);
    if (!(near_distance > 0) || !std::isfinite(near_distance) || !(out->raw_near > c))
        return true;
    out->linear = true;
    out->k = static_cast<float>(k);
    out->c = static_cast<float>(c);
    return true;
}

float zr_views_depth_distance(const ZrViewDepthMapping *m, float depth) {
    const float below = depth - m->c;
    return below > 1e-6f ? m->k / below : 1e30f;
}

bool zr_views_depth_extent(const uint8_t *packed, int pixels, uint32_t *nearest, uint32_t *farthest) {
    static thread_local std::vector<uint32_t> depths;
    depths.clear();
    for (int i = 0; packed && i < pixels; i++) {
        const uint8_t *p = packed + static_cast<size_t>(i) * 4;
        const uint32_t depth = static_cast<uint32_t>(p[0]) << 16 | static_cast<uint32_t>(p[1]) << 8 | p[2];
        if (depth > 0)
            depths.push_back(depth);
    }
    if (depths.empty())
        return false;
    const size_t low = depths.size() / 100, high = depths.size() - 1 - depths.size() / 100;
    std::nth_element(depths.begin(), depths.begin() + static_cast<std::ptrdiff_t>(low), depths.end());
    *farthest = depths[low];
    std::nth_element(depths.begin(), depths.begin() + static_cast<std::ptrdiff_t>(high), depths.end());
    *nearest = depths[high];
    return true;
}

void zr_views_depth_ramp(const ZrViewDepthMapping *m, int depth_mapping, float range, uint32_t nearest,
                         uint32_t farthest, float *white, float *black) {
    range = std::clamp(range, 0.001f, 1.0f);
    if (m->linear) {
        /* The far end at range of the distance from the nearest to the farthest. */
        const float near_distance = zr_views_depth_distance(m, static_cast<float>(nearest));
        const float far_distance = zr_views_depth_distance(m, static_cast<float>(farthest));
        const float end = near_distance + range * (far_distance - near_distance);
        if (depth_mapping == ZR_VIEW_DEPTH_LINEAR) {
            *white = near_distance;
            *black = end;
        } else {
            *white = static_cast<float>(nearest);
            *black = m->c + m->k / end;
        }
        return;
    }
    *white = static_cast<float>(nearest);
    *black = static_cast<float>(nearest) + range * (static_cast<float>(farthest) - static_cast<float>(nearest));
}

float zr_views_depth_grey(const ZrViewDepthMapping *m, int depth_mapping, float white, float black, uint32_t depth) {
    if (depth == 0)
        return -1.0f;
    float value = static_cast<float>(depth);
    if (depth_mapping == ZR_VIEW_DEPTH_LINEAR && m->linear)
        value = zr_views_depth_distance(m, value);
    const float span = black - white;
    const float t = std::clamp(std::fabs(span) > 1e-30f ? (value - white) / span : 0.0f, 0.0f, 1.0f);
    return 1.0f - t;
}
