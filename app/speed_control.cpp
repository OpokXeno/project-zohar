/* The speed of the game that the player asks for (speed_control.h). */
#include "speed_control.h"

#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"
#include "zohar/zstep.h"
#include "zohar/zstr.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {

/* The choices of the factor, by name in the settings file. */
const char *const kFactorNames[] = {"1.5", "2", "3", "4"};
const int kFactorPercent[] = {150, 200, 300, 400};
const int kFactorCount = static_cast<int>(sizeof(kFactorNames) / sizeof(kFactorNames[0]));
const char *const kBattleNames[] = {"off", "1.5", "2", "3", "4"};
const char *const kModeNames[] = {"hold", "toggle"};

/* The default key is Tab. The gamepad's default is the buttons that no control of the pad profile
 * and no game uses: the share button of the pads that have one and the touchpad click of the pads that
 * have a touchpad. The sticks' clicks are read by the games, and the guide button opens the settings page. */
const char *const kDefaultKey = "key:Tab";
const char *const kDefaultPad = "pad:misc1 pad:touchpad";

/* How far an axis is pushed for the control to count as pressed, of its 32767. */
const int kAxisPress = 16384;

struct State {
    SpeedStart start;
    FastForwardSources keys;
    std::string keys_key_text, keys_pad_text; /* the texts that keys was set from */
    bool latched = false;       /* switched on: by the toggle mode, or by the command */
    int debug_percent = 0;      /* the debug layer */
    bool in_battle = false;
    int last_mode = SPEED_MODE_HOLD;
    SpeedSource source = SPEED_SOURCE_NONE;
    uint64_t present_interval = ~0ull; /* the present interval last set */
    bool started = false;
};
State g;

int option_int(const ZcfgOption *o, int fallback) {
    return o ? zcfg_get_int(o) : fallback;
}

bool fast_forward_on() {
    return g.start.player_layers && (g.keys.held() || g.latched);
}

void log_change(SpeedSource before, int percent_before, int percent) {
    if (before == g.source && percent_before == percent)
        return;
    static const char *const kNames[] = {"none", "the debug layer", "the fast forward", "the battle speed"};
    zlog_write(g.start.log, ZLOG_INFO, "game speed %d%% (was %d%%), set by %s, at logic frame %llu", percent,
               percent_before, kNames[g.source], static_cast<unsigned long long>(zrt_clock_frame_count()));
}

/* The present interval at the speed: faster than normal, the game makes more pictures than the
 * display shows. Those that come within three quarters of the period of the pictures at the
 * normal speed (at most of a field) after the last one shown are drawn but not shown, so that the
 * game does not wait for the display, and a display of 240 hertz at double speed still shows 240
 * pictures a second. */
void set_present_interval(int percent) {
    if (!g.start.render)
        return;
    uint64_t interval = 0;
    if (percent > ZRT_SPEED_NORMAL) {
        interval = zrt_clock_field_period_ns();
        if (zstep_active() && !zstep_measured() && zstep_picture_millihertz() > 0)
            interval = std::min<uint64_t>(interval, 1000000000000ull / zstep_picture_millihertz());
        interval = interval * 3 / 4;
    }
    if (interval == g.present_interval)
        return;
    g.present_interval = interval;
    zr_context_set_present_min_interval(g.start.render, interval);
}

void apply() {
    SpeedLayers layers;
    layers.debug_percent = g.debug_percent;
    if (g.start.player_layers) {
        layers.fast_forward = fast_forward_on();
        layers.fast_forward_percent = speed_factor_percent(option_int(g.start.options.factor, 1));
        layers.in_battle = g.in_battle;
        layers.battle_percent = speed_battle_percent(option_int(g.start.options.battle, 0));
    }
    SpeedSource source = SPEED_SOURCE_NONE;
    const int percent = speed_resolve(layers, &source);
    const int before = zrt_clock_speed();
    const SpeedSource source_before = g.source;
    g.source = source;
    if (before != percent)
        zrt_clock_set_speed(percent);
    set_present_interval(zrt_clock_speed());
    log_change(source_before, before, zrt_clock_speed());
}

