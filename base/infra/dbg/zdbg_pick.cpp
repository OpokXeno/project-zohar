/* The pick tool (zohar/zdbg_pick.h): picks in the kept frame and the world layers, the panel
 * base.pick and the actions pick.at, pick.clear and pick.arm. */
#include "zohar/zdbg_pick.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"
#include "zohar/zstr.h"

#include <imgui.h>

#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace {

/* Frames to wait after the tool comes into use before a pick: the game enters its models in one
 * round of its threads and the renderer draws them in the next, so the frame after two rounds is
 * the first whose draws all carry their owners. One more for a frame in flight. */
const uint64_t kSettleFrames = 3;
/* Turns without a frame after which a waiting pick takes what there is (a paused game). */
const int kPatientTurns = 20;
/* A line of a world layer within this many pixels of the game picture is under the pointer. */
const float kLineRadius = 4.0f;

struct Pending {
    bool on = false;
    float x = 0, y = 0;
    bool log = true; /* write the result to the log */
    int turns = 0;
};

struct Tool {
    ZrContext *render = nullptr;
    ZdbgPickGame game = {};
    bool armed = false;
    bool hover = true;      /* the preview under the pointer while armed */
    uint64_t turn = 0;      /* zdbg_pick_turn calls */
    uint64_t panel_turn = 0; /* the turn the panel was drawn last, 0 for never */
    bool in_use = false;
    uint64_t in_use_since = 0; /* zr_context_frames when it came into use */
    Pending pending;
    ZdbgPickResult result = {};
    /* The preview. */
    bool hover_asked = false;
    float hover_x = -1, hover_y = -1;
    std::string hover_text;
};

Tool g;

int channel() {
    static int c = zlog_channel("pick");
    return c;
}

const char *text(const char *key) {
    return zstr_get(key);
}

const char *family_name(int family) {
    static const char *const kKeys[ZR_FAMILY_COUNT] = {"views.family.0", "views.family.1", "views.family.2",
                                                         "views.family.3", "views.family.4", "views.family.5",
                                                         "views.family.6", "views.family.7"};
    return family >= 0 && family < ZR_FAMILY_COUNT ? zstr_get(kKeys[family]) : "";
}

const char *const kKindKeys[ZR_DRAW_KINDS] = {"views.kind.2d", "views.kind.scene", "views.kind.effect"};
const char *const kLayerKeys[ZR_LAYER_COUNT] = {"views.layer.scene", "views.layer.effects", "views.layer.interface",
                                                "views.layer.post"};
const char *const kClassKeys[ZR_VIEW_CLASSES] = {
    "views.class.opaque", "views.class.no_depth_write", "views.class.alpha_test", "views.class.blend",
    "views.class.add",    "views.class.subtract",       "views.class.other",
};

std::string format(const char *f, ...) ZOHAR_PRINTF(1, 2);
std::string format(const char *f, ...) {
    char line[512];
    va_list args;
    va_start(args, f);
    std::vsnprintf(line, sizeof(line), f, args);
    va_end(args);
    return line;
}

/* The rows that tell a picked draw: a label key and the value. */
using Rows = std::vector<std::pair<const char *, std::string>>;

