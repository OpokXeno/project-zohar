/* The program's detectors in a session (detector_wiring.h). */
#include "detector_wiring.h"

#include "zohar/zdbg_detectors.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"
#include "zohar/zrt_watchdog.h"

#include <cstdio>
#include <cstring>

namespace {

struct Wiring {
    const ZGameModule *game = nullptr;
    SettingsAutosave *autosave = nullptr;
    uint64_t turns = 0;
    char state[128] = "";
    uint64_t state_since = 0; /* the logic frame at which it was first read */
    bool started = false;
};

Wiring g_wiring;

/* The game's state in a short line: its state text when it has one, else the part of its
 * statistics line that names the state. */
void read_game_state(Wiring &w) {
    char text[256] = "";
    if (w.game && w.game->state_text) {
        w.game->state_text(text, sizeof(text), 0);
    } else if (w.game && w.game->stats_text) {
        w.game->stats_text(text, sizeof(text));
        char *bar = std::strchr(text, '|');
        if (bar) {
            *bar = 0;
            while (bar > text && bar[-1] == ' ')
                *--bar = 0;
        }
    }
    text[sizeof(w.state) - 1] = 0;
    if (!std::strcmp(w.state, text))
        return;
    std::snprintf(w.state, sizeof(w.state), "%s", text);
    w.state_since = zrt_clock_frame_count();
}

void state_for_detectors(void *user, char *out, size_t size) {
    std::snprintf(out, size, "%s", static_cast<Wiring *>(user)->state);
}

int settings_for_detectors(void *user, int *writes) {
    Wiring *w = static_cast<Wiring *>(user);
    *writes = 0;
    if (!w->autosave)
        return Z_ERROR_NOT_FOUND;
    *writes = settings_autosave_writes(w->autosave);
    return settings_autosave_result(w->autosave);
}

} // namespace

void detectors_start(const DetectorStart &start) {
    Wiring &w = g_wiring;
    w.game = start.game;
    w.turns = 0;
    w.state[0] = 0;
    w.state_since = 0;
    ZdbgDetectorInputs inputs = {};
    inputs.state_text = state_for_detectors;
    inputs.settings_write = settings_for_detectors;
    inputs.user = &w;
    zdbg_base_detectors_register(&inputs);
    zdbg_base_watchdog_start(!start.deterministic, start.has_window);
    w.started = true;
}

void detectors_set_settings(SettingsAutosave *autosave) {
    g_wiring.autosave = autosave;
}

void detectors_turn() {
    Wiring &w = g_wiring;
    if (!w.started)
        return;
    zrt_watchdog_beat();
    /* The state is read where the game's threads are parked, twice a second at 30 turns. */
    if (w.turns++ % 15 == 0) {
        read_game_state(w);
        zrt_watchdog_set_state(w.state);
    }
}

uint64_t detectors_state_frames() {
    return zrt_clock_frame_count() - g_wiring.state_since;
}

void detectors_held_turn() {
    if (g_wiring.started)
        zrt_watchdog_beat();
}

void detectors_pause(bool paused, const char *why) {
    if (!g_wiring.started)
        return;
    if (paused)
        zrt_watchdog_busy_begin(why);
    else
        zrt_watchdog_busy_end();
}

void detectors_end() {
    if (!g_wiring.started)
        return;
    g_wiring.started = false;
    ZrtWatchdogStats stats = {};
    zrt_watchdog_stats(&stats);
    zlog_write(zlog_channel("watchdog"), ZLOG_INFO,
               "the session ends: the longest wait between two main turns was %.2f s, %llu hang reports",
               stats.longest_gap_s, static_cast<unsigned long long>(stats.hangs));
    zrt_coop_set_idle(0, nullptr, nullptr);
    zrt_watchdog_stop();
}
