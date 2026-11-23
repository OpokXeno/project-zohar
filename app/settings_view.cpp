/* The settings view of the launcher and the in-game settings page. */
#include "settings_view.h"

#include "display.h"
#include "ui_strings.h"

#include "zohar/za_dev.h"
#include "zohar/zp.h"
#include "zohar/zstr.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

bool starts_with(const char *text, const char *prefix) {
    return std::strncmp(text, prefix, std::strlen(prefix)) == 0;
}

/* The option's value as text, to tell whether it changed since the start. */
std::string value_text(const ZcfgOption *o) {
    switch (zcfg_type(o)) {
    case ZCFG_STRING: return zcfg_get_string(o);
    case ZCFG_FLOAT: {
        char text[64];
        std::snprintf(text, sizeof(text), "%.9g", static_cast<double>(zcfg_get_float(o)));
        return text;
    }
    default: return std::to_string(zcfg_get_int(o));
    }
}

/* ASCII case folding is enough to find keys and most words. */
std::string folded(const std::string &text) {
    std::string out = text;
    for (char &c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool matches(const ZcfgOption *o, const std::string &search) {
    if (search.empty())
        return true;
    return folded(zcfg_key(o)).find(search) != std::string::npos ||
           folded(ui_option_label(o)).find(search) != std::string::npos ||
           folded(ui_option_description(o)).find(search) != std::string::npos;
}

const ImVec4 kNoteColor(1.0f, 0.75f, 0.25f, 1.0f);
const ImVec4 kChangedColor(0.55f, 0.80f, 1.0f, 1.0f);

/* The sections of a group's tab, in the order shown, and the options of each in their order. */
struct SectionRule {
    const char *key, *section;
};
const char *const kSectionOrder[] = {"window", "picture", "graphics", "advanced", "volume", "output"};
const SectionRule kSections[] = {
    {"video.window_mode", "window"},
    {"video.exclusive_resolution", "window"},
    {"video.pause_unfocused", "window"},
    {"video.aspect", "picture"},
    {"video.resolution", "picture"},
    {"video.vsync", "picture"},
    {"video.frame_rate", "picture"},
    {"video.frame_limiter", "picture"},
    {"video.lighting", "graphics"},
    {"video.mipmaps", "graphics"},
    {"video.anisotropy", "graphics"},
    {"video.shadows", "graphics"},
    {"video.shadow_quality", "graphics"},
    {"video.shadow_strength", "graphics"},
    {"video.shadow_softness", "graphics"},
    {"video.occlusion", "graphics"},
    {"video.occlusion_places", "graphics"},
    {"video.occlusion_characters", "graphics"},
    {"video.occlusion_radius", "graphics"},
    {"video.glow", "graphics"},
    {"video.glow_light", "graphics"},
    {"video.glow_bloom", "graphics"},
    {"video.reflections", "graphics"},
    {"video.reflection_strength", "graphics"},
    {"video.bounce_light", "graphics"},
    {"video.bounce_light_strength", "graphics"},
    {"video.bounce_light_radius", "graphics"},
    {"video.bounce_light_scenery", "graphics"},
    {"video.dither", "graphics"},
    {"video.antialiasing", "graphics"},
    {"video.antialiasing_level", "graphics"},
    {"video.filter", "advanced"},
    {"video.line_blend", "advanced"},
    {"video.field_rate", "advanced"},
    {"video.vertex_stage", "advanced"},
    {"video.backend", "advanced"},
    {"audio.volume.master", "volume"},
    {"audio.volume.music", "volume"},
    {"audio.volume.effects", "volume"},
    {"audio.volume.voices", "volume"},
    {"audio.volume.movies", "volume"},
    {"audio.device", "output"},
    {"audio.latency", "output"},
    {"audio.mute_unfocused", "output"},
};

/* Settings the view leaves out: the window's place and size and the display it was on, which the
 * program keeps by itself at exit, and the way the picture fills the window, whose default suits
 * every display. They stay in the settings file and on the command line. */
const char *const kUnlisted[] = {"video.window_width", "video.window_height", "video.window_x",   "video.window_y",
                                 "video.display",      "video.display_name",  "video.scale",      "video.integer_aspect",
                                 "ui.font", "saves.autosave_test_seconds",
                                 /* the fast forward's older key and button, moved into the program control input.program.fast_forward */
                                 "input.fast_forward.key", "input.fast_forward.pad"};

/* An option that only acts under one choice of another option, or under any choice but one when the
 * choice starts with '!'. */
struct EnableRule {
    const char *key, *controller, *choice;
};
const EnableRule kEnableRules[] = {
    {"video.exclusive_resolution", "video.window_mode", "exclusive"},
    {"saves.autosave_minutes", "saves.autosave", "true"},
    {"saves.autosave_notice", "saves.autosave", "true"},
    {"video.shadow_quality", "video.shadows", "dynamic"},
    {"video.shadow_strength", "video.shadows", "dynamic"},
    {"video.shadow_softness", "video.shadows", "dynamic"},
    {"video.occlusion_places", "video.occlusion", "true"},
    {"video.occlusion_characters", "video.occlusion", "true"},
    {"video.occlusion_radius", "video.occlusion", "true"},
    {"video.glow_light", "video.glow", "true"},
    {"video.glow_bloom", "video.glow", "true"},
    {"video.reflection_strength", "video.reflections", "true"},
    {"video.bounce_light_strength", "video.bounce_light", "true"},
    {"video.bounce_light_radius", "video.bounce_light", "true"},
    {"video.bounce_light_scenery", "video.bounce_light", "true"},
    {"video.antialiasing_level", "video.antialiasing", "!off"},
};

/* The place of an option in its tab: its section's place, then its place in the section. */
int section_rank(const ZcfgOption *o, int *within) {
    const char *section = settings_section_for(o);
    *within = static_cast<int>(sizeof(kSections) / sizeof(kSections[0]));
    if (!section)
        return 0;
    for (int i = 0; i < *within; i++) {
        if (!std::strcmp(kSections[i].key, zcfg_key(o)))
            *within = i;
    }
    for (int i = 0; i < static_cast<int>(sizeof(kSectionOrder) / sizeof(kSectionOrder[0])); i++) {
        if (!std::strcmp(kSectionOrder[i], section))
            return i;
    }
    return 0;
}

bool draw_language(ZcfgOption *o, const std::string &label) {
    char system[256] = "";
    zp_preferred_languages(system, sizeof(system));
    std::string current = zcfg_get_string(o);
    std::vector<UiLanguage> languages = ui_languages();
    std::string automatic = ui_format("settings.language.auto", {ui_resolve_language("auto", system).name});
    std::string shown = automatic;
    for (const UiLanguage &l : languages) {
        if (l.code == current)
            shown = l.name;
    }
    bool changed = false;
    if (ImGui::BeginCombo(label.c_str(), shown.c_str())) {
        if (ImGui::Selectable(automatic.c_str(), current == "auto"))
            changed = zcfg_set_string(o, "auto") == Z_OK;
        for (const UiLanguage &l : languages) {
            if (ImGui::Selectable((l.name + "###" + l.code).c_str(), current == l.code))
                changed = zcfg_set_string(o, l.code.c_str()) == Z_OK;
        }
        ImGui::EndCombo();
    }
    return changed;
}

/* audio.device: "system default" and the output devices the system has now, listed when the choice
 * opens. A chosen device that is not connected stays shown, with a note. */
bool draw_audio_device(ZcfgOption *o, const std::string &label) {
    std::string current = zcfg_get_string(o);
    std::string shown = current.empty() ? std::string(ui_text("settings.audio.device.default")) : current;
    bool changed = false;
    if (ImGui::BeginCombo(label.c_str(), shown.c_str())) {
        ZaDevOutput devices[32];
        int count = za_dev_list_outputs(devices, 32);
        if (ImGui::Selectable((std::string(ui_text("settings.audio.device.default")) + "###default").c_str(),
                              current.empty()))
            changed = zcfg_set_string(o, "") == Z_OK;
        bool present = current.empty();
        for (int i = 0; i < count; i++) {
            bool is_current = current == devices[i].name;
            present = present || is_current;
            if (ImGui::Selectable((std::string(devices[i].name) + "###" + std::to_string(i)).c_str(), is_current))
                changed = zcfg_set_string(o, devices[i].name) == Z_OK;
        }
        if (!present) {
            std::string absent = ui_format("settings.audio.device.absent", {current});
            ImGui::BeginDisabled();
            ImGui::Selectable((absent + "###absent").c_str(), true);
            ImGui::EndDisabled();
        }
        ImGui::EndCombo();
    }
    return changed;
}

bool draw_display(ZcfgRegistry *r, ZcfgOption *o, const std::string &label) {
    ZpDisplayInfo displays[16];
    int count = std::min(zp_display_list(displays, 16), 16);
    int current = zcfg_get_int(o);
    auto name = [&](int i) {
        return i < 0
                   ? std::string(ui_text("settings.display.primary"))
                   : ui_format("settings.display.entry",
                               {std::to_string(i), i < count ? displays[i].name : ui_text("settings.display.absent")});
    };
    bool changed = false;
    if (ImGui::BeginCombo(label.c_str(), name(current).c_str())) {
        for (int i = -1; i < count; i++) {
            if (!ImGui::Selectable((name(i) + "###" + std::to_string(i)).c_str(), i == current))
                continue;
            /* The name first, then the number, as display_set_display does: one change of the window. */
            if (ZcfgOption *display_name = zcfg_find(r, "video.display_name"))
                zcfg_set_string(display_name, i >= 0 ? displays[i].name : "");
            changed = zcfg_set_int(o, i) == Z_OK;
        }
        ImGui::EndCombo();
    }
    return changed;
}

/* One option as a row of its tab's table: its label and its widget. The row pointed at, or the
 * one the keyboard or a gamepad is on, is the one the help strip describes. */
void draw_option(SettingsView *v, ZcfgOption *o, int index) {
    std::string label = std::string("##") + zcfg_key(o);
    ImGui::PushID(index);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::BeginDisabled(!settings_option_enabled(v->registry, o));
    ImGui::AlignTextToFramePadding();
    bool changed = !zcfg_is_default(o);
    if (changed)
        ImGui::PushStyleColor(ImGuiCol_Text, kChangedColor);
    ImGui::TextWrapped("%s", ui_option_label(o).c_str());
    if (changed)
        ImGui::PopStyleColor();
    bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    switch (settings_widget_for(o)) {
    case SETTINGS_WIDGET_CHECKBOX: {
        bool value = zcfg_get_bool(o);
        if (ImGui::Checkbox(label.c_str(), &value))
            zcfg_set_bool(o, value);
        break;
    }
    case SETTINGS_WIDGET_COMBO: {
        int value = zcfg_get_int(o);
        if (ImGui::BeginCombo(label.c_str(), ui_option_choice(o, value).c_str())) {
            for (int i = 0; zcfg_enum_name(o, i); i++) {
                if (display_choice_hidden(o, i))
                    continue;
                std::string choice = ui_option_choice(o, i) + "###" + zcfg_enum_name(o, i);
                if (ImGui::Selectable(choice.c_str(), i == value))
                    zcfg_set_int(o, i);
            }
            ImGui::EndCombo();
        }
        break;
    }
    case SETTINGS_WIDGET_SLIDER_INT: {
        double min = 0, max = 0;
        zcfg_range(o, &min, &max);
        int value = zcfg_get_int(o);
        /* A volume reads as a percentage. */
        const char *format = starts_with(zcfg_key(o), "audio.volume.") ? "%d%%" : "%d";
        if (ImGui::SliderInt(label.c_str(), &value, static_cast<int>(min), static_cast<int>(max), format))
            zcfg_set_int(o, value);
        break;
    }
    case SETTINGS_WIDGET_INPUT_INT: {
        int value = zcfg_get_int(o);
        if (ImGui::InputInt(label.c_str(), &value, 1, 10, ImGuiInputTextFlags_EnterReturnsTrue))
            zcfg_set_int(o, value);
        break;
    }
    case SETTINGS_WIDGET_SLIDER_FLOAT: {
        double min = 0, max = 0;
        zcfg_range(o, &min, &max);
        float value = zcfg_get_float(o);
        if (ImGui::SliderFloat(label.c_str(), &value, static_cast<float>(min), static_cast<float>(max), "%.2f"))
            zcfg_set_float(o, value);
        break;
    }
    case SETTINGS_WIDGET_INPUT_FLOAT: {
        float value = zcfg_get_float(o);
        if (ImGui::InputFloat(label.c_str(), &value, 0.0f, 0.0f, "%.3f", ImGuiInputTextFlags_EnterReturnsTrue))
            zcfg_set_float(o, value);
        break;
    }
    case SETTINGS_WIDGET_TEXT: {
        char text[1024];
        std::snprintf(text, sizeof(text), "%s", zcfg_get_string(o));
        if (ImGui::InputText(label.c_str(), text, sizeof(text), ImGuiInputTextFlags_EnterReturnsTrue))
            zcfg_set_string(o, text);
        break;
    }
    case SETTINGS_WIDGET_LANGUAGE: draw_language(o, label); break;
    case SETTINGS_WIDGET_DISPLAY: draw_display(v->registry, o, label); break;
    case SETTINGS_WIDGET_AUDIO_DEVICE: draw_audio_device(o, label); break;
    case SETTINGS_WIDGET_REMAPPING: break;
    }
    if (hovered || ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) || ImGui::IsItemActive())
        v->pointed = o;
    if (ImGui::IsItemFocused())
        v->focused = o;
    ImGui::EndDisabled();
    ImGui::PopID();
}

int index_of(const SettingsView *v, const ZcfgOption *o) {
    int index = 0;
    while (index < zcfg_count(v->registry) && zcfg_at(v->registry, index) != o)
        index++;
    return index;
}

/* The options of one group as rows, under the titles of their sections, and the button that
 * takes the whole group back to its defaults. */
void draw_group(SettingsView *v, const SettingsGroup &g, const std::vector<int> &shown) {
    std::vector<int> order = shown;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        int wa = 0, wb = 0;
        int ra = section_rank(g.options[static_cast<size_t>(a)], &wa);
        int rb = section_rank(g.options[static_cast<size_t>(b)], &wb);
        return ra != rb ? ra < rb : wa < wb;
    });
    const char *section = nullptr;
    bool table = false;
    for (size_t n = 0; n < order.size(); n++) {
        ZcfgOption *o = g.options[static_cast<size_t>(order[n])];
        const char *now = settings_section_for(o);
        bool new_section = now && (!section || std::strcmp(now, section) != 0);
        if (new_section || !table) {
            if (table)
                ImGui::EndTable();
            section = now;
            if (new_section)
                ImGui::SeparatorText(ui_text((std::string("settings.section.") + now).c_str()));
            table = ImGui::BeginTable("##options", 2, ImGuiTableFlags_SizingStretchProp);
            if (!table)
                break;
            ImGui::TableSetupColumn("##label", ImGuiTableColumnFlags_WidthStretch, 0.42f);
            ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch, 0.58f);
        }
        ImGui::PushID(static_cast<int>(n));
        draw_option(v, o, index_of(v, o));
        ImGui::PopID();
    }
    if (table)
        ImGui::EndTable();
    bool any_changed = false;
    for (ZcfgOption *o : g.options)
        any_changed = any_changed || !zcfg_is_default(o);
    ImGui::Spacing();
    ImGui::BeginDisabled(!any_changed);
    if (ImGui::Button(ui_text("settings.defaults"))) {
        for (ZcfgOption *o : g.options) {
            if (!zcfg_is_default(o))
                zcfg_reset(o);
        }
    }
    ImGui::EndDisabled();
}

