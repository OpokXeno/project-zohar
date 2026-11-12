/* The Console panel (actions typed as text, with completion, a history and their results) and the
 * Watch values panel. */
#include "zdbg_registry.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zlog.h"
#include "zohar/zstr.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

namespace {

const size_t kLinesKept = 500;
const size_t kHistoryKept = 100;

enum LineKind { LINE_PLAIN, LINE_INPUT, LINE_GOOD, LINE_BAD };

struct Line {
    LineKind kind;
    std::string text;
};

struct Console {
    std::deque<Line> lines;
    std::vector<std::string> history; /* lines entered, oldest first */
    int history_at = -1;              /* the history entry being shown, -1 for a new line */
    char input[512] = "";
    int records_seen = 0; /* action records already printed */
    bool focus = false;
};

Console &console() {
    static Console c;
    return c;
}

void print(LineKind kind, const char *format, ...) ZOHAR_PRINTF(2, 3);
void print(LineKind kind, const char *format, ...) {
    char text[1024];
    va_list list;
    va_start(list, format);
    std::vsnprintf(text, sizeof(text), format, list);
    va_end(list);
    Console &c = console();
    c.lines.push_back({kind, text});
    while (c.lines.size() > kLinesKept)
        c.lines.pop_front();
}

const char *const kCommands[] = {"help", "list", "pending", "cancel", "watch", "log", "clear"};

const char *kind_name(ZdbgParamKind kind) {
    switch (kind) {
    case ZDBG_PARAM_INT: return "number";
    case ZDBG_PARAM_BOOL: return "1 or 0";
    case ZDBG_PARAM_CHOICE: return "choice";
    default: return "text";
    }
}

/* The parameters of an action, as the help and the list show them: "panel=choice open=1 or 0". */
std::string signature(const zdbg_registry::Action &a) {
    std::string text;
    for (const zdbg_registry::Param &p : a.params) {
        text += " " + p.name + "=" + kind_name(p.kind);
        if (p.kind == ZDBG_PARAM_INT && p.min < p.max)
            text += " (" + std::to_string(p.min) + " to " + std::to_string(p.max) + ")";
    }
    return text;
}

void help(const std::string &id) {
    if (id.empty()) {
        print(LINE_PLAIN, "Type an action with its parameters, for example: base.panel panel=base.memory open=1");
        print(LINE_PLAIN, "Parameters go by name (name=value) or in their order. \"@N\" first waits for logic frame "
                          "N, \"@ready\" until the action can run. Tab completes, the arrows recall earlier lines.");
        print(LINE_PLAIN, "Commands: help [ACTION], list [WORD], pending, cancel, watch [ID], "
                          "log LEVEL CHANNEL (trace, debug, info, warn, error, off), clear.");
        return;
    }
    zdbg_registry::Action a;
    if (!zdbg_registry::find_action(id, &a)) {
        print(LINE_BAD, "there is no action '%s'", id.c_str());
        return;
    }
    print(LINE_PLAIN, "%s%s: %s", a.id.c_str(), signature(a).c_str(), zdbg_registry::text_of(a.label_key.c_str()));
    if (!a.help_key.empty())
        print(LINE_PLAIN, "  %s", zdbg_registry::text_of(a.help_key.c_str()));
    for (const zdbg_registry::Param &p : a.params) {
        if (p.kind != ZDBG_PARAM_CHOICE)
            continue;
        std::vector<ZdbgChoice> choices = zdbg_registry::choices_of(a, p);
        std::string names;
        for (size_t i = 0; i < choices.size() && i < 40; i++)
            names += std::string(i ? ", " : "") + (choices[i].name ? choices[i].name : "?");
        if (choices.size() > 40)
            names += ", ... (" + std::to_string(choices.size()) + " in all)";
        print(LINE_PLAIN, "  %s: %s", p.name.c_str(), names.empty() ? "none now" : names.c_str());
    }
    if (a.safe_point == ZDBG_AT_GAME_GATE)
        print(LINE_PLAIN, "  It runs where the game allows its records to change, and waits for that place.");
    if (a.flags & ZDBG_CHANGES_GAME)
        print(LINE_PLAIN, "  It changes the game%s.",
              zdbg_game_changes_allowed() ? "" : " and needs the setting debug.tester_tools");
}

void list(const std::string &word) {
    int shown = 0;
    for (const zdbg_registry::Action &a : zdbg_registry::actions()) {
        if (!word.empty() && a.id.find(word) == std::string::npos)
            continue;
        const char *why = a.unavailable ? a.unavailable(a.user) : nullptr;
        bool refused = (a.flags & ZDBG_CHANGES_GAME) && !zdbg_game_changes_allowed();
        print(refused || why ? LINE_PLAIN : LINE_GOOD, "%s%s: %s%s%s", a.id.c_str(), signature(a).c_str(),
              zdbg_registry::text_of(a.label_key.c_str()), refused ? " [needs debug.tester_tools]" : "",
              why ? (std::string(" [not now: ") + zdbg_registry::text_of(why) + "]").c_str() : "");
        shown++;
    }
    if (!shown)
        print(LINE_PLAIN, "no action%s", word.empty() ? "" : " has that word");
}

void watch(const std::string &id) {
    int shown = 0;
    for (int i = 0; i < zdbg_watch_count(); i++) {
        ZdbgWatchValue v;
        if (!zdbg_watch_read(i, &v) || (!id.empty() && std::strstr(v.id, id.c_str()) == nullptr))
            continue;
        char limit[64] = "";
        if (v.limit > 0)
            zdbg_format_value(v.limit, v.unit, limit, sizeof(limit));
        print(v.state == ZDBG_STATE_ERROR ? LINE_BAD : LINE_PLAIN, "%s: %s%s%s (%s)", v.id, v.text,
              limit[0] ? " of " : "", limit, zdbg_registry::text_of(v.label_key));
        shown++;
    }
    if (!shown)
        print(LINE_PLAIN, "no watch value%s", id.empty() ? "" : " has that id");
}

void set_log_level(const std::vector<std::string> &words) {
    static const char *const kLevels[] = {"trace", "debug", "info", "warn", "error", "off"};
    int level = -1;
    for (int i = 0; i < 6 && words.size() >= 3; i++) {
        if (words[1] == kLevels[i])
            level = i;
    }
    if (level < 0) {
        print(LINE_BAD, "usage: log LEVEL CHANNEL, LEVEL one of trace, debug, info, warn, error, off");
        return;
    }
    zlog_set_level(zlog_channel(words[2].c_str()), level);
    print(LINE_GOOD, "the channel %s now writes %s and above", words[2].c_str(), kLevels[level]);
}

void execute(const char *text) {
    std::string line = text;
    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back())))
        line.pop_back();
    size_t start = line.find_first_not_of(" \t");
    if (start == std::string::npos)
        return;
    line = line.substr(start);
    Console &c = console();
    print(LINE_INPUT, "> %s", line.c_str());
    if (c.history.empty() || c.history.back() != line)
        c.history.push_back(line);
    if (c.history.size() > kHistoryKept)
        c.history.erase(c.history.begin());
    c.history_at = -1;

    std::vector<std::string> words;
    for (size_t at = 0; at < line.size();) {
        size_t end = line.find(' ', at);
        if (end == std::string::npos)
            end = line.size();
        if (end > at)
            words.push_back(line.substr(at, end - at));
        at = end + 1;
    }
    const std::string &command = words[0];
    std::string argument = words.size() > 1 ? words[1] : "";
    if (command == "help")
        help(argument);
    else if (command == "list")
        list(argument);
    else if (command == "watch")
        watch(argument);
    else if (command == "log")
        set_log_level(words);
    else if (command == "clear")
        c.lines.clear();
    else if (command == "cancel") {
        int n = zdbg_actions_pending_count();
        zdbg_actions_cancel_pending();
        print(LINE_GOOD, "%d waiting request%s cancelled", n, n == 1 ? "" : "s");
    } else if (command == "pending") {
        std::vector<std::string> pending = zdbg_registry::pending_lines();
        for (const std::string &p : pending)
            print(LINE_PLAIN, "waiting: %s", p.c_str());
        if (pending.empty())
            print(LINE_PLAIN, "nothing is waiting");
    } else {
        char error[256];
        if (zdbg_action_submit(line.c_str(), ZDBG_FROM_OVERLAY, error, sizeof(error)) == Z_OK)
            print(LINE_PLAIN, "queued: it runs at the game's next safe point");
        else
            print(LINE_BAD, "%s", error);
    }
}

