/* Debug drawing in the game's world (zohar/zdbg_world.h): the layers, the projection with its
 * clipping, the drawing into the overlay's background, the panel base.world and the actions
 * world.layer and world.labels. */
#include "zohar/zdbg_world.h"

#include "zdbg_world_internal.h"
#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zstr.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {

struct Layer {
    std::string id, title_key, help_key;
    void (*emit)(void *) = nullptr;
    void *user = nullptr;
    const char *(*unavailable)(void *) = nullptr;
    void (*describe)(void *, uint64_t, char *, size_t) = nullptr;
    ZdbgWorldStats last = {};
};

/* A shape under the pixel of a pick. */
struct Hit {
    size_t layer = 0;
    uint64_t tag = 0;
    float distance = 0, area = 0;
};

/* What a pick looks for, while the layers run through it. */
struct Pick {
    float x = 0, y = 0, radius = 4;
    size_t layer = 0;
    uint64_t tag = 0;
    std::vector<Hit> hits;
};

std::vector<Layer> g_layers;
std::map<std::string, bool> g_switches; /* by id, also for layers not added yet */
bool g_labels = true;
/* Shapes hidden by the scene in front of them (zdbg_world_set_hidden_by_walls), and what the last
 * overlay frame gave the renderer for that. */
bool g_hidden_by_walls = false;
std::vector<ZrDebugVertex> g_lines, g_fills;
ZrDebugGeometry g_geometry = {};
bool g_geometry_ready = false;
ZdbgWorldViewSource g_source = nullptr;
void *g_source_user = nullptr;
void (*g_panel_extra)(void *) = nullptr;
void *g_panel_extra_user = nullptr;

/* What the primitives of one layer go through while its emit runs. */
struct Pass {
    bool has_view = false;
    ZdbgWorldView view = {};
    ImDrawList *list = nullptr;        /* null while measuring */
    bool geometry = false;             /* lines and fills go to the renderer's geometry, not to list */
    float x = 0, y = 0, sx = 1, sy = 1; /* game picture pixel to overlay coordinates */
    ZdbgWorldStats *stats = nullptr;
    Pick *pick = nullptr; /* a pick: the shapes are tested against its pixel, not drawn */
};
Pass *g_pass = nullptr;

/* The smallest w a clipped point keeps, so that the divide stays finite. */
const float kMinW = 1.0e-5f;
const int kMaxPolygon = 16;
/* The polygon clipper adds at most one point per plane. */
const int kClipPoints = kMaxPolygon + 4;
const float kLineWidth = 1.5f;

bool switch_of(const std::string &id) {
    auto it = g_switches.find(id);
    return it != g_switches.end() && it->second;
}

Layer *find_layer(const char *id) {
    for (Layer &layer : g_layers) {
        if (layer.id == id)
            return &layer;
    }
    return nullptr;
}

/* ---- Projection and clipping ---- */

struct Clip {
    float v[4];
};

Clip to_clip(const ZdbgWorldView &view, const float p[3]) {
    const float *m = view.m;
    Clip c;
    for (int i = 0; i < 4; i++)
        c.v[i] = m[i] * p[0] + m[4 + i] * p[1] + m[8 + i] * p[2] + m[12 + i];
    return c;
}

/* The signed distance of a clip point to plane k, inside when not negative: w above its least
 * value, then the near and far planes of z. */
float plane_distance(const Clip &c, int k) {
    switch (k) {
    case 0: return c.v[3] - kMinW;
    case 1: return c.v[3] + c.v[2];
    default: return c.v[3] - c.v[2];
    }
}

Clip lerp(const Clip &a, const Clip &b, float t) {
    Clip c;
    for (int i = 0; i < 4; i++)
        c.v[i] = a.v[i] + (b.v[i] - a.v[i]) * t;
    return c;
}

/* Cuts the segment to the part inside every plane. False when nothing is left. */
bool clip_segment(Clip &a, Clip &b) {
    for (int k = 0; k < 3; k++) {
        float da = plane_distance(a, k), db = plane_distance(b, k);
        /* Written so that a value that is not a number counts as outside. */
        if (!(da >= 0) && !(db >= 0))
            return false;
        if (!(da >= 0))
            a = lerp(a, b, da / (da - db));
        else if (!(db >= 0))
            b = lerp(a, b, da / (da - db));
    }
    return true;
}

