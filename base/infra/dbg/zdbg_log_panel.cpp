/* The Log panel: the last lines of the log with filters by level, channel and text, and the level
 * of each channel, changed while the game runs. Its lines come from a log sink that keeps the last
 * 5000 of them. */
#include "zdbg_problems_internal.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zrt.h"
#include "zohar/zstr.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace {

const size_t kLinesKept = 5000;

struct Line {
    uint64_t number; /* counts every line since the start, to read only the new ones */
    uint64_t frame;
    uint64_t ns;     /* since the ring started */
    int channel;
    int level;
    std::string text;
};

struct Ring {
    std::mutex mutex;
    std::deque<Line> lines;
    uint64_t next = 0;
    uint64_t start_ns = 0;
    bool started = false;
};

Ring &ring() {
    static Ring r;
    return r;
}

void ring_sink(void *, int channel, int level, const char *text) {
    Ring &r = ring();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.lines.push_back({r.next++, zrt_clock_frame_count(), zp_time_ns() - r.start_ns, channel, level, text});
    while (r.lines.size() > kLinesKept)
        r.lines.pop_front();
}

/* What the panel shows: its own copy of the lines, and the filters. */
struct View {
    std::vector<Line> lines;
    uint64_t read_to = 0;  /* the number of the next line to copy from the ring */
    int min_level = ZLOG_INFO;
    std::vector<bool> hidden; /* by channel id */
    char filter[128] = "";
    bool follow = true;
    bool show_levels = false;
};

View &view() {
    static View v;
    return v;
}

void copy_new_lines(View &v) {
    Ring &r = ring();
    std::lock_guard<std::mutex> lock(r.mutex);
    for (const Line &line : r.lines) {
        if (line.number >= v.read_to)
            v.lines.push_back(line);
    }
    v.read_to = r.next;
    if (v.lines.size() > kLinesKept)
        v.lines.erase(v.lines.begin(), v.lines.begin() + static_cast<std::ptrdiff_t>(v.lines.size() - kLinesKept));
}

ImVec4 level_colour(int level) {
    switch (level) {
    case ZLOG_ERROR: return ImVec4(0.92f, 0.38f, 0.36f, 1.0f);
    case ZLOG_WARN: return ImVec4(0.92f, 0.78f, 0.30f, 1.0f);
    case ZLOG_INFO: return ImGui::GetStyle().Colors[ImGuiCol_Text];
    default: return ImGui::GetStyle().Colors[ImGuiCol_TextDisabled];
    }
}

bool shown(const View &v, const Line &line) {
    if (line.level < v.min_level)
        return false;
    if (line.channel >= 0 && line.channel < static_cast<int>(v.hidden.size()) && v.hidden[static_cast<size_t>(line.channel)])
        return false;
    return !v.filter[0] || line.text.find(v.filter) != std::string::npos ||
           std::strstr(zlog_channel_name(line.channel), v.filter) != nullptr;
}

std::string line_text(const Line &line) {
    char head[96];
    std::snprintf(head, sizeof(head), "%9.3f f%-6llu [%s] %s: ", static_cast<double>(line.ns) / 1e9,
                  static_cast<unsigned long long>(line.frame), zlog_level_name(line.level),
                  zlog_channel_name(line.channel));
    return head + line.text;
}

