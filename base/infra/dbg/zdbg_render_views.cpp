/* The panel "Render views" and the actions render.* over the debug views of the renderer
 * (zohar/zdbg_render_views.h, zohar/zr_views.h). */
#include "zohar/zdbg_render_views.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zr_scene.h"
#include "zohar/zr_views.h"
#include "zohar/zstr.h"

#include <string>
#include <imgui.h>

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstring>

namespace {

ZrContext *g_render = nullptr;

struct Named {
    const char *id;
    const char *key; /* zstr key of its name; help is key + ".help" */
};

const Named kModes[ZR_VIEW_MODES] = {
    {"normal", "views.mode.normal"},
    {"wireframe", "views.mode.wireframe"},
    {"wireframe_over", "views.mode.wireframe_over"},
    {"depth", "views.mode.depth"},
    {"no_textures", "views.mode.no_textures"},
    {"textures_only", "views.mode.textures_only"},
    {"overdraw", "views.mode.overdraw"},
    {"states", "views.mode.states"},
    {"layout", "views.mode.layout"},
    {"texture_levels", "views.mode.texture_levels"},
};
const char *const kModeHelp[ZR_VIEW_MODES] = {
    "views.mode.normal.help",   "views.mode.wireframe.help",     "views.mode.wireframe_over.help",
    "views.mode.depth.help",    "views.mode.no_textures.help",   "views.mode.textures_only.help",
    "views.mode.overdraw.help", "views.mode.states.help",
    "views.mode.layout.help",   "views.mode.texture_levels.help",
};

/* The switches of render.option: the kinds of drawing left out, and the depth mapping. */
struct Option {
    const char *id;
    const char *key;
    uint32_t hide; /* 0 for depth_linear */
};
const Option kOptions[] = {
    {"hide_2d", "views.hide.2d", ZR_VIEW_HIDE_2D},
    {"hide_scene", "views.hide.scene", ZR_VIEW_HIDE_SCENE},
    {"hide_effects", "views.hide.effects", ZR_VIEW_HIDE_EFFECTS},
    {"hide_fog", "views.hide.fog", ZR_VIEW_HIDE_FOG},
    {"hide_interface", "views.hide.interface", ZR_VIEW_HIDE_INTERFACE},
    {"hide_family_1", "views.family.1", 1u << (ZR_VIEW_HIDE_FAMILY_SHIFT + 1)},
    {"hide_family_2", "views.family.2", 1u << (ZR_VIEW_HIDE_FAMILY_SHIFT + 2)},
    {"hide_family_3", "views.family.3", 1u << (ZR_VIEW_HIDE_FAMILY_SHIFT + 3)},
    {"hide_family_4", "views.family.4", 1u << (ZR_VIEW_HIDE_FAMILY_SHIFT + 4)},
    {"hide_family_5", "views.family.5", 1u << (ZR_VIEW_HIDE_FAMILY_SHIFT + 5)},
    {"hide_family_6", "views.family.6", 1u << (ZR_VIEW_HIDE_FAMILY_SHIFT + 6)},
    {"hide_family_7", "views.family.7", 1u << (ZR_VIEW_HIDE_FAMILY_SHIFT + 7)},
    {"depth_linear", "views.depth.linear", 0},
};
const int kOptionCount = static_cast<int>(sizeof(kOptions) / sizeof(kOptions[0]));
const int kFirstFamilyOption = 5;

const char *const kClassKeys[ZR_VIEW_CLASSES] = {
    "views.class.opaque", "views.class.no_depth_write", "views.class.alpha_test", "views.class.blend",
    "views.class.add",    "views.class.subtract",       "views.class.other",
};
const char *const kKindKeys[ZR_DRAW_KINDS] = {"views.kind.2d", "views.kind.scene", "views.kind.effect"};

const char *family_name(int family) {
    static const char *const kKeys[ZR_FAMILY_COUNT] = {"views.family.0", "views.family.1", "views.family.2",
                                                         "views.family.3", "views.family.4", "views.family.5",
                                                         "views.family.6", "views.family.7"};
    return family >= 0 && family < ZR_FAMILY_COUNT ? zstr_get(kKeys[family]) : "";
}

void request(const char *format, ...) ZOHAR_PRINTF(1, 2);
void request(const char *format, ...) {
    char line[128];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    zdbg_action_request(line);
}

void format_text(char *out, size_t size, const char *key, const char *a, const char *b = nullptr,
                 const char *c = nullptr) {
    const char *args[3] = {a, b, c};
    zstr_format(out, size, key, args, c ? 3 : b ? 2 : 1);
}

/* A row of a value with a key's label. */
void row(const char *key, const char *format, ...) ZOHAR_PRINTF(2, 3);
void row(const char *key, const char *format, ...) {
    char value[192];
    va_list args;
    va_start(args, format);
    std::vsnprintf(value, sizeof(value), format, args);
    va_end(args);
    zdbg_value_row(zstr_get(key), value, ZDBG_STATE_PLAIN);
}

const char *blend_sentence(int view_class) {
    return view_class >= 0 && view_class < ZR_VIEW_CLASSES ? zstr_get(kClassKeys[view_class]) : "";
}

/* What draw number index (from 0) of the kept frame is. */
void draw_details(int index) {
    ZrViewDrawInfo info;
    if (zr_views_draw_info(g_render, index, &info) != Z_OK)
        return;
    if (!zdbg_begin_table("draw", 2, 0.0f))
        return;
    if (info.kind == ZR_DRAW_KIND_SCENE && info.family >= 0)
        row("views.draw.what", "%s, %s %d", zstr_get(kKindKeys[info.kind]), family_name(info.family), info.family);
    else
        row("views.draw.what", "%s", zstr_get(kKindKeys[info.kind % ZR_DRAW_KINDS]));
    static const char *const kLayerKeys[ZR_LAYER_COUNT] = {"views.layer.scene", "views.layer.effects",
                                                           "views.layer.interface", "views.layer.post"};
    row("views.draw.layer", "%s", zstr_get(kLayerKeys[info.layer % ZR_LAYER_COUNT]));
    if (info.has_item) {
        const ZrSceneItemRecord &r = info.item;
        row("views.draw.model", "%s / %s (block %u)", r.model_name, r.block_name, r.block);
        row("views.draw.key", "%016" PRIx64 ", pass %u, variant %u", r.key, r.pass, r.variant);
        if (r.image != ZR_IMAGE_NONE)
            row("views.draw.image", "%u", r.image);
    }
    static const char *const kTextureKeys[4] = {"views.texture.none", "views.texture.image", "views.texture.capture",
                                                "views.texture.aux"};
    if (info.texture_kind > 0 && info.texture_kind < 4) {
        if (info.texture_kind == ZR_TEXTURE_CAPTURE)
            row("views.draw.texture", "%s %d, %d x %d", zstr_get(kTextureKeys[info.texture_kind]), info.texture_slot,
                info.texture_width, info.texture_height);
        else
            row("views.draw.texture", "%s, %d x %d", zstr_get(kTextureKeys[info.texture_kind]), info.texture_width,
                info.texture_height);
    } else {
        row("views.draw.texture", "%s", zstr_get(kTextureKeys[0]));
    }
    const char *shape = info.topology == ZR_TOPOLOGY_LINES    ? zstr_get("views.draw.lines")
                        : info.topology == ZR_TOPOLOGY_POINTS ? zstr_get("views.draw.points")
                                                              : zstr_get("views.draw.triangles");
    const uint32_t shapes = info.topology == ZR_TOPOLOGY_LINES    ? info.count / 2
                            : info.topology == ZR_TOPOLOGY_POINTS ? info.count
                                                                  : info.count / 3;
    row("views.draw.vertices", "%u (%u %s)%s", info.count, shapes, shape,
        info.card ? zstr_get("views.draw.on_card") : "");
    row("views.draw.blend", "%s (%d %d %d %d)", blend_sentence(info.view_class), info.blend_a, info.blend_b,
        info.blend_c, info.blend_d);
    static const char *const kDepthTests[4] = {"always", ">=", ">", "never"};
    row("views.draw.depth", "%s %s, %s %s", zstr_get("views.draw.test"), kDepthTests[info.depth_test & 3],
        zstr_get("views.draw.write"), zstr_get(info.depth_write ? "views.yes" : "views.no"));
    static const char *const kAlphaTests[8] = {"never", "always", "<", "<=", "=", ">=", ">", "!="};
    if (info.alpha_test != ZR_ATEST_ALWAYS)
        row("views.draw.alpha_test", "%s %u%s", kAlphaTests[info.alpha_test & 7], info.alpha_ref,
            info.alpha_test_invert ? zstr_get("views.draw.failing") : "");
    if (info.mask_test || info.mask_write)
        row("views.draw.mask", "%d / %d", info.mask_test, info.mask_write);
    row("views.draw.fog", "%s", zstr_get(info.fog ? "views.yes" : "views.no"));
    if (info.scissor)
        row("views.draw.scissor", "%d, %d, %d x %d", info.scissor_rect[0], info.scissor_rect[1], info.scissor_rect[2],
            info.scissor_rect[3]);
    zdbg_end_table();
}

void draw_panel(void *) {
    if (!g_render) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", zstr_get("views.no_renderer"));
        return;
    }
    /* While the panel is open the frames are kept, so that a view chosen while the game is paused
     * shows the paused picture and the counts below are there. */
    zr_views_keep_frames(g_render, 30);
    ZrViewSettings st;
    zr_views_get(g_render, &st);
    ZrViewStatus status;
    zr_views_status(g_render, &status);
    zdbg_text_wrapped("%s", zstr_get("views.intro"));

