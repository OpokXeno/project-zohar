/* The settings view of the launcher and the in-game settings page. */
#include "settings_view.h"

#include "display.h"
#include "ui_strings.h"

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

bool word_in(const std::string &list, const std::string &word) {
    size_t at = 0;
    while (at <= list.size()) {
        size_t end = list.find(',', at);
        if (end == std::string::npos)
            end = list.size();
        if (list.compare(at, end - at, word) == 0)
            return true;
        at = end + 1;
    }
    return false;
}

const ImVec4 kNoteColor(1.0f, 0.75f, 0.25f, 1.0f);

void draw_description(const ZcfgOption *o) {
    std::string description = ui_option_description(o);
    if (description.empty())
        return;
    ImGui::Indent();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
    ImGui::TextWrapped("%s", description.c_str());
    ImGui::PopStyleColor();
    ImGui::Unindent();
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

/* One option as its widget, with its notes and its description. */
void draw_option(SettingsView *v, ZcfgOption *o, int index) {
    std::string label = ui_option_label(o) + "###" + zcfg_key(o);
    ImGui::PushID(index);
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
        if (ImGui::SliderInt(label.c_str(), &value, static_cast<int>(min), static_cast<int>(max)))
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
        if (ImGui::SliderFloat(label.c_str(), &value, static_cast<float>(min), static_cast<float>(max)))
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
    case SETTINGS_WIDGET_REMAPPING: break;
    }
    ImGui::SetItemTooltip("%s", ui_format("settings.key_in_file", {zcfg_key(o)}).c_str());
    if (v->in_session && !std::strcmp(zcfg_key(o), "video.vertex_stage") && display_vertex_stage_replaced()) {
        ImGui::Indent();
        ImGui::PushStyleColor(ImGuiCol_Text, kNoteColor);
        ImGui::TextWrapped("%s", ui_text("settings.note.vertex_stage_replaced"));
        ImGui::PopStyleColor();
        ImGui::Unindent();
    }
    if (const char *note = settings_apply_note(o, v->in_session)) {
        /* A value changed since the start waits, and says so more plainly. */
        bool changed =
            index < static_cast<int>(v->values_at_start.size()) && v->values_at_start[index] != value_text(o);
        if (changed && zcfg_apply(o) == ZCFG_APPLY_RESTART)
            note = "settings.note.restart_pending";
        ImGui::Indent();
        ImGui::PushStyleColor(ImGuiCol_Text, kNoteColor);
        ImGui::TextWrapped("%s", ui_text(note));
        ImGui::PopStyleColor();
        ImGui::Unindent();
    }
    draw_description(o);
    ImGui::PopID();
}

} // namespace

SettingsWidget settings_widget_for(const ZcfgOption *o) {
    const char *key = zcfg_key(o);
    if (!std::strcmp(key, "ui.language") && zcfg_type(o) == ZCFG_STRING)
        return SETTINGS_WIDGET_LANGUAGE;
    if (!std::strcmp(key, "video.display") && zcfg_type(o) == ZCFG_INT)
        return SETTINGS_WIDGET_DISPLAY;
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

std::vector<SettingsGroup> settings_groups(ZcfgRegistry *r) {
    static const char *const kOrder[] = {"video", "ui", "input", "files"};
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
    auto rank = [](const SettingsGroup &g) {
        for (int i = 0; i < 4; i++) {
            if (g.id == kOrder[i])
                return i;
        }
        return g.id.compare(0, 5, "game.") == 0 ? 4 : 5;
    };
    std::stable_sort(groups.begin(), groups.end(), [&](const SettingsGroup &a, const SettingsGroup &b) {
        int ra = rank(a), rb = rank(b);
        return ra != rb ? ra < rb : (ra >= 4 && a.id < b.id);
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
    ImGui::TextWrapped("%s", ui_text(v->in_session ? "settings.intro.session" : "settings.intro.launcher"));
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##search", ui_text("settings.search"), v->search, sizeof(v->search));
    std::string search = folded(v->search);
    int result = settings_autosave_result(v->autosave);
    if (result != Z_ERROR_NOT_FOUND) {
        ImGui::PushStyleColor(ImGuiCol_Text,
                              result == Z_OK ? ImGui::GetStyle().Colors[ImGuiCol_TextDisabled] : kNoteColor);
        ImGui::TextWrapped("%s", ui_text(result == Z_OK ? "settings.saved" : "settings.save_failed"));
        ImGui::PopStyleColor();
    }
    std::vector<SettingsGroup> groups = settings_groups(v->registry);
    for (const SettingsGroup &g : groups) {
        std::vector<int> shown;
        for (size_t i = 0; i < g.options.size(); i++) {
            if (!g.remapping && matches(g.options[i], search))
                shown.push_back(static_cast<int>(i));
        }
        bool title_matches = folded(g.title).find(search) != std::string::npos;
        if (!search.empty() && shown.empty() && !(g.remapping && title_matches))
            continue;
        if (v->draws == 0 && word_in(v->open, g.id))
            ImGui::SetNextItemOpen(true);
        if (!search.empty())
            ImGui::SetNextItemOpen(true);
        if (!ImGui::CollapsingHeader((g.title + "###group." + g.id).c_str()))
            continue;
        /* Opened from the command line: brought to the top once its place is known. */
        if (v->draws == 1 && word_in(v->open, g.id) && v->open.find(',') == std::string::npos)
            ImGui::SetScrollHereY(0.0f);
        ImGui::PushID(g.id.c_str());
        if (g.remapping) {
            if (v->input)
                input_screen_draw(&v->input_screen, v->input, now_ns);
            else
                ImGui::TextDisabled("%s", ui_text("settings.input.unavailable"));
        } else {
            for (int i : shown) {
                ZcfgOption *o = g.options[static_cast<size_t>(i)];
                int index = 0;
                while (index < zcfg_count(v->registry) && zcfg_at(v->registry, index) != o)
                    index++;
                draw_option(v, o, index);
            }
            bool any_changed = false;
            for (ZcfgOption *o : g.options)
                any_changed = any_changed || !zcfg_is_default(o);
            ImGui::BeginDisabled(!any_changed);
            if (ImGui::Button(ui_text("settings.defaults"))) {
                for (ZcfgOption *o : g.options) {
                    if (!zcfg_is_default(o))
                        zcfg_reset(o);
                }
            }
            ImGui::EndDisabled();
        }
        ImGui::PopID();
    }
    v->draws++;
}

bool settings_view_route_event(SettingsView *v, const ZpEvent *event) {
    return input_screen_route_event(&v->input_screen, v->input, event);
}
