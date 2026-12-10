/* The debug views of the picture and the debug geometry tested against its depth (zohar/zr_views.h).
 *
 * A kept frame is the list of what its execution gave to the device. A view draws that list again
 * into targets of its own, changing what each draw writes but not which pixels it covers (except
 * the wireframe, which draws the edges). */
#include "zr_views_internal.h"
#include "zr_picture.h"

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

/* The tints of ZR_VIEW_LAYOUT, by ZR_ANCHOR_. */
const uint32_t kAnchorColors[7] = {
    pack(60, 220, 90),   /* CENTRE */
    pack(70, 130, 255),  /* LEFT */
    pack(255, 80, 70),   /* RIGHT */
    pack(250, 220, 60),  /* SPAN */
    pack(190, 90, 230),  /* FILL */
    pack(150, 150, 150), /* PICTURE */
    pack(190, 90, 230),  /* COVER, as FILL */
};

/* The layout mark of a 2D draw of a kept frame (ZrViewStatus.layout_revealed). */
bool layout_revealed(const zr_views::Kept &k, const zr_views::Record &r) {
    if (r.op != zr_views::Op::Draw || r.card || r.page || r.anchor != ZR_ANCHOR_CENTRE || k.extend == 0)
        return false;
    const float width = static_cast<float>(k.space_width), height = static_cast<float>(ZR_GAME_HEIGHT);
    const float original0 = static_cast<float>(k.extend), original1 = original0 + ZR_GAME_WIDTH;
    for (uint32_t i = 0; i < r.count; i++) {
        size_t at = static_cast<size_t>(r.first) + i;
        if (r.indexed) {
            if (at >= k.indices.size())
                return false;
            at = k.indices[at];
        }
        if (at >= k.vertices.size())
            return false;
        const ZrGpuVertex &v = k.vertices[at];
        if (v.x > 0.0f && v.x < width && v.y > 0.0f && v.y < height &&
            (v.x < original0 - 0.5f || v.x > original1 + 0.5f))
            return true;
    }
    return false;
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
    /* The game target's size, which the views' targets take (set_size). */
    int width = ZR_GAME_WIDTH, height = ZR_GAME_HEIGHT;
    /* The width of the game target's drawing space (the picture's width). */
    int space = ZR_GAME_WIDTH;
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
    /* The passes of the glow (zr_picture.h), with textures of their own, made on the first glow
     * a view draws. */
    zr_picture::State *picture = nullptr;
    /* The settings generation under which the views last captured each slot, 0 for none: a slot
     * keeps its view picture into later frames, as the game's slot keeps the game's. */
    uint64_t capture_settings[ZR_CAPTURE_SLOTS] = {};
    std::vector<uint32_t> scratch, lines;
    std::vector<uint8_t> readback;
    float depth_near = 0, depth_far = 0; /* of the depth view drawn last, under the kept lock */
    bool unavailable = false; /* the device could not draw the last view (its pass is missing) */

    /* The pick pass of the kept frame (zr_views_pick), under the kept lock: its targets, the
     * kept frame it was drawn for, and the draw numbers and scene depths read back. */
    ZrGpuTexture *pick_ids = nullptr, *pick_depth = nullptr, *pick_packed = nullptr;
    bool pick_ready = false;
    uint64_t pick_generation = 0;
    /* The draw numbers with every draw, and without the effects (draws from a copy of the picture). */
    std::vector<uint8_t> pick_id_pixels, pick_base_pixels, pick_depth_pixels;

    /* The marked draw (zr_views_set_highlight): what it is, to find it in later kept frames. */
    struct Mark {
        bool on = false;
        int draw = -1; /* in the kept frame of generation */
        uint64_t generation = 0;
        bool scene = false; /* a scene item's draw: followed by its item */
        ZrSceneItemRecord item = {};
        uint32_t tag = 0;
    };
    std::mutex mark_mutex;
    Mark mark;
    ZrGpuTexture *marked = nullptr;
    std::vector<ZrGpuVertex> mark_vertices;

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
    for (ZrGpuTexture *t : {s->start, s->work, s->out, s->depth, s->compose, s->pick_ids, s->pick_depth,
                            s->pick_packed, s->marked})
        zr_gpu_texture_destroy(s->gpu, t);
    for (ZrGpuTexture *t : s->captures)
        zr_gpu_texture_destroy(s->gpu, t);
    if (s->picture)
        zr_picture::destroy(s->gpu, s->picture);
    delete s;
}