void load_sources() {
    const std::string key = g.start.options.key ? zcfg_get_string(g.start.options.key) : "";
    const std::string pad = g.start.options.pad ? zcfg_get_string(g.start.options.pad) : "";
    if (key == g.keys_key_text && pad == g.keys_pad_text)
        return;
    g.keys_key_text = key;
    g.keys_pad_text = pad;
    g.keys.set(key, pad);
}

} // namespace

int speed_factor_percent(int choice) {
    return kFactorPercent[std::clamp(choice, 0, kFactorCount - 1)];
}

int speed_battle_percent(int choice) {
    return choice <= 0 ? 0 : speed_factor_percent(choice - 1);
}

void speed_register_options(ZcfgRegistry *r, SpeedOptions *out) {
    ZcfgMeta now = {nullptr, ZCFG_APPLY_NOW};
    now.description_key = "settings.speed.fast_forward.factor";
    out->factor = zcfg_register_enum(r, "speed.fast_forward.factor", 1, kFactorNames, kFactorCount, &now);
    now.description_key = "settings.speed.fast_forward.mode";
    out->mode = zcfg_register_enum(r, "speed.fast_forward.mode", SPEED_MODE_HOLD, kModeNames, 2, &now);
    now.description_key = "settings.speed.fast_forward.indicator";
    out->indicator = zcfg_register_bool(r, "speed.fast_forward.indicator", true, &now);
    now.description_key = "settings.speed.battle";
    out->battle = zcfg_register_enum(r, "speed.battle", 0, kBattleNames, kFactorCount + 1, &now);
    now.description_key = "settings.input.fast_forward.key";
    out->key = zcfg_register_string(r, "input.fast_forward.key", kDefaultKey, &now);
    now.description_key = "settings.input.fast_forward.pad";
    out->pad = zcfg_register_string(r, "input.fast_forward.pad", kDefaultPad, &now);
}

int speed_resolve(const SpeedLayers &l, SpeedSource *source) {
    int percent = ZRT_SPEED_NORMAL;
    SpeedSource by = SPEED_SOURCE_NONE;
    if (l.debug_percent != 0 && l.debug_percent != ZRT_SPEED_NORMAL) {
        percent = l.debug_percent;
        by = SPEED_SOURCE_DEBUG;
    } else {
        if (l.in_battle && l.battle_percent > percent) {
            percent = l.battle_percent;
            by = SPEED_SOURCE_BATTLE;
        }
        if (l.fast_forward && l.fast_forward_percent > percent) {
            percent = l.fast_forward_percent;
            by = SPEED_SOURCE_FAST_FORWARD;
        }
        /* Both ask for the same speed: the key is the one the player is using. */
        if (l.fast_forward && l.fast_forward_percent == percent)
            by = SPEED_SOURCE_FAST_FORWARD;
    }
    if (source)
        *source = by;
    return percent;
}

/* ---- The sources of the control ---- */

void FastForwardSources::set(const std::string &keyboard_text, const std::string &pad_text) {
    sources.clear();
    for (const std::string *text : {&keyboard_text, &pad_text}) {
        size_t at = 0;
        while (at < text->size()) {
            while (at < text->size() && (*text)[at] == ' ')
                at++;
            size_t end = text->find(' ', at);
            if (end == std::string::npos)
                end = text->size();
            if (end > at) {
                ZiBinding b = {};
                if (zi_source_parse(text->substr(at, end - at).c_str(), &b) == Z_OK && b.source != ZI_SOURCE_MOUSE_WHEEL)
                    sources.push_back(b);
            }
            at = end;
        }
    }
    down.assign(sources.size(), 0);
}

bool FastForwardSources::held() const {
    return std::find(down.begin(), down.end(), 1) != down.end();
}

void FastForwardSources::release_all() {
    std::fill(down.begin(), down.end(), 0);
}