void draw_rows(const ZdbgPickResult &r, Rows &rows) {
    const ZrViewDrawInfo &info = r.info;
    if (info.kind == ZR_DRAW_KIND_SCENE && info.family >= 0)
        rows.emplace_back("pick.row.kind", format("%s, %s %d", text(kKindKeys[info.kind]), family_name(info.family),
                                                  info.family));
    else
        rows.emplace_back("pick.row.kind", text(kKindKeys[info.kind % ZR_DRAW_KINDS]));
    rows.emplace_back("pick.row.layer", text(kLayerKeys[info.layer % ZR_LAYER_COUNT]));
    rows.emplace_back("pick.row.draw", format("%d / %d", r.draw + 1, r.draws));
    if (info.has_item) {
        const ZrSceneItemRecord &it = info.item;
        rows.emplace_back("pick.row.model", format("%s", it.model_name));
        rows.emplace_back("pick.row.block", format("%u %s", it.block, it.block_name));
        rows.emplace_back("pick.row.key", format("%016" PRIx64 ", pass %u, variant %u", it.key,
                                                      static_cast<unsigned>(it.pass), static_cast<unsigned>(it.variant)));
    }
    std::string texture;
    switch (info.texture_kind) {
    case ZR_TEXTURE_IMAGE:
        texture = format("%s, %d x %d", text("views.texture.image"), info.texture_width, info.texture_height);
        if (info.has_item && info.item.image != ZR_IMAGE_NONE)
            texture += format(", %s %u", text("pick.image"), info.item.image);
        if (info.has_item && info.item.has_texture_set) {
            const uint8_t *k = info.item.texture_set_key;
            texture += format(", %s %02x%02x%02x%02x%02x%02x%02x%02x", text("pick.set"), k[0], k[1], k[2], k[3], k[4],
                              k[5], k[6], k[7]);
        }
        break;
    case ZR_TEXTURE_CAPTURE:
        texture = format("%s %d, %d x %d", text("views.texture.capture"), info.texture_slot, info.texture_width,
                         info.texture_height);
        break;
    case ZR_TEXTURE_AUX:
        texture = format("%s, %d x %d", text("views.texture.aux"), info.texture_width, info.texture_height);
        break;
    default: texture = text("views.texture.none"); break;
    }
    rows.emplace_back("pick.row.texture", texture);
    rows.emplace_back("pick.row.blend",
                      format("%s (%d %d %d %d)", text(kClassKeys[info.view_class % ZR_VIEW_CLASSES]), info.blend_a,
                             info.blend_b, info.blend_c, info.blend_d));
    static const char *const kDepthTests[4] = {"always", ">=", ">", "never"};
    rows.emplace_back("pick.row.depth", format("%s %s, %s %s", text("views.draw.test"), kDepthTests[info.depth_test & 3],
                                               text("views.draw.write"),
                                               text(info.depth_write ? "views.yes" : "views.no")));
    if (!info.has_item && info.tag)
        rows.emplace_back("pick.row.tag", format("%u", info.tag));
    if (r.over >= 0)
        rows.emplace_back("pick.row.over", format("%d%s%s", r.over + 1, r.over_game[0] ? ": " : "", r.over_game));
}

/* The whole result as lines for the log. */
void log_result(const ZdbgPickResult &r) {
    const int c = channel();
    zlog_write(c, ZLOG_INFO, "pixel %.0f %.0f, frame %" PRIu64 ", draw %d of %d", static_cast<double>(r.x),
               static_cast<double>(r.y), r.frame, r.has_draw ? r.draw : -1, r.draws);
    if (r.status != Z_OK)
        zlog_write(c, ZLOG_INFO, "%s", text("pick.no_frame"));
    if (r.has_draw) {
        Rows rows;
        draw_rows(r, rows);
        for (const auto &row : rows)
            zlog_write(c, ZLOG_INFO, "%s: %s", zstr_english(row.first), row.second.c_str());
    } else if (r.status == Z_OK) {
        zlog_write(c, ZLOG_INFO, "%s", text("pick.no_draw"));
    }
    /* The game's lines, one log line each. */
    const char *at = r.game;
    while (*at) {
        const char *end = std::strchr(at, '\n');
        const size_t n = end ? static_cast<size_t>(end - at) : std::strlen(at);
        if (n > 0)
            zlog_write(c, ZLOG_INFO, "game: %.*s", static_cast<int>(n), at);
        at += n + (end ? 1 : 0);
    }
    if (r.has_point)
        zlog_write(c, ZLOG_INFO, "point %.3f %.3f %.3f, distance %.3f", static_cast<double>(r.point[0]),
                   static_cast<double>(r.point[1]), static_cast<double>(r.point[2]), static_cast<double>(r.distance));
    else
        zlog_write(c, ZLOG_INFO, "point none");
    for (int i = 0; i < r.hits && i < static_cast<int>(sizeof(r.hit) / sizeof(r.hit[0])); i++) {
        std::string text = r.hit[i].text;
        for (size_t at = text.find('\n'); at != std::string::npos; at = text.find('\n', at))
            text.replace(at, 1, " / ");
        zlog_write(c, ZLOG_INFO, "shape %s: %s (distance %.3f)", r.hit[i].layer, text.c_str(),
                   static_cast<double>(r.hit[i].distance));
    }
}