/* The help strip under the options: the label, the key in the settings file, the notes and the
 * description of the option last pointed at. */
void draw_help(SettingsView *v) {
    ImGui::BeginChild("##help", ImVec2(0, 0), ImGuiChildFlags_Borders);
    const ZcfgOption *o = v->help;
    if (!o) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", ui_text("settings.help.hint"));
        ImGui::PopStyleColor();
        ImGui::EndChild();
        return;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, kChangedColor);
    ImGui::TextUnformatted(ui_option_label(o).c_str());
    ImGui::PopStyleColor();
    if (ui_option_label(o) != zcfg_key(o)) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", zcfg_key(o));
    }
    int index = index_of(v, o);
    const char *note = settings_apply_note(o, v->in_session);
    if (note) {
        /* A value changed since the start waits, and says so more plainly. */
        bool changed =
            index < static_cast<int>(v->values_at_start.size()) && v->values_at_start[index] != value_text(o);
        if (changed && zcfg_apply(o) == ZCFG_APPLY_RESTART)
            note = "settings.note.restart_pending";
    }
    if (v->in_session && !std::strcmp(zcfg_key(o), "video.vertex_stage") && display_vertex_stage_replaced())
        note = "settings.note.vertex_stage_replaced";
    if (note) {
        ImGui::PushStyleColor(ImGuiCol_Text, kNoteColor);
        ImGui::TextWrapped("%s", ui_text(note));
        ImGui::PopStyleColor();
    }
    ImGui::TextWrapped("%s", ui_option_description(o).c_str());
    ImGui::EndChild();
}

} // namespace

