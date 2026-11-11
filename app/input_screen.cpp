/* The remapping screen. */
#include "input_screen.h"

#include "zohar/zi.h"
#include "zohar/zp.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>

namespace {

const ImVec4 kConflictColor(1.0f, 0.75f, 0.25f, 1.0f);

std::string action_label(int control) {
    const ZiAction *action = zi_action_of_control(control);
    return action ? action->label : "control " + std::to_string(control);
}

/* The combo of a pad's gamepad rule: auto, none, or one of the models the screen knows. */
void draw_pad_rule(InputRuntime *rt, int port, const std::vector<std::string> &ids) {
    char label[32];
    std::snprintf(label, sizeof(label), "Pad %d gamepad", port + 1);
    std::string current = input_pad_gamepad(rt, port);
    std::string shown = current == "auto"   ? "the first free gamepad"
                        : current == "none" ? "none"
                                            : input_profile_label(rt, current);
    if (ImGui::BeginCombo(label, shown.c_str())) {
        if (ImGui::Selectable("the first free gamepad", current == "auto"))
            input_set_pad_gamepad(rt, port, "auto");
        if (ImGui::Selectable("none", current == "none"))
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
    static const char *const kPads[] = {"pad 1", "pad 2", "none"};
    int keyboard = input_keyboard_pad(rt);
    int choice = keyboard < 0 ? 2 : keyboard;
    if (ImGui::Combo("Keyboard and mouse drive", &choice, kPads, 3))
        input_set_keyboard_pad(rt, choice < ZI_PORTS ? choice : -1);
    for (int port = 0; port < ZI_PORTS; port++)
        draw_pad_rule(rt, port, ids);
    ZiDeviceInfo pads[16];
    int count = std::min(zi_gamepad_list(pads, 16), 16);
    if (count == 0)
        ImGui::TextDisabled("No gamepad is connected.");
    for (int i = 0; i < count; i++) {
        std::string label = pads[i].model[0] ? input_profile_label(rt, pads[i].model) : "a gamepad of unknown model";
        if (pads[i].port >= 0)
            ImGui::BulletText("%s: pad %d", label.c_str(), pads[i].port + 1);
        else
            ImGui::BulletText("%s: no pad", label.c_str());
    }
}

void draw_tuning(InputRuntime *rt, const std::string &id) {
    ZiTuning t = input_tuning(rt, id);
    int dead_zone = t.dead_zone, threshold = t.threshold, sensitivity = t.stick_sensitivity;
    if (ImGui::SliderInt("Stick dead zone", &dead_zone, 0, 90, "%d%%"))
        input_set_dead_zone(rt, id, dead_zone);
    ImGui::SetItemTooltip("Travel of a stick read as rest. The game applies its own dead zone after it.");
    if (ImGui::SliderInt("Button threshold", &threshold, 1, 100, "%d%%"))
        input_set_threshold(rt, id, threshold);
    ImGui::SetItemTooltip("Travel of an axis, such as a trigger, that presses the button bound to it.");
    if (ImGui::SliderInt("Stick sensitivity", &sensitivity, 10, 400, "%d%%"))
        input_set_sensitivity(rt, id, sensitivity);
    ImGui::SetItemTooltip("The factor on a stick's travel: above 100%% the full range is reached sooner.");
}

void draw_bindings(InputScreen *screen, InputRuntime *rt, const std::string &id, uint64_t now_ns) {
    std::vector<ZiBinding> bindings = input_bindings(rt, id);
    std::vector<InputConflict> conflicts = input_conflicts(rt, id);
    if (!conflicts.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, kConflictColor);
        ImGui::TextWrapped("%d %s more than one action. That is allowed: each of them is pressed together.",
                           static_cast<int>(conflicts.size()),
                           conflicts.size() == 1 ? "source drives" : "sources drive");
        ImGui::PopStyleColor();
    }
    std::string capture_id;
    int capture_control = -1;
    bool capturing = input_capturing(rt, &capture_id, &capture_control, now_ns, nullptr);
    int count = 0;
    const ZiAction *actions = zi_actions(&count);
    if (!ImGui::BeginTable("bindings", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH))
        return;
    ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 150.0f);
    ImGui::TableSetupColumn("Sources", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 140.0f);
    ImGui::TableHeadersRow();
    for (int a = 0; a < count; a++) {
        int control = actions[a].control;
        ImGui::PushID(a);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(actions[a].label);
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
                ImGui::SetItemTooltip("Also drives %s. Click to remove it from %s.", also.c_str(), actions[a].label);
            } else {
                ImGui::SetItemTooltip("Click to remove it from %s.", actions[a].label);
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
            ImGui::TextDisabled("none");
        ImGui::TableNextColumn();
        if (capturing && capture_id == id && capture_control == control) {
            ImGui::TextUnformatted("press...");
        } else {
            ImGui::BeginDisabled(capturing);
            if (ImGui::SmallButton("Set"))
                input_capture_begin(rt, id, control, true, now_ns);
            ImGui::SetItemTooltip("The next press replaces the sources of %s.", actions[a].label);
            ImGui::SameLine();
            if (ImGui::SmallButton("Add"))
                input_capture_begin(rt, id, control, false, now_ns);
            ImGui::SetItemTooltip("The next press is one more source of %s.", actions[a].label);
            ImGui::SameLine();
            ImGui::BeginDisabled(!any);
            if (ImGui::SmallButton("Clear"))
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
    const char *what = id == ZI_PROFILE_KEYBOARD ? "a key, a mouse button or the mouse wheel"
                                                 : "a button, a trigger or a stick of the gamepad";
    ImGui::PushStyleColor(ImGuiCol_Text, kConflictColor);
    ImGui::TextWrapped("Press %s for %s (%s). Escape cancels. %d s left.", what, action_label(control).c_str(),
                       input_profile_label(rt, id).c_str(), static_cast<int>((left + 999999999ull) / 1000000000ull));
    ImGui::PopStyleColor();
    if (ImGui::Button("Stop waiting"))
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
            screen->message = action + " now has: " + sources + ".";
        } else {
            screen->message = state == ZI_CAPTURE_TIMED_OUT ? "No press came in time: " + action + " is unchanged."
                                                            : "Cancelled: " + action + " is unchanged.";
        }
    }
    ImGui::TextWrapped("A change takes effect at once, in a running game too, and is saved. The game reads two pads: "
                       "each device drives one of them.");
    std::vector<std::string> ids = input_profile_ids(rt);
    ImGui::SeparatorText("Pads");
    draw_pads(rt, ids);
    ImGui::SeparatorText("Bindings");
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
            ImGui::TextWrapped("This model uses the profile of any gamepad. A change here gives it a profile of its "
                               "own.");
        if (profile == ZI_PROFILE_GAMEPAD)
            ImGui::TextWrapped("For every gamepad whose model has no profile of its own.");
        if (profile != ZI_PROFILE_KEYBOARD)
            draw_tuning(rt, profile);
        draw_bindings(screen, rt, profile, now_ns);
        if (ImGui::Button(model ? "Use the profile of any gamepad" : "Back to the defaults"))
            input_reset_profile(rt, profile);
        ImGui::EndTabItem();
    }
    screen->select.clear();
    ImGui::EndTabBar();
}

bool input_screen_route_event(InputScreen *screen, InputRuntime *rt, const ZpEvent *event) {
    std::string id;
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
