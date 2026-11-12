/* The program's own detectors and the Detectors panel (zohar/zdbg_detectors.h). */
#include "zohar/zdbg_detectors.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_problems.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zr_scene.h"
#include "zohar/zrt_watchdog.h"
#include "zohar/zstr.h"

#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#if defined(__linux__)
#include <unistd.h>
#endif

namespace {

const ZstrEntry kStrings[] = {
    /* The panel. */
    {"detectors.title", "Detectors"},
    {"detectors.help", "Automatic checks that watch the program while it runs. When one finds something wrong it "
                       "adds a problem to the Problems list. Untick a check to switch it off for this session."},
    {"detectors.on", "On"},
    {"detectors.watches", "What it watches"},
    {"detectors.found", "Found"},
    {"detectors.never", "nothing so far"},
    {"detectors.once", "once"},
    {"detectors.times", "{1} times"},
    {"detectors.not_in_run", "not in this run"},
    {"detectors.not_in_run.help", "It measures real time, and this run is a deterministic one (frame by frame or a "
                                  "replay), whose times mean nothing."},
    {"detectors.off", "switched off"},
    /* What each detector watches. */
    {"detector.frame.slow", "Frames that take longer than their time"},
    {"detector.frame.uneven", "Frames shown at uneven times"},
    {"detector.gpu.slow_upload", "Sending to the graphics card"},
    {"detector.gpu.error", "Errors of the graphics card"},
    {"detector.render.no_room", "Models the graphics card had no room for"},
    {"detector.render.compare_differs", "The comparison of the two vertex stages"},
    {"detector.audio.output_dry", "Sound output running dry"},
    {"detector.memory.growth", "Memory that keeps growing"},
    {"detector.save.settings", "Saving the settings"},
    {"detector.hang", "A game that stops responding"},
    /* The problems they report. */
    {"problem.frame.slow", "The game ran slower than its normal speed"},
    {"problem.frame.slow.advice", "Close other programs that keep the processor busy. If it happens at the same "
                                  "place every time, save a problem report there."},
    {"problem.frame.uneven", "The pictures came at uneven times"},
    {"problem.frame.uneven.advice", "Other programs may be keeping the processor busy: close them. If it goes on, "
                                    "save a problem report."},
    {"problem.gpu.slow_upload", "Sending pictures to the graphics card has become very slow"},
    {"problem.gpu.slow_upload.advice", "Close other programs that use the graphics card and restart the game."},
    {"problem.render.no_room", "Some models were prepared by the processor because the graphics card had no room"},
    {"problem.render.no_room.advice", "The pictures stay right, but the game may run slower here. Save a problem "
                                      "report if it happens often."},
    {"problem.render.compare_differs", "The vertex stage of the graphics card gave other results than the "
                                       "processor's"},
    {"problem.render.compare_differs.advice", "This check runs only with the comparison stage, for developers. Save "
                                              "a problem report."},
    {"problem.audio.output_dry", "The sound stopped for a moment"},
    {"problem.audio.output_dry.advice", "The program could not prepare the sound in time. Close other programs that "
                                        "keep the processor busy. If it goes on, save a problem report."},
    {"problem.memory.growth", "The program keeps taking more memory"},
    {"problem.memory.growth.advice", "Save a problem report, then save your game and restart it before the computer "
                                     "runs short of memory."},
    {"problem.save.settings", "The settings could not be saved"},
    {"problem.save.settings.advice", "Check that the settings folder can be written and has free space. Changes made "
                                     "now are lost when the game ends."},
    {"problem.hang", "The game stopped responding for a while"},
    {"problem.hang.advice", "If it does not go on, close the window: the log file says what the game was doing. "
                            "Save a problem report."},
};

const ZdbgProblem kFrameSlow = {"frame.slow", ZDBG_WARNING, "problem.frame.slow", "problem.frame.slow.advice", 0};
const ZdbgProblem kFrameUneven = {"frame.uneven", ZDBG_WARNING, "problem.frame.uneven", "problem.frame.uneven.advice",
                                  0};
const ZdbgProblem kSlowUpload = {"gpu.slow_upload", ZDBG_ERROR, "problem.gpu.slow_upload",
                                 "problem.gpu.slow_upload.advice", 0};
const ZdbgProblem kNoRoom = {"render.no_room", ZDBG_WARNING, "problem.render.no_room", "problem.render.no_room.advice",
                             0};
const ZdbgProblem kCompareDiffers = {"render.compare_differs", ZDBG_ERROR, "problem.render.compare_differs",
                                     "problem.render.compare_differs.advice", 0};
const ZdbgProblem kSoundDry = {"audio.output_dry", ZDBG_WARNING, "problem.audio.output_dry",
                               "problem.audio.output_dry.advice", 0};
const ZdbgProblem kMemoryGrowth = {"memory.growth", ZDBG_WARNING, "problem.memory.growth",
                                   "problem.memory.growth.advice", 0};
const ZdbgProblem kSettingsSave = {"save.settings", ZDBG_ERROR, "problem.save.settings", "problem.save.settings.advice",
                                   ZDBG_PROBLEM_NOTICE};

const uint64_t kSecond = 1000000000ull;
const uint64_t kMiB = 1024ull * 1024ull;

/* ---- The real sources ---- */

bool real_sound_paced() {
    return zrt_clock_mode() == ZRT_CLOCK_AUDIO;
}

uint64_t real_resident_bytes() {
#if defined(__linux__)
    FILE *f = std::fopen("/proc/self/statm", "r");
    if (!f)
        return 0;
    unsigned long long size = 0, resident = 0;
    int read = std::fscanf(f, "%llu %llu", &size, &resident);
    std::fclose(f);
    if (read != 2)
        return 0;
    return static_cast<uint64_t>(resident) * static_cast<uint64_t>(sysconf(_SC_PAGESIZE));
#else
    return 0;
#endif
}

uint32_t real_kept_no_room() {
    ZrSceneStats scene = {};
    zr_scene_last_stats(&scene);
    return scene.items_by_stage[ZR_ITEM_STAGE_ROOM];
}

uint64_t real_compare_differ() {
    static ZrVertexStageCompare compare;
    zr_scene_vertex_stage_compare(&compare);
    uint64_t differ = 0;
    if (compare.frames) {
        for (int family = 0; family < ZR_FAMILY_COUNT; family++)
            for (int variant = 0; variant < ZR_VSTAGE_VARIANTS; variant++)
                differ += compare.integer[family][variant].differ + compare.integer[family][variant].triangles_differ;
    }
    return differ;
}

/* ---- Shared state ---- */

/* The silences of the timing checks: after a change of the game's state (a load), a restart of
 * the frame clock (a pause, a long load), while a movie sets the pace, while nobody watches. */
struct Quiet {
    bool started = false;
    uint64_t until_ns = 0;
    std::string state;
    uint64_t restarts = 0;
};

struct Detectors {
    ZdbgDetectorInputs in = {};
    Quiet quiet;
    char state_now[128] = "";
    uint64_t state_read_frame = UINT64_MAX;
    uint64_t judged_ns = UINT64_MAX; /* the turn may_judge last looked at */
    bool judge = false;
    bool deterministic = false; /* of the last turn a check saw */
    /* frame.slow and frame.uneven */
    bool clock_known = false, late_clock_known = false;
    ZrtClockCounters clock = {}, late_clock = {};
    std::deque<uint64_t> slow_times, late_times;
    uint32_t worst_work_us = 0;
    /* After a report the same check waits one window before the next, so that a run that stays
     * slow gives one report every ten seconds, not one every few frames. */
    uint64_t slow_next_ns = 0, late_next_ns = 0, dry_next_ns = 0;
    /* gpu.slow_upload */
    bool uploads_known = false;
    ZrGpuUploadTiming uploads = {};
    uint64_t upload_second_ns = 0;
    int slow_upload_seconds = 0;
    bool slow_upload_reported = false;
    double slowest_mib_s = 0;
    /* render.no_room and render.compare_differs */
    uint64_t no_room_frames = 0, no_room_items = 0;
    uint64_t no_room_reported_frame = 0;
    bool no_room_reported = false;
    uint64_t compare_known = 0;
    uint64_t compare_reported_frame = 0;
    bool compare_reported = false;
    /* audio.output_dry */
    bool sound_known = false;
    ZaDevOutputCounters sound = {};
    std::deque<uint64_t> dry_times;
    uint64_t dry_us = 0;
    /* memory.growth */
    uint64_t memory_next_ns = 0, memory_window_end_ns = 0;
    uint64_t memory_window_low = 0;
    std::vector<uint64_t> memory_lows;
    uint64_t memory_reported_at = 0; /* the lowest reading when it last reported */
    /* save.settings */
    int settings_writes = 0;
    bool settings_failing = false;
};

Detectors &det() {
    static Detectors d;
    return d;
}

/* The state text, read a few times a second for the silences and the details. */
void read_state(Detectors &d, const ZdbgDetectorContext *c) {
    if (!d.in.state_text || c->frame == d.state_read_frame)
        return;
    if (c->frame % 10 == 0 || d.state_read_frame == UINT64_MAX) {
        d.state_read_frame = c->frame;
        d.in.state_text(d.in.user, d.state_now, sizeof(d.state_now));
    }
}

/* Updates the silences and says whether a timing check may judge this turn. The checks of one
 * turn share the answer. */
bool may_judge(Detectors &d, const ZdbgDetectorContext *c) {
    if (c->now_ns == d.judged_ns)
        return d.judge;
    d.judged_ns = c->now_ns;
    d.deterministic = c->deterministic;
    read_state(d, c);
    Quiet &q = d.quiet;
    ZrtClockCounters clock = {};
    d.in.clock(&clock);
    if (!q.started) {
        q.started = true;
        q.until_ns = c->now_ns + ZDBG_QUIET_AT_START_S * kSecond;
        q.restarts = clock.restarts;
        q.state = d.state_now;
    }
    const bool restart = clock.restarts != q.restarts || q.state != d.state_now;
    q.restarts = clock.restarts;
    q.state = d.state_now;
    /* A game speed chosen for testing changes what a frame may take. */
    const bool speed_changed = clock.speed_percent != ZRT_SPEED_NORMAL || clock.paused;
    if (restart || speed_changed || c->unfocused || c->settings_page_open || d.in.sound_paced()) {
        uint64_t until = c->now_ns + ZDBG_QUIET_AFTER_LOAD_S * kSecond;
        if (until > q.until_ns)
            q.until_ns = until;
    }
    d.judge = c->now_ns >= q.until_ns;
    return d.judge;
}

/* Keeps the times of the last events of a window and drops those older than it. */
void keep_window(std::deque<uint64_t> &times, uint64_t now_ns, uint64_t count) {
    for (uint64_t i = 0; i < count && i < 64; i++)
        times.push_back(now_ns);
    while (!times.empty() && now_ns - times.front() > ZDBG_FRAME_WINDOW_S * kSecond)
        times.pop_front();
    while (times.size() > 64)
        times.pop_front();
}

/* ---- The checks ---- */

void check_frames(void *, const ZdbgDetectorContext *c) {
    Detectors &d = det();
    const bool judge = may_judge(d, c);
    ZrtClockCounters clock = {};
    d.in.clock(&clock);
    if (!d.clock_known || !judge) {
        d.clock_known = true;
        d.clock = clock;
        d.slow_times.clear();
        d.worst_work_us = 0;
        return;
    }
    const uint64_t slow = clock.slow_frames - d.clock.slow_frames;
    const bool new_frame = clock.frames != d.clock.frames;
    d.clock = clock;
    if (new_frame && clock.last_work_us > d.worst_work_us)
        d.worst_work_us = clock.last_work_us;
    keep_window(d.slow_times, c->now_ns, slow);
    if (d.slow_times.size() > ZDBG_FRAME_SLOW_COUNT && c->now_ns >= d.slow_next_ns) {
        d.slow_next_ns = c->now_ns + ZDBG_FRAME_WINDOW_S * kSecond;
        zdbg_detector_fired("frame.slow");
        zdbg_problem(&kFrameSlow,
                     "%zu frames took longer than their %.1f ms in %d s (the slowest %.1f ms), game state '%s'",
                     d.slow_times.size(), clock.last_budget_us / 1000.0, static_cast<int>(ZDBG_FRAME_WINDOW_S),
                     d.worst_work_us / 1000.0, d.state_now);
        d.slow_times.clear();
        d.worst_work_us = 0;
    }
}

void check_pacing(void *, const ZdbgDetectorContext *c) {
    Detectors &d = det();
    const bool judge = may_judge(d, c);
    ZrtClockCounters clock = {};
    d.in.clock(&clock);
    if (!d.late_clock_known || !judge) {
        d.late_clock_known = true;
        d.late_clock = clock;
        d.late_times.clear();
        return;
    }
    const uint64_t slow = clock.slow_frames - d.late_clock.slow_frames;
    const uint64_t late = clock.late_frames - d.late_clock.late_frames;
    d.late_clock = clock;
    /* A late frame whose work fitted its time: the wait came back late, or the frame before had
     * overslept. Frames that were slow themselves are frame.slow's. */
    keep_window(d.late_times, c->now_ns, late > slow ? late - slow : 0);
    if (d.late_times.size() > ZDBG_FRAME_LATE_COUNT && c->now_ns >= d.late_next_ns) {
        d.late_next_ns = c->now_ns + ZDBG_FRAME_WINDOW_S * kSecond;
        zdbg_detector_fired("frame.uneven");
        zdbg_problem(&kFrameUneven,
                     "%zu frames began late in %d s although their work took less than %.1f ms, game state '%s'",
                     d.late_times.size(), static_cast<int>(ZDBG_FRAME_WINDOW_S), clock.last_budget_us / 1000.0,
                     d.state_now);
        d.late_times.clear();
    }
}

/* gpu.error reports from the graphics library's error callback (zr_gpu.cpp), which reads this
 * detector's switch, and the hang reports come from the watchdog's thread, which reads its
 * switch too: their entries have nothing to do at the turn. */
void check_nothing(void *, const ZdbgDetectorContext *c) {
    det().deterministic = c->deterministic;
}

void check_uploads(void *, const ZdbgDetectorContext *c) {
    Detectors &d = det();
    d.deterministic = c->deterministic;
    ZrGpuUploadTiming now = {};
    d.in.uploads(&now);
    if (!d.uploads_known) {
        d.uploads_known = true;
        d.uploads = now;
        d.upload_second_ns = c->now_ns;
        return;
    }
    if (c->now_ns - d.upload_second_ns < kSecond)
        return;
    const uint64_t bytes = now.bytes - d.uploads.bytes;
    const uint64_t ns = now.ns - d.uploads.ns;
    d.uploads = now;
    d.upload_second_ns = c->now_ns;
    if (bytes < static_cast<uint64_t>(ZDBG_UPLOAD_MIN_BYTES) || ns == 0)
        return; /* too little was sent to tell */
    const double mib_s = static_cast<double>(bytes) / static_cast<double>(kMiB) / (static_cast<double>(ns) / 1e9);
    if (mib_s >= static_cast<double>(static_cast<int>(ZR_GPU_SLOW_UPLOAD_MIB_S))) {
        d.slow_upload_seconds = 0;
        d.slow_upload_reported = false;
        return;
    }
    if (d.slow_upload_seconds == 0 || mib_s < d.slowest_mib_s)
        d.slowest_mib_s = mib_s;
    if (++d.slow_upload_seconds >= ZDBG_UPLOAD_SLOW_SECONDS && !d.slow_upload_reported) {
        d.slow_upload_reported = true;
        zdbg_detector_fired("gpu.slow_upload");
        zdbg_problem(&kSlowUpload,
                     "uploads ran at %.0f MiB/s (the slowest second) for %d seconds in a row, below %d MiB/s: the "
                     "graphics library's upload memory is in the slow mappable window of video memory",
                     d.slowest_mib_s, d.slow_upload_seconds, static_cast<int>(ZR_GPU_SLOW_UPLOAD_MIB_S));
    }
}

void check_no_room(void *, const ZdbgDetectorContext *c) {
    Detectors &d = det();
    d.deterministic = c->deterministic;
    const uint32_t kept = d.in.kept_no_room();
    if (!kept)
        return;
    read_state(d, c);
    d.no_room_frames++;
    d.no_room_items += kept;
    if (d.no_room_reported && c->frame < d.no_room_reported_frame + ZDBG_RENDER_REPORT_FRAMES)
        return;
    zdbg_detector_fired("render.no_room");
    zdbg_problem(&kNoRoom,
                 "%llu frames with items kept on the processor for want of room on the card (%llu items, %u in the "
                 "last frame), game state '%s'",
                 static_cast<unsigned long long>(d.no_room_frames), static_cast<unsigned long long>(d.no_room_items),
                 kept, d.state_now);
    d.no_room_reported = true;
    d.no_room_reported_frame = c->frame;
    d.no_room_frames = d.no_room_items = 0;
}

void check_compare(void *, const ZdbgDetectorContext *c) {
    Detectors &d = det();
    const uint64_t differ = d.in.compare_differ();
    if (differ > d.compare_known &&
        (!d.compare_reported || c->frame >= d.compare_reported_frame + ZDBG_RENDER_REPORT_FRAMES)) {
        read_state(d, c);
        zdbg_detector_fired("render.compare_differs");
        zdbg_problem(&kCompareDiffers,
                     "%llu vertices or triangle decisions of the integer passes differ from the processor's so far, "
                     "game state '%s'",
                     static_cast<unsigned long long>(differ), d.state_now);
        d.compare_reported = true;
        d.compare_reported_frame = c->frame;
    }
    d.compare_known = differ;
}

void check_sound(void *, const ZdbgDetectorContext *c) {
    Detectors &d = det();
    /* The silences of the frames apply: a pause, a load, a movie and a person away. */
    const bool judge = may_judge(d, c);
    ZaDevOutputCounters now = {};
    d.in.sound(&now);
    if (!d.sound_known || !judge) {
        d.sound_known = true;
        d.sound = now;
        d.dry_times.clear();
        d.dry_us = 0;
        return;
    }
    const uint64_t late = now.late_requests - d.sound.late_requests;
    d.dry_us += now.late_us - d.sound.late_us;
    d.sound = now;
    keep_window(d.dry_times, c->now_ns, late);
    if (d.dry_times.size() > ZDBG_SOUND_LATE_COUNT && c->now_ns >= d.dry_next_ns) {
        d.dry_next_ns = c->now_ns + ZDBG_FRAME_WINDOW_S * kSecond;
        zdbg_detector_fired("audio.output_dry");
        zdbg_problem(&kSoundDry, "the mix of the sound came late %zu times in %d s (%.1f ms of gap), game state '%s'",
                     d.dry_times.size(), static_cast<int>(ZDBG_FRAME_WINDOW_S), d.dry_us / 1000.0, d.state_now);
        d.dry_times.clear();
        d.dry_us = 0;
    }
}

void check_memory(void *, const ZdbgDetectorContext *c) {
    Detectors &d = det();
    if (c->now_ns < d.memory_next_ns)
        return;
    d.memory_next_ns = c->now_ns + ZDBG_MEMORY_SAMPLE_S * kSecond;
    const uint64_t bytes = d.in.resident_bytes();
    if (!bytes)
        return;
    if (!d.memory_window_end_ns) {
        d.memory_window_end_ns = c->now_ns + ZDBG_MEMORY_WINDOW_S * kSecond;
        d.memory_window_low = bytes;
        return;
    }
    if (bytes < d.memory_window_low)
        d.memory_window_low = bytes;
    if (c->now_ns < d.memory_window_end_ns)
        return;
    /* A window ends: its lowest reading is what the program kept, whatever came and went. */
    d.memory_lows.push_back(d.memory_window_low);
    d.memory_window_end_ns = c->now_ns + ZDBG_MEMORY_WINDOW_S * kSecond;
    d.memory_window_low = bytes;
    if (d.memory_lows.size() > ZDBG_MEMORY_WINDOWS)
        d.memory_lows.erase(d.memory_lows.begin());
    if (d.memory_lows.size() < ZDBG_MEMORY_WINDOWS)
        return;
    for (size_t i = 1; i < d.memory_lows.size(); i++)
        if (d.memory_lows[i] <= d.memory_lows[i - 1])
            return; /* it came down once: not a steady growth */
    const uint64_t first = d.memory_lows.front(), last = d.memory_lows.back();
    const uint64_t floor = d.memory_reported_at > first ? d.memory_reported_at : first;
    if (last < floor + ZDBG_MEMORY_GROWTH_MIB * kMiB)
        return;
    d.memory_reported_at = last;
    read_state(d, c);
    zdbg_detector_fired("memory.growth");
    zdbg_problem(&kMemoryGrowth,
                 "the lowest resident memory of each of the last %d minutes grew every minute, from %.0f MiB to "
                 "%.0f MiB, game state '%s'",
                 static_cast<int>(ZDBG_MEMORY_WINDOWS), static_cast<double>(first) / kMiB,
                 static_cast<double>(last) / kMiB, d.state_now);
}

void check_settings(void *, const ZdbgDetectorContext *c) {
    Detectors &d = det();
    d.deterministic = c->deterministic;
    if (!d.in.settings_write)
        return;
    int writes = 0;
    int result = d.in.settings_write(d.in.user, &writes);
    if (writes == d.settings_writes)
        return;
    d.settings_writes = writes;
    if (result == Z_OK || result == Z_ERROR_NOT_FOUND) {
        d.settings_failing = false;
        return;
    }
    if (d.settings_failing)
        return; /* the same failure again */
    d.settings_failing = true;
    zdbg_detector_fired("save.settings");
    zdbg_problem(&kSettingsSave, "the settings file could not be written (error %d)", result);
}

/* ---- The watchdog ---- */

const ZdbgProblem kHang = {"hang", ZDBG_ERROR, "problem.hang", "problem.hang.advice", 0};

bool hang_may_report(void *) {
    return zdbg_detector_enabled("hang");
}

void on_hang(void *, const ZrtWatchdogInfo *info) {
    zdbg_detector_fired("hang");
    zdbg_problem(&kHang, "the main turn did not come for %.0f s; %s held the game; the game's last state '%s'",
                 info->seconds, info->thread, info->state);
}

/* While a game thread does not hand over, the window's close button is still seen here. */
void look_for_quit(void *) {
    if (zp_quit_waiting())
        zrt_watchdog_request_end("the window's close button");
}

/* ---- Actions ---- */

int run_detector_switch(void *, const int *values, const char *const *texts, char *result, size_t size) {
    if (zdbg_detector_set_enabled(texts[0], values[1] != 0) != Z_OK) {
        std::snprintf(result, size, "There is no detector '%s'.", texts[0]);
        return Z_ERROR_NOT_FOUND;
    }
    std::snprintf(result, size, "The detector '%s' is %s.", texts[0], values[1] ? "on" : "off");
    return Z_OK;
}

/* Holds the main turn as a game stuck in an endless loop would, to show the watchdog at work. */
int run_test_hang(void *, const int *values, const char *const *, char *result, size_t size) {
    const uint64_t until = zp_time_ns() + static_cast<uint64_t>(values[0]) * kSecond;
    volatile uint64_t spins = 0;
    while (zp_time_ns() < until)
        spins = spins + 1;
    std::snprintf(result, size, "The main turn was held for %d s.", values[0]);
    return Z_OK;
}

/* ---- The panel ---- */

void draw_panel(void *) {
    const int count = zdbg_detector_count();
    if (!zdbg_begin_table("detectors", 3, 0))
        return;
    zdbg_table_column(zstr_get("detectors.on"));
    zdbg_table_column(zstr_get("detectors.watches"));
    zdbg_table_column(zstr_get("detectors.found"));
    zdbg_table_headers();
    const bool deterministic = det().deterministic;
    for (int i = 0; i < count; i++) {
        ZdbgDetectorInfo info;
        if (!zdbg_detector_info(i, &info))
            continue;
        zdbg_push_id(i);
        zdbg_table_next_row();
        zdbg_table_next_column();
        bool on = info.enabled;
        if (zdbg_checkbox("##on", &on))
            zdbg_detector_set_enabled(info.id, on);
        zdbg_tooltip(info.id);
        zdbg_table_next_column();
        const char *label = info.audience == ZDBG_FOR_TESTER ? zstr_get(info.label_key) : info.label_key;
        zdbg_text("%s", label);
        zdbg_tooltip(info.id);
        zdbg_table_next_column();
        char found[64];
        if (!info.enabled) {
            zdbg_badge(zstr_get("detectors.off"), ZDBG_STATE_INACTIVE);
        } else if ((info.flags & ZDBG_DETECTOR_REAL_TIME_ONLY) && deterministic) {
            zdbg_badge(zstr_get("detectors.not_in_run"), ZDBG_STATE_INACTIVE);
            zdbg_tooltip(zstr_get("detectors.not_in_run.help"));
        } else if (info.fired == 0) {
            zdbg_badge(zstr_get("detectors.never"), ZDBG_STATE_GOOD);
        } else if (info.fired == 1) {
            zdbg_badge(zstr_get("detectors.once"), ZDBG_STATE_WARNING);
        } else {
            const char *args[1];
            std::string n = std::to_string(static_cast<unsigned long long>(info.fired));
            args[0] = n.c_str();
            zstr_format(found, sizeof(found), "detectors.times", args, 1);
            zdbg_badge(found, ZDBG_STATE_WARNING);
        }
        zdbg_pop_id();
    }
    zdbg_end_table();
}

/* ---- Resets: a detector switched on again starts from what it sees then ---- */

void reset_frames(void *) {
    det().clock_known = false;
}
void reset_pacing(void *) {
    det().late_clock_known = false;
}
void reset_uploads(void *) {
    Detectors &d = det();
    d.uploads_known = false;
    d.slow_upload_seconds = 0;
    d.slow_upload_reported = false;
}
void reset_sound(void *) {
    det().sound_known = false;
}
void reset_memory(void *) {
    Detectors &d = det();
    d.memory_next_ns = d.memory_window_end_ns = 0;
    d.memory_lows.clear();
}
void reset_render(void *) {
    Detectors &d = det();
    d.no_room_frames = d.no_room_items = 0;
    d.no_room_reported = false;
}
void reset_compare(void *) {
    Detectors &d = det();
    d.compare_known = d.in.compare_differ ? d.in.compare_differ() : 0;
}
void reset_settings(void *) {
    Detectors &d = det();
    int writes = 0;
    if (d.in.settings_write)
        d.in.settings_write(d.in.user, &writes);
    d.settings_writes = writes;
    d.settings_failing = false;
}

void add(const char *id, unsigned flags, int period, void (*check)(void *, const ZdbgDetectorContext *),
         void (*reset)(void *) = nullptr) {
    std::string label = std::string("detector.") + id;
    ZdbgDetectorDesc desc = {};
    desc.id = id;
    desc.label_key = label.c_str();
    desc.audience = ZDBG_FOR_TESTER;
    desc.flags = flags;
    desc.period_turns = period;
    desc.check = check;
    desc.reset = reset;
    zdbg_add_detector(&desc);
}

} // namespace