SettingsWidget settings_widget_for(const ZcfgOption *o) {
    const char *key = zcfg_key(o);
    if (!std::strcmp(key, "ui.language") && zcfg_type(o) == ZCFG_STRING)
        return SETTINGS_WIDGET_LANGUAGE;
    if (!std::strcmp(key, "video.display") && zcfg_type(o) == ZCFG_INT)
        return SETTINGS_WIDGET_DISPLAY;
    if (!std::strcmp(key, "audio.device") && zcfg_type(o) == ZCFG_STRING)
        return SETTINGS_WIDGET_AUDIO_DEVICE;
    if (starts_with(key, "input."))
        return SETTINGS_WIDGET_REMAPPING;
    double min = 0, max = 0;
    switch (zcfg_type(o)) {
    case ZCFG_BOOL: return SETTINGS_WIDGET_CHECKBOX;
    case ZCFG_ENUM: return SETTINGS_WIDGET_COMBO;
    case ZCFG_INT:
        zcfg_range(o, &min, &max);
        return max - min <= kSettingsSliderSpan ? SETTINGS_WIDGET_SLIDER_INT : SETTINGS_WIDGET_INPUT_INT;
    case ZCFG_FLOAT:
        zcfg_range(o, &min, &max);
        return std::isfinite(min) && std::isfinite(max) && max - min <= kSettingsSliderSpan
                   ? SETTINGS_WIDGET_SLIDER_FLOAT
                   : SETTINGS_WIDGET_INPUT_FLOAT;
    default: return SETTINGS_WIDGET_TEXT;
    }
}

