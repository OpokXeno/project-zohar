/* The C drawing calls of the debug overlay: thin wrappers of the interface library. */
#include "zohar/zdbg.h"

#include "zohar/zstr.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

void zdbg_text(const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    ImGui::TextV(format, arguments);
    va_end(arguments);
}

void zdbg_text_colored(uint32_t rgba, const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    ImGui::TextColoredV(ImGui::ColorConvertU32ToFloat4(rgba), format, arguments);
    va_end(arguments);
}

void zdbg_separator(void) {
    ImGui::Separator();
}

void zdbg_same_line(void) {
    ImGui::SameLine();
}

bool zdbg_button(const char *label) {
    return ImGui::Button(label);
}

bool zdbg_checkbox(const char *label, bool *value) {
    return ImGui::Checkbox(label, value);
}

bool zdbg_input_int(const char *label, int *value) {
    return ImGui::InputInt(label, value);
}

bool zdbg_input_text(const char *label, char *text, size_t size) {
    return ImGui::InputText(label, text, size);
}

bool zdbg_selectable(const char *label, bool selected) {
    return ImGui::Selectable(label, selected);
}

void zdbg_progress_bar(float fraction, float width, const char *text) {
    ImGui::ProgressBar(fraction, ImVec2(width > 0 ? width : -1.0f, 0), text);
}

void zdbg_plot_lines(const char *label, const float *values, int count, int offset, float min, float max,
                     float height) {
    ImGui::PlotLines(label, values, count, offset, nullptr, min, max, ImVec2(0, height));
}

void zdbg_push_id(int id) {
    ImGui::PushID(id);
}

void zdbg_pop_id(void) {
    ImGui::PopID();
}

bool zdbg_collapsing_header(const char *label, bool open_at_first) {
    return ImGui::CollapsingHeader(label, open_at_first ? ImGuiTreeNodeFlags_DefaultOpen : 0);
}

bool zdbg_begin_table(const char *id, int columns, float scroll_height) {
    ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit;
    if (scroll_height > 0)
        flags |= ImGuiTableFlags_ScrollY;
    return ImGui::BeginTable(id, columns, flags, ImVec2(0, scroll_height > 0 ? scroll_height : 0));
}

void zdbg_table_column(const char *name) {
    ImGui::TableSetupColumn(name);
}

void zdbg_table_headers(void) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();
}

void zdbg_table_next_row(void) {
    ImGui::TableNextRow();
}

void zdbg_table_next_column(void) {
    ImGui::TableNextColumn();
}

void zdbg_end_table(void) {
    ImGui::EndTable();
}

bool zdbg_begin_child(const char *id, float width, float height) {
    return ImGui::BeginChild(id, ImVec2(width, height), ImGuiChildFlags_Borders);
}

void zdbg_end_child(void) {
    ImGui::EndChild();
}

void zdbg_scroll_to_end_if_at_end(void) {
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
        ImGui::SetScrollHereY(1.0f);
}

/* ---- Calls for panels that people other than their author read ---- */

namespace {

ImVec4 state_colour(ZdbgState state) {
    switch (state) {
    case ZDBG_STATE_GOOD: return ImVec4(0.42f, 0.80f, 0.42f, 1.0f);
    case ZDBG_STATE_WARNING: return ImVec4(0.92f, 0.78f, 0.30f, 1.0f);
    case ZDBG_STATE_ERROR: return ImVec4(0.92f, 0.38f, 0.36f, 1.0f);
    case ZDBG_STATE_INACTIVE: return ImGui::GetStyle().Colors[ImGuiCol_TextDisabled];
    default: return ImGui::GetStyle().Colors[ImGuiCol_Text];
    }
}

/* The reasons of zdbg_begin_disabled, innermost last. */
std::vector<const char *> &disabled_reasons() {
    static std::vector<const char *> reasons;
    return reasons;
}

} // namespace

