/* The sound driver of x3_sound.h: start and stop, the queue of the game's channel calls, the
 * commands, the voices and the laws by which a voice sounds.
 *
 * From a cue to a sound (formats/sound.md, x3_sound_seq.c for the cues):
 *   1. A tone cue layer names a key record of T4, a note of an event stream plays the tone of its
 *      channel's program (T1). Both give a sample, a tune in cents against 48 kHz, a volume, a pan and
 *      the two envelope words of a voice.
 *   2. The sample lies in sound memory in the range of the bank slot that owns it: the bank itself,
 *      or the bank it links to.
 *   3. The flags of the ADPCM blocks decide whether the voice loops or ends by itself, the bank
 *      follows them.
 *
 * The laws below are not visible in the game code. Each is one function or constant marked
 * "assumption until compared with the original's sound", so that a comparison can settle it in one
 * place. */
#include "x3_sound_internal.h"

#include "zohar/zlog.h"

#include <math.h>
#include <string.h>

X3SndState x3_snd;

#define LEVEL_MAX 127
#define PAN_CENTRE 64
#define BEND_CENTRE 64
#define VOICE_VOLUME_FULL 0x3FFF
#define PRIORITY_DEFAULT 64
#define CENTS_PER_SEMITONE 100
#define CENTS_PER_OCTAVE 1200.0

/* The command words of the game (architecture/audio.md, "The SNDF client"). */
#define COMMAND_STOP_ALL 0xA0000100u
#define COMMAND_STOP_SLOT 0xA0001100u
#define COMMAND_PAUSE 0xA0000500u
#define COMMAND_RESUME 0xA0000600u
#define COMMAND_STEREO 0xA0000800u
#define COMMAND_MONO 0xA0000900u

/* The bits of the mix register of a core that the voices use: to the reverb, and dry. */
#define MIX_VOICES_WET 0x300u
#define MIX_VOICES_DRY 0xC00u

/* The room of the reverb. The original driver chose it itself (its module names the sound library's
 * effect call), and which room is not known. Assumption until compared with the original's sound. */
#define REVERB_ROOM ZA_REVERB_STUDIO_C

int x3_snd_log_channel(void) {
    static int channel = -1;

    if (channel < 0)
        channel = zlog_channel("x3.sound");
    return channel;
}

void x3_snd_lock(void) {
    if (x3_snd.bank != NULL)
        za_lock(x3_snd.bank);
}

void x3_snd_unlock(void) {
    if (x3_snd.bank != NULL)
        za_unlock(x3_snd.bank);
}

static int clamp_int(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}

static bool channel_valid(int channel) {
    return channel >= 1 && channel < X3_SND_CHANNELS;
}

static bool voice_active(int voice) {
    ZaVoiceInfo info;

    za_voice_info(x3_snd.bank, voice, &info);
    return info.active;
}

/* ---- The laws ---- */

/* A level of 0 to 127 as a factor of the voice volume: linear (0..127), verified against
 * PCSX2 recordings of Master.dap menu cues, field 1010 ambient loops and opening 7000. */
static double level_curve(int level) {
    return (double)level / LEVEL_MAX;
}

/* The volume of a voice: the game's channel volume, and for a note of an event stream its channel
 * volume, expression and velocity, for a tone cue layer its level, then the volume of the tone or key
 * record. Assumption until compared with the original's sound. */
static double voice_level(const X3SndVoice *v) {
    const X3SndChannel *ch = &x3_snd.channels[v->channel];
    double level = VOICE_VOLUME_FULL * level_curve(ch->volume) * level_curve(v->level) * level_curve(v->tone_volume);

    if (v->sequence) {
        const X3SndMidiChannel *m = &ch->midi[v->midi];

        level = level * level_curve(m->volume) * level_curve(m->expression);
    }
    return level;
}

/* The pan of a voice, 0 (left) to 127 (right): the game's pan (64 for the centre call), the stream
 * channel's pan around 64 and the tone's offset. Assumption until compared with the original's sound. */