const char *settings_section_for(const ZcfgOption *o) {
    const char *key = zcfg_key(o);
    for (const SectionRule &rule : kSections) {
        if (!std::strcmp(rule.key, key))
            return rule.section;
    }
    return starts_with(key, "video.") ? "advanced" : nullptr;
}

bool settings_option_listed(const ZcfgOption *o) {
    for (const char *key : kUnlisted) {
        if (!std::strcmp(key, zcfg_key(o)))
            return false;
    }
    return true;
}

bool settings_option_enabled(ZcfgRegistry *r, const ZcfgOption *o) {
    for (const EnableRule &rule : kEnableRules) {
        if (std::strcmp(rule.key, zcfg_key(o)) != 0)
            continue;
        const ZcfgOption *controller = zcfg_find(r, rule.controller);
        /* The choice of an enumeration by its name, of a switch as true or false. */
        const char *choice = !controller                          ? nullptr
                             : zcfg_type(controller) == ZCFG_BOOL ? (zcfg_get_bool(controller) ? "true" : "false")
                                                                  : zcfg_enum_name(controller, zcfg_get_int(controller));
        if (rule.choice[0] == '!')
            return !choice || std::strcmp(choice, rule.choice + 1) != 0;
        return !choice || !std::strcmp(choice, rule.choice);
    }
    return true;
}