/* Sutherland-Hodgman against the three planes. Returns the number of points left. */
int clip_polygon(Clip *points, int count) {
    Clip work[kClipPoints];
    for (int k = 0; k < 3 && count > 0; k++) {
        int out = 0;
        for (int i = 0; i < count; i++) {
            const Clip &a = points[i];
            const Clip &b = points[(i + 1) % count];
            float da = plane_distance(a, k), db = plane_distance(b, k);
            bool ina = da >= 0, inb = db >= 0;
            if (ina && out < kClipPoints)
                work[out++] = a;
            if (ina != inb && out < kClipPoints && std::isfinite(da) && std::isfinite(db))
                work[out++] = lerp(a, b, da / (da - db));
        }
        for (int i = 0; i < out; i++)
            points[i] = work[i];
        count = out;
    }
    return count;
}

/* The game picture's pixel of a clipped point. */
void to_pixel(const ZdbgWorldView &view, const Clip &c, float out[2]) {
    float q = 1.0f / c.v[3];
    out[0] = c.v[0] * q * view.scale[0] + view.offset[0];
    out[1] = c.v[1] * q * view.scale[1] + view.offset[1];
}

ImVec2 to_overlay(const Pass &pass, const float pixel[2]) {
    return ImVec2(pass.x + pixel[0] * pass.sx, pass.y + pixel[1] * pass.sy);
}

/* A clipped point as a vertex of the renderer's geometry: the pixel and z / w. */
ZrDebugVertex to_vertex(const ZdbgWorldView &view, const Clip &c, uint32_t rgba) {
    float pixel[2];
    to_pixel(view, c, pixel);
    ZrDebugVertex v;
    v.x = pixel[0];
    v.y = pixel[1];
    v.z = c.v[2] / c.v[3];
    v.rgba = rgba;
    return v;
}

/* The view now, from the game. */
bool fetch_view(ZdbgWorldView *out) {
    if (!g_source)
        return false;
    *out = ZdbgWorldView{};
    if (!g_source(g_source_user, out))
        return false;
    return out->width > 0 && out->height > 0;
}

/* ---- Picking ---- */

void add_hit(Pass &pass, float distance, float area) {
    Pick &p = *pass.pick;
    Hit hit;
    hit.layer = p.layer;
    hit.tag = p.tag;
    hit.distance = distance;
    hit.area = area;
    p.hits.push_back(hit);
}

/* A clipped segment near the pick's pixel: the distance along the view at its nearest point,
 * from 1 / w that goes evenly across the picture. */
void pick_segment(Pass &pass, const Clip &a, const Clip &b) {
    float pa[2], pb[2];
    to_pixel(pass.view, a, pa);
    to_pixel(pass.view, b, pb);
    const float dx = pb[0] - pa[0], dy = pb[1] - pa[1];
    const float length2 = dx * dx + dy * dy;
    float t = length2 > 1e-12f ? ((pass.pick->x - pa[0]) * dx + (pass.pick->y - pa[1]) * dy) / length2 : 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    const float nx = pa[0] + dx * t - pass.pick->x, ny = pa[1] + dy * t - pass.pick->y;
    if (nx * nx + ny * ny > pass.pick->radius * pass.pick->radius)
        return;
    const float inverse = (1.0f - t) / a.v[3] + t / b.v[3];
    add_hit(pass, inverse > 0 ? 1.0f / inverse : a.v[3], 0.0f);
}

/* A clipped convex polygon that covers the pick's pixel: the distance along the view there, from
 * the triangle of its fan that holds the pixel. */