/* The words that can complete the word before the cursor: the commands and action ids for the
 * first word, the parameter names of the action for the others. */
std::vector<std::string> completions(const std::string &before) {
    std::vector<std::string> words;
    for (size_t at = 0; at < before.size();) {
        size_t end = before.find(' ', at);
        if (end == std::string::npos)
            end = before.size();
        if (end > at)
            words.push_back(before.substr(at, end - at));
        at = end + 1;
    }
    bool new_word = before.empty() || before.back() == ' ';
    std::string partial = new_word || words.empty() ? "" : words.back();
    if (!new_word && !words.empty())
        words.pop_back();
    if (!words.empty() && words[0][0] == '@')
        words.erase(words.begin());
    std::vector<std::string> found;
    if (words.empty()) {
        if (partial.empty() || partial[0] != '@')
            for (const char *c : kCommands)
                if (std::strncmp(c, partial.c_str(), partial.size()) == 0)
                    found.push_back(c);
        for (const zdbg_registry::Action &a : zdbg_registry::actions())
            if (a.id.compare(0, partial.size(), partial) == 0)
                found.push_back(a.id);
        return found;
    }
    zdbg_registry::Action a;
    if (words[0] == "help" && words.size() == 1) {
        for (const zdbg_registry::Action &e : zdbg_registry::actions())
            if (e.id.compare(0, partial.size(), partial) == 0)
                found.push_back(e.id);
        return found;
    }
    if (!zdbg_registry::find_action(words[0], &a))
        return found;
    size_t equals = partial.find('=');
    if (equals == std::string::npos) {
        for (const zdbg_registry::Param &p : a.params)
            if (p.name.compare(0, partial.size(), partial) == 0)
                found.push_back(p.name + "=");
        return found;
    }
    /* A choice's names after "name=". */
    std::string name = partial.substr(0, equals), value = partial.substr(equals + 1);
    for (const zdbg_registry::Param &p : a.params) {
        if (p.name != name)
            continue;
        for (const ZdbgChoice &choice : zdbg_registry::choices_of(a, p))
            if (choice.name && std::strncmp(choice.name, value.c_str(), value.size()) == 0)
                found.push_back(name + "=" + choice.name);
    }
    return found;
}