std::vector<SettingsGroup> settings_groups(ZcfgRegistry *r) {
    static const char *const kOrder[] = {"video", "audio", "ui", "input", "speed", "saves", "files"};
    const int kOrderCount = static_cast<int>(sizeof(kOrder) / sizeof(kOrder[0]));
    std::vector<SettingsGroup> groups;
    auto group_of = [&](const std::string &id) -> SettingsGroup & {
        for (SettingsGroup &g : groups) {
            if (g.id == id)
                return g;
        }
        groups.push_back({});
        SettingsGroup &g = groups.back();
        g.id = id;
        g.remapping = id == "input";
        std::string key = "settings.group." + id;
        if (zstr_known(key.c_str()))
            g.title = ui_text(key.c_str());
        else if (id.compare(0, 5, "game.") == 0)
            g.title = ui_format("settings.group.game", {id.substr(5)});
        else
            g.title = ui_format("settings.group.other", {id});
        return g;
    };
    for (const char *id : kOrder)
        group_of(id);
    for (int i = 0; i < zcfg_count(r); i++) {
        ZcfgOption *o = zcfg_at(r, i);
        std::string key = zcfg_key(o);
        size_t dot = key.find('.');
        std::string id = key.substr(0, dot);
        /* A game's options form one group per game: game.x1.fix.* and game.x1.limit.* alike. */
        if (id == "game" && dot != std::string::npos) {
            size_t second = key.find('.', dot + 1);
            id = key.substr(0, second);
        }
        group_of(id).options.push_back(o);
    }
    /* The built-in groups first in their order, the games next, then the rest by name. */
    auto rank = [&](const SettingsGroup &g) {
        for (int i = 0; i < kOrderCount; i++) {
            if (g.id == kOrder[i])
                return i;
        }
        return g.id.compare(0, 5, "game.") == 0 ? kOrderCount : kOrderCount + 1;
    };
    std::stable_sort(groups.begin(), groups.end(), [&](const SettingsGroup &a, const SettingsGroup &b) {
        int ra = rank(a), rb = rank(b);
        return ra != rb ? ra < rb : (ra >= kOrderCount && a.id < b.id);
    });
    groups.erase(std::remove_if(groups.begin(), groups.end(), [](const SettingsGroup &g) { return g.options.empty(); }),
                 groups.end());
    return groups;
}