void pick_polygon(Pass &pass, const Clip *points, int count) {
    if (count < 3)
        return;
    float pixel[kClipPoints][2];
    for (int i = 0; i < count; i++)
        to_pixel(pass.view, points[i], pixel[i]);
    float area = 0;
    for (int i = 0; i < count; i++) {
        const float *a = pixel[i], *b = pixel[(i + 1) % count];
        area += a[0] * b[1] - b[0] * a[1];
    }
    area = std::fabs(area) * 0.5f;
    const float x = pass.pick->x, y = pass.pick->y;
    for (int i = 1; i + 1 < count; i++) {
        const float *a = pixel[0], *b = pixel[i], *c = pixel[i + 1];
        const float d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1]);
        if (std::fabs(d) < 1e-9f)
            continue;
        const float u = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / d;
        const float v = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / d;
        const float w = 1.0f - u - v;
        if (u < 0 || v < 0 || w < 0)
            continue;
        const float inverse = u / points[0].v[3] + v / points[i].v[3] + w / points[i + 1].v[3];
        add_hit(pass, inverse > 0 ? 1.0f / inverse : points[0].v[3], area);
        return;
    }
}

/* One segment: counted, clipped and drawn. Returns whether a part is in view. */
bool segment(Pass &pass, const float a[3], const float b[3], uint32_t rgba) {
    if (!pass.has_view)
        return false;
    Clip ca = to_clip(pass.view, a), cb = to_clip(pass.view, b);
    if (!clip_segment(ca, cb))
        return false;
    if (pass.pick) {
        pick_segment(pass, ca, cb);
    } else if (pass.geometry) {
        g_lines.push_back(to_vertex(pass.view, ca, rgba));
        g_lines.push_back(to_vertex(pass.view, cb, rgba));
    } else if (pass.list) {
        float pa[2], pb[2];
        to_pixel(pass.view, ca, pa);
        to_pixel(pass.view, cb, pb);
        pass.list->AddLine(to_overlay(pass, pa), to_overlay(pass, pb), rgba, kLineWidth);
    }
    return true;
}

void count(Pass &pass, bool drawn) {
    pass.stats->submitted++;
    if (drawn)
        pass.stats->drawn++;
}

/* Runs one layer's emit in a pass. */
void run_layer(Layer &layer, Pass &pass) {
    ZdbgWorldStats stats = {};
    pass.stats = &stats;
    g_pass = &pass;
    layer.emit(layer.user);
    g_pass = nullptr;
    layer.last = stats;
}

/* ---- The panel and the actions ---- */

void draw_panel(void *) {
    zdbg_text_wrapped("%s", zstr_get("world.intro"));
    if (zdbg_button(zstr_get("world.all_on")))
        zdbg_action_request("world.layer name=all on=1");
    zdbg_same_line();
    if (zdbg_button(zstr_get("world.all_off")))
        zdbg_action_request("world.layer name=all on=0");
    zdbg_same_line();
    bool labels = g_labels;
    if (zdbg_checkbox(zstr_get("world.labels"), &labels)) {
        char line[64];
        std::snprintf(line, sizeof(line), "world.labels on=%d", labels ? 1 : 0);
        zdbg_action_request(line);
    }
    /* On top of everything, or hidden by the scene in front of them. */
    bool hidden = g_hidden_by_walls;
    if (zdbg_checkbox(zstr_get("world.hidden_by_walls"), &hidden)) {
        char line[64];
        std::snprintf(line, sizeof(line), "world.depth on=%d", hidden ? 1 : 0);
        zdbg_action_request(line);
    }
    zdbg_same_line();
    zdbg_help_mark(zstr_get("world.hidden_by_walls.help"));
    zdbg_separator();
    if (g_layers.empty())
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", zstr_get("world.none"));
    for (size_t i = 0; i < g_layers.size(); i++) {
        const Layer &layer = g_layers[i];
        zdbg_push_id(static_cast<int>(i));
        bool on = switch_of(layer.id);
        if (zdbg_checkbox(zstr_get(layer.title_key.c_str()), &on)) {
            char line[160];
            std::snprintf(line, sizeof(line), "world.layer name=%s on=%d", layer.id.c_str(), on ? 1 : 0);
            zdbg_action_request(line);
        }
        if (!layer.help_key.empty()) {
            zdbg_same_line();
            zdbg_help_mark(zstr_get(layer.help_key.c_str()));
        }
        const char *why = layer.unavailable ? layer.unavailable(layer.user) : nullptr;
        if (why) {
            zdbg_text_state(ZDBG_STATE_INACTIVE, "    %s", zstr_get(why));
        } else if (on) {
            char submitted[16], drawn[16];
            const char *args[2] = {submitted, drawn};
            char text[160];
            std::snprintf(submitted, sizeof(submitted), "%d", layer.last.submitted);
            std::snprintf(drawn, sizeof(drawn), "%d", layer.last.drawn);
            zstr_format(text, sizeof(text), "world.figures", args, 2);
            zdbg_text_state(layer.last.submitted > 0 ? ZDBG_STATE_PLAIN : ZDBG_STATE_WARNING, "    %s", text);
        }
        zdbg_pop_id();
    }
    if (g_panel_extra) {
        zdbg_separator();
        g_panel_extra(g_panel_extra_user);
    }
}

