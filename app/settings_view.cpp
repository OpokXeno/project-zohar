/* The settings view of the launcher and the in-game settings page. */
#include "settings_view.h"

#include "display.h"
#include "ui_strings.h"
#include "ui_widgets.h"

#include "zohar/za_dev.h"
#include "zohar/zp.h"
#include "zohar/zsettings.h"
#include "zohar/zstr.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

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

const ImVec4 kNoteColor(0.96f, 0.74f, 0.36f, 1.0f);

/* The words that named the groups before the categories: the namespaces of the keys. */
struct GroupAlias {
    const char *word, *group;
};
const GroupAlias kAliases[] = {
    {"video", "display"}, {"files", "mods"}, {"debug", "advanced"}, {"speed", "game"}, {"saves", "game"},
};

/* The labels of the games by id, for the sections of their options. */
std::vector<std::pair<std::string, std::string>> &game_labels() {
    static std::vector<std::pair<std::string, std::string>> labels;
    return labels;
}

std::string game_label(const std::string &id) {
    for (const auto &l : game_labels()) {
        if (l.first == id)
            return l.second;
    }
    return id;
}

/* The category and section of an option (zsettings.h). */
void place_of(const ZcfgOption *o, std::string *group, std::string *section) {
    char place[128];
    *group = zsettings_group(o, place, sizeof(place));
    *section = place;
}

std::string section_title(const std::string &id) {
    if (id.empty())
        return "";
    if (id.compare(0, 5, "game.") == 0)
        return game_label(id.substr(5));
    if (id.compare(0, 6, "other.") == 0)
        return ui_format("settings.group.other", {id.substr(6)});
    return ui_text(("settings.section." + id).c_str());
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

/* One option as a row of its section's table: a mark when it is not at its default, its label and
 * its widget. A dependent option is indented under the one it depends on. The row pointed at, or the
 * one the keyboard or a gamepad is on, is the one the help strip describes. */
void draw_option(SettingsView *v, ZcfgOption *o, int index, bool dependent) {
    std::string label = std::string("##") + zcfg_key(o);
    ImGui::PushID(index);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::BeginDisabled(!settings_option_enabled(v->registry, o));
    if (dependent)
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 1.2f);
    ImGui::AlignTextToFramePadding();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(ui_option_label(o).c_str());
    ImGui::PopTextWrapPos();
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
                if (zsettings_choice_hidden(o, i))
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

/* The rows of a section: a table of two columns, the labels and the widgets, no wider than a
 * comfortable line so that a label stays near its widget in a wide window. */
void draw_rows(SettingsView *v, const std::vector<ZcfgOption *> &options) {
    const float width = std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 50.0f);
    const float value = std::clamp(width * 0.46f, ImGui::GetFontSize() * 11.0f, ImGui::GetFontSize() * 24.0f);
    if (!ImGui::BeginTable("##options", 2, ImGuiTableFlags_SizingFixedFit, ImVec2(width, 0.0f)))
        return;
    ImGui::TableSetupColumn("##label", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthFixed, value);
    for (ZcfgOption *o : options)
        draw_option(v, o, index_of(v, o), zsettings_dependent(o));
    ImGui::EndTable();
}

/* The options of one category, section by section, and the button that takes the category back
 * to its defaults. While a search is typed every match shows, and folded sections open. */
void draw_group(SettingsView *v, const SettingsGroup &g, const std::string &search) {
    bool any = false;
    for (const SettingsSection &s : g.sections) {
        std::vector<ZcfgOption *> shown;
        for (ZcfgOption *o : s.options) {
            if (!settings_option_listed(o) || !matches(o, search))
                continue;
            /* An option that does nothing under the present choice of another waits out of sight. */
            if (search.empty() && zsettings_dependent(o) && !settings_option_enabled(v->registry, o))
                continue;
            shown.push_back(o);
        }
        if (shown.empty())
            continue;
        any = true;
        ImGui::PushID(s.id.c_str());
        if (s.folded && search.empty()) {
            ImGui::Dummy(ImVec2(0.0f, kUiSpace));
            const bool open = ui_fold((s.title + "###fold").c_str(), ImGuiTreeNodeFlags_NoTreePushOnOpen);
            if (open)
                draw_rows(v, shown);
        } else {
            if (!s.title.empty())
                ui_heading(s.title.c_str());
            draw_rows(v, shown);
        }
        ImGui::PopID();
    }
    if (!search.empty())
        return;
    if (!any)
        ui_muted(ui_text("settings.group.empty"));
    if (!g.note.empty()) {
        ImGui::Dummy(ImVec2(0.0f, kUiSpace));
        ui_muted(ui_text(g.note.c_str()));
    }
    bool any_changed = false;
    for (ZcfgOption *o : g.options)
        any_changed = any_changed || !zcfg_is_default(o);
    ImGui::Dummy(ImVec2(0.0f, kUiSpaceGroup));
    ImGui::BeginDisabled(!any_changed);
    if (ui_small_button(ui_label("settings.defaults", "defaults").c_str())) {
        for (ZcfgOption *o : g.options) {
            if (!zcfg_is_default(o))
                zcfg_reset(o);
        }
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("%s", ui_format("settings.defaults.help", {g.title}).c_str());
}

/* The help strip under the options: the label and the key in the settings file of the option last
 * pointed at, what waits for a restart, its description at a reading measure, and a way back to its
 * default when it is changed. */
void draw_help(SettingsView *v, float height) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(1.0f, 1.0f, 1.0f, 0.035f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 8.0f));
    ImGui::BeginChild("##help", ImVec2(0, height), ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    ZcfgOption *o = v->help;
    if (!o) {
        ui_muted(ui_text("settings.help.hint"));
        ImGui::EndChild();
        return;
    }
    ImGui::TextUnformatted(ui_option_label(o).c_str());
    if (ui_option_label(o) != zcfg_key(o)) {
        ImGui::SameLine(0.0f, kUiSpaceGroup);
        ImGui::TextDisabled("%s", zcfg_key(o));
    }
    if (!zcfg_is_default(o)) {
        const char *back = ui_text("settings.help.reset");
        const float width = ui_button_width(back);
        ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - width));
        if (ui_small_button(ui_label("settings.help.reset", "reset_one").c_str()))
            zcfg_reset(o);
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
    if (note)
        ui_colored(kNoteColor, ui_text(note));
    const std::string description = ui_option_description(o);
    if (!description.empty())
        ui_wrapped(description.c_str());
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
    char section[128];
    zsettings_group(o, section, sizeof(section));
    /* The sections of the categories and of the rules, as names that last. */
    static const char *const kNames[] = {"window",    "picture", "frames", "quality", "effects", "advanced",
                                         "volume",    "output",  "speed",  "saves",   "tools",   "mod_lists"};
    for (const char *name : kNames) {
        if (!std::strcmp(section, name))
            return name;
    }
    return nullptr;
}