/* The game's words for a draw. */
void game_text(const ZrViewDrawInfo &info, char *out, size_t size) {
    out[0] = 0;
    if (info.has_item && g.game.describe_item)
        g.game.describe_item(g.game.user, &info.item, out, size);
    else if (!info.has_item && info.tag && info.layer == ZR_LAYER_SCENE && g.game.describe_tag)
        /* Outside the scene layer the layer says what the draw is, and a tag set around it (the
         * flush's, the final packets') would name the pass it runs in instead. */
        g.game.describe_tag(g.game.user, info.tag, out, size);
}

/* Picks now in what is kept. */
void pick_now(float x, float y, bool log) {
    ZdbgPickResult &r = g.result;
    r = ZdbgPickResult{};
    r.valid = true;
    r.draw = -1;
    r.over = -1;
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    r.x = static_cast<float>(ix);
    r.y = static_cast<float>(iy);
    ZrViewPick vp;
    r.status = g.render ? zr_views_pick(g.render, ix, iy, &vp) : Z_ERROR_UNSUPPORTED;
    if (r.status == Z_OK) {
        r.frame = vp.frame;
        ZrViewStatus status;
        zr_views_status(g.render, &status);
        r.draws = status.draws;
        if (vp.draw >= 0 && zr_views_draw_info(g.render, vp.draw, &r.info) == Z_OK) {
            r.has_draw = true;
            r.draw = vp.draw;
            game_text(r.info, r.game, sizeof(r.game));
        }
        ZrViewDrawInfo over;
        if (vp.over >= 0 && zr_views_draw_info(g.render, vp.over, &over) == Z_OK) {
            r.over = vp.over;
            game_text(over, r.over_game, sizeof(r.over_game));
            if (!r.over_game[0])
                std::snprintf(r.over_game, sizeof(r.over_game), "%s", text(kKindKeys[over.kind % ZR_DRAW_KINDS]));
        }
        r.has_point = vp.has_point;
        std::memcpy(r.point, vp.point, sizeof(r.point));
        r.distance = vp.distance;
    }
    r.hits = zdbg_world_pick(static_cast<float>(ix), static_cast<float>(iy), kLineRadius, r.hit,
                             static_cast<int>(sizeof(r.hit) / sizeof(r.hit[0])));
    if (g.render)
        zr_views_set_highlight(g.render, r.has_draw ? r.draw : -1);
    if (log)
        log_result(r);
}

/* Whether the frame kept now was drawn with the tool in use for long enough. */
bool settled() {
    return g.render && g.in_use && zr_context_frames(g.render) >= g.in_use_since + kSettleFrames;
}

