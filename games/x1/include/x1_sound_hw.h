/* The sound hardware as the game's sound driver sees it.
 *
 * The driver was written against a sound processor with two cores of 24 voices, 2 MiB of
 * sound memory, a reverb unit per core, a timer that called the driver every 2 ms, an
 * interrupt at a sound memory address and a looped block input for raw samples. Here the
 * base's voice bank stands behind the same requests. The driver keeps computing the values
 * it computed for the registers (pitch, volume words, the two envelope words, byte addresses
 * in the sound memory) and this layer hands them to the bank.
 *
 * Register meanings and where they go:
 *
 *   voice left and right volume   za_voice_set, ZA_VOICE_VOLUME_LEFT and ZA_VOICE_VOLUME_RIGHT.
 *                                 The word is passed unchanged: bit 15 clear is a fixed volume
 *                                 with 0x3FFF as full scale.
 *   voice pitch                   za_voice_set, ZA_VOICE_PITCH. 4.12 fixed point, 0x1000 plays
 *                                 one source sample per output frame at 48 kHz.
 *   voice envelope word 1         za_voice_set, ZA_VOICE_ENVELOPE1. Attack mode, attack rate,
 *                                 decay rate and sustain level.
 *   voice envelope word 2         za_voice_set, ZA_VOICE_ENVELOPE2. Sustain mode and rate,
 *                                 release mode and rate.
 *   voice start address           za_voice_set, ZA_VOICE_SAMPLE_START. A byte offset into the
 *                                 sound memory, used at the next key on.
 *   voice loop address            za_voice_set, ZA_VOICE_LOOP_START. A byte offset.
 *   voice envelope level (read)   za_voice_envelope, 0 to 0x7FFF. The driver keeps the upper
 *                                 seven bits.
 *   key on and key off masks      za_voice_key, the 24 bits of a core shifted to its voices.
 *   noise, pitch modulation,      za_core_switches. The original had a left and a right mask
 *   reverb send and dry masks     for the reverb send and for the dry mix. The driver always
 *                                 writes the same value to both, so one mask of each is kept.
 *   master volume of a core       za_core_volume. A volume word, 0x3FFF is full scale.
 *   external input volume         za_core_input_volume. A plain signed 16-bit volume. Core 1's
 *   of a core                     external input is the output of core 0.
 *   reverb attributes of a core   za_reverb_set: room type 0 to 9, depth left and right
 *                                 (0x7FFF full, negative inverts), delay and feedback.
 *   reverb enable of a core       za_reverb_enable.
 *   block input volume            za_pcm_stream_set_volume of stream 0. 0x7FFF passes the
 *                                 samples nearly unchanged.
 *   interrupt address             za_bank_set_address_callback, slot 1 (the original used
 *                                 the second core's address register).
 *
 * Registers of the original that have no counterpart and are accepted without effect: the
 * digital output mode, the end address of a reverb work area (the bank owns the work
 * buffers of its reverbs) and the clearing of that work area (the bank clears it when the
 * room type changes). The mixer routing bits of a core have no counterpart either: the
 * bank's routing is fixed to the one the driver leaves at start-up (core 0's output into
 * core 1's direct mix only, the block input into core 1's direct mix only).
 *
 * Threads. The bank has one recursive mutex. The tick, the address handler and the block
 * handler run on the thread that renders the bank, with the mutex held. A caller on another
 * thread brackets a group of driver calls with x1_sound_hw_lock and x1_sound_hw_unlock.
 * No function here waits for anything other than that mutex. */
#ifndef X1_SOUND_HW_H
#define X1_SOUND_HW_H

#include "zohar/za.h"

/* The driver's tick: 2 ms, 500 times per second. */
#define X1_SOUND_HW_TICK_RATE 500
#define X1_SOUND_HW_TICK_FRAMES (ZA_OUTPUT_RATE / X1_SOUND_HW_TICK_RATE) /* 96 */
#define X1_SOUND_HW_VOICES 48
#define X1_SOUND_HW_CORES 2
#define X1_SOUND_HW_CORE_VOICES 24

/* ---- Mix groups ----
 *
 * The bank scales its voices by a level for each mix group (za.h, ZaGroup), which the player sets.
 * The driver tags each hardware voice with the group it plays for when it keys it on: the voices
 * of music sequences are ZA_GROUP_MUSIC and those of effects ZA_GROUP_EFFECTS (the group of their
 * MIDI device, ssd_chan.h). A voice that no sequence owns plays a stream: the voice streams and
 * the movie sound use the same stream voices of the driver, so the game tells them apart by the
 * group it sets before it opens a stream (x1_sound_hw_stream_group): ZA_GROUP_VOICES at the start,
 * ZA_GROUP_MOVIES while a movie's sound plays. The block input (stream 0 of the bank) is always
 * ZA_GROUP_VOICES. */
void x1_sound_hw_voice_group(int voice, int group);
void x1_sound_hw_stream_group(int group);
int x1_sound_hw_stream_group_get(void);

