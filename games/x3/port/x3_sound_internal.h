/* State shared by the files of the sound system (x3_sound.h). Not for the game code. */
#ifndef X3_SOUND_INTERNAL_H
#define X3_SOUND_INTERNAL_H

#include "x3_sound.h"

#include "zohar/za_dev.h"
#include "zohar/zfs.h"
#include "zohar/zmem.h"

#include <stdbool.h>

/* ---- Banks ---- */

/* A sample of the sample table T8. */
typedef struct X3SndSample {
    uint32_t address; /* place of the data in sound memory */
    uint32_t size;    /* bytes of ADPCM data */
    uint32_t rate;
    bool loop;
} X3SndSample;

/* A tone of T1 or a key record of T4: the fields a voice takes from them. */
typedef struct X3SndTone {
    bool used;           /* tone: the in-use byte. Key record: always */
    uint8_t sample;      /* index into the samples of the bank that owns the samples */
    int16_t tune;        /* cents against 48 kHz */
    uint8_t volume;      /* 0 to 127 */
    int8_t pan;          /* offset, 0 in the data */
    uint16_t envelope1;  /* the envelope words of the voice */
    uint16_t envelope2;
    bool has_group;      /* T4 voice-limit group active (+0x14 bit 7 & low bits, +0x17 > 0) */
    uint8_t voice_group; /* T4 +0x15: voice-limit / choke group id */
    uint8_t max_voices;  /* T4 +0x17: max simultaneous held voices in voice_group */
} X3SndTone;

typedef struct X3SndBankSlot {
    bool loaded;
    int status;           /* X3_SNDF_BANK_ */
    uint32_t generation;  /* changes at every register and release, so channels see a new bank */
    uint32_t id;          /* bank id at +0x84 */
    bool linked;          /* plays the samples of the bank whose id is link_id */
    uint32_t link_id;
    uint8_t *table;       /* copy of the bank from its first byte to its table size */
    uint32_t table_size;
    uint32_t t3;          /* offset of the cue table, 0 when the bank has none */
    uint32_t address;     /* the slot's range of sound memory */
    uint32_t sample_bytes;
    int sample_count;
    X3SndSample *samples;
    int tone_count;
    X3SndTone *tones;
    int key_count;
    X3SndTone *keys;
} X3SndBankSlot;

/* ---- Channels ---- */

/* The state of one channel of an event stream. */
typedef struct X3SndMidiChannel {
    uint8_t program;
    uint8_t volume, expression, pan;
    uint8_t bend;        /* 0 to 127, 64 is the centre */
    uint8_t bend_range;  /* semitones */
    uint8_t parameter_msb, parameter_lsb;
} X3SndMidiChannel;

/* One channel of the game: the cue it plays and the item program of a sequence cue. */
typedef struct X3SndChannel {
    bool prepared;       /* a cue was given by x3_sndf_channel_start */
    bool running;        /* note on was given and the item program runs */
    bool paused;         /* held by the pause command */
    uint8_t slot, kind, group, index;
    uint32_t generation; /* of the slot's bank when the cue was prepared */
    uint8_t volume, pan;
    bool centre;
    uint8_t priority;
    /* The item program (sequence cues), offsets into the bank's table copy. */
    uint32_t item;
    uint32_t word;       /* the next word of the item */
    bool stream_active;
    bool end_after_stream; /* the stream came from a 0x91 word */
    uint32_t stream;     /* next byte of the event stream */
    uint8_t running_status;
    uint32_t clock_ms;   /* time since the stream started */
    uint32_t event_ms;   /* time of the next event */
    X3SndMidiChannel midi[X3_SND_MIDI_CHANNELS];
} X3SndChannel;

/* One voice of the bank as the driver uses it. */
typedef struct X3SndVoice {
    bool used;           /* started and not seen idle since */
    bool held;           /* key on, no note off yet */
    bool frozen;         /* held by the pause command: pitch and volume at 0 */
    uint8_t channel;     /* game channel */
    uint8_t midi;        /* channel of the event stream, 0 for a tone cue */
    uint8_t note;
    uint8_t slot;        /* the bank slot of the cue */
    uint8_t sample_slot; /* the bank slot that owns the sample */
    bool sequence;       /* started by an event stream, else by a tone cue layer */
    uint8_t priority;
    uint8_t level;       /* velocity, or the layer level of a tone cue */
    uint8_t tone_volume;
    int8_t tone_pan;
    int32_t cents;       /* the tone's tune and the note's distance from the reference */
    uint32_t age;
    bool has_group;      /* belongs to a T4 voice-limit group */
    uint8_t voice_group; /* T4 +0x15 group id */
} X3SndVoice;