static int voice_pan(const X3SndVoice *v) {
    const X3SndChannel *ch = &x3_snd.channels[v->channel];
    int pan = ch->centre ? PAN_CENTRE : ch->pan;

    if (v->sequence)
        pan += ch->midi[v->midi].pan - PAN_CENTRE;
    return clamp_int(pan + v->tone_pan, 0, LEVEL_MAX);
}

/* The two sides share the level on a quarter circle, in whole degrees as the driver's table of sines
 * in percent holds them: 0 is all left, 127 all right, the centre gives each side about 0.71 of the
 * level. In mono output both sides take the centre. Assumption until compared with the original's
 * sound. */
static void pan_law(double level, int pan, int16_t *left, int16_t *right) {
    int degrees = (x3_snd.stereo ? pan : PAN_CENTRE) * 90 / LEVEL_MAX;
    double angle = degrees * (3.14159265358979323846 / 180.0);

    *left = (int16_t)(level * cos(angle));
    *right = (int16_t)(level * sin(angle));
}

/* The pitch of a voice: the cents of its tone (or key record) and note, and a stream note's pitch
 * bend (one data byte, 64 the centre, up to the bend range in semitones), as a pitch word of the bank:
 * 0x1000 times 2 to the power cents / 1200. Assumption until compared with the original's sound. */
static uint16_t voice_pitch(const X3SndVoice *v) {
    double cents = v->cents;
    double pitch;

    if (v->sequence) {
        const X3SndMidiChannel *m = &x3_snd.channels[v->channel].midi[v->midi];

        cents += (double)((int)m->bend - BEND_CENTRE) * m->bend_range * CENTS_PER_SEMITONE / BEND_CENTRE;
    }
    pitch = ZA_PITCH_UNITY * exp2(cents / CENTS_PER_OCTAVE);
    if (pitch > ZA_PITCH_MAX)
        pitch = ZA_PITCH_MAX;
    if (pitch < 0)
        pitch = 0;
    return (uint16_t)pitch;
}

/* ---- Voices ---- */

static void voice_apply_volume(int voice) {
    const X3SndVoice *v = &x3_snd.voices[voice];
    ZaVoiceParams params;

    memset(&params, 0, sizeof(params));
    if (!v->frozen)
        pan_law(voice_level(v), voice_pan(v), &params.volume_left, &params.volume_right);
    za_voice_set(x3_snd.bank, voice, &params, ZA_VOICE_VOLUME_LEFT | ZA_VOICE_VOLUME_RIGHT);
}

static void voice_apply_pitch(int voice) {
    ZaVoiceParams params;

    memset(&params, 0, sizeof(params));
    params.pitch = x3_snd.voices[voice].frozen ? 0 : voice_pitch(&x3_snd.voices[voice]);
    za_voice_set(x3_snd.bank, voice, &params, ZA_VOICE_PITCH);
}

static void voice_release(int voice) {
    x3_snd.voices[voice].held = false;
    za_voice_key(x3_snd.bank, 0, (uint64_t)1 << voice);
}

/* Takes a voice for a note of the given priority: an idle voice first, else the one of the lowest
 * priority not above it, released voices before held ones and the oldest among equals. -1 when every
 * voice plays at a higher priority. Assumption until compared with the original's sound (the rule of
 * Episode II's driver). */
static int voice_allocate(int priority) {
    int best = -1;
    int voice;

    for (voice = 0; voice < X3_SND_VOICES; voice++) {
        if (!x3_snd.voices[voice].used || !voice_active(voice)) {
            x3_snd.voices[voice].used = false;
            return voice;
        }
    }
    for (voice = 0; voice < X3_SND_VOICES; voice++) {
        const X3SndVoice *v = &x3_snd.voices[voice];
        const X3SndVoice *b;

        if (v->priority > priority)
            continue;
        if (best < 0) {
            best = voice;
            continue;
        }
        b = &x3_snd.voices[best];
        if (v->held != b->held) {
            if (!v->held)
                best = voice;
            continue;
        }
        if (v->priority != b->priority) {
            if (v->priority < b->priority)
                best = voice;
            continue;
        }
        if ((int32_t)(v->age - b->age) < 0)
            best = voice;
    }
    return best;
}

/* Enforces a T4 key record's voice-limit group (+0x14..+0x17): while at least max_voices held
 * tone-cue voices of the same group are active, releases the oldest one (so e.g. an E.S.
 * move-stop cue in group 0 with max_voices=1 releases the looping hover voice in group 0). */