    /* The view. */
    for (int i = 0; i < ZR_VIEW_MODES; i++) {
        if (ImGui::RadioButton(zstr_get(kModes[i].key), st.mode == i))
            request("render.view name=%s", kModes[i].id);
        zdbg_tooltip(zstr_get(kModeHelp[i]));
        if (i % 2 == 0)
            zdbg_same_line();
    }
    char text[256], a[32], b[32];
    if (st.mode == ZR_VIEW_DEPTH) {
        bool linear = st.depth_mapping == ZR_VIEW_DEPTH_LINEAR;
        if (zdbg_checkbox(zstr_get("views.depth.linear"), &linear))
            request("render.option name=depth_linear on=%d", linear ? 1 : 0);
        zdbg_same_line();
        zdbg_help_mark(zstr_get("views.depth.linear.help"));
        int percent = static_cast<int>(st.depth_range * 100.0f + 0.5f);
        if (ImGui::SliderInt(zstr_get("views.depth.range"), &percent, 1, 100, "%d %%"))
            request("render.depth_range percent=%d", percent);
        zdbg_tooltip(zstr_get("views.depth.range.help"));
        if (status.depth_from_view) {
            std::snprintf(a, sizeof(a), "%.6g", static_cast<double>(status.depth_near));
            std::snprintf(b, sizeof(b), "%.6g", static_cast<double>(status.depth_far));
            format_text(text, sizeof(text), status.depth_linear ? "views.depth.planes" : "views.depth.planes_raw", a,
                        b);
            zdbg_text_wrapped("%s", text);
        } else {
            zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", zstr_get("views.depth.no_view"));
        }
    } else if (st.mode == ZR_VIEW_OVERDRAW) {
        int max = st.heat_max;
        if (ImGui::SliderInt(zstr_get("views.heat.max"), &max, 2, 64))
            request("render.heat max=%d", max);
        zdbg_text_wrapped("%s", zstr_get("views.heat.legend"));
    } else if (st.mode == ZR_VIEW_STATES) {
        for (int i = 0; i < ZR_VIEW_CLASSES; i++)
            zdbg_text_colored(zr_view_class_color(i), "%s", zstr_get(kClassKeys[i]));
    } else if (st.mode == ZR_VIEW_WIREFRAME || st.mode == ZR_VIEW_WIREFRAME_OVER) {
        zdbg_text_wrapped("%s", zstr_get("views.wire.legend"));
        if (!status.polygon_lines)
            zdbg_text_state(status.card_lines_missing ? ZDBG_STATE_WARNING : ZDBG_STATE_INACTIVE, "%s",
                            zstr_get(status.card_lines_missing ? "views.wire.card_missing" : "views.wire.indices"));
    }