const char *settings_apply_note(const ZcfgOption *o, bool in_session) {
    /* In the launcher every option takes effect when a game starts. */
    if (!in_session)
        return nullptr;
    switch (zcfg_apply(o)) {
    case ZCFG_APPLY_RESTART: return "settings.note.restart";
    case ZCFG_APPLY_NEXT_SCENE: return "settings.note.next_scene";
    default: return nullptr;
    }
}

struct SettingsAutosave {
    ZcfgRegistry *registry = nullptr;
    std::string path;
    int followed = 0; /* options with the callback so far */
    bool dirty = false;
    int result = Z_ERROR_NOT_FOUND;
    int writes = 0;
};

namespace {

void mark_changed(void *user) {
    static_cast<SettingsAutosave *>(user)->dirty = true;
}

void follow_new_options(SettingsAutosave *a) {
    for (; a->followed < zcfg_count(a->registry); a->followed++)
        zcfg_on_change(zcfg_at(a->registry, a->followed), mark_changed, a);
}

} // namespace

SettingsAutosave *settings_autosave_start(ZcfgRegistry *r, const std::string &path) {
    SettingsAutosave *a = new SettingsAutosave();
    a->registry = r;
    a->path = path;
    follow_new_options(a);
    return a;
}

bool settings_autosave_flush(SettingsAutosave *a) {
    if (!a)
        return false;
    follow_new_options(a);
    if (!a->dirty || a->path.empty())
        return false;
    a->dirty = false;
    a->result = zcfg_save(a->registry, a->path.c_str());
    a->writes++;
    return true;
}

int settings_autosave_result(const SettingsAutosave *a) {
    return a ? a->result : Z_ERROR_NOT_FOUND;
}