Level level(const State *s) {
    return s ? static_cast<Level>(s->level.load(std::memory_order_relaxed)) : kNone;
}

namespace {

/* A target of the views at the game target's size, with the game's drawing space. */
ZrGpuTexture *view_target(State &s, ZrGpuTexture *&t, int format, int usage) {
    if (!t) {
        const bool original = s.width == s.space && s.height == ZR_GAME_HEIGHT;
        t = original ? zr_gpu_texture_create(s.gpu, s.width, s.height, format, usage)
                     : zr_gpu_texture_try_create(s.gpu, s.width, s.height, format, usage);
        zr_gpu_texture_set_space(t, s.space, ZR_GAME_HEIGHT);
    }
    return t;
}

ZrGpuTexture *color_target(State &s, ZrGpuTexture *&t) {
    return view_target(s, t, ZR_GPU_FORMAT_RGBA8,
                       ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE | ZR_GPU_USAGE_COPY_DEST);
}

ZrGpuTexture *depth_target(State &s, ZrGpuTexture *&t) {
    return view_target(s, t, ZR_GPU_FORMAT_DEPTH24_STENCIL8, ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED);
}

bool targets_ready(State &s) {
    color_target(s, s.work);
    color_target(s, s.out);
    depth_target(s, s.depth);
    return s.work && s.out && s.depth;
}

/* The pixel of the views' targets that shows the picture pixel (x, y). */
size_t pixel_at(const State &s, int x, int y) {
    const int tx = zr_target_pixel(x, s.space, s.width), ty = zr_target_pixel(y, ZR_GAME_HEIGHT, s.height);
    return (static_cast<size_t>(ty) * static_cast<size_t>(s.width) + static_cast<size_t>(tx)) * 4;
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

void set_size(State *s, int width, int height, int space) {
    if (!s || (width == s->width && height == s->height && space == s->space))
        return;
    std::lock_guard<std::mutex> lock(s->kept_mutex);
    for (ZrGpuTexture **t : {&s->start, &s->work, &s->out, &s->depth, &s->compose, &s->pick_ids, &s->pick_depth,
                             &s->pick_packed, &s->marked}) {
        zr_gpu_texture_destroy(s->gpu, *t);
        *t = nullptr;
    }
    for (ZrGpuTexture *&t : s->captures) {
        zr_gpu_texture_destroy(s->gpu, t);
        t = nullptr;
    }
    for (uint64_t &g : s->capture_settings)
        g = 0;
    s->width = width;
    s->height = height;
    s->space = space;
    s->shown = nullptr;
    s->pick_ready = false;
    s->has_kept = false;
    s->kept = Kept{};
    s->kept_generation++;
}

void keep_start_picture(State *s, ZrGpuTexture *target) {
    if (color_target(*s, s->start)) {
        if (!s->picture && zr_gpu_texture_format(target) != zr_gpu_texture_format(s->start))
            s->picture = zr_picture::create();
        zr_picture::copy_format(s->gpu, s->picture, target, s->start);
    }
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

    /* A draw of the frame under the view's mode. A draw that samples a capture (a screen filter, a
     * fade between pictures, the page of an effect added over the picture) is drawn as the frame drew
     * it in the views that recolor draws: from a capture the view made of its own picture it carries
     * that picture, where a recolored copy would cover what was drawn before it. The overdraw counts
     * it as any draw. */
    void draw(const Record &r) {
        if (r.card && (!k.card_vertices || !k.card_indices))
            return;
        ZrGpuPipelineDesc desc = r.desc;
        ZrGpuDrawParams p = r.params;
        ZrGpuTexture *texture = texture_of(r);
        if (st.hide & ZR_VIEW_HIDE_FOG)
            p.fog_enable = 0;
        const bool copy = r.texture_kind == ZR_TEXTURE_CAPTURE;
        const bool recolors = st.mode == ZR_VIEW_NO_TEXTURES || st.mode == ZR_VIEW_TEXTURES_ONLY ||
                              st.mode == ZR_VIEW_STATES || st.mode == ZR_VIEW_LAYOUT ||
                              st.mode == ZR_VIEW_TEXTURE_LEVELS;
        switch (copy && recolors ? ZR_VIEW_NORMAL : st.mode) {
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
        case ZR_VIEW_TEXTURE_LEVELS: desc.view = ZR_GPU_VIEW_LEVELS; break;
        case ZR_VIEW_STATES:
            desc.view = ZR_GPU_VIEW_TINT;
            set_color(p, kClassColors[class_of(r.desc, r.params)]);
            break;
        case ZR_VIEW_LAYOUT:
            if (r.anchor < 7) {
                desc.view = ZR_GPU_VIEW_TINT;
                set_color(p, kAnchorColors[r.anchor]);
            }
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

/* Draws the view of the kept frame. generation: the settings generation of st. */
void render(State &s, const ZrViewSettings &st, uint64_t generation) {
    ZrGpuDevice *d = s.gpu;
    const Kept &k = s.kept;
    if (!targets_ready(s)) {
        s.shown = nullptr;
        return;
    }
    Replay replay{s, d, k, st};
    for (int slot = 0; slot < ZR_CAPTURE_SLOTS; slot++)
        replay.captured[slot] = s.captures[slot] && s.capture_settings[slot] == generation;
    for (const Record &r : k.records)
        replay.has_scene = replay.has_scene || (r.op == Op::Draw && r.kind == ZR_DRAW_KIND_SCENE);
    if (!k.vertices.empty())
        replay.base = zr_gpu_vertices(d, k.vertices.data(), static_cast<uint32_t>(k.vertices.size()));
    if (!k.indices.empty())
        replay.index_base =
            zr_gpu_indices(d, k.indices.data(), static_cast<uint32_t>(k.indices.size()), replay.base);
    /* The sides of the original picture, then those of the interface width where they differ:
     * bars a drawing unit wide. */
    uint32_t bars_base = 0, bars_count = 0;
    if (st.mode == ZR_VIEW_LAYOUT && k.extend != 0) {
        ZrGpuVertex bars[24];
        const int at[4] = {k.extend, k.extend + ZR_GAME_WIDTH - 1, k.extend - k.edge, k.space_width - (k.extend - k.edge) - 1};
        const int sides = k.edge != 0 && k.edge != k.extend ? 4 : 2;
        for (int i = 0; i < sides; i++) {
            const float x0 = static_cast<float>(at[i]) - 0.5f, x1 = x0 + 1.0f, y0 = -0.5f, y1 = ZR_GAME_HEIGHT - 0.5f;
            const float corner[6][2] = {{x0, y0}, {x1, y0}, {x0, y1}, {x1, y0}, {x1, y1}, {x0, y1}};
            for (int c = 0; c < 6; c++) {
                ZrGpuVertex &v = bars[bars_count++];
                v = ZrGpuVertex{};
                v.x = corner[c][0];
                v.y = corner[c][1];
                v.q = 1.0f;
                v.r = v.g = v.b = v.a = 128;
                v.fog = 1.0f;
            }
        }
        bars_base = zr_gpu_vertices(d, bars, bars_count);
    }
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
            if (!in_aux && !r.page && !hidden(r, st))
                replay.draw(r);
            break;
        }
        case Op::Clear: {
            if (in_aux || r.page)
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
            if (r.capture_slot < 0 || r.capture_slot >= ZR_CAPTURE_SLOTS)
                break;
            if (in_aux || r.page) {
                /* A capture of a page: its later readers take the frame's own. */
                replay.captured[r.capture_slot] = false;
                s.capture_settings[r.capture_slot] = 0;
                break;
            }
            if (color_target(s, s.captures[r.capture_slot])) {
                zr_gpu_copy(d, s.work, s.captures[r.capture_slot]);
                replay.captured[r.capture_slot] = true;
                s.capture_settings[r.capture_slot] = generation;
            }
            zr_gpu_pass_begin(d, s.work, s.depth, nullptr);
            break;
        case Op::AuxBegin: in_aux = true; break;
        case Op::AuxEnd: in_aux = false; break;
        case Op::Glow:
            /* The glow over the picture as the frame drew it there, in the views that show the
             * picture's colors as drawn, unless the effects are left out. */
            if (in_aux || r.page || !r.texture || (st.hide & ZR_VIEW_HIDE_EFFECTS) ||
                (st.mode != ZR_VIEW_NORMAL && st.mode != ZR_VIEW_WIREFRAME_OVER && st.mode != ZR_VIEW_LAYOUT))
                break;
            if (!s.picture)
                s.picture = zr_picture::create();
            {
                zr_picture::GlowInputs in;
                in.target = s.work;
                in.page = r.texture;
                in.base = r.glow_base;
                in.light = r.glow_light;
                in.bloom = r.glow_bloom;
                in.dither = r.glow_dither;
                std::memcpy(in.rect, r.glow_rect, sizeof(in.rect));
                zr_picture::glow(d, s.picture, in);
            }
            zr_gpu_pass_begin(d, s.work, s.depth, nullptr);
            break;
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
            if (r.op != Op::Draw || in_aux || r.page || hidden(r, st))
                continue;
            ZrGpuPipelineDesc desc = r.desc;
            ZrGpuDrawParams p = r.params;
            as_lines(desc, p, wire_color(r));
            replay.issue(r, desc, p, replay.texture_of(r), true);
        }
    }
    if (marked)
        replay.mark(*marked);
    if (st.mode == ZR_VIEW_LAYOUT && bars_count != 0) {
        ZrGpuPipelineDesc desc = {};
        ZrGpuDrawParams p = {};
        desc.has_depth = 1;
        as_lines(desc, p, pack(255, 255, 255));
        ZrGpuPipeline *pipeline = zr_gpu_pipeline_get(d, &desc);
        if (zr_gpu_pipeline_valid(pipeline)) {
            zr_gpu_draw(d, pipeline, nullptr, 0, bars_base, 12, &p);
            if (bars_count > 12) {
                set_color(p, pack(250, 220, 60));
                zr_gpu_draw(d, pipeline, nullptr, 0, bars_base + 12, bars_count - 12, &p);
            }
        }
    }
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
        s.readback.resize(static_cast<size_t>(s.width) * s.height * 4);
        uint32_t nearest = 16777215, farthest = 0;
        if (zr_gpu_read(d, s.out, 0, 0, s.width, s.height, s.readback.data()) != Z_OK ||
            !zr_views_depth_extent(s.readback.data(), s.width * s.height, &nearest, &farthest)) {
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
        /* New settings have no view pictures in the slots yet: a first drawing makes them, from the
         * same frame, for the draws that read a slot before the frame captures it. */
        if (s.drawn_settings != settings)
            render(s, st, settings);
        render(s, st, settings);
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
    if (!color_target(s, s.compose))
        return picture;
    /* The depth scale and offset of the scene view that drew with the same projection. */
    float scale = 0.0f, offset = 0.0f;
    bool matched = false;
    for (const ZrViewParams &v : s.shown_views) {
        if (same_matrix(v.clip_matrix, g.view_matrix)) {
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
    if (!s.picture && zr_gpu_texture_format(picture) != zr_gpu_texture_format(s.compose))
        s.picture = zr_picture::create();
    zr_picture::copy_format(d, s.picture, picture, s.compose);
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

/* ---- The pick pass ---- */

uint32_t id_color(int draw) {
    const uint32_t n = static_cast<uint32_t>(draw + 1);
    return (n & 0xFFFFFFu) | 0xFF000000u;
}

int id_of(const uint8_t *p) {
    const uint32_t n = static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16;
    return static_cast<int>(n) - 1;
}

/* The pick pass's state of a draw: its own tests, the view that writes its number, no blend. False
 * for a draw that writes no color or never changes it. */
bool as_id(ZrGpuPipelineDesc &desc, ZrGpuDrawParams &p, int draw) {
    const int view =
        zr_views_pick_view(desc.blend_enable, desc.blend_a, desc.blend_b, desc.blend_c, desc.blend_d, p.fix);
    if (view < 0 || !(desc.color_mask & ZR_COLOR_MASK_RGB))
        return false;
    desc.view = static_cast<uint8_t>(view);
    desc.blend_enable = 0;
    desc.color_mask = ZR_COLOR_MASK_RGB;
    p.premultiply = ZR_PREMULTIPLY_NONE;
    set_color(p, id_color(draw));
    return true;
}

/* Draws the pick pass of the kept frame and reads it back. Under the kept lock, with the device
 * idle. */
bool render_pick(State &s) {
    ZrGpuDevice *d = s.gpu;
    const Kept &k = s.kept;
    if (!color_target(s, s.pick_ids) || !color_target(s, s.pick_packed) || !depth_target(s, s.pick_depth))
        return false;
    ZrViewSettings st;
    zr_views_default(&st);
    Replay replay{s, d, k, st};
    if (!k.vertices.empty())
        replay.base = zr_gpu_vertices(d, k.vertices.data(), static_cast<uint32_t>(k.vertices.size()));
    if (!k.indices.empty())
        replay.index_base =
            zr_gpu_indices(d, k.indices.data(), static_cast<uint32_t>(k.indices.size()), replay.base);
    ZrGpuClear clear = {};
    clear.clear_color = clear.clear_depth = clear.clear_mask = true;
    /* Pass 0: the number of the draw that wrote each pixel last. Pass 1: the same without the
     * effects, which draw a copy of the picture over it. Pass 2: the 3D scene's depth. */
    for (int pass = 0; pass < 3; pass++) {
        ZrGpuTexture *color = pass < 2 ? s.pick_ids : s.pick_packed;
        zr_gpu_pass_begin(d, color, s.pick_depth, &clear);
        bool in_aux = false;
        int n = 0;
        for (const Record &r : k.records) {
            switch (r.op) {
            case Op::Draw: {
                const int draw = n++;
                if (in_aux || r.page || (r.card && (!k.card_vertices || !k.card_indices)))
                    break;
                if ((pass == 1 && r.kind == ZR_DRAW_KIND_EFFECT) || (pass == 2 && r.kind != ZR_DRAW_KIND_SCENE))
                    break;
                ZrGpuPipelineDesc desc = r.desc;
                ZrGpuDrawParams p = r.params;
                const bool writes = as_id(desc, p, draw);
                if (pass == 2 || !writes) {
                    /* The depth and the mask alone. */
                    if (!desc.depth_write && !desc.mask_write)
                        break;
                    desc.view = ZR_GPU_VIEW_ID;
                    desc.blend_enable = 0;
                    desc.color_mask = 0;
                }
                replay.issue(r, desc, p, r.texture, false);
                break;
            }
            case Op::Clear: {
                if (in_aux || r.page)
                    break;
                ZrGpuClear c = {};
                c.clear_color = pass < 2 && r.clear_color;
                c.clear_depth = r.clear_depth;
                c.clear_mask = r.clear_color;
                c.mask = static_cast<uint8_t>(r.rgba >> 24) >= 128 ? 1 : 0;
                zr_gpu_pass_begin(d, color, s.pick_depth, &c);
                break;
            }
            case Op::AuxBegin: in_aux = true; break;
            case Op::AuxEnd: in_aux = false; break;
            default: break;
            }
        }
        zr_gpu_pass_end(d);
        if (pass < 2) {
            std::vector<uint8_t> &pixels = pass == 0 ? s.pick_id_pixels : s.pick_base_pixels;
            pixels.resize(static_cast<size_t>(s.width) * s.height * 4);
            if (zr_gpu_read(d, s.pick_ids, 0, 0, s.width, s.height, pixels.data()) != Z_OK)
                return false;
        }
    }
    float params[8] = {2.0f};
    if (!zr_gpu_resolve(d, s.pick_packed, s.pick_depth, ZR_GPU_RESOLVE_DEPTH, params))
        return false;
    s.pick_depth_pixels.resize(static_cast<size_t>(s.width) * s.height * 4);
    return zr_gpu_read(d, s.pick_packed, 0, 0, s.width, s.height, s.pick_depth_pixels.data()) == Z_OK;
}

/* ---- The marked draw ---- */

bool same_item(const ZrSceneItemRecord &a, const ZrSceneItemRecord &b) {
    if (a.key != b.key || a.block != b.block || a.pass != b.pass)
        return false;
    return std::strcmp(a.model_name, b.model_name) == 0 && std::strcmp(a.block_name, b.block_name) == 0;
}

/* The draws of the kept frame that the mark names, in order. Under the kept and mark locks. */
void marked_draws(const State &s, std::vector<int> &out) {
    out.clear();
    const State::Mark &m = s.mark;
    if (!m.on || !s.has_kept)
        return;
    const Kept &k = s.kept;
    int n = 0;
    if (m.generation == s.kept_generation) {
        /* The frame picked in: the draw itself and the other draws of its item. */
        int32_t item = -1;
        for (const Record &r : k.records) {
            if (r.op == Op::Draw && n++ == m.draw)
                item = r.kind == ZR_DRAW_KIND_SCENE ? r.item : -1;
        }
        n = 0;
        for (const Record &r : k.records) {
            if (r.op != Op::Draw)
                continue;
            const int draw = n++;
            if (draw == m.draw || (item >= 0 && r.item == item))
                out.push_back(draw);
        }
        return;
    }
    for (const Record &r : k.records) {
        if (r.op != Op::Draw)
            continue;
        const int draw = n++;
        if (m.scene) {
            if (r.kind == ZR_DRAW_KIND_SCENE && r.item >= 0 && static_cast<size_t>(r.item) < k.items.size() &&
                same_item(k.items[static_cast<size_t>(r.item)], m.item))
                out.push_back(draw);
        } else if (draw == m.draw && r.kind != ZR_DRAW_KIND_SCENE && r.tag == m.tag) {
            out.push_back(draw);
        }
    }
}

/* Draws the marked draws over picture into the marked target. */
ZrGpuTexture *highlight(State &s, ZrGpuTexture *picture, ZrGpuTexture *game_depth) {
    std::lock_guard<std::mutex> kept_lock(s.kept_mutex);
    std::lock_guard<std::mutex> mark_lock(s.mark_mutex);
    if (!s.mark.on || !s.has_kept || !game_depth)
        return picture;
    static thread_local std::vector<int> draws;
    marked_draws(s, draws);
    if (draws.empty())
        return picture;
    ZrGpuDevice *d = s.gpu;
    if (!color_target(s, s.marked))
        return picture;
    const Kept &k = s.kept;
    /* The marked draws' records, by their numbers. */
    std::vector<const Record *> records;
    {
        int n = 0;
        size_t next = 0;
        for (const Record &r : k.records) {
            if (r.op != Op::Draw)
                continue;
            if (next < draws.size() && n == draws[next]) {
                records.push_back(&r);
                next++;
            }
            n++;
        }
    }
    /* The vertices of the draws that are not on the card, each draw's in its own order. */
    s.mark_vertices.clear();
    std::vector<uint32_t> starts;
    for (const Record *r : records) {
        starts.push_back(static_cast<uint32_t>(s.mark_vertices.size()));
        if (r->card)
            continue;
        for (uint32_t i = 0; i < r->count; i++) {
            size_t at = static_cast<size_t>(r->first) + i;
            if (r->indexed)
                at = at < k.indices.size() ? k.indices[at] : k.vertices.size();
            s.mark_vertices.push_back(at < k.vertices.size() ? k.vertices[at] : ZrGpuVertex{});
        }
    }
    uint32_t base = 0;
    if (!s.mark_vertices.empty())
        base = zr_gpu_vertices(d, s.mark_vertices.data(), static_cast<uint32_t>(s.mark_vertices.size()));
    if (!s.picture && zr_gpu_texture_format(picture) != zr_gpu_texture_format(s.marked))
        s.picture = zr_picture::create();
    zr_picture::copy_format(d, s.picture, picture, s.marked);
    zr_gpu_pass_begin(d, s.marked, game_depth, nullptr);
    /* A magenta tint over the inside, then the edges in white where the device draws them. */
    for (int edges = 0; edges < 2; edges++) {
        if (edges && !zr_gpu_polygon_lines(d))
            break;
        for (size_t i = 0; i < records.size(); i++) {
            const Record &r = *records[i];
            if (r.card && (!k.card_vertices || !k.card_indices))
                continue;
            if (edges && r.desc.topology != ZR_TOPOLOGY_TRIANGLES)
                continue;
            ZrGpuPipelineDesc desc = r.desc;
            ZrGpuDrawParams p = r.params;
            const int view = zr_views_pick_view(desc.blend_enable, desc.blend_a, desc.blend_b, desc.blend_c,
                                                desc.blend_d, p.fix);
            desc.view = static_cast<uint8_t>(view < 0 || edges ? ZR_GPU_VIEW_ID : view);
            desc.polygon_lines = edges ? 1 : 0;
            desc.blend_enable = 1;
            desc.blend_a = ZR_SEL_CS;
            desc.blend_b = ZR_SEL_CD;
            desc.blend_c = ZR_SEL_FIX;
            desc.blend_d = ZR_SEL_CD;
            desc.depth_write = 0;
            desc.depth_test = r.kind == ZR_DRAW_KIND_SCENE ? ZR_DEPTH_GEQUAL : ZR_DEPTH_ALWAYS;
            desc.mask_test = ZR_MASK_TEST_OFF;
            desc.mask_write = ZR_MASK_WRITE_KEEP;
            desc.color_mask = ZR_COLOR_MASK_RGB;
            desc.has_depth = 1;
            p.premultiply = ZR_PREMULTIPLY_NONE;
            p.fix = static_cast<uint8_t>(edges ? 128 : 88);
            set_color(p, edges ? pack(255, 255, 255) : kMark);
            ZrGpuPipeline *pipeline = zr_gpu_pipeline_get(d, &desc);
            if (!zr_gpu_pipeline_valid(pipeline))
                continue;
            if (r.card)
                zr_gpu_draw_indexed_from(d, pipeline, r.texture, r.sampler, k.card_vertices, k.card_indices, r.first,
                                         r.count, r.base_vertex, &p);
            else
                zr_gpu_draw(d, pipeline, r.texture, r.sampler, base + starts[i], r.count, &p);
        }
    }
    zr_gpu_pass_end(d);
    return s.marked;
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
    return highlight(*s, compose(*s, view_picture(s, game_picture), game_depth), game_depth);
}

} // namespace zr_views

/* ---- Public calls ---- */

uint32_t zr_view_anchor_color(int anchor) {
    return anchor >= 0 && anchor < 7 ? kAnchorColors[anchor] : 0;
}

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
        out->layout_revealed += layout_revealed(k, r) ? 1 : 0;
    }
    out->picture_width = k.space_width;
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
        out->anchor = r.anchor < 7 ? r.anchor : -1;
        out->layout_revealed = layout_revealed(k, r);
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
        out->tag = r.tag;
        out->layer = r.layer;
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

/* ---- Picking ---- */

int zr_views_pick_view(uint8_t blend_enable, uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t fix) {
    if (!blend_enable || d != ZR_SEL_CD)
        return ZR_GPU_VIEW_ID;
    /* (A - B) * C + D: a share C of the source over the destination, or the source (or its
     * negative) times C added to it. */
    const bool mix = a == ZR_SEL_CS && b == ZR_SEL_CD;
    const bool add = (a == ZR_SEL_CS && b == ZR_SEL_ZERO) || (a == ZR_SEL_ZERO && b == ZR_SEL_CS);
    if (c == ZR_SEL_FIX && fix < 2 && (mix || add))
        return -1;
    if (mix)
        return c == ZR_SEL_AS ? ZR_GPU_VIEW_ID_ALPHA : ZR_GPU_VIEW_ID;
    if (add)
        return c == ZR_SEL_AS ? ZR_GPU_VIEW_ID_COLOR_ALPHA : ZR_GPU_VIEW_ID_COLOR;
    return ZR_GPU_VIEW_ID;
}

namespace {

/* The inverse of a 4 x 4 matrix, false when it has none. */
bool invert(const double m[16], double inv[16]) {
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] +
             m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] -
             m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] +
             m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] -
              m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] -
             m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] +
             m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] -
             m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] +
              m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] +
             m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] -
             m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] +
              m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] -
              m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] -
             m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] +
             m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] -
              m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] +
              m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    const double det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (!(std::fabs(det) > 1e-30) || !std::isfinite(det))
        return false;
    for (int i = 0; i < 16; i++)
        inv[i] /= det;
    return true;
}

} // namespace