static void voice_group_limit(uint8_t group, uint8_t max_voices) {
    for (;;) {
        int count = 0;
        int oldest = -1;
        int voice;

        for (voice = 0; voice < X3_SND_VOICES; voice++) {
            const X3SndVoice *v = &x3_snd.voices[voice];

            if (!v->used || !v->held || v->sequence || !v->has_group || v->voice_group != group)
                continue;
            if (!voice_active(voice)) {
                x3_snd.voices[voice].used = false;
                x3_snd.voices[voice].held = false;
                continue;
            }
            count++;
            if (oldest < 0 || (int32_t)(v->age - x3_snd.voices[oldest].age) < 0)
                oldest = voice;
        }
        if (count < max_voices || oldest < 0)
            break;
        voice_release(oldest);
    }
}

void x3_snd_voice_start(int channel, int midi, int note, int level, int slot, int sample_slot, const X3SndTone *tone,
                        bool sequence) {
    const X3SndChannel *ch = &x3_snd.channels[channel];
    int owner = -1;
    const X3SndBankSlot *bank;
    const X3SndSample *sample;
    ZaVoiceParams params;
    X3SndVoice *v;
    int voice;

    if (tone == NULL || !tone->used)
        return;
    owner = x3_snd_bank_sample_owner(sample_slot);
    if (owner < 0)
        return;
    bank = &x3_snd.slots[owner];
    if (tone->sample >= bank->sample_count)
        return;
    sample = &bank->samples[tone->sample];
    if (sample->size < ZA_BLOCK_BYTES)
        return;
    if (!sequence && tone->has_group)
        voice_group_limit(tone->voice_group, tone->max_voices);
    voice = voice_allocate(ch->priority);
    if (voice < 0)
        return;
    v = &x3_snd.voices[voice];
    memset(v, 0, sizeof(*v));
    v->used = true;
    v->held = true;
    v->channel = (uint8_t)channel;
    v->midi = (uint8_t)midi;
    v->note = (uint8_t)note;
    v->slot = (uint8_t)slot;
    v->sample_slot = (uint8_t)owner;
    v->sequence = sequence;
    v->priority = ch->priority;
    v->level = (uint8_t)clamp_int(level, 0, LEVEL_MAX);
    v->tone_volume = tone->volume;
    v->tone_pan = tone->pan;
    v->cents = tone->tune;
    if (sequence)
        v->cents += (note - X3_SND_REFERENCE_NOTE) * CENTS_PER_SEMITONE;
    v->frozen = ch->paused;
    v->age = x3_snd.voice_age++;
    v->has_group = !sequence && tone->has_group;
    v->voice_group = tone->voice_group;

    memset(&params, 0, sizeof(params));
    params.sample_start = sample->address;
    params.loop_start = sample->address;
    params.pitch = v->frozen ? 0 : voice_pitch(v);
    if (!v->frozen)
        pan_law(voice_level(v), voice_pan(v), &params.volume_left, &params.volume_right);
    params.envelope1 = tone->envelope1;
    params.envelope2 = tone->envelope2;
    za_voice_set(x3_snd.bank, voice, &params, ZA_VOICE_ALL);
    /* Everything the driver plays is a sound effect or an ambient sound, the music is streamed. */
    za_voice_set_group(x3_snd.bank, voice, ZA_GROUP_EFFECTS);
    za_voice_key(x3_snd.bank, (uint64_t)1 << voice, 0);
}

void x3_snd_voice_note_off(int channel, int midi, int note) {
    int voice;

    for (voice = 0; voice < X3_SND_VOICES; voice++) {
        X3SndVoice *v = &x3_snd.voices[voice];

        if (v->used && v->held && v->sequence && v->channel == channel && v->midi == midi && v->note == note)
            voice_release(voice);
    }
}

void x3_snd_channel_levels(int channel, int midi) {
    int voice;

    for (voice = 0; voice < X3_SND_VOICES; voice++) {
        const X3SndVoice *v = &x3_snd.voices[voice];

        if (v->used && v->channel == channel && (midi < 0 || (v->sequence && v->midi == midi)))
            voice_apply_volume(voice);
    }
}

