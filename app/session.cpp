/* A game session: one run of a game in this process. */
#include "app.h"
#include "display.h"
#include "input_options.h"
#include "overrides.h"
#include "settings_view.h"
#include "ui_strings.h"

#include "zohar/za_dev.h"
#include "zohar/zcfg.h"
#include "zohar/zdbg.h"
#include "zohar/zfs.h"
#include "zohar/zi.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zp.h"
#include "zohar/zstr.h"
#include "zohar/zr.h"
#include "zohar/zr_gpu.h"
#include "zohar/zr_scene.h"
#include "zohar/zrt.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <utility>
#include <vector>

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#include <xxhash.h>

namespace {

const int kScancodeF1 = 58, kScancodeF2 = 59, kScancodeF11 = 68;
/* The gamepad's guide (home) button, by the platform library's number. The console pad had no
 * such button, so no control of the game is on it unless the user binds one there. */
const int kPadGuide = 5;

/* The date of a deterministic run: 2001-01-01 12:00:00 (a Monday) when it starts, then moved
 * on by what the frames have lasted, as a clock moves in real time. Games count play time and
 * seed things from the date. */
ZpDateTime step_date(uint64_t step_ns) {
    const int64_t kDaysTo2001 = 11323; /* 1970-01-01 to 2001-01-01 */
    int64_t seconds = 12 * 3600 + static_cast<int64_t>(step_ns / 1000000000ull);
    int64_t days = kDaysTo2001 + seconds / 86400;
    int64_t of_day = seconds % 86400;
    /* Civil date from a day count since 1970-01-01, in the proleptic Gregorian calendar. */
    int64_t z = days + 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    int64_t day_of_era = z - era * 146097;
    int64_t year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
    int64_t day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
    int64_t month_index = (5 * day_of_year + 2) / 153;
    ZpDateTime date;
    date.day = static_cast<int>(day_of_year - (153 * month_index + 2) / 5 + 1);
    date.month = static_cast<int>(month_index < 10 ? month_index + 3 : month_index - 9);
    date.year = static_cast<int>(year_of_era + era * 400 + (date.month <= 2 ? 1 : 0));
    date.hour = static_cast<int>(of_day / 3600);
    date.minute = static_cast<int>(of_day / 60 % 60);
    date.second = static_cast<int>(of_day % 60);
    date.weekday = static_cast<int>((4 + days) % 7); /* 1970-01-01 was a Thursday */
    return date;
}

struct Session {
    ZpWindow *window = nullptr;
    ZrContext *render = nullptr;
    ZdbgOverlay *overlay = nullptr;
    DisplayRuntime *display = nullptr;
    int log = 0;
    uint64_t last_turn_ns = 0;
    bool step = false;
    bool no_input = false; /* the pads stay at rest for the whole run */
    std::string capture_path;
    bool capture_window = false;          /* captures hold the window with the overlay */
    std::vector<uint64_t> capture_frames; /* the listed frames to capture, in order */
    size_t capture_next = 0;              /* the first of them not written yet */
    uint64_t capture_every = 0;           /* one capture every this many frames, 0 for none */
    uint64_t capture_every_next = 0;      /* the next of those, 0 for none */
    InputRuntime *input = nullptr;
    SettingsView settings;                /* the in-game settings page */
    SettingsAutosave *autosave = nullptr; /* writes the settings file at each change */
    /* video.pause_unfocused, followed in a session with a window that a person uses: never in
     * a hidden or a deterministic run, whose windows have no focus to lose. */
    ZcfgOption *pause_unfocused = nullptr;
    bool unfocused = false; /* the window lost the focus and has not had it back */
    /* The periodic statistics line (--stats-every): its period, the game's own counters, and
     * the sums of the current period. */
    uint64_t stats_period_ns = 0;
    bool stats_log = false; /* --stats-every was given: the line goes to the log */
    /* The rows of the Performance panel: the last period's figures, a name and a value each. */
    std::vector<std::pair<std::string, std::string>> perf_rows;
    const ZGameModule *game = nullptr;
    uint64_t stats_start_ns = 0, stats_last_turn_ns = 0, stats_session_start_ns = 0;
    uint64_t stats_turns = 0, stats_turn_sum_ns = 0, stats_turn_max_ns = 0, stats_frames_start = 0;
    uint64_t stats_upload_bytes = 0, stats_draws = 0;
    uint64_t stats_vertex_bytes = 0, stats_index_bytes = 0, stats_uniform_bytes = 0, stats_texture_bytes = 0;
    uint64_t stats_cpu_start_ns = 0, stats_logic_start = 0, stats_skipped_bytes = 0;
    uint64_t stats_scene_vertices = 0, stats_scene_triangles = 0, stats_scene_us = 0, stats_scene_strips = 0;
    /* The vertex stage on the card: vertices it ran, the parameters built and sent, the model
     * arrays sent, and the sum and number of the card times seen. */
    uint64_t stats_card_vertices = 0, stats_param_bytes = 0, stats_param_sent = 0, stats_array_sent = 0;
    uint64_t stats_card_ns = 0, stats_card_times = 0, stats_card_runs = 0;
    ZpkCounters stats_reads_start = {};
    std::vector<uint32_t> stats_work_us;    /* the work time of each logic frame of the period */
    std::vector<uint32_t> stats_present_us; /* the time between two presents, of the period */
    std::string stats_state;             /* the game's state as its statistics text names it */
    bool first_picture_logged = false;
    uint64_t session_start_ns = 0;
};

const char *const kStageNames[ZR_VERTEX_STAGE_COUNT] = {"precise", "fast", "very_fast", "compare"};

/* The comparison of the vertex stage on the card with the processor's, since the start: per
 * family and variant that the card ran, the vertices compared and those that differ, then per
 * field the count and the largest difference, and the triangle decisions. */
void stats_compare_line(Session *s) {
    static const char *const kFields[ZR_VSTAGE_FIELDS] = {"x",  "y", "xy", "z", "q", "s",   "t",
                                                          "r",  "g", "b",  "a", "fog", "clip"};
    static const char *const kVariants[ZR_VSTAGE_VARIANTS] = {"vertex-color", "light", "highlight", "two-strips",
                                                               "reflection"};
    ZrVertexStageCompare c = {};
    zr_scene_vertex_stage_compare(&c);
    for (int side = 0; side < 2; side++)
        for (int family = 0; family < ZR_FAMILY_COUNT; family++)
            for (int variant = 0; variant < ZR_VSTAGE_VARIANTS; variant++) {
                const ZrVertexStageDiff &d = side ? c.native[family][variant] : c.integer[family][variant];
                if (!d.vertices)
                    continue;
                std::string fields;
                for (int k = 0; k < ZR_VSTAGE_FIELDS; k++) {
                    char text[64];
                    std::snprintf(text, sizeof(text), " %s=%llu/%llu/%llu", kFields[k],
                                  static_cast<unsigned long long>(d.field_differ[k]),
                                  static_cast<unsigned long long>(d.field_max[k]),
                                  static_cast<unsigned long long>(d.field_over_bar[k]));
                    fields += text;
                }
                zlog_write(s->log, ZLOG_INFO,
                           "stats: vertex stage compare %s family=%d %s frames=%llu vertices=%llu differ=%llu "
                           "triangles=%llu triangles-differ=%llu (now kept %llu, now dropped %llu) fields "
                           "(count/largest/beyond the native bar):%s",
                           side ? "native" : "integer", family, kVariants[variant],
                           static_cast<unsigned long long>(c.frames), static_cast<unsigned long long>(d.vertices),
                           static_cast<unsigned long long>(d.differ), static_cast<unsigned long long>(d.triangles),
                           static_cast<unsigned long long>(d.triangles_differ),
                           static_cast<unsigned long long>(d.triangles_now_kept),
                           static_cast<unsigned long long>(d.triangles_now_dropped), fields.c_str());
            }
}

/* The processor time the process has used so far, every thread and the system's share. */
uint64_t process_cpu_ns() {
    std::timespec t = {};
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t) != 0)
        return 0;
    return static_cast<uint64_t>(t.tv_sec) * 1000000000ull + static_cast<uint64_t>(t.tv_nsec);
}