int FastForwardSources::event(const ZpEvent &e, bool allow_press) {
    const bool was_held = held();
    if (e.type == ZP_EVENT_FOCUS_LOST) {
        release_all();
    } else if (e.type == ZP_EVENT_GAMEPAD_REMOVED) {
        for (size_t i = 0; i < sources.size(); i++) {
            if (sources[i].source == ZI_SOURCE_PAD_BUTTON || sources[i].source == ZI_SOURCE_PAD_AXIS_PLUS ||
                sources[i].source == ZI_SOURCE_PAD_AXIS_MINUS)
                down[i] = 0;
        }
    } else {
        for (size_t i = 0; i < sources.size(); i++) {
            const ZiBinding &s = sources[i];
            int now = -1; /* -1: this event is not about the source */
            switch (e.type) {
            case ZP_EVENT_KEY_DOWN:
                if (s.source == ZI_SOURCE_KEY && s.code == e.a)
                    now = 1;
                break;
            case ZP_EVENT_KEY_UP:
                if (s.source == ZI_SOURCE_KEY && s.code == e.a)
                    now = 0;
                break;
            case ZP_EVENT_MOUSE_BUTTON:
                if (s.source == ZI_SOURCE_MOUSE_BUTTON && s.code == e.a)
                    now = e.b ? 1 : 0;
                break;
            case ZP_EVENT_GAMEPAD_BUTTON:
                if (s.source == ZI_SOURCE_PAD_BUTTON && s.code == e.b)
                    now = e.c ? 1 : 0;
                break;
            case ZP_EVENT_GAMEPAD_AXIS:
                if (s.source == ZI_SOURCE_PAD_AXIS_PLUS && s.code == e.b)
                    now = e.c >= kAxisPress ? 1 : 0;
                else if (s.source == ZI_SOURCE_PAD_AXIS_MINUS && s.code == e.b)
                    now = e.c <= -kAxisPress ? 1 : 0;
                break;
            default: break;
            }
            if (now == 1 && !allow_press)
                continue;
            if (now >= 0)
                down[i] = static_cast<char>(now);
        }
    }
    const bool is_held = held();
    return is_held == was_held ? 0 : (is_held ? 1 : -1);
}

/* ---- The session's layer ---- */

void speed_start(const SpeedStart &start) {
    g = State();
    g.start = start;
    g.started = true;
    g.last_mode = option_int(start.options.mode, SPEED_MODE_HOLD);
    load_sources();
}

void speed_stop() {
    if (!g.started)
        return;
    g.debug_percent = 0;
    g.latched = false;
    g.keys.release_all();
    g.in_battle = false;
    apply();
    g = State();
}

void speed_release_event(const ZpEvent &event) {
    if (!g.started || !g.start.player_layers)
        return;
    g.keys.event(event, false);
}

void speed_press_event(const ZpEvent &event) {
    if (!g.started || !g.start.player_layers)
        return;
    if (g.keys.event(event, true) > 0 && option_int(g.start.options.mode, SPEED_MODE_HOLD) == SPEED_MODE_TOGGLE)
        g.latched = !g.latched;
}

void speed_control_turn() {
    if (!g.started)
        return;
    load_sources();
    /* A change of the mode ends what the old one had on. */
    const int mode = option_int(g.start.options.mode, SPEED_MODE_HOLD);
    if (mode != g.last_mode) {
        g.last_mode = mode;
        g.latched = false;
    }
    g.in_battle = g.start.player_layers && g.start.game && g.start.game->in_battle && g.start.game->in_battle();
    apply();
}

void speed_set_debug(int percent) {
    if (percent == ZRT_SPEED_NORMAL)
        percent = 0;
    g.debug_percent = percent == 0 ? 0 : std::clamp(percent, 10, 1000);
    if (g.started)
        apply();
}

bool speed_debug_set() {
    return g.debug_percent != 0;
}

void speed_fast_forward_command(int state) {
    g.latched = state < 0 ? !g.latched : state != 0;
    if (g.started)
        apply();
}

SpeedSource speed_source() {
    return g.source;
}

std::string speed_indicator_text() {
    if (g.source != SPEED_SOURCE_FAST_FORWARD && g.source != SPEED_SOURCE_BATTLE)
        return std::string();
    if (!g.start.options.indicator || !zcfg_get_bool(g.start.options.indicator))
        return std::string();
    /* A movie follows its own sound: the speed does not act on it. */
    if (zrt_clock_mode() == ZRT_CLOCK_AUDIO || zrt_clock_speed() == ZRT_SPEED_NORMAL)
        return std::string();
    char factor[32];
    std::snprintf(factor, sizeof(factor), "%g", zrt_clock_speed() / 100.0);
    const char *args[] = {factor};
    char text[128];
    zstr_format(text, sizeof(text), g.source == SPEED_SOURCE_BATTLE ? "speed.indicator.battle" : "speed.indicator.fast",
                args, 1);
    return text;
}