void x3_snd_channel_pitch(int channel, int midi) {
    int voice;

    for (voice = 0; voice < X3_SND_VOICES; voice++) {
        const X3SndVoice *v = &x3_snd.voices[voice];

        if (v->used && v->sequence && v->channel == channel && v->midi == midi)
            voice_apply_pitch(voice);
    }
}

void x3_snd_channel_release(int channel) {
    int voice;

    for (voice = 0; voice < X3_SND_VOICES; voice++) {
        const X3SndVoice *v = &x3_snd.voices[voice];

        if (v->used && v->held && v->channel == channel)
            voice_release(voice);
    }
}

/* Silences the voices whose cue belongs to the slot, or whose sample lies in its range, at once:
 * the slot's memory is about to change. */
void x3_snd_slot_silence(int slot) {
    int voice;

    for (voice = 0; voice < X3_SND_VOICES; voice++) {
        X3SndVoice *v = &x3_snd.voices[voice];
        ZaVoiceParams params;

        if (!v->used || (v->slot != slot && v->sample_slot != slot))
            continue;
        memset(&params, 0, sizeof(params));
        za_voice_set(x3_snd.bank, voice, &params, ZA_VOICE_VOLUME_LEFT | ZA_VOICE_VOLUME_RIGHT);
        za_voice_key(x3_snd.bank, 0, (uint64_t)1 << voice);
        v->used = false;
        v->held = false;
    }
}

/* Holds or frees the voices of a channel for the pause command: a held voice keeps its place in its
 * sample (pitch 0) and is silent. Assumption until compared with the original's sound (the game's
 * callers show only that ambient loops and steps stop where they are and go on after). */
static void channel_freeze(int channel, bool frozen) {
    int voice;

    for (voice = 0; voice < X3_SND_VOICES; voice++) {
        X3SndVoice *v = &x3_snd.voices[voice];

        if (!v->used || v->channel != channel || v->frozen == frozen)
            continue;
        v->frozen = frozen;
        voice_apply_pitch(voice);
        voice_apply_volume(voice);
    }
}

/* ---- Channel calls ---- */

static void channel_stop(int channel) {
    X3SndChannel *ch = &x3_snd.channels[channel];

    x3_snd_channel_release(channel);
    ch->running = false;
    ch->stream_active = false;
    ch->paused = false;
}

static void call_apply(const X3SndQueued *q) {
    X3SndChannel *ch = &x3_snd.channels[q->channel];
    int i;

    switch (q->call) {
    case X3_SND_CALL_START:
        /* A new cue on a channel ends the one it played: its program stops, its voices go on to their
         * release. */
        x3_snd_channel_release(q->channel);
        ch->running = false;
        ch->stream_active = false;
        ch->paused = false;
        ch->prepared = false;
        ch->slot = (uint8_t)q->a;
        ch->kind = (uint8_t)q->b;
        ch->group = (uint8_t)q->c;
        ch->index = (uint8_t)q->d;
        ch->prepared = x3_snd_cue_prepare(q->channel);
        break;
    case X3_SND_CALL_NOTE_ON:
        if (ch->prepared && x3_snd.slots[ch->slot].loaded && x3_snd.slots[ch->slot].generation == ch->generation)
            x3_snd_cue_start(q->channel);
        break;
    case X3_SND_CALL_KEY_OFF: channel_stop(q->channel); break;
    case X3_SND_CALL_VOLUME:
        ch->volume = (uint8_t)clamp_int(q->a, 0, LEVEL_MAX);
        x3_snd_channel_levels(q->channel, -1);
        break;
    case X3_SND_CALL_PAN:
        ch->pan = (uint8_t)clamp_int(q->a & 0xFF, 0, LEVEL_MAX);
        ch->centre = false;
        x3_snd_channel_levels(q->channel, -1);
        break;
    case X3_SND_CALL_CENTRE:
        ch->centre = true;
        x3_snd_channel_levels(q->channel, -1);
        break;
    case X3_SND_CALL_ENABLE: x3_snd.enabled[q->a & 0xFF] = (uint8_t)q->b; break;
    case X3_SND_CALL_COMMAND:
        switch (q->word) {
        case COMMAND_STOP_ALL:
            for (i = 1; i < X3_SND_CHANNELS; i++)
                channel_stop(i);
            break;
        case COMMAND_STOP_SLOT:
            for (i = 1; i < X3_SND_CHANNELS; i++) {
                if (x3_snd.channels[i].prepared && x3_snd.channels[i].slot == q->a)
                    channel_stop(i);
            }
            break;
        case COMMAND_PAUSE:
            for (i = 1; i < X3_SND_CHANNELS; i++) {
                X3SndChannel *c = &x3_snd.channels[i];

                if (c->running || c->prepared) {
                    c->paused = true;
                    channel_freeze(i, true);
                }
            }
            break;
        case COMMAND_RESUME:
            for (i = 1; i < X3_SND_CHANNELS; i++) {
                if (x3_snd.channels[i].paused) {
                    x3_snd.channels[i].paused = false;
                    channel_freeze(i, false);
                }
            }
            break;
        case COMMAND_STEREO:
        case COMMAND_MONO:
            x3_snd.stereo = q->word == COMMAND_STEREO;
            for (i = 0; i < X3_SND_VOICES; i++) {
                if (x3_snd.voices[i].used)
                    voice_apply_volume(i);
            }
            break;
        default: {
            static uint32_t logged;

            if (logged != q->word) {
                logged = q->word;
                zlog_write(x3_snd_log_channel(), ZLOG_INFO, "driver command 0x%08X (argument 0x%X) has no known effect",
                           q->word, q->b);
            }
            break;
        }
        }
        break;
    default: break;
    }
}