int layer_choices(void *, ZdbgChoice *out, int max) {
    int n = 0;
    if (n < max)
        out[n] = {-1, "all", zstr_get("world.all")};
    n++;
    for (size_t i = 0; i < g_layers.size(); i++, n++) {
        if (n < max)
            out[n] = {static_cast<int>(i), g_layers[i].id.c_str(), zstr_get(g_layers[i].title_key.c_str())};
    }
    return n;
}

int run_layer_switch(void *, const int *values, const char *const *texts, char *result, size_t size) {
    bool on = values[1] != 0;
    const char *args[1];
    if (values[0] == -1) {
        zdbg_world_layer_set("all", on);
        zstr_format(result, size, on ? "world.done.all_on" : "world.done.all_off", nullptr, 0);
        return Z_OK;
    }
    if (values[0] < 0 || values[0] >= static_cast<int>(g_layers.size())) {
        args[0] = texts[0];
        zstr_format(result, size, "world.done.unknown", args, 1);
        return Z_ERROR_NOT_FOUND;
    }
    const Layer &layer = g_layers[static_cast<size_t>(values[0])];
    zdbg_world_layer_set(layer.id.c_str(), on);
    args[0] = zstr_get(layer.title_key.c_str());
    zstr_format(result, size, on ? "world.done.on" : "world.done.off", args, 1);
    return Z_OK;
}

int run_labels(void *, const int *values, const char *const *, char *result, size_t size) {
    g_labels = values[0] != 0;
    zstr_format(result, size, g_labels ? "world.done.labels_on" : "world.done.labels_off", nullptr, 0);
    return Z_OK;
}

int run_depth(void *, const int *values, const char *const *, char *result, size_t size) {
    g_hidden_by_walls = values[0] != 0;
    zstr_format(result, size, g_hidden_by_walls ? "world.done.hidden_by_walls" : "world.done.on_top", nullptr, 0);
    return Z_OK;
}

} // namespace

/* ---- Public calls ---- */

void zdbg_world_set_view_source(ZdbgWorldViewSource source, void *user) {
    g_source = source;
    g_source_user = user;
}

void zdbg_world_set_panel_extra(void (*draw)(void *user), void *user) {
    g_panel_extra = draw;
    g_panel_extra_user = user;
}

void zdbg_add_world_layer(const ZdbgWorldLayerDesc *desc) {
    if (!desc || !desc->id || !desc->emit)
        return;
    Layer layer;
    layer.id = desc->id;
    layer.title_key = desc->title_key ? desc->title_key : desc->id;
    layer.help_key = desc->help_key ? desc->help_key : "";
    layer.emit = desc->emit;
    layer.user = desc->user;
    layer.unavailable = desc->unavailable;
    layer.describe = desc->describe;
    if (Layer *existing = find_layer(desc->id))
        *existing = layer;
    else
        g_layers.push_back(layer);
}

int zdbg_world_layer_set(const char *id, bool on) {
    if (!id)
        return Z_ERROR_INVALID_ARGUMENT;
    if (!std::strcmp(id, "all")) {
        for (const Layer &layer : g_layers)
            g_switches[layer.id] = on;
        return Z_OK;
    }
    g_switches[id] = on;
    return find_layer(id) ? Z_OK : Z_ERROR_NOT_FOUND;
}