/* A queued channel call. */
typedef enum X3SndCall {
    X3_SND_CALL_START,
    X3_SND_CALL_NOTE_ON,
    X3_SND_CALL_KEY_OFF,
    X3_SND_CALL_VOLUME,
    X3_SND_CALL_PAN,
    X3_SND_CALL_CENTRE,
    X3_SND_CALL_COMMAND,
    X3_SND_CALL_ENABLE
} X3SndCall;

typedef struct X3SndQueued {
    uint8_t call;
    uint8_t channel;
    int32_t a, b, c, d;
    uint32_t word;
} X3SndQueued;

typedef struct X3SndState {
    ZaBank *bank;
    ZaDevice *device;
    ZmemScope *scope;
    bool owns_bank;
    bool started;
    bool stereo;
    uint32_t table_work_bytes;
    uint32_t sample_area_bytes;

    int32_t pair_keys[X3_SND_BANK_SLOTS];
    int32_t pair_values[X3_SND_BANK_SLOTS];
    X3SndBankSlot slots[X3_SND_BANK_SLOTS];
    uint32_t generation;

    X3SndChannel channels[X3_SND_CHANNELS];
    X3SndVoice voices[X3_SND_VOICES];
    uint32_t voice_age;
    uint8_t enabled[256];

    uint32_t mix_bits[ZA_CORES];
    int16_t effect_return[ZA_CORES][2];

    X3SndQueued queue[X3_SND_QUEUE];
    int queue_head;
    int queue_count;
} X3SndState;

extern X3SndState x3_snd;

void x3_snd_lock(void);
void x3_snd_unlock(void);
int x3_snd_log_channel(void);

/* The note at which a tone plays at the pitch its tune gives. Assumption until compared with the
 * original's sound (the tones hold no root key, formats/sound.md). */
#define X3_SND_REFERENCE_NOTE 60

/* ---- x3_sound.c: voices ---- */

/* Applies every queued channel call: before a bank operation. The caller holds the lock. */
void x3_snd_queue_flush(void);

/* Starts a voice for a tone or key record of a bank: slot is the cue's bank slot and sample_slot
 * is the slot whose samples (or linked bank's samples) the tone names. The caller holds the lock. */
void x3_snd_voice_start(int channel, int midi, int note, int level, int slot, int sample_slot, const X3SndTone *tone,
                        bool sequence);
/* Releases the held voices of a channel's stream channel that play note. */
void x3_snd_voice_note_off(int channel, int midi, int note);
/* Applies a channel's volume and pan (midi -1: every stream channel) or pitch to its voices. */
void x3_snd_channel_levels(int channel, int midi);
void x3_snd_channel_pitch(int channel, int midi);
/* Releases every voice of a channel, or of a bank slot. */
void x3_snd_channel_release(int channel);
void x3_snd_slot_silence(int slot);

/* ---- x3_sound_bank.c ---- */

/* The slot whose loaded bank has samples and the id, or -1. */
int x3_snd_bank_find_id(uint32_t id);
/* The tone a program of a channel's bank plays and the slot that owns its sample, or null. */
const X3SndTone *x3_snd_bank_program(int slot, int program, int *sample_slot);
/* The slot that owns the samples of a slot's bank (itself or its link), or -1. */
int x3_snd_bank_sample_owner(int slot);
void x3_snd_banks_shutdown(void);

/* ---- x3_sound_seq.c ---- */

/* Prepares the item of a cue on a channel: finds the entry of the kind and group and its item.
 * Returns false when the bank has no such item. The caller holds the lock. */
bool x3_snd_cue_prepare(int channel);
/* Starts the prepared cue: the layers of a tone cue, or the first events of a sequence cue. */
void x3_snd_cue_start(int channel);
/* Advances every running sequence cue by one tick. */
void x3_snd_sequences_tick(void);
/* Whether a channel's item program still runs. */
bool x3_snd_cue_running(int channel);
/* A channel's controllers at their start values. */
void x3_snd_midi_defaults(X3SndChannel *ch);

/* ---- x3_sound_adx.c ---- */

void x3_snd_streams_shutdown(void);
void x3_snd_streams_update(void);

/* ---- Files ---- */

/* Opens a file of the game's file system with the lookup rules of the game's file layer: a leading
 * "data\\" is dropped, '/' is read as '\\', and a name that begins with '\\' is taken as it is without
 * that character. Null when the file does not exist. */
ZfsFile *x3_snd_open_file(const char *path);
/* Reads a whole file into memory of the sound system's scope. Null when the file is missing or
 * cannot be read. Free the result with zmem_free. */
void *x3_snd_read_file(const char *path, size_t *size);

/* Little- and big-endian reads. */
static inline uint16_t x3_snd_le16(const uint8_t *p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}
static inline uint32_t x3_snd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint16_t x3_snd_be16(const uint8_t *p) {
    return (uint16_t)((p[0] << 8) | p[1]);
}
static inline uint32_t x3_snd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

#endif