static int queue_push(X3SndCall call, int channel, int a, int b, int c, int d, uint32_t word) {
    X3SndQueued *q;
    int result = 0;

    x3_snd_lock();
    if (!x3_snd.started) {
        result = X3_SNDF_ERROR_NOT_STARTED;
    } else if (x3_snd.queue_count >= X3_SND_QUEUE) {
        zlog_write(x3_snd_log_channel(), ZLOG_WARN, "the driver's call queue is full, a call is dropped");
        result = -1;
    } else {
        q = &x3_snd.queue[(x3_snd.queue_head + x3_snd.queue_count) % X3_SND_QUEUE];
        q->call = (uint8_t)call;
        q->channel = (uint8_t)channel;
        q->a = a;
        q->b = b;
        q->c = c;
        q->d = d;
        q->word = word;
        x3_snd.queue_count++;
    }
    x3_snd_unlock();
    return result;
}

static void queue_apply(int limit) {
    while (x3_snd.queue_count > 0 && limit-- > 0) {
        X3SndQueued q = x3_snd.queue[x3_snd.queue_head];

        x3_snd.queue_head = (x3_snd.queue_head + 1) % X3_SND_QUEUE;
        x3_snd.queue_count--;
        call_apply(&q);
    }
}

/* Applies every call queued so far: before a bank operation, which the port does at once, so that the
 * calls the game made before it keep their order. Under the lock. */
void x3_snd_queue_flush(void) {
    queue_apply(X3_SND_QUEUE);
}

void x3_sndf_drain(void) {
    if (x3_snd.bank == NULL)
        return;
    x3_snd_lock();
    queue_apply(X3_SND_DRAIN_COMMANDS);
    x3_snd_unlock();
}

int x3_sndf_channel_start(int channel, int slot, int kind, int group, int index) {
    if (!channel_valid(channel) || slot < 0 || slot >= X3_SND_BANK_SLOTS)
        return X3_SNDF_ERROR_ARGUMENT;
    return queue_push(X3_SND_CALL_START, channel, slot, kind, group, index, 0);
}

int x3_sndf_note_on(int channel) {
    return channel_valid(channel) ? queue_push(X3_SND_CALL_NOTE_ON, channel, 0, 0, 0, 0, 0) : X3_SNDF_ERROR_ARGUMENT;
}

int x3_sndf_key_off(int channel) {
    return channel_valid(channel) ? queue_push(X3_SND_CALL_KEY_OFF, channel, 0, 0, 0, 0, 0) : X3_SNDF_ERROR_ARGUMENT;
}