    /* What is left out. */
    zdbg_separator();
    zdbg_text("%s", zstr_get("views.hide.title"));
    for (int i = 0; i < kFirstFamilyOption; i++) {
        bool on = (st.hide & kOptions[i].hide) != 0;
        if (zdbg_checkbox(zstr_get(kOptions[i].key), &on))
            request("render.option name=%s on=%d", kOptions[i].id, on ? 1 : 0);
        if (i + 1 < kFirstFamilyOption)
            zdbg_same_line();
    }
    if (zdbg_collapsing_header(zstr_get("views.hide.families"), false)) {
        for (int i = kFirstFamilyOption; i < kOptionCount; i++) {
            if (!kOptions[i].hide)
                continue;
            bool on = (st.hide & kOptions[i].hide) != 0;
            if (zdbg_checkbox(zstr_get(kOptions[i].key), &on))
                request("render.option name=%s on=%d", kOptions[i].id, on ? 1 : 0);
        }
    }

    /* Only the first draws. */
    zdbg_separator();
    bool limited = st.step > 0;
    if (zdbg_checkbox(zstr_get("views.step.on"), &limited))
        request("render.step n=%d", limited ? std::max(status.draws, 1) : 0);
    zdbg_same_line();
    zdbg_help_mark(zstr_get("views.step.help"));
    if (limited) {
        const int last = std::max(status.draws, 1);
        int n = std::min(st.step, last);
        if (zdbg_button("|<"))
            request("render.step n=1");
        zdbg_same_line();
        if (zdbg_button("-1"))
            request("render.step n=%d", std::max(n - 1, 1));
        zdbg_same_line();
        if (zdbg_button("+1"))
            request("render.step n=%d", std::min(n + 1, last));
        zdbg_same_line();
        if (zdbg_button(">|"))
            request("render.step n=%d", last);
        if (ImGui::SliderInt(zstr_get("views.step.draw"), &n, 1, last))
            request("render.step n=%d", n);
        std::snprintf(a, sizeof(a), "%d", n);
        std::snprintf(b, sizeof(b), "%d", status.draws);
        format_text(text, sizeof(text), "views.step.of", a, b);
        zdbg_text("%s", text);
        draw_details(n - 1);
    }

