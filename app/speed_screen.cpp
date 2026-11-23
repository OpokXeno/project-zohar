/* The fast-forward control on the remapping screen. */
#include "speed_screen.h"

#include "ui_strings.h"

#include "zohar/zi.h"

#include <imgui.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace {

const ImVec4 kConflictColor(1.0f, 0.75f, 0.25f, 1.0f);

/* The capture that waits: 0 none, 1 the keyboard and mouse sources, 2 the gamepad's. */
struct Capture {
    int which = 0;
    bool replace = false;
    uint64_t deadline = 0;
    bool cancel_hovered = false;
    std::string message; /* the outcome of the last capture */
};
Capture g_capture;

std::vector<ZiBinding> sources_of(const char *text) {
    std::vector<ZiBinding> out;
    const std::string all = text;
    size_t at = 0;
    while (at < all.size()) {
        while (at < all.size() && all[at] == ' ')
            at++;
        size_t end = all.find(' ', at);
        if (end == std::string::npos)
            end = all.size();
        ZiBinding b = {};
        if (end > at && zi_source_parse(all.substr(at, end - at).c_str(), &b) == Z_OK)
            out.push_back(b);
        at = end;
    }
    return out;
}

std::string text_of(const std::vector<ZiBinding> &sources) {
    std::string text;
    for (const ZiBinding &b : sources) {
        char one[64];
        zi_source_format(&b, one, sizeof(one));
        text += (text.empty() ? "" : " ") + std::string(one);
    }
    return text;
}

bool same(const ZiBinding &a, const ZiBinding &b) {
    return a.source == b.source && a.code == b.code;
}

/* The controls of the game that the source also drives in the profile, as a text. */
std::string game_use(InputRuntime *rt, const char *profile, const ZiBinding &b) {
    std::string controls;
    for (const ZiBinding &x : input_bindings(rt, profile)) {
        if (!same(x, b))
            continue;
        const ZiAction *action = zi_action_of_control(x.control);
        std::string name = action ? ui_text((std::string("input.action.") + action->name).c_str())
                                  : ui_format("input.control_number", {std::to_string(x.control)});
        controls += (controls.empty() ? "" : ", ") + name;
    }
    return controls;
}

void finish_capture(ZcfgOption *option, ZiBinding source) {
    if (source.source == ZI_SOURCE_MOUSE_WHEEL) {
        g_capture.message = ui_text("input.fast_forward.wheel");
        return;
    }
    source.control = 0;
    source.threshold = 0;
    source.dead_zone = 0;
    std::vector<ZiBinding> sources = g_capture.replace ? std::vector<ZiBinding>() : sources_of(zcfg_get_string(option));
    const bool present =
        std::any_of(sources.begin(), sources.end(), [&](const ZiBinding &x) { return same(x, source); });
    if (!present)
        sources.push_back(source);
    zcfg_set_string(option, text_of(sources).c_str());
    g_capture.message = ui_format("input.fast_forward.done", {input_source_label(source)});
}

void draw_row(InputRuntime *rt, uint64_t now_ns, int which, const char *label_key, const char *key, const char *profile) {
    ZcfgOption *option = zcfg_find(input_registry(rt), key);
    if (!option)
        return;
    ImGui::PushID(which);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(ui_text(label_key));
    ImGui::TableNextColumn();
    std::vector<ZiBinding> sources = sources_of(zcfg_get_string(option));
    int removed = -1;
    for (size_t i = 0; i < sources.size(); i++) {
        const std::string use = game_use(rt, profile, sources[i]);
        ImGui::PushID(static_cast<int>(i));
        if (!use.empty())
            ImGui::PushStyleColor(ImGuiCol_Text, kConflictColor);
        const bool click = ImGui::SmallButton((input_source_label(sources[i]) + (use.empty() ? "" : " !")).c_str());
        if (!use.empty()) {
            ImGui::PopStyleColor();
            ImGui::SetItemTooltip("%s", ui_format("input.fast_forward.also", {use}).c_str());
        } else {
            ImGui::SetItemTooltip("%s", ui_text("input.fast_forward.remove"));
        }
        ImGui::PopID();
        ImGui::SameLine();
        if (click)
            removed = static_cast<int>(i);
    }
    if (sources.empty())
        ImGui::TextDisabled("%s", ui_text("input.none"));
    ImGui::TableNextColumn();
    if (g_capture.which == which) {
        ImGui::TextUnformatted(ui_text("input.press"));
    } else {
        ImGui::BeginDisabled(g_capture.which != 0 || input_capturing(rt, nullptr, nullptr, now_ns, nullptr));
        if (ImGui::SmallButton(ui_label("input.set", "set").c_str()) &&
            zi_capture_begin(profile, now_ns + kInputCaptureNs) == Z_OK) {
            g_capture.which = which;
            g_capture.replace = true;
            g_capture.deadline = now_ns + kInputCaptureNs;
        }
        ImGui::SetItemTooltip("%s", ui_text("input.fast_forward.set.help"));
        ImGui::SameLine();
        if (ImGui::SmallButton(ui_label("input.add", "add").c_str()) &&
            zi_capture_begin(profile, now_ns + kInputCaptureNs) == Z_OK) {
            g_capture.which = which;
            g_capture.replace = false;
            g_capture.deadline = now_ns + kInputCaptureNs;
        }
        ImGui::SetItemTooltip("%s", ui_text("input.fast_forward.add.help"));
        ImGui::SameLine();
        ImGui::BeginDisabled(sources.empty());
        if (ImGui::SmallButton(ui_label("input.clear", "clear").c_str()))
            zcfg_set_string(option, "");
        ImGui::EndDisabled();
        ImGui::EndDisabled();
    }
    if (removed >= 0) {
        sources.erase(sources.begin() + removed);
        zcfg_set_string(option, text_of(sources).c_str());
    }
    ImGui::PopID();
}

} // namespace