/* The resident memory of the process in KiB, 0 where the system does not say. */
uint64_t resident_kib() {
#ifdef __linux__
    FILE *status = std::fopen("/proc/self/status", "r");
    uint64_t kib = 0;
    if (!status)
        return 0;
    char line[256];
    while (std::fgets(line, sizeof(line), status)) {
        unsigned long long value = 0;
        if (std::sscanf(line, "VmRSS: %llu kB", &value) == 1) {
            kib = value;
            break;
        }
    }
    std::fclose(status);
    return kib;
#else
    return 0;
#endif
}

/* Empties the sums of the statistics period. */
void stats_clear(Session *s) {
    s->stats_turns = s->stats_turn_sum_ns = s->stats_turn_max_ns = 0;
    s->stats_upload_bytes = s->stats_draws = 0;
    s->stats_vertex_bytes = s->stats_index_bytes = s->stats_uniform_bytes = s->stats_texture_bytes = 0;
    s->stats_skipped_bytes = 0;
    s->stats_scene_vertices = s->stats_scene_triangles = s->stats_scene_us = s->stats_scene_strips = 0;
    s->stats_card_vertices = s->stats_param_bytes = s->stats_param_sent = s->stats_array_sent = 0;
    s->stats_card_ns = s->stats_card_times = s->stats_card_runs = 0;
    s->stats_work_us.clear();
    s->stats_present_us.clear();
}

/* Adds this turn to the statistics and writes one line per period of wall time: the turns and the
 * pictures of the period, the average and the longest time between two turns, the resident memory,
 * the game memory, the draws and the uploads per turn, the textures, the pack reads of the period
 * (reads, KiB delivered, KiB expanded, the time spent expanding and the whole time spent in pack
 * reads, summed over threads) and the game's own counters.
 * The render counters are those of the last picture, sampled once per turn. */
