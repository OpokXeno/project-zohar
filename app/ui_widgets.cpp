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

bool ui_fold(const char *label, ImGuiTreeNodeFlags extra) {
    /* The box spills to the left by its own padding, so that the arrow sits where the text of the
     * column starts; the clipping is widened by as much, since the column often starts at the edge
     * of a child window. */
    const float pad = ImGui::GetStyle().FramePadding.x;
    ImDrawList *draw = ImGui::GetWindowDrawList();
    ImGui::PushClipRect(ImVec2(draw->GetClipRectMin().x - pad, draw->GetClipRectMin().y), draw->GetClipRectMax(),
                        false);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() - pad);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(pad, ImGui::GetStyle().FramePadding.y));
    /* The hover box is drawn here, under the label and with the corners of the other controls; the
     * tree node's own square one is turned off. */
    ImDrawListSplitter splitter;
    splitter.Split(draw, 2);
    splitter.SetCurrentChannel(draw, 1);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    const bool open = ImGui::TreeNodeEx(
        label, ImGuiTreeNodeFlags_SpanLabelWidth | ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_NoTreePushOnOpen | extra);
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar();
    if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
        splitter.SetCurrentChannel(draw, 0);
        draw->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                            ImGui::GetColorU32(ImGui::IsItemActive() ? ImGuiCol_HeaderActive : ImGuiCol_HeaderHovered),
                            ImGui::GetStyle().FrameRounding);
    }
    splitter.Merge(draw);
    ImGui::PopClipRect();
    if (open && !(extra & ImGuiTreeNodeFlags_NoTreePushOnOpen))
        ImGui::TreePush(label);
    return open;
}

bool ui_small_button(const char *label) {
    /* ImGui's own small button has no room above and below its label; this one keeps half the
     * padding of a full button. */
    const ImVec2 pad = ImGui::GetStyle().FramePadding;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(pad.x * 0.8f, pad.y * 0.5f));
    const bool pressed = ImGui::Button(label);
    ImGui::PopStyleVar();
    return pressed;
}
