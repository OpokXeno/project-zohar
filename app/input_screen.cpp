/* The remapping screen. */
#include "input_screen.h"

#include "speed_screen.h"
#include "ui_strings.h"

#include "zohar/zi.h"
#include "zohar/zp.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>

namespace {

const ImVec4 kConflictColor(1.0f, 0.75f, 0.25f, 1.0f);

std::string action_label(int control) {
    const ZiAction *action = zi_action_of_control(control);
    if (!action)
        return ui_format("input.control_number", {std::to_string(control)});
    return ui_text((std::string("input.action.") + action->name).c_str());
}

/* The combo of a pad's gamepad rule: auto, none, or one of the models the screen knows. */
void draw_pad_rule(InputRuntime *rt, int port, const std::vector<std::string> &ids) {
    std::string label = ui_format("input.pad_gamepad", {std::to_string(port + 1)}) + "###pad" + std::to_string(port);
    std::string current = input_pad_gamepad(rt, port);
    std::string shown = current == "auto"   ? ui_text("input.pad_gamepad.auto")
                        : current == "none" ? ui_text("input.none")
                                            : input_profile_label(rt, current);
    if (ImGui::BeginCombo(label.c_str(), shown.c_str())) {
        if (ImGui::Selectable(ui_label("input.pad_gamepad.auto", "auto").c_str(), current == "auto"))
            input_set_pad_gamepad(rt, port, "auto");
        if (ImGui::Selectable(ui_label("input.none", "none").c_str(), current == "none"))
            input_set_pad_gamepad(rt, port, "none");
        for (const std::string &id : ids) {
            if (id == ZI_PROFILE_KEYBOARD || id == ZI_PROFILE_GAMEPAD)
                continue;
            if (ImGui::Selectable(input_profile_label(rt, id).c_str(), current == id))
                input_set_pad_gamepad(rt, port, id);
        }
        ImGui::EndCombo();
    }
}

void draw_pads(InputRuntime *rt, const std::vector<std::string> &ids) {
    const char *const choices[] = {ui_text("input.pad1"), ui_text("input.pad2"), ui_text("input.none")};
    int keyboard = input_keyboard_pad(rt);
    int choice = keyboard < 0 ? 2 : keyboard;
    if (ImGui::Combo(ui_label("input.keyboard_drives", "keyboard_pad").c_str(), &choice, choices, 3))
        input_set_keyboard_pad(rt, choice < ZI_PORTS ? choice : -1);
    for (int port = 0; port < ZI_PORTS; port++)
        draw_pad_rule(rt, port, ids);
    ZiDeviceInfo pads[16];
    int count = std::min(zi_gamepad_list(pads, 16), 16);
    if (count == 0)
        ImGui::TextDisabled("%s", ui_text("input.no_gamepad"));
    for (int i = 0; i < count; i++) {
        std::string label =
            pads[i].model[0] ? input_profile_label(rt, pads[i].model) : std::string(ui_text("input.unknown_model"));
        if (pads[i].port >= 0)
            ImGui::BulletText("%s",
                              ui_format("input.gamepad_on_pad", {label, std::to_string(pads[i].port + 1)}).c_str());
        else
            ImGui::BulletText("%s", ui_format("input.gamepad_no_pad", {label}).c_str());
    }
}

void draw_tuning(InputRuntime *rt, const std::string &id) {
    ZiTuning t = input_tuning(rt, id);
    int dead_zone = t.dead_zone, threshold = t.threshold, sensitivity = t.stick_sensitivity;
    if (ImGui::SliderInt(ui_label("input.dead_zone", "dead_zone").c_str(), &dead_zone, 0, 90, "%d%%"))
        input_set_dead_zone(rt, id, dead_zone);
    ImGui::SetItemTooltip("%s", ui_text("input.dead_zone.help"));
    if (ImGui::SliderInt(ui_label("input.threshold", "threshold").c_str(), &threshold, 1, 100, "%d%%"))
        input_set_threshold(rt, id, threshold);
    ImGui::SetItemTooltip("%s", ui_text("input.threshold.help"));
    if (ImGui::SliderInt(ui_label("input.sensitivity", "sensitivity").c_str(), &sensitivity, 10, 400, "%d%%"))
        input_set_sensitivity(rt, id, sensitivity);
    ImGui::SetItemTooltip("%s", ui_text("input.sensitivity.help"));
}

void draw_bindings(InputScreen *screen, InputRuntime *rt, const std::string &id, uint64_t now_ns) {
    std::vector<ZiBinding> bindings = input_bindings(rt, id);
    std::vector<InputConflict> conflicts = input_conflicts(rt, id);
    if (!conflicts.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, kConflictColor);
        ImGui::TextWrapped("%s", ui_format(conflicts.size() == 1 ? "input.conflicts.one" : "input.conflicts.many",
                                           {std::to_string(conflicts.size())})
                                     .c_str());
        ImGui::PopStyleColor();
    }
    std::string capture_id;
    int capture_control = -1;
    bool capturing = input_capturing(rt, &capture_id, &capture_control, now_ns, nullptr);
    int count = 0;
    const ZiAction *actions = zi_actions(&count);
    if (!ImGui::BeginTable("bindings", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH))
        return;
    /* The fixed columns fit their contents, whose width depends on the language. */
    ImGui::TableSetupColumn(ui_text("input.column.action"), ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn(ui_text("input.column.sources"), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableHeadersRow();
    for (int a = 0; a < count; a++) {
        int control = actions[a].control;
        ImGui::PushID(a);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        std::string action = action_label(control);
        ImGui::TextUnformatted(action.c_str());
        ImGui::TableNextColumn();
        int which = 0;
        bool any = false;
        for (const ZiBinding &b : bindings) {
            if (b.control != control)
                continue;
            any = true;
            ImGui::PushID(which);
            std::vector<int> others = input_conflicts_of(rt, id, b);
            if (!others.empty())
                ImGui::PushStyleColor(ImGuiCol_Text, kConflictColor);
            std::string label = input_source_label(b) + (others.empty() ? "" : " !");
            bool remove = ImGui::SmallButton(label.c_str());
            if (!others.empty()) {
                ImGui::PopStyleColor();
                std::string also;
                for (int other : others)
                    also += (also.empty() ? "" : ", ") + action_label(other);
                ImGui::SetItemTooltip("%s", ui_format("input.source.also", {also, action}).c_str());
            } else {
                ImGui::SetItemTooltip("%s", ui_format("input.source.remove", {action}).c_str());
            }
            ImGui::SameLine();
            ImGui::PopID();
            if (remove) {
                input_unbind(rt, id, control, which);
                ImGui::PopID();
                ImGui::EndTable();
                return; /* the list changed under the loop */
            }
            which++;
        }
        if (!any)
            ImGui::TextDisabled("%s", ui_text("input.none"));
        ImGui::TableNextColumn();
        if (capturing && capture_id == id && capture_control == control) {
            ImGui::TextUnformatted(ui_text("input.press"));
        } else {
            ImGui::BeginDisabled(capturing);
            if (ImGui::SmallButton(ui_label("input.set", "set").c_str()))
                input_capture_begin(rt, id, control, true, now_ns);
            ImGui::SetItemTooltip("%s", ui_format("input.set.help", {action}).c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton(ui_label("input.add", "add").c_str()))
                input_capture_begin(rt, id, control, false, now_ns);
            ImGui::SetItemTooltip("%s", ui_format("input.add.help", {action}).c_str());
            ImGui::SameLine();
            ImGui::BeginDisabled(!any);
            if (ImGui::SmallButton(ui_label("input.clear", "clear").c_str()))
                input_clear(rt, id, control);
            ImGui::EndDisabled();
            ImGui::EndDisabled();
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
    (void)screen;
}

void draw_capture(InputScreen *screen, InputRuntime *rt, uint64_t now_ns) {
    screen->cancel_hovered = false;
    std::string id;
    int control = 0;
    uint64_t left = 0;
    if (!input_capturing(rt, &id, &control, now_ns, &left)) {
        if (!screen->message.empty())
            ImGui::TextWrapped("%s", screen->message.c_str());
        return;
    }
    const char *key = id == ZI_PROFILE_KEYBOARD ? "input.capture.keyboard" : "input.capture.gamepad";
    ImGui::PushStyleColor(ImGuiCol_Text, kConflictColor);
    ImGui::TextWrapped("%s", ui_format(key, {action_label(control), input_profile_label(rt, id),
                                             std::to_string((left + 999999999ull) / 1000000000ull)})
                                 .c_str());
    ImGui::PopStyleColor();
    if (ImGui::Button(ui_label("input.capture.stop", "stop").c_str()))
        input_capture_cancel(rt);
    screen->cancel_hovered = ImGui::IsItemHovered();
}

} // namespace

void input_screen_draw(InputScreen *screen, InputRuntime *rt, uint64_t now_ns) {
    std::string id;
    int control = 0;
    bool was_capturing = input_capturing(rt, &id, &control, now_ns, nullptr);
    int state = input_capture_update(rt, now_ns);
    if (was_capturing && state != ZI_CAPTURE_WAITING) {
        std::string action = action_label(control);
        if (state == ZI_CAPTURE_DONE) {
            std::vector<ZiBinding> b = input_bindings(rt, id);
            std::string sources;
            for (const ZiBinding &x : b) {
                if (x.control == control)
                    sources += (sources.empty() ? "" : ", ") + input_source_label(x);
            }
            screen->message = ui_format("input.capture.done", {action, sources});
        } else {
            screen->message = ui_format(
                state == ZI_CAPTURE_TIMED_OUT ? "input.capture.timed_out" : "input.capture.cancelled", {action});
        }
    }
    ImGui::TextWrapped("%s", ui_text("input.intro"));
    std::vector<std::string> ids = input_profile_ids(rt);
    ImGui::SeparatorText(ui_text("input.pads"));
    draw_pads(rt, ids);
    /* The fast-forward control is not a control of the game: it has a section of its own. */
    speed_screen_draw(rt, now_ns);
    ImGui::SeparatorText(ui_text("input.bindings"));
    draw_capture(screen, rt, now_ns);
    if (!ImGui::BeginTabBar("profiles"))
        return;
    for (const std::string &profile : ids) {
        ImGuiTabItemFlags flags = screen->select == profile ? ImGuiTabItemFlags_SetSelected : 0;
        std::string label = input_profile_label(rt, profile) + "###" + profile;
        if (!ImGui::BeginTabItem(label.c_str(), nullptr, flags))
            continue;
        bool model = profile != ZI_PROFILE_KEYBOARD && profile != ZI_PROFILE_GAMEPAD;
        if (model && !input_profile_is_own(rt, profile))
            ImGui::TextWrapped("%s", ui_text("input.model_shared"));
        if (profile == ZI_PROFILE_GAMEPAD)
            ImGui::TextWrapped("%s", ui_text("input.gamepad_profile"));
        if (profile != ZI_PROFILE_KEYBOARD)
            draw_tuning(rt, profile);
        draw_bindings(screen, rt, profile, now_ns);
        if (ImGui::Button(ui_label(model ? "input.use_gamepad_profile" : "settings.defaults", "reset").c_str()))
            input_reset_profile(rt, profile);
        ImGui::EndTabItem();
    }
    screen->select.clear();
    ImGui::EndTabBar();
}

bool input_screen_route_event(InputScreen *screen, InputRuntime *rt, const ZpEvent *event) {
    std::string id;
    if (speed_screen_route_event(event))
        return true;
    if (!rt || !input_capturing(rt, &id, nullptr, 0, nullptr))
        return false;
    bool keyboard = id == ZI_PROFILE_KEYBOARD;
    bool to_capture = false;
    switch (event->type) {
    case ZP_EVENT_KEY_DOWN: to_capture = true; break; /* Escape cancels any capture */
    case ZP_EVENT_MOUSE_BUTTON: to_capture = keyboard && event->b && !screen->cancel_hovered; break;
    case ZP_EVENT_MOUSE_WHEEL: to_capture = keyboard; break;
    case ZP_EVENT_GAMEPAD_BUTTON: to_capture = !keyboard && event->c; break;
    case ZP_EVENT_GAMEPAD_AXIS: to_capture = !keyboard; break;
    default: break;
    }
    if (to_capture)
        zi_handle_event(event);
    return to_capture;
}