bool zdbg_world_layer_on(const char *id) {
    return id && switch_of(id);
}

bool zdbg_world_any_on(void) {
    for (const Layer &layer : g_layers) {
        if (switch_of(layer.id))
            return true;
    }
    return false;
}

void zdbg_world_set_labels(bool on) {
    g_labels = on;
}

bool zdbg_world_labels(void) {
    return g_labels;
}

void zdbg_world_set_hidden_by_walls(bool on) {
    g_hidden_by_walls = on;
}

bool zdbg_world_hidden_by_walls(void) {
    return g_hidden_by_walls;
}

const ZrDebugGeometry *zdbg_world_geometry(void) {
    if (!g_geometry_ready || (g_lines.empty() && g_fills.empty()))
        return nullptr;
    g_geometry.lines = g_lines.data();
    g_geometry.line_vertices = static_cast<int>(g_lines.size());
    g_geometry.triangles = g_fills.data();
    g_geometry.triangle_vertices = static_cast<int>(g_fills.size());
    g_geometry.depth_test = true;
    return &g_geometry;
}

int zdbg_world_layer_count(void) {
    return static_cast<int>(g_layers.size());
}

bool zdbg_world_layer_info(int index, const char **id, bool *on, ZdbgWorldStats *last) {
    if (index < 0 || index >= static_cast<int>(g_layers.size()))
        return false;
    const Layer &layer = g_layers[static_cast<size_t>(index)];
    if (id)
        *id = layer.id.c_str();
    if (on)
        *on = switch_of(layer.id);
    if (last)
        *last = layer.last;
    return true;
}

int zdbg_world_layer_measure(const char *id, ZdbgWorldStats *out) {
    Layer *layer = id ? find_layer(id) : nullptr;
    if (!layer)
        return Z_ERROR_NOT_FOUND;
    if (layer->unavailable && layer->unavailable(layer->user)) {
        if (out)
            *out = ZdbgWorldStats{};
        return Z_ERROR_UNSUPPORTED;
    }
    Pass pass;
    pass.has_view = fetch_view(&pass.view);
    run_layer(*layer, pass);
    if (out)
        *out = layer->last;
    return Z_OK;
}

void zdbg_world_line(const float a[3], const float b[3], uint32_t rgba) {
    if (!g_pass)
        return;
    count(*g_pass, segment(*g_pass, a, b, rgba));
}

void zdbg_world_polygon(const float *points, int n, bool closed, uint32_t rgba) {
    if (!g_pass || !points || n < 2)
        return;
    if (n > kMaxPolygon)
        n = kMaxPolygon;
    bool drawn = false;
    int edges = closed ? n : n - 1;
    for (int i = 0; i < edges; i++)
        drawn = segment(*g_pass, points + 3 * i, points + 3 * ((i + 1) % n), rgba) || drawn;
    count(*g_pass, drawn);
}

void zdbg_world_convex(const float *points, int n, uint32_t rgba, uint32_t fill_rgba) {
    if (!g_pass || !points || n < 3)
        return;
    Pass &pass = *g_pass;
    if (n > kMaxPolygon)
        n = kMaxPolygon;
    bool drawn = false;
    if (fill_rgba != 0 && pass.has_view) {
        Clip clipped[kClipPoints];
        for (int i = 0; i < n; i++)
            clipped[i] = to_clip(pass.view, points + 3 * i);
        int left = clip_polygon(clipped, n);
        if (left >= 3) {
            drawn = true;
            if (pass.pick) {
                pick_polygon(pass, clipped, left);
            } else if (pass.geometry) {
                /* A fan of triangles from the first point. */
                for (int i = 1; i + 1 < left; i++) {
                    g_fills.push_back(to_vertex(pass.view, clipped[0], fill_rgba));
                    g_fills.push_back(to_vertex(pass.view, clipped[i], fill_rgba));
                    g_fills.push_back(to_vertex(pass.view, clipped[i + 1], fill_rgba));
                }
            } else if (pass.list) {
                ImVec2 screen[kClipPoints];
                for (int i = 0; i < left; i++) {
                    float pixel[2];
                    to_pixel(pass.view, clipped[i], pixel);
                    screen[i] = to_overlay(pass, pixel);
                }
                /* The fill takes no anti-aliased fringe, which would go to the wrong side of a
                 * polygon wound the other way. */
                ImDrawListFlags flags = pass.list->Flags;
                pass.list->Flags &= ~ImDrawListFlags_AntiAliasedFill;
                pass.list->AddConvexPolyFilled(screen, left, fill_rgba);
                pass.list->Flags = flags;
            }
        }
    }
    if (rgba != 0) {
        for (int i = 0; i < n; i++)
            drawn = segment(pass, points + 3 * i, points + 3 * ((i + 1) % n), rgba) || drawn;
    }
    count(pass, drawn);
}