void stats_turn(Session *s) {
    /* The figures are gathered for the log line (--stats-every) and for the Performance panel
     * while the debug panels are shown, which takes a period of one second without the line. */
    const bool panel = s->overlay && zdbg_overlay_visible(s->overlay);
    if (!s->stats_log && !panel) {
        if (s->stats_start_ns)
            stats_clear(s);
        s->stats_start_ns = 0;
        return;
    }
    const uint64_t period_ns = s->stats_log ? s->stats_period_ns : 1000000000ull;
    uint64_t now = zp_time_ns();
    if (s->stats_log && !s->first_picture_logged && zr_context_frames(s->render) > 0) {
        s->first_picture_logged = true;
        zlog_write(s->log, ZLOG_INFO, "stats: first game picture %.0f ms after the session started",
                   static_cast<double>(now - s->session_start_ns) / 1e6);
    }
    /* Each change of the game's state, with the session time and the logic frame. */
    if (s->stats_log && s->game && s->game->stats_text) {
        char text[256] = "";
        s->game->stats_text(text, sizeof(text));
        const char *bar = std::strchr(text, '|');
        if (bar) {
            std::string state(text, static_cast<size_t>(bar - text));
            if (state != s->stats_state) {
                s->stats_state = state;
                zlog_write(s->log, ZLOG_INFO, "stats: state %s at %.3f s, frame %llu", state.c_str(),
                           static_cast<double>(now - s->session_start_ns) / 1e9,
                           static_cast<unsigned long long>(zrt_clock_frame_count()));
            }
        }
    }
    if (!s->stats_start_ns) {
        s->stats_start_ns = s->stats_session_start_ns = s->stats_last_turn_ns = now;
        s->stats_frames_start = zr_context_frames(s->render);
        s->stats_cpu_start_ns = process_cpu_ns();
        s->stats_logic_start = zrt_clock_frame_count();
        zpk_counters(&s->stats_reads_start);
        uint32_t discard[64];
        while (zrt_clock_take_work_us(discard, 64) == 64) {
        }
        while (zr_context_take_present_intervals(s->render, discard, 64) == 64) {
        }
        return;
    }
    {
        uint32_t taken[256];
        int n = zrt_clock_take_work_us(taken, 256);
        s->stats_work_us.insert(s->stats_work_us.end(), taken, taken + n);
        n = zr_context_take_present_intervals(s->render, taken, 256);
        s->stats_present_us.insert(s->stats_present_us.end(), taken, taken + n);
    }
    uint64_t interval = now - s->stats_last_turn_ns;
    s->stats_last_turn_ns = now;
    s->stats_turns++;
    s->stats_turn_sum_ns += interval;
    s->stats_turn_max_ns = std::max(s->stats_turn_max_ns, interval);
    ZrGpuStats gpu = {};
    zr_gpu_last_stats(&gpu);
    s->stats_upload_bytes += gpu.vertex_bytes + gpu.index_bytes + gpu.uniform_bytes + gpu.texture_write_bytes -
                             gpu.upload_skipped_bytes + gpu.storage_bytes - gpu.storage_skipped_bytes +
                             gpu.buffer_write_bytes;
    s->stats_param_sent += gpu.storage_bytes - gpu.storage_skipped_bytes;
    s->stats_array_sent += gpu.buffer_write_bytes;
    if (gpu.compute_ns) {
        s->stats_card_ns += gpu.compute_ns;
        s->stats_card_times++;
    }
    s->stats_skipped_bytes += gpu.upload_skipped_bytes;
    ZrSceneStats scene = {};
    zr_scene_last_stats(&scene);
    s->stats_scene_vertices += scene.vertices_in;
    s->stats_scene_triangles += scene.triangles_out;
    s->stats_scene_us += scene.cpu_microseconds;
    s->stats_scene_strips += scene.highlight_strips + scene.reflection_strips;
    s->stats_card_vertices += scene.vertices_card;
    s->stats_card_runs += scene.runs_card;
    s->stats_param_bytes += scene.card_param_bytes;
    s->stats_vertex_bytes += gpu.vertex_bytes;
    s->stats_index_bytes += gpu.index_bytes;
    s->stats_uniform_bytes += gpu.uniform_bytes;
    s->stats_texture_bytes += gpu.texture_write_bytes;
    s->stats_draws += gpu.draws;
    if (now - s->stats_start_ns < period_ns)
        return;
    uint64_t frames = zr_context_frames(s->render);
    uint64_t pictures = frames - s->stats_frames_start;
    double turns = static_cast<double>(std::max<uint64_t>(s->stats_turns, 1));
    ZmemInfo memory = {};
    zmem_info(&memory);
    char game_text[256] = "";
    if (s->game && s->game->stats_text)
        s->game->stats_text(game_text, sizeof(game_text));
    /* The work time of the logic frames: average, median, 99th percentile and longest. */
    std::vector<uint32_t> &work = s->stats_work_us;
    double work_avg = 0, work_p50 = 0, work_p99 = 0, work_max = 0;
    if (!work.empty()) {
        uint64_t sum = 0;
        for (uint32_t w : work)
            sum += w;
        std::sort(work.begin(), work.end());
        work_avg = static_cast<double>(sum) / static_cast<double>(work.size()) / 1000.0;
        work_p50 = work[work.size() / 2] / 1000.0;
        work_p99 = work[std::min(work.size() - 1, work.size() * 99 / 100)] / 1000.0;
        work_max = work.back() / 1000.0;
    }
    /* The time between two presents: average, shortest, median, 99th percentile, longest and
     * the standard deviation, which show how evenly the pictures are paced. */
    std::vector<uint32_t> &presents = s->stats_present_us;
    double present_avg = 0, present_min = 0, present_p50 = 0, present_p99 = 0, present_max = 0, present_sd = 0;
    if (!presents.empty()) {
        double sum = 0, squares = 0;
        for (uint32_t p : presents) {
            sum += p;
            squares += static_cast<double>(p) * p;
        }
        const double n = static_cast<double>(presents.size());
        std::sort(presents.begin(), presents.end());
        present_avg = sum / n / 1000.0;
        present_sd = std::sqrt(std::max(0.0, squares / n - (sum / n) * (sum / n))) / 1000.0;
        present_min = presents.front() / 1000.0;
        present_p50 = presents[presents.size() / 2] / 1000.0;
        present_p99 = presents[std::min(presents.size() - 1, presents.size() * 99 / 100)] / 1000.0;
        present_max = presents.back() / 1000.0;
    }
    uint64_t logic = zrt_clock_frame_count();
    double logic_frames = static_cast<double>(std::max<uint64_t>(logic - s->stats_logic_start, 1));
    uint64_t cpu = process_cpu_ns();
    double cpu_share = static_cast<double>(cpu - s->stats_cpu_start_ns) / static_cast<double>(now - s->stats_start_ns);
    ZpkCounters reads = {};
    zpk_counters(&reads);
    {
        const double seconds = static_cast<double>(now - s->stats_start_ns) / 1e9;
        const double kib = 1.0 / 1024.0, mib = 1.0 / 1048576.0;
        auto &rows = s->perf_rows;
        rows.clear();
        auto row = [&rows](const char *name, const char *format, ...) ZOHAR_PRINTF(3, 4) {
            char text[256];
            va_list list;
            va_start(list, format);
            std::vsnprintf(text, sizeof(text), format, list);
            va_end(list);
            rows.emplace_back(name, text);
        };
        row("Measured over", "%.1f seconds", seconds);
        row("Pictures shown", "%.1f per second", static_cast<double>(pictures) / seconds);
        row("Time between pictures", "%.2f ms on average, %.2f ms for the slowest 1 %%, %.1f ms at worst", present_avg,
            present_p99, present_max);
        row("Game work per frame", "%.2f ms on average, %.2f ms for the slowest 1 %%, %.1f ms at worst", work_avg,
            work_p99, work_max);
        row("Processor use", "%.1f %% of one core (%.2f ms per frame)", cpu_share * 100.0,
            static_cast<double>(cpu - s->stats_cpu_start_ns) / logic_frames / 1e6);
        row("Memory", "%.0f MiB for the program, %.0f MiB of it the game's own",
            static_cast<double>(resident_kib()) / 1024.0, static_cast<double>(memory.live_bytes) * mib);
        row("Graphics card memory", "%u textures (%.1f MiB), buffers %.1f MiB, model arrays %.1f MiB", gpu.textures,
            static_cast<double>(gpu.texture_bytes) * mib, static_cast<double>(gpu.buffer_bytes) * mib,
            static_cast<double>(scene.card_array_bytes) * mib);
        row("Sent to the card per frame", "%.0f KiB (another %.0f KiB unchanged and not sent)",
            static_cast<double>(s->stats_upload_bytes) / turns * kib,
            static_cast<double>(s->stats_skipped_bytes) / turns * kib);
        row("Draw calls per frame", "%.0f", static_cast<double>(s->stats_draws) / turns);
        row("Scene per frame", "%.0f vertices, %.0f triangles drawn", static_cast<double>(s->stats_scene_vertices) / turns,
            static_cast<double>(s->stats_scene_triangles) / turns);
        row("Model vertices", "%s: %.0f on the graphics card, %.0f on the processor",
            kStageNames[zr_scene_vertex_stage(s->render) % ZR_VERTEX_STAGE_COUNT],
            static_cast<double>(s->stats_card_vertices) / turns,
            static_cast<double>(s->stats_scene_vertices - s->stats_card_vertices) / turns);
        row("Vertex work per frame", "%.2f ms on the processor, %.3f ms on the graphics card",
            static_cast<double>(s->stats_scene_us) / turns / 1000.0,
            s->stats_card_times ? static_cast<double>(s->stats_card_ns) / static_cast<double>(s->stats_card_times) / 1e6
                                : 0.0);
        row("Game data read", "%llu reads, %.0f KiB, %.1f ms",
            static_cast<unsigned long long>(reads.reads - s->stats_reads_start.reads),
            static_cast<double>(reads.bytes - s->stats_reads_start.bytes) * kib,
            static_cast<double>(reads.read_ns - s->stats_reads_start.read_ns) / 1e6);
        if (game_text[0])
            row("Game", "%s", game_text);
    }
    if (s->stats_log)
    zlog_write(s->log, ZLOG_INFO,
               "stats: t=%.0fs turns=%llu pictures=%llu logic=%llu turn-ms avg=%.2f max=%.1f "
               "work-ms avg=%.2f p50=%.2f p99=%.2f max=%.1f "
               "present-ms avg=%.2f min=%.2f p50=%.2f p99=%.2f max=%.1f sd=%.2f "
               "cpu=%.0f%% cpu-ms/frame=%.2f rss=%.1fMiB game-mem=%.1fMiB "
               "draws/turn=%.0f upload-KiB/turn=%.1f (vtx=%.1f idx=%.1f uni=%.1f tex=%.1f, unchanged and not sent=%.1f) "
               "textures=%u (%.1fMiB) "
               "gpu-buffers=%.1fMiB scene: vertices=%.0f triangles=%.0f second-strips=%.0f vertex-stage-ms=%.2f "
               "card: stage=%s vertices=%.0f strips=%.0f cpu-vertices=%.0f params-KiB=%.1f (sent %.1f) arrays-sent-KiB=%.1f "
               "arrays-held=%.1fMiB card-ms=%.3f inherited-state-draws=%llu "
               "items-on-card=%u kept-wide=%u kept-joints=%u kept-room=%u "
               "reads=%llu read-KiB=%.0f expanded-KiB=%.0f expand-ms=%.1f read-ms=%.1f %s",
               static_cast<double>(now - s->stats_session_start_ns) / 1e9,
               static_cast<unsigned long long>(s->stats_turns), static_cast<unsigned long long>(pictures),
               static_cast<unsigned long long>(logic - s->stats_logic_start),
               static_cast<double>(s->stats_turn_sum_ns) / turns / 1e6, static_cast<double>(s->stats_turn_max_ns) / 1e6,
               work_avg, work_p50, work_p99, work_max, present_avg, present_min, present_p50, present_p99, present_max,
               present_sd, cpu_share * 100.0,
               static_cast<double>(cpu - s->stats_cpu_start_ns) / logic_frames / 1e6,
               static_cast<double>(resident_kib()) / 1024.0, static_cast<double>(memory.live_bytes) / 1048576.0,
               static_cast<double>(s->stats_draws) / turns, static_cast<double>(s->stats_upload_bytes) / turns / 1024.0,
               static_cast<double>(s->stats_vertex_bytes) / turns / 1024.0,
               static_cast<double>(s->stats_index_bytes) / turns / 1024.0,
               static_cast<double>(s->stats_uniform_bytes) / turns / 1024.0,
               static_cast<double>(s->stats_texture_bytes) / turns / 1024.0,
               static_cast<double>(s->stats_skipped_bytes) / turns / 1024.0, gpu.textures,
               static_cast<double>(gpu.texture_bytes) / 1048576.0, static_cast<double>(gpu.buffer_bytes) / 1048576.0,
               static_cast<double>(s->stats_scene_vertices) / turns, static_cast<double>(s->stats_scene_triangles) / turns,
               static_cast<double>(s->stats_scene_strips) / turns, static_cast<double>(s->stats_scene_us) / turns / 1000.0,
               kStageNames[zr_scene_vertex_stage(s->render) % ZR_VERTEX_STAGE_COUNT],
               static_cast<double>(s->stats_card_vertices) / turns, static_cast<double>(s->stats_card_runs) / turns,
               static_cast<double>(s->stats_scene_vertices - s->stats_card_vertices) / turns,
               static_cast<double>(s->stats_param_bytes) / turns / 1024.0,
               static_cast<double>(s->stats_param_sent) / turns / 1024.0,
               static_cast<double>(s->stats_array_sent) / turns / 1024.0,
               static_cast<double>(scene.card_array_bytes) / 1048576.0,
               s->stats_card_times ? static_cast<double>(s->stats_card_ns) / static_cast<double>(s->stats_card_times) / 1e6
                                   : 0.0,
               static_cast<unsigned long long>(zr_scene_inherited_state_draws()),
               scene.items_by_stage[ZR_ITEM_STAGE_CARD], scene.items_by_stage[ZR_ITEM_STAGE_WIDE],
               scene.items_by_stage[ZR_ITEM_STAGE_JOINTS], scene.items_by_stage[ZR_ITEM_STAGE_ROOM],
               static_cast<unsigned long long>(reads.reads - s->stats_reads_start.reads),
               static_cast<double>(reads.bytes - s->stats_reads_start.bytes) / 1024.0,
               static_cast<double>(reads.bytes_expanded - s->stats_reads_start.bytes_expanded) / 1024.0,
               static_cast<double>(reads.expand_ns - s->stats_reads_start.expand_ns) / 1e6,
               static_cast<double>(reads.read_ns - s->stats_reads_start.read_ns) / 1e6, game_text);
    stats_clear(s);
    if (s->stats_log && zr_scene_vertex_stage(s->render) == ZR_VERTEX_STAGE_COMPARE)
        stats_compare_line(s);
    s->stats_start_ns = now;
    s->stats_frames_start = frames;
    s->stats_cpu_start_ns = cpu;
    s->stats_logic_start = logic;
    s->stats_reads_start = reads;
}

