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

ZOHAR_EXTERN_C_END

#endif