void zdbg_world_triangle(const float a[3], const float b[3], const float c[3], uint32_t rgba, uint32_t fill_rgba) {
    float points[9];
    std::memcpy(points, a, sizeof(float) * 3);
    std::memcpy(points + 3, b, sizeof(float) * 3);
    std::memcpy(points + 6, c, sizeof(float) * 3);
    zdbg_world_convex(points, 3, rgba, fill_rgba);
}

void zdbg_world_box(const float low[3], const float high[3], uint32_t rgba) {
    if (!g_pass)
        return;
    float corner[8][3];
    for (int i = 0; i < 8; i++) {
        corner[i][0] = (i & 1) ? high[0] : low[0];
        corner[i][1] = (i & 2) ? high[1] : low[1];
        corner[i][2] = (i & 4) ? high[2] : low[2];
    }
    bool drawn = false;
    for (int i = 0; i < 8; i++) {
        for (int bit = 1; bit < 8; bit <<= 1) {
            if (!(i & bit))
                drawn = segment(*g_pass, corner[i], corner[i | bit], rgba) || drawn;
        }
    }
    count(*g_pass, drawn);
}

namespace {

bool circle_segments(Pass &pass, const float center[3], float radius, int axis, uint32_t rgba) {
    const int kSegments = 24;
    int u = axis == 0 ? 1 : 0, v = axis == 2 ? 1 : 2;
    bool drawn = false;
    float previous[3];
    /* A pick takes the inside of a ring on the ground too, as a fan of 8 sides. */
    if (pass.pick && pass.has_view && axis == 1) {
        const int kSides = 8;
        Clip ring[kClipPoints];
        for (int i = 0; i < kSides; i++) {
            float angle = 6.28318530718f * static_cast<float>(i) / kSides;
            float point[3] = {center[0], center[1], center[2]};
            point[u] += std::cos(angle) * radius;
            point[v] += std::sin(angle) * radius;
            ring[i] = to_clip(pass.view, point);
        }
        pick_polygon(pass, ring, clip_polygon(ring, kSides));
    }
    for (int i = 0; i <= kSegments; i++) {
        float angle = 6.28318530718f * static_cast<float>(i) / kSegments;
        float point[3] = {center[0], center[1], center[2]};
        point[u] += std::cos(angle) * radius;
        point[v] += std::sin(angle) * radius;
        if (i > 0)
            drawn = segment(pass, previous, point, rgba) || drawn;
        std::memcpy(previous, point, sizeof(previous));
    }
    return drawn;
}

} // namespace

void zdbg_world_circle(const float center[3], float radius, int axis, uint32_t rgba) {
    if (!g_pass)
        return;
    count(*g_pass, circle_segments(*g_pass, center, radius, axis < 0 || axis > 2 ? 1 : axis, rgba));
}

void zdbg_world_sphere(const float center[3], float radius, uint32_t rgba) {
    if (!g_pass)
        return;
    bool drawn = false;
    for (int axis = 0; axis < 3; axis++)
        drawn = circle_segments(*g_pass, center, radius, axis, rgba) || drawn;
    count(*g_pass, drawn);
}

