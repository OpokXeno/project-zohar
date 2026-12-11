#include "audio_options.h"

#include "zohar/za.h"
#include "zohar/za_dev.h"
#include "zohar/zdbg_problems.h"
#include "zohar/zlog.h"

#include <cstring>
#include <initializer_list>

namespace {

const char *const kLatencies[] = {"normal", "low", "high"};

/* The notices of the output moving. Each shows at the top of the window. */
const ZdbgProblem kFellBack = {"audio.output_fell_back", ZDBG_WARNING, "problem.audio.output_fell_back",
                               "problem.audio.output_fell_back.advice", ZDBG_PROBLEM_NOTICE};
const ZdbgProblem kFailed = {"audio.output_failed", ZDBG_WARNING, "problem.audio.output_failed",
                             "problem.audio.output_failed.advice", ZDBG_PROBLEM_NOTICE};
const ZdbgProblem kReturned = {"audio.output_returned", ZDBG_NOTE, "problem.audio.output_returned", nullptr,
                               ZDBG_PROBLEM_NOTICE};

struct VolumeKey {
    const char *key;
    int group; /* ZaGroup, or -1 for the master level */
};
const VolumeKey kVolumeKeys[] = {
    {"audio.volume.master", -1},
    {"audio.volume.music", ZA_GROUP_MUSIC},
    {"audio.volume.effects", ZA_GROUP_EFFECTS},
    {"audio.volume.voices", ZA_GROUP_VOICES},
    {"audio.volume.movies", ZA_GROUP_MOVIES},
};

} // namespace

struct AudioRuntime {
    AudioOptions options;
    int log = 0;
    bool unfocused = false;
    bool stopped = false; /* the session is over: the registry keeps the callbacks, which do nothing */
};

int audio_group_of_key(const char *key) {
    for (const VolumeKey &k : kVolumeKeys) {
        if (!std::strcmp(k.key, key))
            return k.group;
    }
    return -1;
}

void audio_register_options(ZcfgRegistry *r, AudioOptions *o) {
    ZcfgMeta now = {nullptr, ZCFG_APPLY_NOW};
    now.description_key = "settings.audio.volume.master";
    o->master = zcfg_register_int(r, "audio.volume.master", 100, 0, 100, &now);
    now.description_key = "settings.audio.volume.music";
    o->music = zcfg_register_int(r, "audio.volume.music", 100, 0, 100, &now);
    now.description_key = "settings.audio.volume.effects";
    o->effects = zcfg_register_int(r, "audio.volume.effects", 100, 0, 100, &now);
    now.description_key = "settings.audio.volume.voices";
    o->voices = zcfg_register_int(r, "audio.volume.voices", 100, 0, 100, &now);
    now.description_key = "settings.audio.volume.movies";
    o->movies = zcfg_register_int(r, "audio.volume.movies", 100, 0, 100, &now);
    now.description_key = "settings.audio.mute_unfocused";
    o->mute_unfocused = zcfg_register_bool(r, "audio.mute_unfocused", false, &now);
    now.description_key = "settings.audio.device";
    o->device = zcfg_register_string(r, "audio.device", "", &now);
    now.description_key = "settings.audio.latency";
    o->latency = zcfg_register_enum(r, "audio.latency", ZA_DEV_LATENCY_NORMAL, kLatencies, 3, &now);
}

namespace {

/* The levels the mixer gets: the options, and silence while the window is in the background and the
 * player asked for that. Only the master level is lowered for the muting, so that the groups'
 * own levels stay as chosen. */
void apply_levels(AudioRuntime *a) {
    const AudioOptions &o = a->options;
    const bool muted = a->unfocused && zcfg_get_bool(o.mute_unfocused);
    za_mix_set_master_level(muted ? 0.0f : static_cast<float>(zcfg_get_int(o.master)) / 100.0f);
    za_mix_set_group_level(ZA_GROUP_MUSIC, static_cast<float>(zcfg_get_int(o.music)) / 100.0f);
    za_mix_set_group_level(ZA_GROUP_EFFECTS, static_cast<float>(zcfg_get_int(o.effects)) / 100.0f);
    za_mix_set_group_level(ZA_GROUP_VOICES, static_cast<float>(zcfg_get_int(o.voices)) / 100.0f);
    za_mix_set_group_level(ZA_GROUP_MOVIES, static_cast<float>(zcfg_get_int(o.movies)) / 100.0f);
}

void on_levels(void *user) {
    AudioRuntime *a = static_cast<AudioRuntime *>(user);
    if (!a->stopped)
        apply_levels(a);
}

void on_device(void *user) {
    AudioRuntime *a = static_cast<AudioRuntime *>(user);
    if (!a->stopped)
        za_dev_set_output(zcfg_get_string(a->options.device));
}

void on_latency(void *user) {
    AudioRuntime *a = static_cast<AudioRuntime *>(user);
    if (!a->stopped)
        za_dev_set_latency(zcfg_get_int(a->options.latency));
}

} // namespace

AudioRuntime *audio_start(const AudioOptions &o, int log) {
    AudioRuntime *a = new AudioRuntime();
    a->options = o;
    a->log = log;
    for (ZcfgOption *option : {o.master, o.music, o.effects, o.voices, o.movies, o.mute_unfocused})
        zcfg_on_change(option, on_levels, a);
    zcfg_on_change(o.device, on_device, a);
    zcfg_on_change(o.latency, on_latency, a);
    apply_levels(a);
    za_dev_set_latency(zcfg_get_int(o.latency));
    za_dev_set_output(zcfg_get_string(o.device));
    return a;
}

void audio_stop(AudioRuntime *a) {
    /* The registry keeps the callbacks, which see the stopped flag; the runtime stays allocated for
     * them until the registry goes. */
    if (a)
        a->stopped = true;
}

void audio_turn(AudioRuntime *a, bool unfocused) {
    if (!a)
        return;
    if (unfocused != a->unfocused) {
        a->unfocused = unfocused;
        apply_levels(a);
    }
    za_dev_service(false);
    ZaDevEvent event;
    while (za_dev_poll_event(&event)) {
        zlog_write(a->log, ZLOG_INFO, "sound output '%s': %s", event.name,
                   event.type == ZA_DEV_EVENT_RETURNED ? "back" : event.type == ZA_DEV_EVENT_FAILED ? "did not open" : "gone");
        const ZdbgProblem *problem = event.type == ZA_DEV_EVENT_RETURNED ? &kReturned
                                     : event.type == ZA_DEV_EVENT_FAILED ? &kFailed
                                                                         : &kFellBack;
        zdbg_problem(problem, "the output device '%s'", event.name);
    }
}