/* The Performance panel of the debug overlay: the figures of the last period in words. */
void draw_performance(void *user) {
    Session *s = static_cast<Session *>(user);
    if (s->perf_rows.empty()) {
        zdbg_text("%s", "Measuring: the first figures come after one period.");
        return;
    }
    if (!zdbg_begin_table("performance", 2, 0))
        return;
    for (const auto &r : s->perf_rows) {
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%s", r.first.c_str());
        zdbg_table_next_column();
        zdbg_text("%s", r.second.c_str());
    }
    zdbg_end_table();
}

/* Whether the guide button of a gamepad drives a control of the game in the profile in effect
 * for that gamepad: then it belongs to the game and does not open the settings page. */
bool guide_bound(Session *s, int device) {
    if (!s->input)
        return false;
    char model[32] = "";
    std::string id = zp_gamepad_model(device, model, sizeof(model)) == Z_OK && model[0] ? model : ZI_PROFILE_GAMEPAD;
    for (const ZiBinding &b : input_bindings(s->input, id)) {
        if (b.source == ZI_SOURCE_PAD_BUTTON && b.code == kPadGuide)
            return true;
    }
    return false;
}

void toggle_settings_page(Session *s) {
    zdbg_overlay_set_page_open(s->overlay, !zdbg_overlay_page_open(s->overlay));
}

/* The in-game settings page: the launcher's settings view over the running game. */
void draw_settings_page(void *user) {
    Session *s = static_cast<Session *>(user);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
    ImGui::TextWrapped("%s", ui_text("settings.page.hint"));
    ImGui::PopStyleColor();
    settings_view_draw(&s->settings, zp_time_ns());
}