/* The preview under the pointer: the draw and the first shape, in one line. */
void preview() {
    g.hover_asked = false;
    g.hover_text.clear();
    if (g.hover_x < 0 || !g.render)
        return;
    ZrViewPick vp;
    std::string line;
    if (zr_views_pick(g.render, static_cast<int>(g.hover_x), static_cast<int>(g.hover_y), &vp) == Z_OK &&
        vp.draw >= 0) {
        ZrViewDrawInfo info;
        if (zr_views_draw_info(g.render, vp.draw, &info) == Z_OK) {
            line = format("%d: %s", vp.draw + 1, text(kKindKeys[info.kind % ZR_DRAW_KINDS]));
            if (info.has_item)
                line += format(", %s / %s", info.item.model_name, info.item.block_name);
            char game[768];
            game_text(info, game, sizeof(game));
            if (game[0]) {
                char *end = std::strchr(game, '\n');
                if (end)
                    *end = 0;
                line += format(" - %s", game);
            }
        }
    }
    ZdbgWorldHit hit;
    if (zdbg_world_pick(g.hover_x, g.hover_y, kLineRadius, &hit, 1) > 0)
        line += (line.empty() ? "" : "\n") + std::string(hit.text);
    g.hover_text = line;
}

/* ---- The panel ---- */

void request(const char *f, ...) ZOHAR_PRINTF(1, 2);
void request(const char *f, ...) {
    char line[160];
    va_list args;
    va_start(args, f);
    std::vsnprintf(line, sizeof(line), f, args);
    va_end(args);
    zdbg_action_request(line);
}

void draw_panel(void *) {
    g.panel_turn = g.turn;
    zdbg_text_wrapped("%s", text("pick.intro"));
    bool armed = g.armed;
    if (zdbg_checkbox(text("pick.armed"), &armed))
        request("pick.arm on=%d", armed ? 1 : 0);
    zdbg_tooltip(text("pick.armed.help"));
    zdbg_same_line();
    zdbg_checkbox(text("pick.preview"), &g.hover);
    zdbg_tooltip(text("pick.preview.help"));
    if (g.result.valid) {
        zdbg_same_line();
        if (zdbg_button(text("pick.clear")))
            request("pick.clear");
    }
    if (g.pending.on)
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("pick.waiting"));
    zdbg_separator();
    const ZdbgPickResult &r = g.result;
    if (!r.valid) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("pick.none_yet"));
        return;
    }
    char a[32], b[32], line[256];
    std::snprintf(a, sizeof(a), "%.0f", static_cast<double>(r.x));
    std::snprintf(b, sizeof(b), "%.0f", static_cast<double>(r.y));
    const char *args[2] = {a, b};
    zstr_format(line, sizeof(line), "pick.at_pixel", args, 2);
    zdbg_text("%s", line);
    if (r.status != Z_OK)
        zdbg_text_state(ZDBG_STATE_WARNING, "%s", text("pick.no_frame"));
    else if (!r.has_draw)
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("pick.no_draw"));
    if (r.has_draw) {
        Rows rows;
        draw_rows(r, rows);
        if (zdbg_begin_table("pick", 2, 0.0f)) {
            for (const auto &row : rows)
                zdbg_value_row(text(row.first), row.second.c_str(), ZDBG_STATE_PLAIN);
            zdbg_end_table();
        }
        if (zdbg_button(text("pick.show_in_views")))
            request("render.step n=%d", r.draw + 1);
        zdbg_tooltip(text("pick.show_in_views.help"));
        if (r.frame != 0 && g.render) {
            ZrViewStatus status;
            zr_views_status(g.render, &status);
            if (status.frame != r.frame)
                zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("pick.frame_moved"));
        }
    }
    if (r.game[0]) {
        zdbg_separator();
        zdbg_text("%s", text("pick.game"));
        zdbg_text_wrapped("%s", r.game);
    }
    zdbg_separator();
    if (r.has_point) {
        char point[96];
        std::snprintf(point, sizeof(point), "%.3f %.3f %.3f", static_cast<double>(r.point[0]),
                      static_cast<double>(r.point[1]), static_cast<double>(r.point[2]));
        if (zdbg_begin_table("point", 2, 0.0f)) {
            zdbg_value_row(text("pick.row.point"), point, ZDBG_STATE_PLAIN);
            char distance[32];
            std::snprintf(distance, sizeof(distance), "%.3f", static_cast<double>(r.distance));
            zdbg_value_row(text("pick.row.distance"), distance, ZDBG_STATE_PLAIN);
            zdbg_end_table();
        }
        if (zdbg_button(text("pick.copy_point")))
            zdbg_copy_text(point);
    } else {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("pick.no_point"));
    }
    zdbg_separator();
    if (r.hits == 0) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text(zdbg_world_any_on() ? "pick.no_shapes" : "pick.layers_off"));
        return;
    }
    zdbg_text("%s", text("pick.shapes"));
    for (int i = 0; i < r.hits && i < static_cast<int>(sizeof(r.hit) / sizeof(r.hit[0])); i++)
        zdbg_text_wrapped("%s", r.hit[i].text);
}