const char *settings_group_for(const ZcfgOption *o) {
    const char *group = zsettings_group(o, nullptr, 0);
    for (int i = 0; zsettings_group_id(i); i++) {
        if (!std::strcmp(group, zsettings_group_id(i)))
            return zsettings_group_id(i);
    }
    return "advanced";
}

std::string settings_group_of_word(const std::string &word) {
    for (int i = 0; zsettings_group_id(i); i++) {
        if (word == zsettings_group_id(i))
            return word;
    }
    for (const GroupAlias &a : kAliases) {
        if (word == a.word)
            return a.group;
    }
    if (word.compare(0, 5, "game.") == 0)
        return "game";
    return "";
}

void settings_set_game_label(const std::string &id, const std::string &label) {
    for (auto &l : game_labels()) {
        if (l.first == id) {
            l.second = label;
            return;
        }
    }
    game_labels().push_back({id, label});
}

bool settings_option_listed(const ZcfgOption *o) {
    return zsettings_listed(o);
}

bool settings_option_enabled(ZcfgRegistry *r, const ZcfgOption *o) {
    return zsettings_enabled(r, o);
}

std::vector<SettingsGroup> settings_groups(ZcfgRegistry *r) {
    std::vector<SettingsGroup> groups;
    for (int index = 0; zsettings_group_id(index); index++) {
        SettingsGroup g;
        g.id = zsettings_group_id(index);
        g.title = ui_text(("settings.group." + g.id).c_str());
        g.remapping = g.id == "input";
        if (g.id == "mods")
            g.note = "settings.mods.note";
        for (int s = 0; zsettings_group_section(index, s); s++) {
            const char *section = zsettings_group_section(index, s);
            g.sections.push_back({section, section_title(section), false, {}});
            if (!section[0])
                break;
        }
        groups.push_back(std::move(g));
    }
    auto group_of = [&](const std::string &id) -> SettingsGroup & {
        for (SettingsGroup &g : groups) {
            if (g.id == id)
                return g;
        }
        return groups.back(); /* place_of names only the categories above */
    };
    /* The options in their place: by their rank, the others in their order. */
    std::vector<ZcfgOption *> options;
    for (int i = 0; i < zcfg_count(r); i++)
        options.push_back(zcfg_at(r, i));
    std::stable_sort(options.begin(), options.end(),
                     [](const ZcfgOption *a, const ZcfgOption *b) { return zsettings_rank(a) < zsettings_rank(b); });
    for (ZcfgOption *o : options) {
        std::string group, section;
        place_of(o, &group, &section);
        SettingsGroup &g = group_of(group);
        g.options.push_back(o);
        if (g.remapping)
            continue;
        SettingsSection *into = nullptr;
        for (SettingsSection &s : g.sections) {
            if (s.id == section)
                into = &s;
        }
        if (!into) {
            g.sections.push_back({section, section_title(section), false, {}});
            into = &g.sections.back();
        }
        into->options.push_back(o);
    }
    for (SettingsGroup &g : groups) {
        for (SettingsSection &s : g.sections)
            s.folded = s.id == "advanced" || s.id == "mod_lists";
        g.sections.erase(std::remove_if(g.sections.begin(), g.sections.end(),
                                        [](const SettingsSection &s) { return s.options.empty(); }),
                         g.sections.end());
    }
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
    for (; a->followed < zcfg_count(a->registry); a->followed++) {
        ZcfgOption *o = zcfg_at(a->registry, a->followed);
        zcfg_on_change(o, mark_changed, a);
        /* Registered and set since the last flush: the name of a new control profile. */
        a->dirty = a->dirty || !zcfg_is_default(o);
    }
}

} // namespace