bool zr_views_unproject(const ZrViewParams *view, float x, float y, uint32_t depth, float out[3], float *distance) {
    if (!view || std::fabs(view->screen_scale[0]) < 1e-12f || std::fabs(view->screen_scale[1]) < 1e-12f ||
        std::fabs(view->screen_scale[2]) < 1e-12f)
        return false;
    /* clip = (point, 1) * M with M stored by rows, then the divide by w and the screen's scale and
     * offset, so that (point, 1) is w * (ndc, 1) * M^-1. Pixel (0, 0) is the drawing coordinate of
     * the target's top left pixel. */
    double m[16], inv[16];
    for (int i = 0; i < 16; i++)
        m[i] = view->clip_matrix[i];
    if (!invert(m, inv))
        return false;
    const double ndc[4] = {(x + view->draw_origin[0] - view->screen_offset[0]) / view->screen_scale[0],
                           (y + view->draw_origin[1] - view->screen_offset[1]) / view->screen_scale[1],
                           (static_cast<double>(depth) - view->screen_offset[2]) / view->screen_scale[2], 1.0};
    double q[4];
    for (int j = 0; j < 4; j++)
        q[j] = ndc[0] * inv[j] + ndc[1] * inv[4 + j] + ndc[2] * inv[8 + j] + ndc[3] * inv[12 + j];
    if (!(std::fabs(q[3]) > 1e-30))
        return false;
    for (int i = 0; i < 3; i++)
        out[i] = static_cast<float>(q[i] / q[3]);
    /* The distance: clip w of the point found. */
    const double w = out[0] * m[3] + out[1] * m[7] + out[2] * m[11] + m[15];
    if (distance)
        *distance = static_cast<float>(w);
    return w > 0 && std::isfinite(w);
}