/* The capture path with the frame number in place of a %d (with an optional zero-padded width). */
std::string capture_name(const std::string &pattern, uint64_t frame) {
    size_t at = pattern.find('%');
    while (at != std::string::npos) {
        size_t end = at + 1;
        while (end < pattern.size() && pattern[end] >= '0' && pattern[end] <= '9')
            end++;
        if (end < pattern.size() && pattern[end] == 'd') {
            char number[32];
            std::snprintf(number, sizeof(number), ("%" + pattern.substr(at + 1, end - at - 1) + "llu").c_str(),
                          static_cast<unsigned long long>(frame));
            return pattern.substr(0, at) + number + pattern.substr(end + 1);
        }
        at = pattern.find('%', at + 1);
    }
    return pattern;
}

bool ends_with(const std::string &text, const char *suffix) {
    size_t n = std::strlen(suffix);
    if (text.size() < n)
        return false;
    for (size_t i = 0; i < n; i++) {
        char c = text[text.size() - n + i];
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
        if (c != suffix[i])
            return false;
    }
    return true;
}

/* A picture read for a capture: RGBA, row by row from the top. */
struct Picture {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
};

/* The game target of the last executed frame. Empty when it cannot be read. */
Picture read_game_picture(ZrContext *render) {
    Picture p;
    p.width = ZR_GAME_WIDTH;
    p.height = ZR_GAME_HEIGHT;
    p.rgba.resize(static_cast<size_t>(p.width) * p.height * 4);
    if (zr_target_read(render, 0, 0, p.width, p.height, p.rgba.data()) != Z_OK)
        p.rgba.clear();
    return p;
}

/* What the window shows, the overlay included. Empty when there is no window. */
Picture read_window_picture(ZrContext *render) {
    Picture p;
    if (zr_context_read_window(render, &p.width, &p.height, nullptr) != Z_OK)
        return p;
    p.rgba.resize(static_cast<size_t>(p.width) * p.height * 4);
    if (zr_context_read_window(render, &p.width, &p.height, p.rgba.data()) != Z_OK)
        p.rgba.clear();
    return p;
}

/* Writes the picture as PNG when the name ends in .png, as PPM otherwise. */
void write_picture(const std::string &path, const Picture &picture, int log) {
    const std::vector<uint8_t> &rgba = picture.rgba;
    std::vector<uint8_t> rgb(static_cast<size_t>(picture.width) * picture.height * 3);
    for (size_t i = 0, j = 0; i < rgba.size(); i += 4, j += 3)
        std::memcpy(&rgb[j], &rgba[i], 3);
    bool written = false;
    if (ends_with(path, ".png")) {
        written = stbi_write_png(path.c_str(), picture.width, picture.height, 3, rgb.data(), picture.width * 3) != 0;
    } else if (std::FILE *f = std::fopen(path.c_str(), "wb")) {
        std::fprintf(f, "P6\n%d %d\n255\n", picture.width, picture.height);
        written = std::fwrite(rgb.data(), 1, rgb.size(), f) == rgb.size();
        written = std::fclose(f) == 0 && written;
    }
    if (!written)
        zlog_write(log, ZLOG_WARN, "the capture '%s' could not be written", path.c_str());
}

/* Writes the captures that are due once the given number of frames has been submitted. A
 * capture whose frame went by between two turns gets the picture of the frame submitted last.
 * The read waits for the render thread to draw it, so the picture of frame N is the same with
 * and without the thread. */
void take_captures(Session *s, uint64_t frames) {
    Picture picture;
    bool read = false;
    for (;;) {
        uint64_t due = UINT64_MAX;
        if (s->capture_next < s->capture_frames.size())
            due = s->capture_frames[s->capture_next];
        if (s->capture_every_next > 0 && s->capture_every_next < due)
            due = s->capture_every_next;
        if (due > frames)
            return;
        if (!read) {
            picture = s->capture_window ? read_window_picture(s->render) : read_game_picture(s->render);
            read = true;
        }
        if (!picture.rgba.empty())
            write_picture(capture_name(s->capture_path, due), picture, s->log);
        else
            zlog_write(s->log, ZLOG_WARN, "the picture for the capture at frame %llu cannot be read",
                       static_cast<unsigned long long>(due));
        while (s->capture_next < s->capture_frames.size() && s->capture_frames[s->capture_next] <= due)
            s->capture_next++;
        if (s->capture_every_next == due)
            s->capture_every_next += s->capture_every;
    }
}

/* Under the address sanitizer the free memory of the range and the guards behind its blocks are
 * poisoned. The hash reads every committed byte, so its copy is not checked there. */
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define APP_RANGE_COPY_UNCHECKED 1
#endif
#endif
#ifdef APP_RANGE_COPY_UNCHECKED
__attribute__((no_sanitize("address"))) void copy_range(void *dst, const uint8_t *src, size_t n) {
    volatile uint8_t *d = static_cast<volatile uint8_t *>(dst);
    const volatile uint8_t *s = src;
    for (size_t i = 0; i < n; i++)
        d[i] = s[i];
}
#else
void copy_range(void *dst, const uint8_t *src, size_t n) {
    std::memcpy(dst, src, n);
}
#endif

/* A hash of the game memory in use that does not depend on where the process's memory lies.
 * Runtime structures in the range hold host pointers, and their values change from run to run
 * with address space randomisation. Every aligned 64-bit word that has the form of a user space
 * pointer is therefore hashed as a marker, with its offset when it points into the range. The
 * range itself and the game's strings lie at the same addresses in every run (zmem_reserve and
 * the game's text tables), because records that reuse memory without clearing it keep parts of
 * such addresses in bytes they do not write, and no marker can find those parts. */
uint64_t hash_game_memory(size_t bytes) {
    const uint8_t *base = static_cast<const uint8_t *>(zmem_range_base());
    uintptr_t first = reinterpret_cast<uintptr_t>(base);
    uintptr_t last = first + zmem_range_size();
    XXH3_state_t *state = XXH3_createState();
    XXH3_64bits_reset(state);
    std::vector<uint64_t> words(8192);
    for (size_t at = 0; at < bytes; at += words.size() * 8) {
        size_t n = std::min(words.size() * 8, bytes - at);
        copy_range(words.data(), base + at, n);
        for (size_t i = 0; i < n / 8; i++) {
            uint64_t w = words[i];
            if (w >= first && w < last)
                words[i] = 0x5a4d454d00000000ull | (w - first); /* a pointer into the range */
            else if (w >= 0x100000000000ull && w < 0x800000000000ull)
                words[i] = 0x5a484f5354000000ull; /* a pointer elsewhere */
        }
        XXH3_64bits_update(state, words.data(), n);
    }
    uint64_t hash = XXH3_64bits_digest(state);
    XXH3_freeState(state);
    return hash;
}