int settings_autosave_writes(const SettingsAutosave *a) {
    return a ? a->writes : 0;
}

void settings_view_init(SettingsView *v, ZcfgRegistry *r, InputRuntime *input, SettingsAutosave *autosave,
                        bool in_session) {
    v->registry = r;
    v->input = input;
    v->autosave = autosave;
    v->in_session = in_session;
    v->values_at_start.clear();
    for (int i = 0; i < zcfg_count(r); i++)
        v->values_at_start.push_back(value_text(zcfg_at(r, i)));
    ui_register_option_strings(r);
}

void settings_view_draw(SettingsView *v, uint64_t now_ns) {
    if (v->strings_for != zcfg_count(v->registry)) {
        v->strings_for = zcfg_count(v->registry);
        ui_register_option_strings(v->registry); /* options registered since, such as a new gamepad model's */
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##search", ui_text("settings.search"), v->search, sizeof(v->search));
    std::string search = folded(v->search);
    int result = settings_autosave_result(v->autosave);
    if (result != Z_ERROR_NOT_FOUND && result != Z_OK) {
        ImGui::PushStyleColor(ImGuiCol_Text, kNoteColor);
        ImGui::TextWrapped("%s", ui_text("settings.save_failed"));
        ImGui::PopStyleColor();
    }
    const ImGuiStyle &style = ImGui::GetStyle();
    float help_height = ImGui::GetTextLineHeightWithSpacing() * 5.0f + style.WindowPadding.y * 2.0f;
    float body_height = -(help_height + style.ItemSpacing.y);
    v->pointed = v->focused = nullptr;
    std::vector<SettingsGroup> groups = settings_groups(v->registry);
    /* The first group named at the start is the tab shown first. */
    std::string first_open = v->open.substr(0, v->open.find(','));
    auto draw_body = [&](const SettingsGroup &g, const std::vector<int> &shown) {
        ImGui::PushID(g.id.c_str());
        if (g.remapping) {
            if (v->input)
                input_screen_draw(&v->input_screen, v->input, now_ns);
            else
                ImGui::TextDisabled("%s", ui_text("settings.input.unavailable"));
        } else {
            draw_group(v, g, shown);
        }
        ImGui::PopID();
    };
    auto shown_of = [&](const SettingsGroup &g) {
        std::vector<int> shown;
        for (size_t i = 0; i < g.options.size(); i++) {
            if (!g.remapping && settings_option_listed(g.options[i]) && matches(g.options[i], search))
                shown.push_back(static_cast<int>(i));
        }
        return shown;
    };
    if (!search.empty()) {
        /* A search shows what it finds in every group, one below the other. */
        ImGui::BeginChild("##found", ImVec2(0, body_height));
        for (const SettingsGroup &g : groups) {
            std::vector<int> shown = shown_of(g);
            bool title_matches = folded(g.title).find(search) != std::string::npos;
            if (shown.empty() && !(g.remapping && title_matches))
                continue;
            ImGui::SeparatorText(g.title.c_str());
            draw_body(g, shown);
        }
        ImGui::EndChild();
    } else if (ImGui::BeginTabBar("##groups", ImGuiTabBarFlags_FittingPolicyScroll)) {
        for (const SettingsGroup &g : groups) {
            ImGuiTabItemFlags flags = v->draws == 0 && g.id == first_open ? ImGuiTabItemFlags_SetSelected : 0;
            if (!ImGui::BeginTabItem((g.title + "###group." + g.id).c_str(), nullptr, flags))
                continue;
            ImGui::BeginChild("##tab", ImVec2(0, body_height));
            draw_body(g, shown_of(g));
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    /* The pointer wins, and the keyboard or a gamepad moves the help when it moves on. */
    if (v->pointed)
        v->help = v->pointed;
    else if (v->focused && v->focused != v->last_focused)
        v->help = v->focused;
    v->last_focused = v->focused;
    draw_help(v);
    v->draws++;
}

bool settings_view_route_event(SettingsView *v, const ZpEvent *event) {
    return input_screen_route_event(&v->input_screen, v->input, event);
}
