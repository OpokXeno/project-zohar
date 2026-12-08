/* The remapping screen. */
#include "input_screen.h"

#include "program_controls.h"
#include "ui_strings.h"
#include "ui_widgets.h"

#include "zohar/zi.h"
#include "zohar/zp.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {

const ImVec4 kConflictColor(0.96f, 0.74f, 0.36f, 1.0f);

std::string action_label(int control) {
    const ZiAction *action = zi_action_of_control(control);
    if (!action)
        return ui_format("input.control_number", {std::to_string(control)});
    return ui_text((std::string("input.action.") + action->name).c_str());
}

std::string program_label(const std::string &name) {
    return ui_text(("input.program." + name).c_str());
}

/* A control of the game, with its profile when that is not the one the screen shows. */
std::string owner_label(InputRuntime *rt, const InputOwner &w) {
    if (w.program)
        return ui_format("input.owner.program", {program_label(w.id)});
    return ui_format("input.owner.action", {action_label(w.control), input_profile_label(rt, w.id)});
}

/* A combo of profiles: the choice by id, with "none_text" first when it is not empty. */
bool profile_combo(InputRuntime *rt, const char *label, const std::string &current, const std::vector<std::string> &ids,
                   const char *none_text, std::string *chosen) {
    std::string shown = current.empty() ? std::string(none_text ? none_text : "") : input_scheme_label(rt, current);
    bool changed = false;
    if (ImGui::BeginCombo(label, shown.c_str())) {
        if (none_text && ImGui::Selectable(none_text, current.empty())) {
            *chosen = "";
            changed = true;
        }
        for (const std::string &id : ids) {
            if (ImGui::Selectable((input_scheme_label(rt, id) + "###s" + id).c_str(), current == id)) {
                *chosen = id;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

const char *error_key(int result) {
    return result == Z_ERROR_BUSY ? "input.profile.error.taken" : "input.profile.error.invalid";
}

void draw_dialog(InputScreen *screen, InputRuntime *rt) {
    std::string edited = input_scheme_edited(rt);
    const char *prompt = screen->dialog == INPUT_DIALOG_NEW      ? "input.profile.dialog.new"
                         : screen->dialog == INPUT_DIALOG_COPY   ? "input.profile.dialog.copy"
                         : screen->dialog == INPUT_DIALOG_RENAME ? "input.profile.dialog.rename"
                                                                 : "input.profile.dialog.delete";
    ImGui::Separator();
    if (screen->dialog == INPUT_DIALOG_DELETE) {
        ImGui::TextWrapped("%s", ui_format(prompt, {input_scheme_label(rt, edited)}).c_str());
        if (ImGui::Button(ui_label("input.profile.delete.yes", "delete_yes").c_str())) {
            input_scheme_delete(rt, edited);
            screen->message = ui_format("input.profile.deleted", {input_scheme_label(rt, edited)});
            screen->dialog = INPUT_DIALOG_NONE;
        }
        ImGui::SameLine();
        if (ImGui::Button(ui_label("input.profile.cancel", "dialog_cancel").c_str()))
            screen->dialog = INPUT_DIALOG_NONE;
        ImGui::Separator();
        return;
    }
    ImGui::TextUnformatted(ui_text(prompt));
    ImGui::SetNextItemWidth(260.0f);
    bool enter = ImGui::InputText("##profile_name", screen->name, sizeof(screen->name), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    bool ok = ImGui::Button(ui_label("input.profile.ok", "dialog_ok").c_str()) || enter;
    ImGui::SameLine();
    if (ImGui::Button(ui_label("input.profile.cancel", "dialog_cancel").c_str()))
        screen->dialog = INPUT_DIALOG_NONE;
    if (ok && screen->dialog != INPUT_DIALOG_NONE) {
        int result;
        std::string id;
        if (screen->dialog == INPUT_DIALOG_RENAME) {
            result = input_scheme_rename(rt, edited, screen->name);
            id = edited;
        } else {
            result = input_scheme_create(rt, screen->name, screen->dialog == INPUT_DIALOG_COPY ? edited : "", &id);
        }
        if (result == Z_OK) {
            /* A new profile is the one edited, and the one in effect for this game when it is made while playing. */
            if (screen->dialog != INPUT_DIALOG_RENAME)
                input_scheme_edit(rt, id);
            screen->message = ui_format(screen->dialog == INPUT_DIALOG_RENAME ? "input.profile.renamed" : "input.profile.made",
                                        {input_scheme_label(rt, id)});
            screen->dialog = INPUT_DIALOG_NONE;
            screen->dialog_error.clear();
        } else {
            screen->dialog_error = ui_text(error_key(result));
        }
    }
    if (!screen->dialog_error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, kConflictColor);
        ImGui::TextWrapped("%s", screen->dialog_error.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::Separator();
}

void draw_profiles(InputScreen *screen, InputRuntime *rt) {
    std::vector<std::string> ids = input_scheme_ids(rt);
    ui_muted(ui_text("input.profiles.help"));
    std::string chosen;
    if (profile_combo(rt, ui_label("input.profile.global", "scheme_global").c_str(), input_scheme_global(rt), ids, nullptr, &chosen))
        input_scheme_set_global(rt, chosen);
    ImGui::SetItemTooltip("%s", ui_text("input.profile.global.help"));
    const std::string running = input_game(rt);
    for (const InputGame &game : input_games(rt)) {
        std::string label = ui_format(game.id == running ? "input.profile.game.running" : "input.profile.game", {game.label}) +
                            "###scheme_game_" + game.id;
        if (profile_combo(rt, label.c_str(), input_scheme_of_game(rt, game.id), ids, ui_text("input.profile.as_global"), &chosen))
            input_scheme_set_game(rt, game.id, chosen);
    }
    ImGui::Spacing();
    std::string edited = input_scheme_edited(rt);
    if (profile_combo(rt, ui_label("input.profile.editing", "scheme_edit").c_str(), edited, ids, nullptr, &chosen))
        input_scheme_edit(rt, chosen == input_scheme_active(rt) ? "" : chosen);
    ImGui::SetItemTooltip("%s", ui_text("input.profile.editing.help"));
    const bool is_default = edited == INPUT_SCHEME_DEFAULT;
    if (ImGui::Button(ui_label("input.profile.new", "scheme_new").c_str())) {
        screen->dialog = INPUT_DIALOG_NEW;
        screen->name[0] = '\0';
        screen->dialog_error.clear();
    }
    ImGui::SetItemTooltip("%s", ui_text("input.profile.new.help"));
    ImGui::SameLine();
    if (ImGui::Button(ui_label("input.profile.copy", "scheme_copy").c_str())) {
        screen->dialog = INPUT_DIALOG_COPY;
        std::snprintf(screen->name, sizeof(screen->name), "%s", ui_format("input.profile.copy_of", {input_scheme_label(rt, edited)}).c_str());
        screen->dialog_error.clear();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(is_default);
    if (ImGui::Button(ui_label("input.profile.rename", "scheme_rename").c_str())) {
        screen->dialog = INPUT_DIALOG_RENAME;
        std::snprintf(screen->name, sizeof(screen->name), "%s", input_scheme_label(rt, edited).c_str());
        screen->dialog_error.clear();
    }
    ImGui::SameLine();
    if (ImGui::Button(ui_label("input.profile.delete", "scheme_delete").c_str()))
        screen->dialog = INPUT_DIALOG_DELETE;
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!is_default);
    if (ImGui::Button(ui_label("input.profile.restore", "scheme_restore").c_str()))
        input_scheme_restore_default(rt);
    ImGui::SetItemTooltip("%s", ui_text("input.profile.restore.help"));
    ImGui::EndDisabled();
    if (screen->dialog != INPUT_DIALOG_NONE)
        draw_dialog(screen, rt);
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

std::string family_text(int family) {
    static const char *const kKeys[] = {"input.family.generic", "input.family.xbox", "input.family.shapes",
                                        "input.family.nintendo"};
    return ui_text(kKeys[family >= 0 && family < 4 ? family : 0]);
}

void draw_pads(InputRuntime *rt, const std::vector<std::string> &ids) {
    const char *const choices[] = {ui_text("input.pad1"), ui_text("input.pad2"), ui_text("input.none")};
    int keyboard = input_keyboard_pad(rt);
    int choice = keyboard < 0 ? 2 : keyboard;
    if (ImGui::Combo(ui_label("input.keyboard_drives", "keyboard_pad").c_str(), &choice, choices, 3))
        input_set_keyboard_pad(rt, choice < ZI_PORTS ? choice : -1);
    for (int port = 0; port < ZI_PORTS; port++)
        draw_pad_rule(rt, port, ids);
    const char *const symbols[INPUT_SYMBOLS_COUNT] = {ui_text("settings.input.button_symbols.choice.auto"),
                                                      ui_text("settings.input.button_symbols.choice.original"),
                                                      ui_text("settings.input.button_symbols.choice.xbox")};
    int symbol_choice = input_button_symbols(rt);
    if (ImGui::Combo(ui_label("input.button_symbols", "button_symbols").c_str(), &symbol_choice, symbols,
                     INPUT_SYMBOLS_COUNT))
        input_set_button_symbols(rt, symbol_choice);
    ImGui::SetItemTooltip("%s", ui_text("input.button_symbols.help"));
    ZiDeviceInfo pads[16];
    int count = std::min(zi_gamepad_list(pads, 16), 16);
    if (count == 0)
        ImGui::TextDisabled("%s", ui_text("input.no_gamepad"));
    for (int i = 0; i < count; i++) {
        std::string label = pads[i].model[0] ? input_profile_label(rt, pads[i].model) : std::string(ui_text("input.unknown_model"));
        if (pads[i].family != ZI_FAMILY_GENERIC)
            label = ui_format("input.gamepad_family", {label, family_text(pads[i].family)});
        if (pads[i].port >= 0)
            ImGui::BulletText("%s", ui_format("input.gamepad_on_pad", {label, std::to_string(pads[i].port + 1)}).c_str());
        else
            ImGui::BulletText("%s", ui_format("input.gamepad_no_pad", {label}).c_str());
    }
}

/* A slider of a tuning value, in percent. */
void tuning_slider(InputRuntime *rt, const std::string &id, int field, const char *key, const char *help, int min, int max) {
    int value = input_tuning_value(rt, id, field);
    if (ImGui::SliderInt(ui_label(key, key).c_str(), &value, min, max, "%d%%"))
        input_set_tuning(rt, id, field, value);
    ImGui::SetItemTooltip("%s", ui_text(help));
}

void tuning_check(InputRuntime *rt, const std::string &id, int field, const char *key, const char *help) {
    bool value = input_tuning_value(rt, id, field) != 0;
    if (ImGui::Checkbox(ui_label(key, key).c_str(), &value))
        input_set_tuning(rt, id, field, value ? 1 : 0);
    if (help)
        ImGui::SetItemTooltip("%s", ui_text(help));
}

void draw_turbo(InputRuntime *rt) {
    int frames = input_turbo_frames(rt);
    /* The label before the control, as in the rows of the other settings. */
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(ui_text("input.turbo"));
    ImGui::SameLine(0.0f, kUiSpaceGroup);
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 14.0f));
    if (ImGui::SliderInt("##turbo", &frames, 1, 30, "%d"))
        input_set_turbo_frames(rt, frames);
    ImGui::SetItemTooltip("%s", ui_text("input.turbo.help"));
}

void draw_tuning(InputRuntime *rt, const std::string &id) {
    tuning_slider(rt, id, INPUT_DEAD_ZONE, "input.dead_zone", "input.dead_zone.help", 0, 90);
    tuning_slider(rt, id, INPUT_THRESHOLD, "input.threshold", "input.threshold.help", 1, 100);
    tuning_slider(rt, id, INPUT_SENSITIVITY, "input.sensitivity", "input.sensitivity.help", 10, 400);
    if (ui_fold(ui_label("input.sticks", "sticks").c_str())) {
        ImGui::TextWrapped("%s", ui_text("input.sticks.help"));
        tuning_check(rt, id, INPUT_SWAP_STICKS, "input.swap_sticks", "input.swap_sticks.help");
        tuning_check(rt, id, INPUT_INVERT_LEFT_X, "input.invert_left_x", nullptr);
        ImGui::SameLine();
        tuning_check(rt, id, INPUT_INVERT_LEFT_Y, "input.invert_left_y", nullptr);
        tuning_check(rt, id, INPUT_INVERT_RIGHT_X, "input.invert_right_x", nullptr);
        ImGui::SameLine();
        tuning_check(rt, id, INPUT_INVERT_RIGHT_Y, "input.invert_right_y", nullptr);
        tuning_check(rt, id, INPUT_ROUND_LEFT, "input.round_left", "input.round.help");
        ImGui::SameLine();
        tuning_check(rt, id, INPUT_ROUND_RIGHT, "input.round_right", "input.round.help");
        ImGui::TreePop();
    }
}

/* What a source chip opens: the mode of a source of the game, and its removal. */
const char *const kModeKeys[] = {"input.mode.held", "input.mode.toggle", "input.mode.turbo"};

/* One row's buttons: set, add, combination, clear, reset. Returns after a change that moves the list. */
struct RowActions {
    bool set = false, add = false, combination = false, clear = false, reset = false;
};

/* Set is the row's one button; adding a source, a combination, clearing and resetting wait in More,
 * so that a long table does not repeat four buttons on every row. */
RowActions draw_row_buttons(bool capturing, bool any, const std::string &action) {
    RowActions a;
    ImGui::BeginDisabled(capturing);
    a.set = ui_small_button(ui_label("input.set", "set").c_str());
    ImGui::SetItemTooltip("%s", ui_format("input.set.help", {action}).c_str());
    ImGui::SameLine();
    if (ui_small_button(ui_label("input.more", "more").c_str()))
        ImGui::OpenPopup("more");
    if (ImGui::BeginPopup("more")) {
        a.add = ImGui::Selectable(ui_label("input.add", "add").c_str());
        ImGui::SetItemTooltip("%s", ui_format("input.add.help", {action}).c_str());
        a.combination = ImGui::Selectable(ui_label("input.combination", "combination").c_str());
        ImGui::SetItemTooltip("%s", ui_format("input.combination.help", {action}).c_str());
        ImGui::Separator();
        ImGui::BeginDisabled(!any);
        a.clear = ImGui::Selectable(ui_label("input.clear", "clear").c_str());
        ImGui::EndDisabled();
        a.reset = ImGui::Selectable(ui_label("input.reset_one", "reset_one").c_str());
        ImGui::SetItemTooltip("%s", ui_format("input.reset_one.help", {action}).c_str());
        ImGui::EndPopup();
    }
    ImGui::EndDisabled();
    return a;
}

/* A source's button after the ones before it in a cell: on the same line while it fits, else on the next. */
void next_chip(const std::string &label, bool *first) {
    if (!*first) {
        const ImGuiStyle &style = ImGui::GetStyle();
        float width = ImGui::CalcTextSize(label.c_str()).x + style.FramePadding.x * 2.0f;
        if (ImGui::GetContentRegionAvail().x > width + style.ItemSpacing.x)
            ImGui::SameLine();
    }
    *first = false;
}

void draw_bindings(InputScreen *screen, InputRuntime *rt, const std::string &id, uint64_t now_ns) {
    std::vector<ZiBinding> bindings = input_bindings(rt, id);
    std::vector<InputConflict> conflicts = input_conflicts(rt, id);
    const int family = input_profile_family(rt, id);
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
    ImGui::TableSetupColumn(ui_text("input.column.action"), ImGuiTableColumnFlags_WidthStretch, 0.8f);
    ImGui::TableSetupColumn(ui_text("input.column.sources"), ImGuiTableColumnFlags_WidthStretch, 1.4f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableHeadersRow();
    for (int a = 0; a < count; a++) {
        int control = actions[a].control;
        ImGui::PushID(a);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        std::string action = action_label(control);
        /* On the line of the row's small buttons (ui_small_button). */
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetStyle().FramePadding.y * 0.5f);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(action.c_str());
        ImGui::PopTextWrapPos();
        ImGui::TableNextColumn();
        int which = 0;
        bool any = false, first_chip = true;
        for (const ZiBinding &b : bindings) {
            if (b.control != control)
                continue;
            any = true;
            ImGui::PushID(which);
            std::vector<int> others = input_conflicts_of(rt, id, b);
            if (!others.empty())
                ImGui::PushStyleColor(ImGuiCol_Text, kConflictColor);
            std::string label = input_source_label(b, family) + (others.empty() ? "" : " !");
            next_chip(label, &first_chip);
            if (ui_small_button(label.c_str()))
                ImGui::OpenPopup("source");
            if (!others.empty())
                ImGui::PopStyleColor();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
                std::string also;
                for (int other : others)
                    also += (also.empty() ? "" : ", ") + action_label(other);
                ImGui::SetTooltip("%s", others.empty() ? ui_format("input.source.menu", {action}).c_str()
                                                       : ui_format("input.source.also", {also, action}).c_str());
            }
            bool removed = false;
            if (ImGui::BeginPopup("source")) {
                ImGui::TextUnformatted(input_source_label(b, family).c_str());
                ImGui::Separator();
                for (int m = 0; m < ZI_MODE_COUNT; m++) {
                    if (ImGui::RadioButton(ui_text(kModeKeys[m]), b.mode == m) && b.mode != m) {
                        input_set_mode(rt, id, control, which, m);
                        ImGui::CloseCurrentPopup();
                    }
                }
                ImGui::Separator();
                if (ImGui::Selectable(ui_format("input.source.remove", {action}).c_str())) {
                    removed = true;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
            if (removed) {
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
            RowActions r = draw_row_buttons(capturing, any, action);
            if (r.set || r.add || r.combination)
                input_capture_begin(rt, id, control, r.set, now_ns, r.combination);
            if (r.clear)
                input_clear(rt, id, control);
            if (r.reset) {
                input_reset_control(rt, id, control);
                ImGui::PopID();
                ImGui::EndTable();
                return;
            }
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
    (void)screen;
}

/* The program's own controls: the same table, a source of any device each. */
void draw_program(InputRuntime *rt, uint64_t now_ns) {
    ImGui::TextWrapped("%s", ui_text("input.program.help"));
    std::string capture_id;
    int capture_control = -1;
    std::string capture_name;
    bool capturing = input_capturing(rt, &capture_id, &capture_control, now_ns, nullptr, &capture_name);
    const int family = input_profile_family(rt, ZI_PROFILE_GAMEPAD);
    int count = 0;
    const ProgramControlDef *defs = program_control_defs(&count);
    if (!ImGui::BeginTable("program", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH))
        return;
    ImGui::TableSetupColumn(ui_text("input.column.action"), ImGuiTableColumnFlags_WidthStretch, 0.8f);
    ImGui::TableSetupColumn(ui_text("input.column.sources"), ImGuiTableColumnFlags_WidthStretch, 1.4f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableHeadersRow();
    for (int i = 0; i < count; i++) {
        const std::string name = defs[i].name;
        ImGui::PushID(i);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        std::string action = program_label(name);
        /* On the line of the row's small buttons (ui_small_button). */
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetStyle().FramePadding.y * 0.5f);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(action.c_str());
        ImGui::PopTextWrapPos();
        ImGui::TableNextColumn();
        std::vector<ZiBinding> sources = input_program_sources(rt, name);
        int which = 0;
        bool first_chip = true;
        for (const ZiBinding &b : sources) {
            ImGui::PushID(which);
            std::string label = input_source_label(b, family);
            next_chip(label, &first_chip);
            bool remove = ui_small_button(label.c_str());
            ImGui::SetItemTooltip("%s", ui_format("input.source.remove", {action}).c_str());
            ImGui::PopID();
            if (remove) {
                input_program_unbind(rt, name, which);
                ImGui::PopID();
                ImGui::EndTable();
                return;
            }
            which++;
        }
        if (sources.empty())
            ImGui::TextDisabled("%s", ui_text("input.none"));
        ImGui::TableNextColumn();
        if (capturing && capture_name == name) {
            ImGui::TextUnformatted(ui_text("input.press"));
        } else {
            RowActions r = draw_row_buttons(capturing, !sources.empty(), action);
            if (r.set || r.add || r.combination)
                input_capture_begin_program(rt, name, r.set, now_ns, r.combination);
            if (r.clear)
                input_program_clear(rt, name);
            if (r.reset) {
                input_program_reset(rt, name);
                ImGui::PopID();
                ImGui::EndTable();
                return;
            }
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
    if (ImGui::Button(ui_label("input.program.reset_all", "program_reset").c_str()))
        input_program_reset_all(rt);
}

void draw_capture(InputScreen *screen, InputRuntime *rt, uint64_t now_ns) {
    screen->cancel_hovered = false;
    std::string id;
    int control = 0;
    uint64_t left = 0;
    std::string program;
    if (!input_capturing(rt, &id, &control, now_ns, &left, &program)) {
        InputPending pending;
        if (input_pending(rt, &pending)) {
            std::string others;
            for (const InputOwner &w : pending.others)
                others += (others.empty() ? "" : ", ") + owner_label(rt, w);
            std::string target = pending.program ? program_label(pending.id) : action_label(pending.control);
            ImGui::PushStyleColor(ImGuiCol_Text, kConflictColor);
            ImGui::TextWrapped("%s", ui_format("input.conflict.question",
                                               {input_source_label(pending.source, input_profile_family(rt, pending.program ? ZI_PROFILE_GAMEPAD : pending.id)),
                                                others, target})
                                         .c_str());
            ImGui::PopStyleColor();
            if (ImGui::Button(ui_label("input.conflict.swap", "conflict_swap").c_str()))
                input_resolve(rt, INPUT_SWAP);
            ImGui::SetItemTooltip("%s", ui_text("input.conflict.swap.help"));
            ImGui::SameLine();
            if (ImGui::Button(ui_label("input.conflict.both", "conflict_both").c_str()))
                input_resolve(rt, INPUT_KEEP_BOTH);
            ImGui::SetItemTooltip("%s", ui_text("input.conflict.both.help"));
            ImGui::SameLine();
            if (ImGui::Button(ui_label("input.conflict.cancel", "conflict_cancel").c_str()))
                input_resolve(rt, INPUT_CANCEL);
            return;
        }
        if (!screen->message.empty())
            ImGui::TextWrapped("%s", screen->message.c_str());
        return;
    }
    const char *key = id == "program" ? "input.capture.program"
                      : id == ZI_PROFILE_KEYBOARD ? "input.capture.keyboard"
                                                  : "input.capture.gamepad";
    std::string what = id == "program" ? program_label(program) : action_label(control);
    ImGui::PushStyleColor(ImGuiCol_Text, kConflictColor);
    ImGui::TextWrapped("%s", ui_format(key, {what, id == "program" ? std::string() : input_profile_label(rt, id),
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
    std::string program;
    bool was_capturing = input_capturing(rt, &id, &control, now_ns, nullptr, &program);
    int state = input_capture_update(rt, now_ns);
    if (was_capturing && state != ZI_CAPTURE_WAITING) {
        std::string action = id == "program" ? program_label(program) : action_label(control);
        InputPending pending;
        if (state == ZI_CAPTURE_DONE && !input_pending(rt, &pending)) {
            std::string sources;
            if (id == "program") {
                for (const ZiBinding &x : input_program_sources(rt, program))
                    sources += (sources.empty() ? "" : ", ") + input_source_label(x, input_profile_family(rt, ZI_PROFILE_GAMEPAD));
            } else {
                for (const ZiBinding &x : input_bindings(rt, id)) {
                    if (x.control == control)
                        sources += (sources.empty() ? "" : ", ") + input_source_label(x, input_profile_family(rt, id));
                }
            }
            screen->message = ui_format("input.capture.done", {action, sources});
        } else if (state != ZI_CAPTURE_DONE) {
            screen->message = ui_format(
                state == ZI_CAPTURE_TIMED_OUT ? "input.capture.timed_out" : "input.capture.cancelled", {action});
        }
    }
    ui_muted(ui_text("input.intro"));
    /* The profiles and the pads are set once and rarely again: they wait behind a fold, with the
     * profile in effect named above it. The bindings are what the page is opened for. */
    std::vector<std::string> ids = input_profile_ids(rt);
    ImGui::Dummy(ImVec2(0.0f, kUiSpaceSmall));
    ImGui::TextUnformatted(
        ui_format("input.profile.in_effect", {input_scheme_label(rt, input_scheme_active(rt))}).c_str());
    if (ui_fold(ui_label("input.setup", "setup").c_str())) {
        ui_heading(ui_text("input.profiles"));
        draw_profiles(screen, rt);
        ui_heading(ui_text("input.pads"));
        draw_pads(rt, ids);
        ImGui::TreePop();
    }
    ui_heading(ui_text("input.bindings"));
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
        draw_turbo(rt);
        draw_bindings(screen, rt, profile, now_ns);
        if (ImGui::Button(ui_label(model ? "input.use_gamepad_profile" : "settings.defaults", "reset").c_str()))
            input_reset_profile(rt, profile);
        ImGui::EndTabItem();
    }
    ImGuiTabItemFlags flags = screen->select == "program" ? ImGuiTabItemFlags_SetSelected : 0;
    if (ImGui::BeginTabItem((std::string(ui_text("input.program.tab")) + "###program").c_str(), nullptr, flags)) {
        draw_program(rt, now_ns);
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
    bool program = id == "program"; /* a source of any device */
    bool to_capture = false;
    switch (event->type) {
    case ZP_EVENT_KEY_DOWN: to_capture = true; break; /* Escape cancels any capture */
    case ZP_EVENT_MOUSE_BUTTON: to_capture = (keyboard || program) && event->b && !screen->cancel_hovered; break;
    case ZP_EVENT_MOUSE_WHEEL: to_capture = keyboard || program; break;
    case ZP_EVENT_GAMEPAD_BUTTON: to_capture = (!keyboard || program) && event->c; break;
    case ZP_EVENT_GAMEPAD_AXIS: to_capture = !keyboard || program; break;
    default: break;
    }
    /* A release is for the capture to see which keys are still held (a combination), and the
     * widgets get it as well. */
    if (!to_capture && ((event->type == ZP_EVENT_MOUSE_BUTTON && !event->b) || (event->type == ZP_EVENT_GAMEPAD_BUTTON && !event->c)))
        zi_handle_event(event);
    if (to_capture)
        zi_handle_event(event);
    return to_capture;
}