int input_callback(ImGuiInputTextCallbackData *data) {
    Console &c = console();
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion) {
        std::string before(data->Buf, static_cast<size_t>(data->CursorPos));
        size_t word_start = before.find_last_of(' ');
        word_start = word_start == std::string::npos ? 0 : word_start + 1;
        std::vector<std::string> found = completions(before);
        if (found.empty())
            return 0;
        /* The longest beginning that every candidate shares. */
        std::string common = found[0];
        for (const std::string &f : found) {
            size_t n = 0;
            while (n < common.size() && n < f.size() && common[n] == f[n])
                n++;
            common.resize(n);
        }
        data->DeleteChars(static_cast<int>(word_start), data->CursorPos - static_cast<int>(word_start));
        data->InsertChars(data->CursorPos, common.c_str());
        if (found.size() == 1 && common.back() != '=')
            data->InsertChars(data->CursorPos, " ");
        if (found.size() > 1) {
            std::string all;
            for (size_t i = 0; i < found.size() && i < 30; i++)
                all += (i ? "  " : "") + found[i];
            print(LINE_PLAIN, "%s%s", all.c_str(), found.size() > 30 ? "  ..." : "");
        }
    } else if (data->EventFlag == ImGuiInputTextFlags_CallbackHistory && !c.history.empty()) {
        int at = c.history_at;
        if (data->EventKey == ImGuiKey_UpArrow)
            at = at < 0 ? static_cast<int>(c.history.size()) - 1 : std::max(0, at - 1);
        else if (data->EventKey == ImGuiKey_DownArrow && at >= 0)
            at = at + 1 >= static_cast<int>(c.history.size()) ? -1 : at + 1;
        if (at != c.history_at) {
            c.history_at = at;
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, at >= 0 ? c.history[static_cast<size_t>(at)].c_str() : "");
        }
    }
    return 0;
}