int zr_views_pick(ZrContext *c, int x, int y, ZrViewPick *out) {
    *out = ZrViewPick{};
    out->draw = -1;
    out->over = -1;
    zr_views::State *s = zr_frame_views(c);
    if (!s)
        return Z_ERROR_UNSUPPORTED;
    if (x < 0 || y < 0 || x >= s->space || y >= ZR_GAME_HEIGHT)
        return Z_ERROR_RANGE;
    /* The executing thread is idle after this, and no frame comes before the caller returns. */
    zr_context_finish(c);
    std::lock_guard<std::mutex> lock(s->kept_mutex);
    if (!s->has_kept)
        return Z_ERROR_UNSUPPORTED;
    if (!s->pick_ready || s->pick_generation != s->kept_generation) {
        s->pick_ready = zr_views::render_pick(*s);
        s->pick_generation = s->kept_generation;
    }
    if (!s->pick_ready)
        return Z_ERROR_UNSUPPORTED;
    out->frame = s->kept.frame;
    /* x and y stay pixels of the game's picture: the target pixel that samples that point. */
    const size_t at = zr_views::pixel_at(*s, x, y);
    /* An effect on top (a copy of the picture drawn over it, often over the whole screen) is
     * named apart, and the draw is the one under it. */
    const int top = zr_views::id_of(&s->pick_id_pixels[at]);
    const int base = zr_views::id_of(&s->pick_base_pixels[at]);
    out->draw = base >= 0 ? base : top;
    out->over = top != out->draw ? top : -1;
    const uint8_t *packed = &s->pick_depth_pixels[at];
    const uint32_t depth = static_cast<uint32_t>(packed[0]) << 16 | static_cast<uint32_t>(packed[1]) << 8 | packed[2];
    if (depth == 0)
        return Z_OK;
    out->has_depth = true;
    out->depth = depth;
    /* The frame's first scene view with a perspective projection, else its first with a depth. */
    const ZrViewParams *best = nullptr;
    for (const ZrViewParams &v : s->kept.views) {
        ZrViewDepthMapping m;
        if (!zr_views_depth_mapping(v.clip_matrix, v.screen_scale[2], v.screen_offset[2], &m))
            continue;
        if (m.linear) {
            best = &v;
            break;
        }
        if (!best)
            best = &v;
    }
    if (best)
        out->has_point = zr_views_unproject(best, static_cast<float>(x), static_cast<float>(y), depth, out->point,
                                            &out->distance);
    return Z_OK;
}