    /* The kept frame. */
    zdbg_separator();
    if (!status.on) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", zstr_get("views.off"));
    } else if (status.unavailable) {
        zdbg_text_state(ZDBG_STATE_WARNING, "%s", zstr_get("views.unavailable"));
    } else if (!status.frame_kept) {
        zdbg_text_state(ZDBG_STATE_WARNING, "%s", zstr_get("views.waiting"));
    } else {
        char c[32];
        std::snprintf(a, sizeof(a), "%d", status.draws_by_kind[ZR_DRAW_KIND_SCENE]);
        std::snprintf(b, sizeof(b), "%d", status.draws_by_kind[ZR_DRAW_KIND_2D]);
        std::snprintf(c, sizeof(c), "%d", status.draws_by_kind[ZR_DRAW_KIND_EFFECT]);
        format_text(text, sizeof(text), "views.counts", a, b, c);
        zdbg_text_wrapped("%s", text);
        if (status.card_draws > 0) {
            std::snprintf(a, sizeof(a), "%d", status.card_draws);
            format_text(text, sizeof(text), "views.card", a);
            zdbg_text_wrapped("%s", text);
        }
    }
    zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", zstr_get("views.pictures"));
}

/* ---- Actions ---- */

int mode_choices(void *, ZdbgChoice *out, int max) {
    for (int i = 0; i < ZR_VIEW_MODES && i < max; i++)
        out[i] = {i, kModes[i].id, zstr_get(kModes[i].key)};
    return ZR_VIEW_MODES;
}

int option_choices(void *, ZdbgChoice *out, int max) {
    for (int i = 0; i < kOptionCount && i < max; i++)
        out[i] = {i, kOptions[i].id, zstr_get(kOptions[i].key)};
    return kOptionCount;
}

