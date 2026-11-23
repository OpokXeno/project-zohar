/* The sound options of the program: the volume of each mix group, the choice of the output device
 * and of its buffer size, and the muting of the sound while the window is in the background. They
 * live in the settings registry under audio.*, with descriptions that the saved file shows. A
 * running session applies a change of any of them at once, with no restart and no click: the
 * levels ramp in the mixer (zohar/za.h, "Mix groups") and the output moves to another device while
 * it plays (zohar/za_dev.h). The options know no game: a game tags its sounds with the mix groups
 * and the levels act on the tags.
 *
 * With every option at its start value the sound is what it was before the options existed, bit for
 * bit, and no deterministic run depends on them. */
#ifndef ZOHAR_APP_AUDIO_OPTIONS_H
#define ZOHAR_APP_AUDIO_OPTIONS_H

#include "zohar/zcfg.h"

struct AudioOptions {
    ZcfgOption *master = nullptr;  /* int 0 to 100, percent: the whole mix */
    ZcfgOption *music = nullptr;   /* the groups of za.h: ZA_GROUP_MUSIC and the others */
    ZcfgOption *effects = nullptr;
    ZcfgOption *voices = nullptr;
    ZcfgOption *movies = nullptr;
    ZcfgOption *mute_unfocused = nullptr; /* bool: silence while the window is in the background */
    ZcfgOption *device = nullptr;         /* string: the system's name of the output device, "" for the default */
    ZcfgOption *latency = nullptr;        /* enum: ZA_DEV_LATENCY_ */
};

void audio_register_options(ZcfgRegistry *r, AudioOptions *o);

struct AudioRuntime;
/* Applies the options to the mixer and the output and follows their changes from now on. */
AudioRuntime *audio_start(const AudioOptions &o, int log);
void audio_stop(AudioRuntime *a);
/* Once per main turn of a session: the window's focus for the muting, a look at the output devices
 * (one that went away or came back) and the notices of that. unfocused: the window has lost the
 * focus. */
void audio_turn(AudioRuntime *a, bool unfocused);

/* The mix group of a volume option's key ("audio.volume.music"), or -1 for another key. */
int audio_group_of_key(const char *key);

#endif