void zr_views_set_highlight(ZrContext *c, int draw) {
    zr_views::State *s = zr_frame_views(c);
    if (!s)
        return;
    std::lock_guard<std::mutex> kept_lock(s->kept_mutex);
    std::lock_guard<std::mutex> mark_lock(s->mark_mutex);
    zr_views::State::Mark &m = s->mark;
    m = zr_views::State::Mark{};
    if (draw < 0 || !s->has_kept)
        return;
    int n = 0;
    for (const zr_views::Record &r : s->kept.records) {
        if (r.op != zr_views::Op::Draw || n++ != draw)
            continue;
        m.on = true;
        m.draw = draw;
        m.generation = s->kept_generation;
        m.tag = r.tag;
        if (r.kind == ZR_DRAW_KIND_SCENE && r.item >= 0 && static_cast<size_t>(r.item) < s->kept.items.size()) {
            m.scene = true;
            m.item = s->kept.items[static_cast<size_t>(r.item)];
        }
        return;
    }
}

int zr_views_highlighted(ZrContext *c) {
    zr_views::State *s = zr_frame_views(c);
    if (!s)
        return -1;
    std::lock_guard<std::mutex> kept_lock(s->kept_mutex);
    std::lock_guard<std::mutex> mark_lock(s->mark_mutex);
    std::vector<int> draws;
    zr_views::marked_draws(*s, draws);
    return draws.empty() ? -1 : draws.front();
}
