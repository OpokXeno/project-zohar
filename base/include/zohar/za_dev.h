/* Audio device: plays a voice bank through the system's output at 48 kHz stereo.
 *
 * The device pulls from the bank on the audio thread. The count of frames played is the
 * time base of the frame clock while a stream or a movie plays. */
#ifndef ZOHAR_ZA_DEV_H
#define ZOHAR_ZA_DEV_H

#include "zohar/za.h"
#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

typedef struct ZaDevice ZaDevice;

#define ZA_DEV_SAMPLE_RATE 48000

/* Opens the default output and starts pulling from the bank. Returns null when the system
 * has no usable output: the game then runs silent and the caller renders the bank itself
 * to keep the sound driver's time moving. */
ZaDevice *za_dev_open(ZaBank *bank);
void za_dev_close(ZaDevice *d);
void za_dev_pause(ZaDevice *d, bool paused);
/* Output volume, 0.0 to 1.0. */
void za_dev_set_volume(ZaDevice *d, float volume);
/* Nanoseconds of sound handed to the system so far, minus what it still holds queued. */
uint64_t za_dev_played_ns(ZaDevice *d);
/* The same as a clock source for zrt_clock_set_audio_source (user is the device). */
uint64_t za_dev_clock_source(void *user);

/* Plays the sound of every system output faster by this ratio (1.0 for the recorded speed, 1.001
 * for a 60 Hz console's 59.94 Hz game played at 60 Hz). Pitch and tempo move together. The
 * time of za_dev_played_ns is the sound's own time, so the frame clock that follows it keeps
 * picture and sound together. Applies to open devices and to those opened later. Stepped
 * devices are not affected. The ratio is limited to 0.5 to 2. */
void za_dev_set_rate(double ratio);
/* Pauses every system output, and those opened later, or lets them play again. A paused output
 * hands nothing to the system and its played time stands still. Stepped devices are not
 * affected. */
void za_dev_pause_outputs(bool paused);

/* How the system outputs kept up, summed over every output since the start: the times the system
 * asked for sound, and those where mixing took longer than the sound it made, so that the output
 * ran dry meanwhile and played a gap. Running totals, read by differences. Any thread. */
typedef struct ZaDevOutputCounters {
    uint64_t requests;      /* calls of the system for more sound */
    uint64_t late_requests; /* of them, mixed slower than they play */
    uint64_t late_us;       /* the sum of the time by which those were late */
} ZaDevOutputCounters;
void za_dev_output_counters(ZaDevOutputCounters *out);

/* ---- Silent output, for hidden runs ----
 * Chosen before the first za_dev_open, it makes the system outputs consume the mix at the real
 * rate without playing it anywhere: the platform library's null output takes the place of the
 * system's sound device, whatever the environment asks for. Timing is that of a played output
 * (the device asks for sound in blocks, za_dev_played_ns follows what it took). No effect once a
 * device is open. */
void za_dev_set_silent(bool silent);

/* ---- Stepped output, for deterministic runs ----
 * Chosen before za_dev_open, it makes the devices open no system output. Their banks are
 * mixed only by za_dev_step_to, so the sound and everything timed by it advance with the
 * program's own time instead of the wall clock. The mixed sound is dropped, or written to a
 * WAV file when wav_path is not null (the first device opened writes it). Returns Z_OK, or an
 * error when the file cannot be created. */
int za_dev_set_stepped(bool stepped, const char *wav_path);
/* Mixes every stepped device up to time_ns of program time, counted by the same clock for all
 * calls. A device opened at time t has mixed (time_ns - t) * ZA_DEV_SAMPLE_RATE / 10^9 frames,
 * rounded down, after the call, so no rounding error builds up from call to call. A paused
 * device lets the time go by without mixing. za_dev_played_ns gives the frames mixed. */
void za_dev_step_to(uint64_t time_ns);

ZOHAR_EXTERN_C_END

#endif