/* One event of the platform layer. Returns false for the request to quit. */
bool handle_event(Session *s, ZpEvent &event) {
    if (event.type == ZP_EVENT_FOCUS_LOST)
        s->unfocused = true;
    if (event.type == ZP_EVENT_FOCUS_GAINED)
        s->unfocused = false;
    /* A capture of a new binding on the settings page takes the presses first. */
    if (s->overlay && zdbg_overlay_page_open(s->overlay) && settings_view_route_event(&s->settings, &event))
        return true;
    if (event.type == ZP_EVENT_GAMEPAD_BUTTON && event.b == kPadGuide && s->overlay && !guide_bound(s, event.a)) {
        if (event.c)
            toggle_settings_page(s);
        return true;
    }
    bool used = s->overlay && zdbg_overlay_event(s->overlay, &event);
    if (event.type == ZP_EVENT_RESIZED)
        zr_context_resize(s->render, event.a, event.b);
    if (event.type == ZP_EVENT_KEY_DOWN && !event.b) {
        if (event.a == kScancodeF11 && s->display) {
            display_cycle_window_mode(s->display);
            return true;
        }
        if (event.a == kScancodeF1 && s->overlay) {
            zdbg_overlay_set_visible(s->overlay, !zdbg_overlay_visible(s->overlay));
            return true;
        }
        if (event.a == kScancodeF2 && s->overlay) {
            toggle_settings_page(s);
            return true;
        }
    }
    if (event.type == ZP_EVENT_GAMEPAD_ADDED) {
        char name[128] = "";
        zp_gamepad_name(event.a, name, sizeof(name));
        zlog_write(s->log, ZLOG_INFO, "gamepad connected: %s (device %d)", name, event.a);
    }
    if (event.type == ZP_EVENT_GAMEPAD_REMOVED)
        zlog_write(s->log, ZLOG_INFO, "gamepad disconnected (device %d)", event.a);
    /* Device changes always reach the input module. Presses do not while the overlay uses them. */
    if (!used || event.type == ZP_EVENT_GAMEPAD_ADDED || event.type == ZP_EVENT_GAMEPAD_REMOVED ||
        event.type == ZP_EVENT_KEY_UP || event.type == ZP_EVENT_FOCUS_LOST)
        zi_handle_event(&event);
    return event.type != ZP_EVENT_QUIT;
}

/* While the window has lost the focus and video.pause_unfocused is on, the game stops here, on
 * the thread that runs it: no logic frame, no new picture, and the sound outputs paused. Events
 * are still taken, a few times a second, so that the focus coming back, a quit or a change of
 * the window reach the program. The frame clock then forgets the pause, as after a long load.
 * Returns false when the program is asked to quit. */
bool pause_while_unfocused(Session *s) {
    if (!s->pause_unfocused || !s->unfocused || !zcfg_get_bool(s->pause_unfocused))
        return true;
    zlog_write(s->log, ZLOG_INFO, "the window lost the focus: the game pauses until it has it back");
    za_dev_pause_outputs(true);
    bool keep_running = true;
    while (keep_running && s->unfocused && zcfg_get_bool(s->pause_unfocused)) {
        zp_sleep_until_ns(zp_time_ns() + 50000000ull);
        ZpEvent event;
        while (zp_poll_event(&event))
            keep_running = handle_event(s, event) && keep_running;
        settings_autosave_flush(s->autosave);
    }
    za_dev_pause_outputs(false);
    zrt_clock_restart();
    s->last_turn_ns = 0;
    zlog_write(s->log, ZLOG_INFO, "the game goes on");
    return keep_running;
}

/* The main thread's turn, once per round of the game's threads. */
bool service(void *user) {
    Session *s = static_cast<Session *>(user);
    bool keep_running = true;
    ZpEvent event;
    while (zp_poll_event(&event))
        keep_running = handle_event(s, event) && keep_running;
    if (keep_running)
        keep_running = pause_while_unfocused(s);
    if (s->overlay) {
        /* The settings page takes the input while it is open, and the game sees the pads at rest.
         * The debug panels alone leave the input with the game. */
        zi_set_blocked(s->no_input || zdbg_overlay_takes_input(s->overlay));
        uint64_t now = zp_time_ns();
        if (s->last_turn_ns)
            zdbg_frame_stats_add(s->overlay, now - s->last_turn_ns, 0);
        s->last_turn_ns = now;
        /* Building the overlay creates, writes and frees its textures on the device, and its
         * panels read the device's counters: the render thread is idle for it. No frame can be
         * submitted meanwhile, since the game's threads wait for this turn to end. The overlay
         * set here goes with every frame after the one just shown, never with half of one. */
        if (zdbg_overlay_active(s->overlay))
            zr_context_finish(s->render);
        zr_context_set_overlay(s->render, zdbg_overlay_build(s->overlay));
    }
    stats_turn(s);
    /* In a deterministic run the sound follows the frames: what they have lasted is mixed now. */
    if (s->step) {
        za_dev_step_to(zrt_clock_step_ns());
        /* The date moves with the frames too. */
        ZpDateTime date = step_date(zrt_clock_step_ns());
        zp_wall_clock_fix(&date);
    }
    /* Captures of the game target, for checking a run by its pictures. */
    if (!s->capture_path.empty())
        take_captures(s, zr_context_submitted(s->render));
    /* A change of a setting, from the settings page or a key, reaches the file at once. */
    settings_autosave_flush(s->autosave);
    zi_frame_advance();
    return keep_running;
}

/* A failure that ends the session before it starts: always a line on the error stream (in
 * English, for the logs), and a dialog for a person in the interface language. A hidden run is
 * an automated one, nobody is there to close a dialog and it would appear on the desktop of
 * whoever is at the machine, so it gets the line only. The language is loaded from the settings
 * here when the failure comes before the session read them. */
void report_start_failure(const AppArgs &args, const char *key, bool language_loaded, int log) {
    std::fprintf(stderr, "[error] session: %s\n", zstr_english(key));
    if (args.hidden)
        return;
    if (!language_loaded)
        ui_apply_language_from_settings(log);
    zp_message_box("Project Zohar", ui_text(key), true);
}

} // namespace