SettingsAutosave *settings_autosave_start(ZcfgRegistry *r, const std::string &path) {
    SettingsAutosave *a = new SettingsAutosave();
    a->registry = r;
    a->path = path;
    follow_new_options(a);
    a->dirty = false; /* what was read from the file */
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
    std::vector<SettingsGroup> groups = settings_groups(v->registry);
    /* The category shown: the one chosen, else the first named at the start, else the first. */
    if (v->draws == 0 && v->current.empty())
        v->current = settings_group_of_word(v->open.substr(0, v->open.find(',')));
    bool known = false;
    for (const SettingsGroup &g : groups)
        known = known || g.id == v->current;
    if (!known && !groups.empty())
        v->current = groups.front().id;

    /* With the categories listed outside, the page's title is the category's, and the search sits at
     * the right end of the title's line. */
    const float search_width = std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 20.0f);
    if (v->outside_list) {
        std::string title = ui_text("settings.page.title");
        for (const SettingsGroup &g : groups) {
            if (g.id == v->current && v->search[0] == '\0')
                title = g.title;
        }
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.45f);
        ImGui::TextUnformatted(title.c_str());
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::SetCursorPosX(
            std::max(ImGui::GetCursorPosX(), ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - search_width));
    }
    ImGui::SetNextItemWidth(search_width);
    ImGui::InputTextWithHint("##search", ui_text("settings.search"), v->search, sizeof(v->search));
    if (v->outside_list)
        ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
    std::string search = folded(v->search);
    int result = settings_autosave_result(v->autosave);
    if (result != Z_ERROR_NOT_FOUND && result != Z_OK)
        ui_colored(kNoteColor, ui_text("settings.save_failed"));
    const ImGuiStyle &style = ImGui::GetStyle();
    /* The help strip: its title and four lines, three and a half in a low window. The remapping screen
     * has tooltips of its own and no strip. */
    bool remapping = false;
    for (const SettingsGroup &g : groups)
        remapping = remapping || (g.remapping && g.id == v->current && v->search[0] == '\0' && v->outside_list);
    const float lines = ImGui::GetContentRegionAvail().y > ImGui::GetFontSize() * 30.0f ? 5.0f : 3.5f;
    const float help_height = remapping ? 0.0f : ImGui::GetTextLineHeightWithSpacing() * lines + 16.0f;
    const float body_height = remapping ? 0.0f : -(help_height + style.ItemSpacing.y);
    v->pointed = v->focused = nullptr;
    auto draw_body = [&](const SettingsGroup &g) {
        ImGui::PushID(g.id.c_str());
        if (g.remapping) {
            if (v->input)
                input_screen_draw(&v->input_screen, v->input, now_ns);
            else
                ui_muted(ui_text("settings.input.unavailable"));
        } else {
            draw_group(v, g, search);
        }
        ImGui::PopID();
    };
    if (!search.empty()) {
        /* A search shows what it finds in every category, one below the other. */
        ImGui::BeginChild("##found", ImVec2(0, body_height));
        bool found = false;
        for (const SettingsGroup &g : groups) {
            bool any = false;
            for (const ZcfgOption *o : g.options)
                any = any || (!g.remapping && settings_option_listed(o) && matches(o, search));
            bool title_matches = folded(g.title).find(search) != std::string::npos;
            if (!any && !(g.remapping && title_matches))
                continue;
            found = true;
            ui_page_title(g.title.c_str());
            draw_body(g);
            ImGui::Dummy(ImVec2(0.0f, kUiSpaceGroup));
        }
        if (!found)
            ui_muted(ui_format("settings.search.none", {v->search}).c_str());
        ImGui::EndChild();
    } else if (v->outside_list) {
        /* The categories are listed by the caller (the launcher's bar): the one chosen fills the page. */
        for (const SettingsGroup &g : groups) {
            if (g.id != v->current)
                continue;
            ImGui::BeginChild("##tab", ImVec2(0, body_height));
            draw_body(g);
            ImGui::EndChild();
        }
    } else if (ImGui::BeginTabBar("##groups", ImGuiTabBarFlags_FittingPolicyScroll)) {
        const std::string wanted = v->current; /* the tab drawn first changes current */
        for (const SettingsGroup &g : groups) {
            ImGuiTabItemFlags flags = v->draws == 0 && g.id == wanted ? ImGuiTabItemFlags_SetSelected : 0;
            if (!ImGui::BeginTabItem((g.title + "###group." + g.id).c_str(), nullptr, flags))
                continue;
            v->current = g.id;
            ImGui::BeginChild("##tab", ImVec2(0, body_height));
            draw_body(g);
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
    if (!remapping)
        draw_help(v, help_height);
    v->draws++;
}

bool settings_view_route_event(SettingsView *v, const ZpEvent *event) {
    return input_screen_route_event(&v->input_screen, v->input, event);
}