/* ---- Start and stop ---- */

/* Creates the bank with 2 MiB of sound memory and 48 voices and opens the output device.
 * Without an output device the game runs silent and the caller renders the bank itself.
 * Returns 0, or a negative value when the bank cannot be created. */
int x1_sound_hw_start(void);
/* The same on a bank of the caller, without a device. The caller renders and destroys it. */
int x1_sound_hw_start_with_bank(ZaBank *bank);
/* Stops the tick and the handlers, closes the device and destroys a bank this layer created. */
void x1_sound_hw_stop(void);
ZaBank *x1_sound_hw_bank(void);

/* The driver mutex. Recursive. */
void x1_sound_hw_lock(void);
void x1_sound_hw_unlock(void);

/* Memory outside the driver's own heap: its work area and the sampling buffer. Zeroed,
 * aligned to 16 bytes. Null when the hardware layer is not started or memory is full. */
void *x1_sound_hw_alloc(unsigned int size);
void x1_sound_hw_free(void *memory);

/* ---- Voices, numbered 0 to 47. Voice v is voice v % 24 of core v / 24 ---- */

void x1_sound_hw_voice_volume(int voice, int left, int right);
void x1_sound_hw_voice_pitch(int voice, int pitch);
void x1_sound_hw_voice_envelope1(int voice, int word);
void x1_sound_hw_voice_envelope2(int voice, int word);
/* The envelope words last written. */
int x1_sound_hw_voice_envelope1_read(int voice);
int x1_sound_hw_voice_envelope2_read(int voice);
void x1_sound_hw_voice_start_address(int voice, unsigned int address);
void x1_sound_hw_voice_loop_address(int voice, unsigned int address);
/* The current envelope level, 0 to 0x7FFF. */
int x1_sound_hw_voice_level(int voice);

/* ---- Cores, 0 and 1. Bit n of a mask is voice n of the core ---- */

void x1_sound_hw_key_on(int core, unsigned int mask);
/* How many voices were keyed on since the start (the run report counts the sounds started). */
unsigned long x1_sound_hw_keyed_voices(void);
/* Key-ons since the start: all of them, and those of voices whose volume was not 0 at the key-on.
 * For the sound probe. */
void x1_sound_hw_key_on_counts(unsigned int *all, unsigned int *with_volume);
void x1_sound_hw_key_off(int core, unsigned int mask);
void x1_sound_hw_pitch_modulation(int core, unsigned int mask);
void x1_sound_hw_noise(int core, unsigned int mask);
void x1_sound_hw_reverb_send(int core, unsigned int mask);
void x1_sound_hw_dry(int core, unsigned int mask);
void x1_sound_hw_master_volume(int core, int left, int right);
void x1_sound_hw_input_volume(int core, int left, int right);

/* ---- Reverb ---- */

typedef struct X1SoundReverb {
    int mode; /* room type, 0 is off */
    short depth_left;
    short depth_right;
    int delay;
    int feedback;
} X1SoundReverb;

/* The attributes last written. A core starts with mode 0 and depth 0. */
void x1_sound_hw_reverb_read(int core, X1SoundReverb *out);
void x1_sound_hw_reverb_write(int core, const X1SoundReverb *reverb);
void x1_sound_hw_reverb_enable(int core, int enabled);

/* ---- Sound memory ---- */

/* The data is in place when the call returns. */
void x1_sound_hw_write(unsigned int address, const void *data, unsigned int size);
void x1_sound_hw_read(unsigned int address, void *out, unsigned int size);

/* ---- Tick ---- */

/* Sets the function that runs every X1_SOUND_HW_TICK_FRAMES output frames, in sample time,
 * and starts it. A null function removes it. */
void x1_sound_hw_tick_set(void (*tick)(void *user), void *user);
/* Stops (0) or restarts (1) the tick that was set. */
void x1_sound_hw_tick_run(int run);

/* ---- Interrupt at a sound memory address ---- */

/* The handler runs each time a voice starts to read the 16-byte block that holds the address,
 * while the interrupt is enabled. */
void x1_sound_hw_address_handler(void (*handler)(void *user), void *user);
void x1_sound_hw_address_set(unsigned int address);
void x1_sound_hw_address_enable(int enabled);

/* ---- Block input ---- */

/* Plays a buffer of raw 16-bit samples in a loop: blocks of 1024 bytes, each with 256
 * samples of the left side followed by 256 samples of the right side, at 48 kHz. The buffer
 * has two halves. The handler runs each time the play position leaves a half, so the driver
 * can refill it. The buffer must stay valid until x1_sound_hw_block_stop. */
void x1_sound_hw_block_handler(void (*handler)(void *user), void *user);
void x1_sound_hw_block_start(const void *buffer, int bytes);
void x1_sound_hw_block_stop(void);
/* The half the play position is in, 0 or 1. */
int x1_sound_hw_block_half(void);
void x1_sound_hw_block_volume(int left, int right);

#endif