void zdbg_format_value(double value, ZdbgUnit unit, char *out, size_t size) {
    if (!out || size == 0)
        return;
    switch (unit) {
    case ZDBG_UNIT_MS: std::snprintf(out, size, "%.2f ms", value); break;
    case ZDBG_UNIT_BYTES: {
        static const char *const kUnits[] = {"B", "KiB", "MiB", "GiB"};
        int u = 0;
        double v = value;
        while (u < 3 && (v >= 1024.0 || v <= -1024.0)) {
            v /= 1024.0;
            u++;
        }
        std::snprintf(out, size, u == 0 ? "%.0f %s" : "%.1f %s", v, kUnits[u]);
        break;
    }
    case ZDBG_UNIT_PERCENT: std::snprintf(out, size, "%.1f %%", value); break;
    case ZDBG_UNIT_FRAMES: std::snprintf(out, size, "%.0f frames", value); break;
    case ZDBG_UNIT_SECONDS: std::snprintf(out, size, "%.1f s", value); break;
    case ZDBG_UNIT_PER_SECOND: std::snprintf(out, size, "%.1f per second", value); break;
    case ZDBG_UNIT_COUNT: std::snprintf(out, size, "%.0f", value); break;
    default: std::snprintf(out, size, "%g", value); break;
    }
}

void zdbg_text_wrapped(const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextV(format, arguments);
    ImGui::PopTextWrapPos();
    va_end(arguments);
}

