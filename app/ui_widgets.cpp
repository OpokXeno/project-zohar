/* The drawing helpers of the launcher and the settings view. */
#include "ui_widgets.h"

#include <algorithm>

ImVec4 ui_color_ok() {
    return ImVec4(0.47f, 0.82f, 0.53f, 1.0f);
}

ImVec4 ui_color_warning() {
    return ImVec4(0.96f, 0.74f, 0.36f, 1.0f);
}

ImVec4 ui_color_accent() {
    return ImVec4(0.45f, 0.70f, 1.0f, 1.0f);
}

float ui_reading_width() {
    /* The characters of the built-in face are a little over half the font size wide. */
    return std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 42.0f);
}

void ui_page_title(const char *text) {
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.45f);
    ImGui::TextUnformatted(text);
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
}

void ui_heading(const char *text) {
    ImGui::Dummy(ImVec2(0.0f, kUiSpace));
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.15f);
    ImGui::TextUnformatted(text);
    ImGui::PopFont();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    ImVec4 rule = ImGui::GetStyleColorVec4(ImGuiCol_Separator);
    rule.w *= 0.6f;
    ImGui::GetWindowDrawList()->AddLine(ImVec2(at.x, at.y + 1.0f), ImVec2(at.x + width, at.y + 1.0f),
                                        ImGui::GetColorU32(rule));
    ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
}

void ui_colored(const ImVec4 &color, const char *text) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ui_wrapped(text);
    ImGui::PopStyleColor();
}

void ui_muted(const char *text) {
    ui_colored(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled), text);
}

void ui_wrapped(const char *text) {
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ui_reading_width());
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
}

bool ui_primary_button(const char *label, const ImVec2 &size) {
    const ImVec4 base(0.20f, 0.44f, 0.80f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_Button, base);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.52f, 0.90f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.17f, 0.38f, 0.70f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    const bool pressed = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    return pressed;
}

float ui_button_width(const char *label) {
    return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
}
