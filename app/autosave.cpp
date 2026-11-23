/* The automatic save, see autosave.h. */
#include "autosave.h"

#include "ui_strings.h"

#include "zohar/zdbg_content.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zrt.h"

#include <cstdio>
#include <cstring>

namespace {

const char *const kAutosaveMinutes[] = {"5", "10", "15", "30"};
const int kAutosaveMinuteValues[] = {5, 10, 15, 30};
const int kAutosaveMinutesDefault = 1; /* 10 minutes */

/* The session's automatic save, for the debug action. */
AutosaveRuntime *g_runtime = nullptr;

} // namespace

struct AutosaveRuntime {
    const ZGameModule *game = nullptr;
    AutosaveOptions options;
    bool deterministic = false;
    void (*notify)(void *user, const char *text) = nullptr;
    void *notify_user = nullptr;
    int log = 0;
    AutosaveTimer timer;
    uint64_t frames = 0;              /* the logic frames counted up to the last turn */
    const char *reason = nullptr;     /* why the game cannot save now, from the last question */
    const char *logged_reason = nullptr; /* the reason last written to the log */
    int written = 0, failed = 0;
};

void autosave_register_options(ZcfgRegistry *r, AutosaveOptions *out) {
    ZcfgMeta now = {nullptr, ZCFG_APPLY_NOW};
    out->enabled = zcfg_register_bool(r, "saves.autosave", true, &now);
    out->minutes = zcfg_register_enum(r, "saves.autosave_minutes", kAutosaveMinutesDefault, kAutosaveMinutes, 4, &now);
    out->notice = zcfg_register_bool(r, "saves.autosave_notice", true, &now);
    out->test_seconds = zcfg_register_int(r, "saves.autosave_test_seconds", 0, 0, 3600, &now);
    out->save_anywhere = zcfg_register_bool(r, "saves.save_anywhere", false, &now);
}

uint64_t autosave_interval_ns(const AutosaveOptions &options, bool deterministic) {
    const uint64_t second = 1000000000ull;
    int test = options.test_seconds ? zcfg_get_int(options.test_seconds) : 0;
    if (test > 0)
        return static_cast<uint64_t>(test) * second;
    if (deterministic || !options.enabled || !zcfg_get_bool(options.enabled))
        return 0;
    int choice = options.minutes ? zcfg_get_int(options.minutes) : kAutosaveMinutesDefault;
    if (choice < 0 || choice >= 4)
        choice = kAutosaveMinutesDefault;
    return static_cast<uint64_t>(kAutosaveMinuteValues[choice]) * 60ull * second;
}

AutosaveStep autosave_timer_step(AutosaveTimer *t, uint64_t played_ns, uint64_t interval_ns, bool (*ready)(void *),
                                 void *user) {
    if (interval_ns == 0)
        t->played_ns = 0;
    else
        t->played_ns += played_ns;
    const bool due = t->asked || (interval_ns != 0 && t->played_ns >= interval_ns);
    if (!due) {
        t->waiting = false;
        return AUTOSAVE_IDLE;
    }
    if (ready && !ready(user)) {
        t->ready_ns = 0;
        t->waiting = true;
        return AUTOSAVE_WAIT;
    }
    t->ready_ns += played_ns;
    if (t->ready_ns < kAutosaveSettleNs) {
        t->waiting = true;
        return AUTOSAVE_WAIT;
    }
    t->waiting = false;
    return AUTOSAVE_NOW;
}

void autosave_timer_done(AutosaveTimer *t, bool ok, uint64_t interval_ns) {
    t->asked = false;
    t->waiting = false;
    t->ready_ns = 0;
    if (ok || interval_ns <= kAutosaveRetryNs)
        t->played_ns = 0;
    else
        t->played_ns = interval_ns - kAutosaveRetryNs;
}