void zdbg_base_detectors_register(const ZdbgDetectorInputs *inputs) {
    zstr_add_table(kStrings, static_cast<int>(sizeof(kStrings) / sizeof(kStrings[0])));
    Detectors &d = det();
    d = Detectors();
    if (inputs)
        d.in = *inputs;
    if (!d.in.clock)
        d.in.clock = zrt_clock_counters;
    if (!d.in.sound_paced)
        d.in.sound_paced = real_sound_paced;
    if (!d.in.uploads)
        d.in.uploads = zr_gpu_upload_timing;
    if (!d.in.sound)
        d.in.sound = za_dev_output_counters;
    if (!d.in.resident_bytes)
        d.in.resident_bytes = real_resident_bytes;
    if (!d.in.kept_no_room)
        d.in.kept_no_room = real_kept_no_room;
    if (!d.in.compare_differ)
        d.in.compare_differ = real_compare_differ;

    add("frame.slow", ZDBG_DETECTOR_REAL_TIME_ONLY, 1, check_frames, reset_frames);
    add("frame.uneven", ZDBG_DETECTOR_REAL_TIME_ONLY, 1, check_pacing, reset_pacing);
    add("audio.output_dry", ZDBG_DETECTOR_REAL_TIME_ONLY, 1, check_sound, reset_sound);
    add("memory.growth", ZDBG_DETECTOR_REAL_TIME_ONLY, 1, check_memory, reset_memory);
    add("hang", ZDBG_DETECTOR_REAL_TIME_ONLY, 30, check_nothing);
    add("gpu.slow_upload", 0, 1, check_uploads, reset_uploads);
    add("gpu.error", 0, 30, check_nothing);
    add("render.no_room", 0, 1, check_no_room, reset_render);
    add("render.compare_differs", 0, 30, check_compare, reset_compare);
    add("save.settings", 0, 30, check_settings, reset_settings);

    ZdbgPanelDesc panel = {};
    panel.id = "base.detectors";
    panel.title_key = "detectors.title";
    panel.group = ZDBG_GROUP_PROBLEMS;
    panel.audience = ZDBG_FOR_TESTER;
    panel.help_key = "detectors.help";
    panel.draw = draw_panel;
    zdbg_add_panel(&panel);

    static const ZdbgParam kSwitchParams[] = {{"name", ZDBG_PARAM_TEXT, 0, 0, 0, nullptr},
                                              {"on", ZDBG_PARAM_BOOL, 0, 0, 1, nullptr}};
    ZdbgActionDesc action = {};
    action.id = "base.detector";
    action.label_key = "Switch a detector on or off";
    action.help_key = "base.detector name=frame.slow on=0 switches the detector off for this session; the "
                      "Detectors panel lists the names.";
    action.audience = ZDBG_FOR_DEVELOPER;
    action.params = kSwitchParams;
    action.param_count = 2;
    action.run = run_detector_switch;
    zdbg_add_action(&action);

    static const ZdbgParam kHangParams[] = {{"seconds", ZDBG_PARAM_INT, 1, 600, 15, nullptr}};
    action = ZdbgActionDesc{};
    action.id = "base.test_hang";
    action.label_key = "Hold the main turn (a test of the watchdog)";
    action.help_key = "base.test_hang seconds=15 keeps the main turn busy in a loop, as a game stuck in its own code "
                      "would, so that the watchdog's report and the end on a terminate signal can be seen.";
    action.audience = ZDBG_FOR_DEVELOPER;
    action.params = kHangParams;
    action.param_count = 1;
    action.run = run_test_hang;
    action.flags = ZDBG_CHANGES_GAME;
    zdbg_add_action(&action);
}

void zdbg_base_watchdog_start(bool report_hangs, bool watch_window) {
    ZrtWatchdogConfig config = {};
    config.report_hangs = report_hangs;
    config.catch_signals = true;
    config.on_hang = on_hang;
    config.may_report = hang_may_report;
    zrt_watchdog_start(&config);
    zrt_coop_set_idle(watch_window ? kSecond : 0, watch_window ? look_for_quit : nullptr, nullptr);
}

void zdbg_detectors_register_strings(void) {
    zstr_add_table(kStrings, static_cast<int>(sizeof(kStrings) / sizeof(kStrings[0])));
}