int app_run_session(const AppArgs &args) {
    /* The game's address range comes first, before anything else takes address space. */
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != Z_OK) {
        if (!args.hidden)
            zp_init("zohar");
        report_start_failure(args, "session.start.no_memory", false, zlog_channel("session"));
        return Z_EXIT_ERROR;
    }
    Session s;
    s.session_start_ns = zp_time_ns();
    s.step = args.step;
    s.no_input = args.no_input;
    s.capture_path = args.capture_path;
    s.capture_window = args.capture_window;
    for (int frame : args.capture_frames)
        if (frame >= 0)
            s.capture_frames.push_back(static_cast<uint64_t>(frame));
    if (args.capture_frame >= 0)
        s.capture_frames.push_back(static_cast<uint64_t>(args.capture_frame));
    if (args.capture_every > 0)
        s.capture_every = s.capture_every_next = static_cast<uint64_t>(args.capture_every);
    else if (s.capture_frames.empty())
        s.capture_frames.push_back(0); /* a single capture of the first frame */
    std::sort(s.capture_frames.begin(), s.capture_frames.end());
    s.log = zlog_channel("session");
    const ZGameModule *game = app_find_game(args.game);
    if (!game) {
        zlog_write(s.log, ZLOG_ERROR, "no game '%s' in this program", args.game.c_str());
        return Z_EXIT_ERROR;
    }
    if (zp_init("zohar") != Z_OK)
        return Z_EXIT_ERROR;

    char folder[1024];
    std::string settings_path;
    if (zp_path(ZP_PATH_CONFIG, folder, sizeof(folder)) == Z_OK)
        settings_path = std::string(folder) + "settings.toml";
    ui_strings_register();
    ZcfgRegistry *settings = zcfg_registry_create();
    DisplayOptions display_options;
    display_register_options(settings, &display_options);
    UiOptions ui_options;
    ui_register_options(settings, &ui_options);
    /* The game's controls name the bindings in the file. */
    zi_set_actions(game->input_actions, game->input_action_count);
    InputOptions input_options;
    input_register_options(settings, settings_path.c_str(), &input_options);
    if (game->register_options)
        game->register_options(settings);
    ZcfgOption *override_setting = overrides_register_option(settings);
    if (!settings_path.empty())
        zcfg_load(settings, settings_path.c_str());
    /* Settings from the command line hold for this run and do not reach the file. */
    std::vector<std::string> overrides = args.settings;
    if (!args.backend.empty())
        overrides.push_back("video.backend=" + args.backend);
    DisplayOverrides overridden;
    display_apply_overrides(settings, overrides, &overridden, s.log);
    /* The interface language now, so that every failure below has its text in it (ui_start
     * follows its changes later). */
    ui_apply_language(zcfg_get_string(ui_options.language), s.log);

    /* The game's data. */
    const uint64_t packs_start = zp_time_ns();
    const uint64_t resident_before_packs = resident_kib();
    ZfsSystem *files = zfs_create(2);
    zfs_set_reads_complete_at_poll(files, args.step);
    std::string pack = args.pack.empty() ? app_pack_path(game) : args.pack;
    int mounted = zfs_mount_pack(files, pack.c_str(), 0, nullptr);
    if (mounted != Z_OK) {
        zlog_write(s.log, ZLOG_ERROR, "the game data is missing or damaged: %s (%d)", pack.c_str(), mounted);
        report_start_failure(args, "session.start.no_data", true, s.log);
        return Z_EXIT_ERROR;
    }
    zlog_write(s.log, ZLOG_INFO, "game %s, data %s", game->id, pack.c_str());
    /* The render pack holds what the converter decoded for drawing. It sits beside the main pack. */
    std::string render_pack = pack.substr(0, pack.find_last_of("/\\") + 1) + "render.zpk";
    if (zfs_mount_pack(files, render_pack.c_str(), 0, nullptr) != Z_OK)
        zlog_write(s.log, ZLOG_WARN, "no render pack at %s: text and textures will be missing", render_pack.c_str());
    /* The project data pack beside the program holds the game text tables. It is
     * mounted below the game's packs, so that a file of the same path in a pack or folder above it
     * overrides the entries of a table it holds (x1_text.c). */
    char program_folder[1024];
    if (zp_path(ZP_PATH_EXECUTABLE, program_folder, sizeof(program_folder)) == Z_OK) {
        std::string project_pack = std::string(program_folder) + game->id + ".project.zpk";
        if (zfs_mount_pack(files, project_pack.c_str(), -1, nullptr) != Z_OK)
            zlog_write(s.log, ZLOG_WARN, "no project data pack at %s: the game text will be missing",
                       project_pack.c_str());
    }

    /* Mods and translations go above every pack (overrides.cpp). */
    overrides_mount(files, override_setting, args.overrides, s.log);
    if (args.stats_every > 0)
        zlog_write(s.log, ZLOG_INFO, "stats: the packs opened in %.1f ms, %.1f ms after the session started, resident "
                   "memory %.1f MiB before and %.1f MiB after",
                   static_cast<double>(zp_time_ns() - packs_start) / 1e6,
                   static_cast<double>(zp_time_ns() - s.session_start_ns) / 1e6,
                   static_cast<double>(resident_before_packs) / 1024.0, static_cast<double>(resident_kib()) / 1024.0);

    ZpWindowDesc desc = {};
    desc.title = "Project Zohar";
    display_window_desc(display_options, &desc);
    desc.hidden = args.hidden;
    s.window = zp_window_create(&desc);
    if (!s.window) {
        report_start_failure(args, "session.start.no_window", true, s.log);
        return Z_EXIT_ERROR;
    }
    int drawable_w = 0, drawable_h = 0;
    zp_window_get_drawable(s.window, &drawable_w, &drawable_h, nullptr);
    ZpNativeHandle native = {};
    bool has_surface = zp_window_native_handle(s.window, &native) == Z_OK;
    ZrContextDesc render_desc = {};
    render_desc.window = has_surface ? &native : nullptr;
    render_desc.window_width = drawable_w;
    render_desc.window_height = drawable_h;
    render_desc.backend = zcfg_get_int(display_options.backend);
    /* Frames are drawn and shown by the render thread (the hand-over rule is in zr.h). */
    render_desc.threaded = true;
    s.render = zr_context_create(&render_desc);
    if (!s.render && render_desc.backend != ZR_GPU_BACKEND_DEFAULT) {
        zlog_write(s.log, ZLOG_WARN, "backend '%s' is not available, using the default",
                   kDisplayBackends[render_desc.backend]);
        render_desc.backend = ZR_GPU_BACKEND_DEFAULT;
        s.render = zr_context_create(&render_desc);
    }
    if (!s.render) {
        report_start_failure(args, "session.start.no_device", true, s.log);
        return Z_EXIT_ERROR;
    }
    if (has_surface) {
        s.overlay = zdbg_overlay_create(s.window, zr_context_gpu(s.render));
        zdbg_register_panel(s.overlay, "Scene", zr_scene_inspector_panel, nullptr);
        zdbg_register_panel(s.overlay, "Performance", draw_performance, &s);
        if (!args.overlay_panels.empty())
            zdbg_overlay_open_panels(s.overlay, args.overlay_panels.c_str());
        zdbg_overlay_set_visible(s.overlay, args.overlay);
        zdbg_overlay_set_page(s.overlay, "settings.page.title", draw_settings_page, &s);
    }
    /* The interface language and the overlay's font, followed from now on. */
    ui_start(ui_options, s.overlay, s.log);
    zi_init();
    zi_set_blocked(args.no_input);
    /* The profiles and pad assignments, followed from now on. A replay replaces the devices
     * whatever they are. */
    InputRuntime *input = input_start(&input_options, s.log);
    s.input = input;
    if (!args.replay.empty()) {
        int result = zi_replay_start(args.replay.c_str());
        ZiReplayInfo recorded = {};
        if (result == Z_OK)
            zi_replay_info(&recorded);
        const char *why = result == Z_ERROR_NOT_FOUND     ? "the file cannot be opened"
                          : result == Z_ERROR_FORMAT      ? "it is not an input recording"
                          : result == Z_ERROR_UNSUPPORTED ? "it has a format version this program does not read"
                          : result == Z_ERROR_CORRUPT     ? "it is cut or damaged: its last frame record is not whole"
                          : result != Z_OK                ? "it cannot be read"
                          : std::strcmp(recorded.game_id, game->id) != 0 ? "it was made with another game"
                          : recorded.rate_millihertz != static_cast<uint32_t>(game->discs[0].field_rate_millihertz)
                              ? "it was made at another field rate"
                              : nullptr;
        if (why) {
            zlog_write(s.log, ZLOG_ERROR, "the input recording '%s' cannot be played: %s (game '%s' at %u mHz)",
                       args.replay.c_str(), why, recorded.game_id, recorded.rate_millihertz);
            return Z_EXIT_ERROR;
        }
        zlog_write(s.log, ZLOG_INFO, "playing the input recording '%s', %llu frames", args.replay.c_str(),
                   static_cast<unsigned long long>(recorded.frames));
    }
    zrt_clock_set_field_period_ns(1000000000000ull / static_cast<uint64_t>(game->discs[0].field_rate_millihertz));
    if (args.step) {
        /* Nothing in the run may depend on the wall clock: the frames step, the sound is mixed
         * as they go by, and the date moves with them (step_date). */
        zrt_clock_set_mode(ZRT_CLOCK_STEP);
        if (za_dev_set_stepped(true, args.audio_out.empty() ? nullptr : args.audio_out.c_str()) != Z_OK)
            zlog_write(s.log, ZLOG_WARN, "the sound file '%s' cannot be written", args.audio_out.c_str());
        ZpDateTime date = step_date(0);
        zp_wall_clock_fix(&date);
        zlog_write(s.log, ZLOG_INFO, "deterministic run: the frame clock steps");
    } else {
        if (!args.audio_out.empty())
            zlog_write(s.log, ZLOG_WARN, "--audio-out needs --step, no sound file is written");
        /* A hidden run is automated: its sound is mixed at the real rate and played nowhere. */
        if (args.hidden)
            za_dev_set_silent(true);
    }
    /* The display options, followed from now on. A deterministic run does not wait for the
     * display and keeps the clock and the sound of the step mode. */
    s.display =
        display_start(display_options, s.window, s.render, game->discs[0].field_rate_millihertz, args.step, s.log);
    if (!args.hidden && !args.step)
        s.pause_unfocused = display_options.pause_unfocused;
    /* From here on every change of a setting is written at once, so that a crash loses none. The
     * command line's settings are held for the run and do not reach the file (display.h). */
    s.autosave = settings_autosave_start(settings, settings_path);
    settings_view_init(&s.settings, settings, input, s.autosave, true);
    if (s.overlay && args.settings_page) {
        s.settings.open = args.settings_groups;
        zdbg_overlay_set_page_open(s.overlay, true);
    }

    ZGameRunArgs run = {};
    run.files = files;
    run.config = settings;
    run.render = s.render;
    run.overlay = s.overlay;
    run.debug_break = args.script_break.empty() ? nullptr : args.script_break.c_str();
    run.service = service;
    run.service_user = &s;
    run.frame_limit = args.frame_limit;
    /* The game's own arguments, after its id in the place of a program name. */
    std::vector<const char *> game_argv;
    game_argv.push_back(game->id);
    for (const std::string &arg : args.game_args)
        game_argv.push_back(arg.c_str());
    run.argc = static_cast<int>(game_argv.size());
    run.argv = game_argv.data();
    run.report_path = args.report.empty() ? nullptr : args.report.c_str();
    s.game = game;
    s.stats_period_ns = static_cast<uint64_t>(args.stats_every) * 1000000000ull;
    s.stats_log = args.stats_every > 0;
    int reason = game->run(&run);
    /* The game's threads are parked now. The render thread draws and shows the last frame
     * and then waits for the end of the process, holding nothing a frame still needs. */
    zr_context_finish(s.render);
    /* The comparison's totals over the whole run. */
    if (zr_scene_vertex_stage(s.render) == ZR_VERTEX_STAGE_COMPARE)
        stats_compare_line(&s);
    /* The run may end right after the frame that a capture asks for. */
    if (!s.capture_path.empty())
        take_captures(&s, zr_context_submitted(s.render));
    if (args.state_hash) {
        /* What two runs of one recording in the step mode must agree on: the frames drawn, the
         * last picture and the game's memory. */
        std::vector<uint8_t> rgba = read_game_picture(s.render).rgba;
        ZmemInfo memory = {};
        zmem_info(&memory);
        uint64_t memory_hash = hash_game_memory(memory.committed_bytes);
        std::printf("state-hash frames=%llu logic-frames=%llu picture=%016llx memory=%016llx memory-bytes=%llu\n",
                    static_cast<unsigned long long>(zr_context_frames(s.render)),
                    static_cast<unsigned long long>(zrt_clock_frame_count()),
                    static_cast<unsigned long long>(XXH3_64bits(rgba.data(), rgba.size())),
                    static_cast<unsigned long long>(memory_hash),
                    static_cast<unsigned long long>(memory.committed_bytes));
        std::fflush(stdout);
    }

    /* The game's threads stay parked, so nothing they could touch is torn down except what
     * must reach the disk. The process ends right after. */
    int status = reason;
    if (args.frame_limit > 0) {
        uint64_t errors = zr_gpu_error_count(zr_context_gpu(s.render));
        uint64_t frames = zr_context_frames(s.render);
        zlog_write(s.log, ZLOG_INFO, "limited run: %llu frames, %llu graphics errors",
                   static_cast<unsigned long long>(frames), static_cast<unsigned long long>(errors));
        if (errors != 0 || frames < static_cast<uint64_t>(args.frame_limit))
            status = Z_EXIT_ERROR;
    }
    display_stop(s.display);
    input_stop(input);
    display_restore_overrides(&overridden);
    if (!settings_path.empty())
        zcfg_save(settings, settings_path.c_str());
    return status;
}