bool settings(ZrViewSettings *st, char *result, size_t size) {
    if (!g_render) {
        zstr_format(result, size, "views.no_renderer", nullptr, 0);
        return false;
    }
    zr_views_get(g_render, st);
    return true;
}

int run_view(void *, const int *values, const char *const *texts, char *result, size_t size) {
    ZrViewSettings st;
    if (!settings(&st, result, size))
        return Z_ERROR_UNSUPPORTED;
    if (values[0] < 0 || values[0] >= ZR_VIEW_MODES) {
        const char *args[1] = {texts[0]};
        zstr_format(result, size, "views.done.unknown", args, 1);
        return Z_ERROR_NOT_FOUND;
    }
    st.mode = values[0];
    zr_views_set(g_render, &st);
    const char *args[1] = {zstr_get(kModes[values[0]].key)};
    zstr_format(result, size, "views.done.view", args, 1);
    return Z_OK;
}

int run_option(void *, const int *values, const char *const *texts, char *result, size_t size) {
    ZrViewSettings st;
    if (!settings(&st, result, size))
        return Z_ERROR_UNSUPPORTED;
    if (values[0] < 0 || values[0] >= kOptionCount) {
        const char *args[1] = {texts[0]};
        zstr_format(result, size, "views.done.unknown", args, 1);
        return Z_ERROR_NOT_FOUND;
    }
    const Option &o = kOptions[values[0]];
    const bool on = values[1] != 0;
    if (o.hide)
        st.hide = on ? (st.hide | o.hide) : (st.hide & ~o.hide);
    else
        st.depth_mapping = on ? ZR_VIEW_DEPTH_LINEAR : ZR_VIEW_DEPTH_RAW;
    zr_views_set(g_render, &st);
    const char *args[1] = {zstr_get(o.key)};
    zstr_format(result, size, on ? "views.done.option_on" : "views.done.option_off", args, 1);
    return Z_OK;
}

int run_step(void *, const int *values, const char *const *, char *result, size_t size) {
    ZrViewSettings st;
    if (!settings(&st, result, size))
        return Z_ERROR_UNSUPPORTED;
    st.step = std::max(values[0], 0);
    zr_views_set(g_render, &st);
    char n[16];
    std::snprintf(n, sizeof(n), "%d", st.step);
    const char *args[1] = {n};
    zstr_format(result, size, st.step > 0 ? "views.done.step" : "views.done.step_off", args, 1);
    return Z_OK;
}

int run_range(void *, const int *values, const char *const *, char *result, size_t size) {
    ZrViewSettings st;
    if (!settings(&st, result, size))
        return Z_ERROR_UNSUPPORTED;
    st.depth_range = static_cast<float>(std::clamp(values[0], 1, 100)) / 100.0f;
    zr_views_set(g_render, &st);
    char n[16];
    std::snprintf(n, sizeof(n), "%d", std::clamp(values[0], 1, 100));
    const char *args[1] = {n};
    zstr_format(result, size, "views.done.range", args, 1);
    return Z_OK;
}

int run_heat(void *, const int *values, const char *const *, char *result, size_t size) {
    ZrViewSettings st;
    if (!settings(&st, result, size))
        return Z_ERROR_UNSUPPORTED;
    st.heat_max = std::clamp(values[0], 2, 255);
    zr_views_set(g_render, &st);
    char n[16];
    std::snprintf(n, sizeof(n), "%d", st.heat_max);
    const char *args[1] = {n};
    zstr_format(result, size, "views.done.heat", args, 1);
    return Z_OK;
}