void draw_console(void *) {
    Console &c = console();
    /* The results of requests that ran since the last frame, from here or elsewhere. */
    int count = zdbg_action_record_count();
    if (c.records_seen > count)
        c.records_seen = 0;
    for (; c.records_seen < count; c.records_seen++) {
        ZdbgActionRecord r;
        if (zdbg_action_record(c.records_seen, &r))
            print(r.status == Z_OK ? LINE_GOOD : LINE_BAD, "[frame %llu] %s: %s",
                  static_cast<unsigned long long>(r.frame), r.line, r.result);
    }
    if (c.lines.empty())
        help("");
    /* The separator and the input line below the lines. */
    const float footer = ImGui::GetStyle().ItemSpacing.y * 2.0f + ImGui::GetFrameHeight() + 1.0f;
    if (ImGui::BeginChild("lines", ImVec2(0, -footer))) {
        ImGui::PushTextWrapPos(0.0f);
        for (const Line &line : c.lines) {
            ImVec4 colour = ImGui::GetStyle().Colors[ImGuiCol_Text];
            if (line.kind == LINE_INPUT)
                colour = ImVec4(0.55f, 0.75f, 1.0f, 1.0f);
            else if (line.kind == LINE_GOOD)
                colour = ImVec4(0.42f, 0.80f, 0.42f, 1.0f);
            else if (line.kind == LINE_BAD)
                colour = ImVec4(0.92f, 0.38f, 0.36f, 1.0f);
            ImGui::PushStyleColor(ImGuiCol_Text, colour);
            ImGui::TextUnformatted(line.text.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::PopTextWrapPos();
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
            ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
    ImGui::Separator();
    int pending = zdbg_actions_pending_count();
    if (pending > 0) {
        ImGui::TextDisabled("%d waiting", pending);
        ImGui::SameLine();
    }
    ImGui::SetNextItemWidth(-1.0f);
    if (c.focus) {
        ImGui::SetKeyboardFocusHere();
        c.focus = false;
    }
    const ImGuiInputTextFlags flags = ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCompletion |
                                      ImGuiInputTextFlags_CallbackHistory | ImGuiInputTextFlags_EscapeClearsAll;
    if (ImGui::InputText("##line", c.input, sizeof(c.input), flags, input_callback)) {
        execute(c.input);
        c.input[0] = 0;
        c.focus = true; /* the field keeps the keyboard for the next line */
    }
}

/* The watch values by group, with a bar against their limit. */
void draw_watch(void *) {
    int count = zdbg_watch_count();
    if (count == 0) {
        ImGui::TextDisabled("%s", zstr_get("overlay.watch.none"));
        return;
    }
    std::vector<ZdbgWatchValue> values;
    for (int i = 0; i < count; i++) {
        ZdbgWatchValue v;
        if (zdbg_watch_read(i, &v))
            values.push_back(v);
    }
    std::stable_sort(values.begin(), values.end(), [](const ZdbgWatchValue &a, const ZdbgWatchValue &b) {
        return zdbg_registry::group_rank(a.group) < zdbg_registry::group_rank(b.group);
    });
    for (const ZdbgWatchValue &v : values) {
        ImGui::PushID(v.id);
        const char *label = zdbg_registry::text_of(v.label_key);
        if (v.limit > 0) {
            zdbg_meter(label, v.value, v.limit, v.unit, v.state);
        } else {
            ImGui::TextUnformatted(label);
            ImGui::SameLine();
            zdbg_badge(v.text, v.state == ZDBG_STATE_PLAIN ? ZDBG_STATE_INACTIVE : v.state);
        }
        char highest[64], text[128];
        zdbg_format_value(v.highest, v.unit, highest, sizeof(highest));
        const char *args[] = {highest};
        zstr_format(text, sizeof(text), "overlay.watch.highest", args, 1);
        zdbg_tooltip((std::string(v.id) + ": " + text).c_str());
        ImGui::PopID();
    }
}

} // namespace

void zdbg_console_register(void) {
    ZdbgPanelDesc panel = {};
    panel.id = "base.console";
    panel.title_key = "Console";
    panel.group = ZDBG_GROUP_PROGRAM;
    panel.audience = ZDBG_FOR_DEVELOPER;
    panel.help_key = "Runs debug actions typed as text, the same lines as --debug-action on the command line. "
                     "Type help for the syntax and list for the actions.";
    panel.draw = draw_console;
    zdbg_add_panel(&panel);
    panel.id = "base.watch";
    panel.title_key = "overlay.watch.title";
    panel.group = ZDBG_GROUP_PROBLEMS;
    panel.audience = ZDBG_FOR_TESTER;
    panel.help_key = "overlay.watch.help";
    panel.draw = draw_watch;
    zdbg_add_panel(&panel);
}