void zdbg_tooltip(const char *text) {
    if (text && text[0] && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        /* A long tooltip is broken into lines of a readable width. */
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

void zdbg_help_mark(const char *text) {
    ImGui::TextDisabled("(?)");
    if (text && text[0] && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

void zdbg_badge(const char *text, ZdbgState state) {
    if (!text)
        return;
    const ImVec2 padding(4.0f, 1.0f);
    ImVec2 size = ImGui::CalcTextSize(text);
    size.x += padding.x * 2;
    size.y += padding.y * 2;
    ImVec2 at = ImGui::GetCursorScreenPos();
    ImVec4 colour = state_colour(state);
    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, ImVec2(at.x + size.x, at.y + size.y),
                        ImGui::GetColorU32(ImVec4(colour.x, colour.y, colour.z, 0.25f)), 3.0f);
    draw->AddRect(at, ImVec2(at.x + size.x, at.y + size.y), ImGui::GetColorU32(colour), 3.0f);
    draw->AddText(ImVec2(at.x + padding.x, at.y + padding.y), ImGui::GetColorU32(colour), text);
    ImGui::Dummy(size);
}

void zdbg_value_row(const char *label, const char *value_text, ZdbgState state) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(label ? label : "");
    ImGui::TableNextColumn();
    ImGui::PushStyleColor(ImGuiCol_Text, state_colour(state));
    /* A long value is broken at the panel's right edge, so that the column grows to the panel's
     * width and no further. */
    const ImGuiStyle &style = ImGui::GetStyle();
    ImGui::PushTextWrapPos(ImGui::GetWindowWidth() - style.WindowPadding.x - style.ScrollbarSize);
    ImGui::TextUnformatted(value_text ? value_text : "");
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

void zdbg_meter(const char *label, double value, double limit, ZdbgUnit unit, ZdbgState state) {
    char value_text[64], limit_text[64], text[160];
    zdbg_format_value(value, unit, value_text, sizeof(value_text));
    if (label && label[0]) {
        ImGui::TextUnformatted(label);
        ImGui::SameLine();
    }
    if (limit <= 0) {
        ImGui::PushStyleColor(ImGuiCol_Text, state_colour(state));
        ImGui::TextUnformatted(value_text);
        ImGui::PopStyleColor();
        return;
    }
    zdbg_format_value(limit, unit, limit_text, sizeof(limit_text));
    std::snprintf(text, sizeof(text), "%s of %s", value_text, limit_text);
    float fraction = static_cast<float>(std::min(1.0, std::max(0.0, value / limit)));
    if (state != ZDBG_STATE_PLAIN)
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, state_colour(state));
    ImGui::ProgressBar(fraction, ImVec2(-1.0f, 0), text);
    if (state != ZDBG_STATE_PLAIN)
        ImGui::PopStyleColor();
}

bool zdbg_combo(const char *label, const ZdbgChoice *choices, int count, int *value) {
    const ZdbgChoice *current = nullptr;
    for (int i = 0; i < count; i++) {
        if (choices[i].value == *value)
            current = &choices[i];
    }
    auto shown = [](const ZdbgChoice *c) { return c ? (c->label ? c->label : c->name ? c->name : "") : ""; };
    bool changed = false;
    if (!ImGui::BeginCombo(label, shown(current)))
        return false;
    /* A long list gets a filter field: the entries whose name or label holds its text. */
    static char filter[64];
    if (ImGui::IsWindowAppearing())
        filter[0] = 0;
    if (count > 12) {
        if (ImGui::IsWindowAppearing())
            ImGui::SetKeyboardFocusHere();
        ImGui::InputText("##filter", filter, sizeof(filter));
    }
    std::string wanted = filter;
    for (char &c : wanted)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (int i = 0; i < count; i++) {
        std::string names = std::string(choices[i].name ? choices[i].name : "") + "\n" + shown(&choices[i]);
        for (char &c : names)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (!wanted.empty() && names.find(wanted) == std::string::npos)
            continue;
        ImGui::PushID(i);
        bool selected = &choices[i] == current;
        if (ImGui::Selectable(shown(&choices[i]), selected)) {
            changed = choices[i].value != *value;
            *value = choices[i].value;
        }
        if (selected)
            ImGui::SetItemDefaultFocus();
        ImGui::PopID();
    }
    ImGui::EndCombo();
    return changed;
}

void zdbg_begin_disabled(const char *reason) {
    disabled_reasons().push_back(reason);
    ImGui::BeginGroup();
    ImGui::BeginDisabled(reason != nullptr);
}

void zdbg_end_disabled(void) {
    ImGui::EndDisabled();
    ImGui::EndGroup();
    std::vector<const char *> &reasons = disabled_reasons();
    const char *reason = reasons.empty() ? nullptr : reasons.back();
    if (!reasons.empty())
        reasons.pop_back();
    zdbg_tooltip(reason);
}

bool zdbg_confirm_button(const char *label, const char *question) {
    if (ImGui::Button(label))
        ImGui::OpenPopup(label);
    bool confirmed = false;
    if (ImGui::BeginPopup(label)) {
        ImGui::TextUnformatted(question ? question : "");
        if (ImGui::Button(zstr_get("overlay.confirm.yes"))) {
            confirmed = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(zstr_get("overlay.confirm.no")))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    return confirmed;
}

void zdbg_text_state(ZdbgState state, const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    ImGui::PushStyleColor(ImGuiCol_Text, state_colour(state));
    ImGui::TextV(format, arguments);
    ImGui::PopStyleColor();
    va_end(arguments);
}

void zdbg_plot_budget(const char *label, const float *values, int count, int offset, float max, float budget,
                      float height, const char *overlay) {
    ImGui::PlotLines(label, values, count, offset, overlay, 0.0f, max, ImVec2(-1.0f, height));
    if (max <= 0 || budget <= 0 || budget > max)
        return;
    /* The line of the budget across the plot's frame, in the colour of a warning. */
    const ImVec2 low = ImGui::GetItemRectMin(), high = ImGui::GetItemRectMax();
    const float padding = ImGui::GetStyle().FramePadding.y;
    const float y = high.y - padding - (high.y - low.y - 2.0f * padding) * (budget / max);
    ImGui::GetWindowDrawList()->AddLine(ImVec2(low.x, y), ImVec2(high.x, y),
                                        ImGui::GetColorU32(state_colour(ZDBG_STATE_WARNING)), 1.0f);
}

bool zdbg_slider_float(const char *label, float *value, float min, float max, const char *format) {
    return ImGui::SliderFloat(label, value, min, max, format ? format : "%.3f");
}

bool zdbg_color_edit3(const char *label, float rgb[3]) {
    return ImGui::ColorEdit3(label, rgb, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
}

void zdbg_copy_text(const char *text) {
    ImGui::SetClipboardText(text ? text : "");
}