/* The layout marks of the kept frame: the count, then the numbers of the first marked draws. A frame is kept from the next one on when none is. */
int run_layout(void *, const int *, const char *const *, char *result, size_t size) {
    if (!g_render) {
        zstr_format(result, size, "views.no_renderer", nullptr, 0);
        return Z_ERROR_UNSUPPORTED;
    }
    zr_views_keep_frames(g_render, 600);
    ZrViewStatus status;
    zr_views_status(g_render, &status);
    if (!status.frame_kept) {
        zstr_format(result, size, "views.layout.no_frame", nullptr, 0);
        return Z_ERROR_UNSUPPORTED;
    }
    std::string marked;
    int listed = 0;
    for (int i = 0; i < status.draws && listed < 12; i++) {
        ZrViewDrawInfo info;
        if (zr_views_draw_info(g_render, i, &info) != Z_OK || !info.layout_revealed)
            continue;
        char one[48];
        std::snprintf(one, sizeof(one), " %d", i + 1);
        marked += one;
        listed++;
    }
    char width[16], revealed[16];
    std::snprintf(width, sizeof(width), "%d", status.picture_width);
    std::snprintf(revealed, sizeof(revealed), "%d", status.layout_revealed);
    const char *args[3] = {width, revealed, marked.c_str()};
    zstr_format(result, size, "views.done.layout", args, 3);
    return Z_OK;
}

} // namespace

void zdbg_render_views_register(ZrContext *render) {
    g_render = render;
    ZdbgPanelDesc panel = {};
    panel.id = "base.render_views";
    panel.title_key = "views.title";
    panel.group = ZDBG_GROUP_GRAPHICS;
    panel.audience = ZDBG_FOR_TESTER;
    panel.help_key = "views.help";
    panel.draw = draw_panel;
    zdbg_add_panel(&panel);

    static const ZdbgParam kViewParams[] = {{"name", ZDBG_PARAM_CHOICE, 0, 0, 0, mode_choices}};
    ZdbgActionDesc action = {};
    action.id = "render.view";
    action.label_key = "views.action.view";
    action.help_key = "views.action.view.help";
    action.audience = ZDBG_FOR_TESTER;
    action.params = kViewParams;
    action.param_count = 1;
    action.run = run_view;
    zdbg_add_action(&action);

    static const ZdbgParam kOptionParams[] = {{"name", ZDBG_PARAM_CHOICE, 0, 0, -1, option_choices},
                                              {"on", ZDBG_PARAM_BOOL, 0, 0, 1, nullptr}};
    action = ZdbgActionDesc{};
    action.id = "render.option";
    action.label_key = "views.action.option";
    action.help_key = "views.action.option.help";
    action.audience = ZDBG_FOR_TESTER;
    action.params = kOptionParams;
    action.param_count = 2;
    action.run = run_option;
    zdbg_add_action(&action);

    static const ZdbgParam kStepParams[] = {{"n", ZDBG_PARAM_INT, 0, 1000000, 0, nullptr}};
    action = ZdbgActionDesc{};
    action.id = "render.step";
    action.label_key = "views.action.step";
    action.help_key = "views.action.step.help";
    action.audience = ZDBG_FOR_TESTER;
    action.params = kStepParams;
    action.param_count = 1;
    action.run = run_step;
    zdbg_add_action(&action);

    static const ZdbgParam kRangeParams[] = {{"percent", ZDBG_PARAM_INT, 1, 100, 100, nullptr}};
    action = ZdbgActionDesc{};
    action.id = "render.depth_range";
    action.label_key = "views.action.range";
    action.help_key = "views.action.range.help";
    action.audience = ZDBG_FOR_TESTER;
    action.params = kRangeParams;
    action.param_count = 1;
    action.run = run_range;
    zdbg_add_action(&action);

    static const ZdbgParam kHeatParams[] = {{"max", ZDBG_PARAM_INT, 2, 255, 8, nullptr}};
    action = ZdbgActionDesc{};
    action.id = "render.heat";
    action.label_key = "views.action.heat";
    action.help_key = "views.action.heat.help";
    action.audience = ZDBG_FOR_TESTER;
    action.params = kHeatParams;
    action.param_count = 1;
    action.run = run_heat;
    zdbg_add_action(&action);

    action = ZdbgActionDesc{};
    action.id = "render.layout";
    action.label_key = "views.action.layout";
    action.help_key = "views.action.layout.help";
    action.audience = ZDBG_FOR_TESTER;
    action.run = run_layout;
    zdbg_add_action(&action);
}