/* The channels: a box each to show or hide its lines, and the level it writes from. */
void draw_channels(View &v) {
    int count = zlog_channel_count();
    if (static_cast<int>(v.hidden.size()) < count)
        v.hidden.resize(static_cast<size_t>(count), false);
    std::vector<int> order;
    for (int i = 0; i < count; i++)
        order.push_back(i);
    std::sort(order.begin(), order.end(),
              [](int a, int b) { return std::strcmp(zlog_channel_name(a), zlog_channel_name(b)) < 0; });
    if (ImGui::SmallButton("all"))
        std::fill(v.hidden.begin(), v.hidden.end(), false);
    ImGui::SameLine();
    if (ImGui::SmallButton("none"))
        std::fill(v.hidden.begin(), v.hidden.end(), true);
    ImGui::SameLine();
    ImGui::TextDisabled("the level is what the channel writes from, for the whole program");
    if (ImGui::BeginTable("channels", 4, ImGuiTableFlags_SizingStretchProp)) {
        for (size_t n = 0; n < order.size(); n++) {
            int channel = order[n];
            ImGui::TableNextColumn();
            ImGui::PushID(channel);
            bool show = !v.hidden[static_cast<size_t>(channel)];
            if (ImGui::Checkbox("##show", &show))
                v.hidden[static_cast<size_t>(channel)] = !show;
            ImGui::SameLine();
            int level = zlog_get_level(channel);
            ImGui::SetNextItemWidth(64.0f);
            if (ImGui::BeginCombo("##level", zlog_level_name(level), ImGuiComboFlags_NoArrowButton)) {
                for (int l = ZLOG_TRACE; l <= ZLOG_OFF; l++) {
                    if (ImGui::Selectable(zlog_level_name(l), l == level))
                        zlog_set_level(channel, l);
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(zlog_channel_name(channel));
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

void draw_log(void *) {
    View &v = view();
    copy_new_lines(v);
    ImGui::SetNextItemWidth(90.0f);
    if (ImGui::BeginCombo("from", zlog_level_name(v.min_level))) {
        for (int l = ZLOG_TRACE; l <= ZLOG_ERROR; l++) {
            if (ImGui::Selectable(zlog_level_name(l), l == v.min_level))
                v.min_level = l;
        }
        ImGui::EndCombo();
    }
    zdbg_tooltip("Lines of this level and above are shown.");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(160.0f);
    ImGui::InputTextWithHint("##filter", "text or channel", v.filter, sizeof(v.filter));
    ImGui::SameLine();
    ImGui::Checkbox("follow", &v.follow);
    zdbg_tooltip("Keeps the newest line in view.");
    ImGui::SameLine();
    ImGui::Checkbox("channels", &v.show_levels);
    zdbg_tooltip("Shows a box per channel to hide its lines, and the level each channel writes from. A level "
                 "set here holds for the rest of the run, as the console's log LEVEL CHANNEL and the command "
                 "line's --log CHANNEL=LEVEL.");
    ImGui::SameLine();
    if (ImGui::Button("Copy")) {
        std::string text;
        for (const Line &line : v.lines) {
            if (shown(v, line))
                text += line_text(line) + "\n";
        }
        ImGui::SetClipboardText(text.c_str());
    }
    zdbg_tooltip("Copies the lines shown.");
    ImGui::SameLine();
    if (ImGui::Button("Clear"))
        v.lines.clear();
    if (v.show_levels) {
        draw_channels(v);
        ImGui::Separator();
    }
    if (ImGui::BeginChild("lines", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) {
        std::vector<int> visible;
        for (size_t i = 0; i < v.lines.size(); i++) {
            if (shown(v, v.lines[i]))
                visible.push_back(static_cast<int>(i));
        }
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(visible.size()));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; row++) {
                const Line &line = v.lines[static_cast<size_t>(visible[static_cast<size_t>(row)])];
                ImGui::PushStyleColor(ImGuiCol_Text, level_colour(line.level));
                ImGui::TextUnformatted(line_text(line).c_str());
                ImGui::PopStyleColor();
            }
        }
        if (v.follow)
            ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
}

} // namespace

void zdbg_log_ring_start(void) {
    Ring &r = ring();
    {
        std::lock_guard<std::mutex> lock(r.mutex);
        if (r.started)
            return;
        r.started = true;
        r.start_ns = zp_time_ns();
    }
    zlog_add_sink(ring_sink, nullptr);
}

void zdbg_log_panel_register(void) {
    zdbg_log_ring_start();
    ZdbgPanelDesc panel = {};
    panel.id = "base.log";
    panel.title_key = "Log";
    panel.group = ZDBG_GROUP_PROBLEMS;
    panel.audience = ZDBG_FOR_DEVELOPER;
    panel.help_key = "The last 5000 lines of the program's log, the newest at the bottom. The whole log of the "
                     "run is also in the file logs/zohar.log of the data folder.";
    panel.draw = draw_log;
    zdbg_add_panel(&panel);
}