/* ---- Actions ---- */

int run_at(void *, const int *values, const char *const *, char *result, size_t size) {
    float x = static_cast<float>(values[0]), y = static_cast<float>(values[1]);
    if (values[2] != 0) {
        int px = 0, py = 0, pw = 0, ph = 0;
        if (g.render)
            zr_context_picture_rect(g.render, &px, &py, &pw, &ph);
        if (pw <= 0 || ph <= 0 || x < px || y < py || x >= px + pw || y >= py + ph) {
            zstr_format(result, size, "pick.done.outside", nullptr, 0);
            return Z_ERROR_RANGE;
        }
        x = (x - static_cast<float>(px) + 0.5f) * static_cast<float>(zr_context_picture_width(g.render)) /
            static_cast<float>(pw);
        y = (y - static_cast<float>(py) + 0.5f) * ZR_GAME_HEIGHT / static_cast<float>(ph);
    }
    if (x < 0 || y < 0 || x >= (g.render ? zr_context_picture_width(g.render) : ZR_GAME_WIDTH) || y >= ZR_GAME_HEIGHT) {
        zstr_format(result, size, "pick.done.outside", nullptr, 0);
        return Z_ERROR_RANGE;
    }
    zdbg_pick_request(x, y);
    char a[16], b[16];
    std::snprintf(a, sizeof(a), "%d", static_cast<int>(x));
    std::snprintf(b, sizeof(b), "%d", static_cast<int>(y));
    const char *args[2] = {a, b};
    zstr_format(result, size, "pick.done.at", args, 2);
    return Z_OK;
}

int run_clear(void *, const int *, const char *const *, char *result, size_t size) {
    zdbg_pick_clear();
    zstr_format(result, size, "pick.done.clear", nullptr, 0);
    return Z_OK;
}

int run_arm(void *, const int *values, const char *const *, char *result, size_t size) {
    zdbg_pick_set_armed(values[0] != 0);
    zstr_format(result, size, values[0] ? "pick.done.armed" : "pick.done.disarmed", nullptr, 0);
    return Z_OK;
}

} // namespace

/* ---- Public calls ---- */

void zdbg_pick_set_game(const ZdbgPickGame *game) {
    g.game = game ? *game : ZdbgPickGame{};
}

void zdbg_pick_register(ZrContext *render) {
    g.render = render;
    ZdbgPanelDesc panel = {};
    panel.id = "base.pick";
    panel.title_key = "pick.title";
    panel.group = ZDBG_GROUP_GRAPHICS;
    panel.audience = ZDBG_FOR_TESTER;
    panel.help_key = "pick.help";
    panel.draw = draw_panel;
    zdbg_add_panel(&panel);

    static const ZdbgParam kAtParams[] = {{"x", ZDBG_PARAM_INT, 0, 0, 0, nullptr},
                                          {"y", ZDBG_PARAM_INT, 0, 0, 0, nullptr},
                                          {"window", ZDBG_PARAM_BOOL, 0, 0, 0, nullptr}};
    ZdbgActionDesc action = {};
    action.id = "pick.at";
    action.label_key = "pick.action.at";
    action.help_key = "pick.action.at.help";
    action.audience = ZDBG_FOR_TESTER;
    action.params = kAtParams;
    action.param_count = 3;
    action.run = run_at;
    zdbg_add_action(&action);

    action = ZdbgActionDesc{};
    action.id = "pick.clear";
    action.label_key = "pick.action.clear";
    action.help_key = "pick.action.clear.help";
    action.audience = ZDBG_FOR_TESTER;
    action.run = run_clear;
    zdbg_add_action(&action);

    static const ZdbgParam kArmParams[] = {{"on", ZDBG_PARAM_BOOL, 0, 0, 1, nullptr}};
    action = ZdbgActionDesc{};
    action.id = "pick.arm";
    action.label_key = "pick.action.arm";
    action.help_key = "pick.action.arm.help";
    action.audience = ZDBG_FOR_TESTER;
    action.params = kArmParams;
    action.param_count = 1;
    action.run = run_arm;
    zdbg_add_action(&action);
}

