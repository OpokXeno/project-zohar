/* The C drawing calls of the debug overlay: thin wrappers of the interface library. */
#include "zohar/zdbg.h"

#include <imgui.h>

#include <cstdarg>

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