namespace {

bool game_ready(void *user) {
    AutosaveRuntime *a = static_cast<AutosaveRuntime *>(user);
    a->reason = a->game->autosave_wait_reason ? a->game->autosave_wait_reason() : nullptr;
    return a->reason == nullptr;
}

int run_autosave_action(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;
    (void)texts;
    if (!g_runtime || !autosave_ask(g_runtime)) {
        std::snprintf(result, size, "%s", ui_text("autosave.action.unavailable"));
        return Z_ERROR_UNSUPPORTED;
    }
    std::snprintf(result, size, "%s", ui_text("autosave.action.asked"));
    return Z_OK;
}

void register_action() {
    ZdbgActionDesc action = {};
    action.id = "saves.autosave";
    action.label_key = "autosave.action";
    action.help_key = "autosave.action.help";
    action.audience = ZDBG_FOR_TESTER;
    action.run = run_autosave_action;
    zdbg_add_action(&action);
}

} // namespace

AutosaveRuntime *autosave_start(const ZGameModule *game, const AutosaveOptions &options, bool deterministic,
                                void (*notify)(void *user, const char *text), void *notify_user, int log) {
    AutosaveRuntime *a = new AutosaveRuntime();
    a->game = game;
    a->options = options;
    a->deterministic = deterministic;
    a->notify = notify;
    a->notify_user = notify_user;
    a->log = log;
    a->frames = zrt_clock_frame_count();
    g_runtime = a;
    register_action();
    if (game->autosave_write)
        zlog_write(log, ZLOG_INFO, "automatic save: %s", autosave_interval_ns(options, deterministic) ? "on" : "off");
    return a;
}

bool autosave_ask(AutosaveRuntime *a) {
    if (!a->game->autosave_write)
        return false;
    a->timer.asked = true;
    zlog_write(a->log, ZLOG_INFO, "automatic save asked for: it is made at the first moment the game allows");
    return true;
}

bool autosave_enabled(const AutosaveRuntime *a) {
    return a->game->autosave_write && autosave_interval_ns(a->options, a->deterministic) != 0;
}

int autosave_count(const AutosaveRuntime *a, int *failed) {
    if (failed)
        *failed = a->failed;
    return a->written;
}

void autosave_turn(AutosaveRuntime *a) {
    const uint64_t frames = zrt_clock_frame_count();
    const uint64_t new_frames = frames >= a->frames ? frames - a->frames : 0;
    a->frames = frames;
    if (!a->game->autosave_write)
        return;
    const int fields = a->game->fields_per_frame > 0 ? a->game->fields_per_frame : 2;
    const uint64_t played = new_frames * static_cast<uint64_t>(fields) * zrt_clock_field_period_ns();
    const uint64_t interval = autosave_interval_ns(a->options, a->deterministic);
    AutosaveStep step = autosave_timer_step(&a->timer, played, interval, game_ready, a);
    if (step == AUTOSAVE_WAIT) {
        if (!a->reason)
            a->reason = "autosave.wait.settle";
        if (a->reason != a->logged_reason) {
            zlog_write(a->log, ZLOG_INFO, "automatic save due: it waits (%s)", a->reason ? a->reason : "");
            a->logged_reason = a->reason;
        }
        return;
    }
    a->logged_reason = nullptr;
    if (step != AUTOSAVE_NOW)
        return;
    const uint64_t start = zp_time_ns();
    const int result = a->game->autosave_write();
    const uint64_t took_us = (zp_time_ns() - start) / 1000;
    const bool ok = result == Z_OK;
    autosave_timer_done(&a->timer, ok, interval);
    if (ok) {
        a->written++;
        zlog_write(a->log, ZLOG_INFO, "automatic save written at logic frame %llu in %llu us",
                   static_cast<unsigned long long>(frames), static_cast<unsigned long long>(took_us));
        if (a->notify && (!a->options.notice || zcfg_get_bool(a->options.notice)))
            a->notify(a->notify_user, ui_text("autosave.notice"));
    } else {
        a->failed++;
        zlog_write(a->log, ZLOG_ERROR, "automatic save failed (%d): it is tried again after a minute of play", result);
    }
}