int x3_sndf_volume(int channel, int volume) {
    return channel_valid(channel) ? queue_push(X3_SND_CALL_VOLUME, channel, volume, 0, 0, 0, 0) : X3_SNDF_ERROR_ARGUMENT;
}

int x3_sndf_pan(int channel, int pan) {
    return channel_valid(channel) ? queue_push(X3_SND_CALL_PAN, channel, pan, 0, 0, 0, 0) : X3_SNDF_ERROR_ARGUMENT;
}

int x3_sndf_centre(int channel) {
    return channel_valid(channel) ? queue_push(X3_SND_CALL_CENTRE, channel, 0, 0, 0, 0, 0) : X3_SNDF_ERROR_ARGUMENT;
}

int x3_sndf_enable(int number, int state) {
    if (number == 0)
        return X3_SNDF_ERROR_ARGUMENT;
    /* The original sent the state 1 as it is and any other value as 2. */
    return queue_push(X3_SND_CALL_ENABLE, 0, number, state == 1 ? 1 : 2, 0, 0, 0);
}

void x3_sndf_command(int target, uint32_t word, int argument) {
    queue_push(X3_SND_CALL_COMMAND, 0, target, argument, 0, 0, word);
}

void x3_sndf_upload_block(uint32_t word, int argument) {
    zlog_write(x3_snd_log_channel(), ZLOG_DEBUG, "driver block 0x%08X, 0x%X accepted", word, argument);
}

int x3_sndf_playing(int channel) {
    int playing = 0;
    int voice;
    int i;

    if (!channel_valid(channel) || x3_snd.bank == NULL)
        return 0;
    x3_snd_lock();
    if (x3_snd_cue_running(channel))
        playing = 1;
    for (voice = 0; voice < X3_SND_VOICES && !playing; voice++) {
        if (x3_snd.voices[voice].used && x3_snd.voices[voice].channel == channel && voice_active(voice))
            playing = 1;
    }
    for (i = 0; i < x3_snd.queue_count && !playing; i++) {
        const X3SndQueued *q = &x3_snd.queue[(x3_snd.queue_head + i) % X3_SND_QUEUE];

        if (q->call == X3_SND_CALL_NOTE_ON && q->channel == channel)
            playing = 1;
    }
    x3_snd_unlock();
    return playing;
}

/* ---- Setup and the cores ---- */

void x3_sndf_setup(uint32_t table_work_bytes, uint32_t sample_area_bytes) {
    x3_snd_lock();
    x3_snd.table_work_bytes = table_work_bytes;
    x3_snd.sample_area_bytes = sample_area_bytes;
    x3_snd_unlock();
}

void x3_sndf_start(void) {
    x3_snd_lock();
    x3_snd.started = x3_snd.bank != NULL;
    x3_snd_unlock();
}

static void reverb_apply(int core) {
    ZaReverbParams params;
    bool wet = (x3_snd.mix_bits[core] & MIX_VOICES_WET) != 0;

    memset(&params, 0, sizeof(params));
    params.type = REVERB_ROOM;
    params.depth_left = x3_snd.effect_return[core][0];
    params.depth_right = x3_snd.effect_return[core][1];
    za_reverb_set(x3_snd.bank, core, &params);
    za_reverb_enable(x3_snd.bank, core, wet);
}

void x3_snd_effect_return_write(int core, int side, int value) {
    if (core < 0 || core >= ZA_CORES || side < 0 || side > 1 || x3_snd.bank == NULL)
        return;
    x3_snd_lock();
    /* The register is 16 bits wide: a level of 127 times 0x102 (0x80FE) reads as a negative depth, an
     * inverted reverb, as on the console. No preset of the game reaches it. */
    x3_snd.effect_return[core][side] = (int16_t)(uint16_t)value;
    reverb_apply(core);
    x3_snd_unlock();
}

int x3_snd_effect_return_read(int core, int side) {
    if (core < 0 || core >= ZA_CORES || side < 0 || side > 1)
        return 0;
    return (uint16_t)x3_snd.effect_return[core][side];
}