bool speed_screen_capturing() {
    return g_capture.which != 0;
}

void speed_screen_draw(InputRuntime *rt, uint64_t now_ns) {
    ZcfgOption *key = zcfg_find(input_registry(rt), "input.fast_forward.key");
    ZcfgOption *pad = zcfg_find(input_registry(rt), "input.fast_forward.pad");
    if (!key || !pad)
        return;
    if (g_capture.which != 0) {
        ZiBinding b = {};
        const int state = zi_capture_poll(now_ns, &b);
        if (state != ZI_CAPTURE_WAITING) {
            if (state == ZI_CAPTURE_DONE)
                finish_capture(g_capture.which == 1 ? key : pad, b);
            else
                g_capture.message = ui_text(state == ZI_CAPTURE_TIMED_OUT ? "input.fast_forward.timed_out"
                                                                          : "input.fast_forward.cancelled");
            g_capture.which = 0;
        }
    }
    ImGui::SeparatorText(ui_text("input.fast_forward.title"));
    ImGui::TextWrapped("%s", ui_text("input.fast_forward.intro"));
    g_capture.cancel_hovered = false;
    if (g_capture.which != 0) {
        const uint64_t left = now_ns < g_capture.deadline ? g_capture.deadline - now_ns : 0;
        ImGui::PushStyleColor(ImGuiCol_Text, kConflictColor);
        ImGui::TextWrapped("%s", ui_format(g_capture.which == 1 ? "input.fast_forward.capture.keyboard"
                                                                : "input.fast_forward.capture.gamepad",
                                           {std::to_string((left + 999999999ull) / 1000000000ull)})
                                     .c_str());
        ImGui::PopStyleColor();
        if (ImGui::Button(ui_label("input.capture.stop", "ffstop").c_str()))
            zi_capture_cancel();
        g_capture.cancel_hovered = ImGui::IsItemHovered();
    } else if (!g_capture.message.empty()) {
        ImGui::TextWrapped("%s", g_capture.message.c_str());
    }
    if (ImGui::BeginTable("fast_forward", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn(ui_text("input.column.action"), ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn(ui_text("input.column.sources"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
        draw_row(rt, now_ns, 1, "input.fast_forward.keyboard", "input.fast_forward.key", ZI_PROFILE_KEYBOARD);
        draw_row(rt, now_ns, 2, "input.fast_forward.gamepad", "input.fast_forward.pad", ZI_PROFILE_GAMEPAD);
        ImGui::EndTable();
    }
    const bool changed = !zcfg_is_default(key) || !zcfg_is_default(pad);
    ImGui::BeginDisabled(!changed);
    if (ImGui::Button(ui_label("settings.defaults", "ffdefaults").c_str())) {
        zcfg_reset(key);
        zcfg_reset(pad);
    }
    ImGui::EndDisabled();
}

bool speed_screen_route_event(const ZpEvent *event) {
    if (g_capture.which == 0)
        return false;
    const bool keyboard = g_capture.which == 1;
    bool to_capture = false;
    switch (event->type) {
    case ZP_EVENT_KEY_DOWN: to_capture = true; break; /* Escape cancels */
    case ZP_EVENT_MOUSE_BUTTON: to_capture = keyboard && event->b && !g_capture.cancel_hovered; break;
    case ZP_EVENT_MOUSE_WHEEL: to_capture = keyboard; break;
    case ZP_EVENT_GAMEPAD_BUTTON: to_capture = !keyboard && event->c; break;
    case ZP_EVENT_GAMEPAD_AXIS: to_capture = !keyboard; break;
    default: break;
    }
    if (to_capture)
        zi_handle_event(event);
    return to_capture;
}