void zdbg_world_text(const float at[3], uint32_t rgba, const char *format, ...) {
    if (!g_pass || !g_labels)
        return;
    Pass &pass = *g_pass;
    bool drawn = false;
    if (pass.has_view) {
        Clip c = to_clip(pass.view, at);
        drawn = plane_distance(c, 0) >= 0 && plane_distance(c, 1) >= 0 && plane_distance(c, 2) >= 0;
        if (drawn && pass.list) {
            char text[160];
            va_list args;
            va_start(args, format);
            std::vsnprintf(text, sizeof(text), format, args);
            va_end(args);
            float pixel[2];
            to_pixel(pass.view, c, pixel);
            ImVec2 p = to_overlay(pass, pixel);
            ImVec2 size = ImGui::CalcTextSize(text);
            p.x -= size.x * 0.5f;
            p.y -= size.y * 0.5f;
            pass.list->AddRectFilled(ImVec2(p.x - 2, p.y - 1), ImVec2(p.x + size.x + 2, p.y + size.y + 1),
                                     IM_COL32(0, 0, 0, 150), 2.0f);
            pass.list->AddText(p, rgba | 0xFF000000u, text);
        }
    }
    count(pass, drawn);
    if (drawn)
        pass.stats->labels++;
}

void zdbg_world_pick_tag(uint64_t tag) {
    if (g_pass && g_pass->pick)
        g_pass->pick->tag = tag;
}

int zdbg_world_pick(float x, float y, float radius, ZdbgWorldHit *out, int max) {
    Pass pass;
    pass.has_view = fetch_view(&pass.view);
    if (!pass.has_view)
        return 0;
    Pick pick;
    pick.x = x;
    pick.y = y;
    pick.radius = radius > 0 ? radius : 4.0f;
    pass.pick = &pick;
    for (size_t i = 0; i < g_layers.size(); i++) {
        Layer &layer = g_layers[i];
        if (!switch_of(layer.id) || (layer.unavailable && layer.unavailable(layer.user)))
            continue;
        pick.layer = i;
        pick.tag = 0;
        ZdbgWorldStats stats = {};
        pass.stats = &stats;
        g_pass = &pass;
        layer.emit(layer.user);
        g_pass = nullptr;
    }
    /* Nearest first, and of two at about the same distance (~2% logarithmic bucket) the smaller
     * shape. Using a per-hit key ensures strict weak ordering. */
    auto distance_bucket = [](float d) -> int64_t {
        if (!std::isfinite(d))
            return std::numeric_limits<int64_t>::max();
        if (d <= 0.0f)
            return std::numeric_limits<int64_t>::min();
        return static_cast<int64_t>(std::floor(std::log(static_cast<double>(d)) / std::log(1.02)));
    };
    std::stable_sort(pick.hits.begin(), pick.hits.end(), [&](const Hit &a, const Hit &b) {
        const int64_t ba = distance_bucket(a.distance);
        const int64_t bb = distance_bucket(b.distance);
        if (ba != bb)
            return ba < bb;
        const bool fa = std::isfinite(a.area);
        const bool fb = std::isfinite(b.area);
        if (fa != fb)
            return fa;
        return fa && a.area < b.area;
    });
    int n = 0;
    std::vector<std::pair<size_t, uint64_t>> seen;
    for (const Hit &hit : pick.hits) {
        const std::pair<size_t, uint64_t> key(hit.layer, hit.tag);
        if (std::find(seen.begin(), seen.end(), key) != seen.end())
            continue;
        seen.push_back(key);
        if (n < max && out) {
            const Layer &layer = g_layers[hit.layer];
            ZdbgWorldHit &o = out[n];
            o = ZdbgWorldHit{};
            o.layer = layer.id.c_str();
            o.tag = hit.tag;
            o.distance = hit.distance;
            o.area = hit.area;
            if (layer.describe)
                layer.describe(layer.user, hit.tag, o.text, sizeof(o.text));
            if (!o.text[0])
                std::snprintf(o.text, sizeof(o.text), "%s", zstr_get(layer.title_key.c_str()));
        }
        n++;
    }
    return n;
}