void x3_snd_core_mix(int core, uint32_t bits) {
    if (core < 0 || core >= ZA_CORES || x3_snd.bank == NULL)
        return;
    x3_snd_lock();
    x3_snd.mix_bits[core] = bits;
    za_core_switches(x3_snd.bank, core, 0, 0, (bits & MIX_VOICES_WET) ? 0xFFFFFF : 0, (bits & MIX_VOICES_DRY) ? 0xFFFFFF : 0);
    reverb_apply(core);
    x3_snd_unlock();
}

/* ---- The tick ---- */

static void voices_tick(void) {
    int voice;

    for (voice = 0; voice < X3_SND_VOICES; voice++) {
        X3SndVoice *v = &x3_snd.voices[voice];

        if (v->used && !voice_active(voice)) {
            v->used = false;
            v->held = false;
        }
    }
}

/* Runs inside za_bank_render with the bank's mutex held. */
static void driver_tick(void *user) {
    (void)user;
    x3_snd_sequences_tick();
    voices_tick();
}

/* ---- Start and stop ---- */

static void state_reset(void) {
    int channel;

    memset(&x3_snd, 0, sizeof(x3_snd));
    x3_snd.stereo = true;
    for (channel = 0; channel < X3_SND_CHANNELS; channel++) {
        x3_snd.channels[channel].volume = LEVEL_MAX;
        x3_snd.channels[channel].pan = PAN_CENTRE;
        x3_snd.channels[channel].centre = true;
        x3_snd.channels[channel].priority = PRIORITY_DEFAULT;
        x3_snd_midi_defaults(&x3_snd.channels[channel]);
    }
}

int x3_snd_init_with_bank(ZaBank *bank) {
    int core;

    if (bank == NULL || za_bank_voice_count(bank) < X3_SND_VOICES)
        return -1;
    if (x3_snd.bank != NULL)
        x3_snd_shutdown();
    state_reset();
    x3_snd.scope = zmem_scope_open(ZMEM_PROCESS, "x3 sound");
    za_lock(bank);
    x3_snd.bank = bank;
    for (core = 0; core < ZA_CORES; core++)
        za_core_switches(bank, core, 0, 0, 0, 0xFFFFFF);
    za_bank_set_tick(bank, X3_SND_TICK_FRAMES, driver_tick, NULL);
    za_unlock(bank);
    return 0;
}

int x3_snd_init(void) {
    ZaBank *bank;

    if (x3_snd.bank != NULL)
        return 0;
    bank = za_bank_create(ZA_SOUND_MEMORY_SIZE, X3_SND_VOICES);
    if (bank == NULL) {
        zlog_write(x3_snd_log_channel(), ZLOG_ERROR, "the voice bank cannot be created");
        return -1;
    }
    if (x3_snd_init_with_bank(bank) != 0) {
        za_bank_destroy(bank);
        return -1;
    }
    x3_snd.owns_bank = true;
    x3_snd.device = za_dev_open(bank);
    if (x3_snd.device == NULL)
        zlog_write(x3_snd_log_channel(), ZLOG_WARN, "no sound output, the game runs silent");
    return 0;
}

void x3_snd_shutdown(void) {
    ZaBank *bank = x3_snd.bank;
    int voice;

    if (bank == NULL)
        return;
    x3_snd_streams_shutdown();
    za_lock(bank);
    za_bank_set_tick(bank, 0, NULL, NULL);
    for (voice = 0; voice < X3_SND_VOICES; voice++) {
        ZaVoiceParams params;

        memset(&params, 0, sizeof(params));
        za_voice_set(bank, voice, &params, ZA_VOICE_VOLUME_LEFT | ZA_VOICE_VOLUME_RIGHT);
    }
    za_voice_key(bank, 0, ~(uint64_t)0 >> (64 - X3_SND_VOICES));
    za_unlock(bank);
    if (x3_snd.device != NULL)
        za_dev_close(x3_snd.device);
    x3_snd_banks_shutdown();
    if (x3_snd.owns_bank)
        za_bank_destroy(bank);
    if (x3_snd.scope != NULL)
        zmem_scope_close(x3_snd.scope);
    state_reset();
}

ZaBank *x3_snd_bank(void) {
    return x3_snd.bank;
}

void x3_snd_update(void) {
    x3_snd_streams_update();
}