void zdbg_pick_turn(void) {
    g.turn++;
    const bool panel = g.panel_turn != 0 && g.turn - g.panel_turn <= 2;
    const bool in_use = g.armed || panel || g.result.valid || g.pending.on;
    if (in_use && !g.in_use)
        g.in_use_since = g.render ? zr_context_frames(g.render) : 0;
    g.in_use = in_use;
    if (!in_use || !g.render)
        return;
    zr_views_keep_frames(g.render, 4);
    if (g.pending.on) {
        g.pending.turns++;
        if (settled() || zrt_clock_holding() || g.pending.turns > kPatientTurns) {
            g.pending.on = false;
            pick_now(g.pending.x, g.pending.y, g.pending.log);
        }
    }
    if (g.hover_asked && settled())
        preview();
}

bool zdbg_pick_tags_on(void) {
    return g.in_use;
}

bool zdbg_pick_world_point(float out[3]) {
    if (!g.result.valid || !g.result.has_point)
        return false;
    std::memcpy(out, g.result.point, sizeof(float) * 3);
    return true;
}

bool zdbg_pick_result(ZdbgPickResult *out) {
    *out = g.result;
    return g.result.valid;
}

void zdbg_pick_request(float x, float y) {
    if (!g.in_use) {
        /* The tool comes into use with this request: the frames from now on carry the tags. */
        g.in_use = true;
        g.in_use_since = g.render ? zr_context_frames(g.render) : 0;
        if (g.render)
            zr_views_keep_frames(g.render, 4);
    }
    g.pending.on = true;
    g.pending.x = x;
    g.pending.y = y;
    g.pending.log = true;
    g.pending.turns = 0;
    if (settled() || zrt_clock_holding()) {
        /* The frame on screen was kept with its tags, or no other frame comes. */
        g.pending.on = false;
        pick_now(x, y, true);
    }
}

void zdbg_pick_clear(void) {
    g.result = ZdbgPickResult{};
    g.pending = Pending{};
    if (g.render)
        zr_views_set_highlight(g.render, -1);
}

void zdbg_pick_set_armed(bool armed) {
    g.armed = armed;
    if (!armed) {
        g.hover_text.clear();
        g.hover_x = -1;
    }
}

bool zdbg_pick_armed(void) {
    return g.armed;
}

bool zdbg_pick_hover_wanted(void) {
    return g.armed && g.hover;
}

void zdbg_pick_hover(float x, float y) {
    if (x < 0 || y < 0 || x >= (g.render ? zr_context_picture_width(g.render) : ZR_GAME_WIDTH) || y >= ZR_GAME_HEIGHT) {
        g.hover_x = g.hover_y = -1;
        g.hover_text.clear();
        g.hover_asked = false;
        return;
    }
    g.hover_x = x;
    g.hover_y = y;
    g.hover_asked = true;
}

const char *zdbg_pick_hover_text(void) {
    return g.armed && g.hover && g.hover_x >= 0 ? g.hover_text.c_str() : "";
}