bool zdbg_world_project(const float point[3], float out[2]) {
    ZdbgWorldView view;
    if (!fetch_view(&view))
        return false;
    Clip c = to_clip(view, point);
    if (!(plane_distance(c, 0) >= 0 && plane_distance(c, 1) >= 0 && plane_distance(c, 2) >= 0))
        return false;
    to_pixel(view, c, out);
    return true;
}

bool zdbg_world_clip_line(const float a[3], const float b[3], float out[4]) {
    ZdbgWorldView view;
    if (!fetch_view(&view))
        return false;
    Clip ca = to_clip(view, a), cb = to_clip(view, b);
    if (!clip_segment(ca, cb))
        return false;
    to_pixel(view, ca, out);
    to_pixel(view, cb, out + 2);
    return true;
}

void zdbg_world_draw_overlay(ImDrawList *list, float x, float y, float width, float height) {
    g_lines.clear();
    g_fills.clear();
    g_geometry_ready = false;
    if (!list || !zdbg_world_any_on())
        return;
    Pass pass;
    pass.has_view = fetch_view(&pass.view);
    if (!pass.has_view)
        return;
    pass.list = list;
    pass.geometry = g_hidden_by_walls;
    if (pass.geometry) {
        std::memcpy(g_geometry.view_matrix, pass.view.m, sizeof(g_geometry.view_matrix));
        g_geometry_ready = true;
    }
    pass.x = x;
    pass.y = y;
    pass.sx = width / pass.view.width;
    pass.sy = height / pass.view.height;
    list->PushClipRect(ImVec2(x, y), ImVec2(x + width, y + height), true);
    for (Layer &layer : g_layers) {
        if (!switch_of(layer.id))
            continue;
        if (layer.unavailable && layer.unavailable(layer.user)) {
            layer.last = ZdbgWorldStats{};
            continue;
        }
        run_layer(layer, pass);
    }
    list->PopClipRect();
}

void zdbg_world_register(void) {
    ZdbgPanelDesc panel = {};
    panel.id = "base.world";
    panel.title_key = "world.title";
    panel.group = ZDBG_GROUP_TEST;
    panel.audience = ZDBG_FOR_TESTER;
    panel.help_key = "world.help";
    panel.draw = draw_panel;
    zdbg_add_panel(&panel);

    static const ZdbgParam kLayerParams[] = {{"name", ZDBG_PARAM_CHOICE, 0, 0, -1, layer_choices},
                                             {"on", ZDBG_PARAM_BOOL, 0, 0, 1, nullptr}};
    ZdbgActionDesc action = {};
    action.id = "world.layer";
    action.label_key = "world.action.layer";
    action.help_key = "world.action.layer.help";
    action.audience = ZDBG_FOR_TESTER;
    action.params = kLayerParams;
    action.param_count = 2;
    action.run = run_layer_switch;
    zdbg_add_action(&action);

    static const ZdbgParam kLabelParams[] = {{"on", ZDBG_PARAM_BOOL, 0, 0, 1, nullptr}};
    action = ZdbgActionDesc{};
    action.id = "world.labels";
    action.label_key = "world.action.labels";
    action.help_key = "world.action.labels.help";
    action.audience = ZDBG_FOR_TESTER;
    action.params = kLabelParams;
    action.param_count = 1;
    action.run = run_labels;
    zdbg_add_action(&action);

    action = ZdbgActionDesc{};
    action.id = "world.depth";
    action.label_key = "world.action.depth";
    action.help_key = "world.action.depth.help";
    action.audience = ZDBG_FOR_TESTER;
    action.params = kLabelParams;
    action.param_count = 1;
    action.run = run_depth;
    zdbg_add_action(&action);
}

void zdbg_world_clear(void) {
    g_layers.clear();
    g_switches.clear();
    g_labels = true;
    g_hidden_by_walls = false;
    g_lines.clear();
    g_fills.clear();
    g_geometry_ready = false;
    g_source = nullptr;
    g_source_user = nullptr;
    g_panel_extra = nullptr;
    g_panel_extra_user = nullptr;
}
