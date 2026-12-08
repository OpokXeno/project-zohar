/* The sound driver of x2_sound.h: start and stop, units and channels, MIDI messages, the voices
 * and the way from a note to a sound.
 *
 * From a note to a sound (formats/sound.md):
 *   1. The channel's bank select names the bank slot, a .vsf and .prj pair.
 *   2. The channel's program maps the note to a key. 0xFFFF in the map is a silent note.
 *   3. Layer 1 of the key always plays; layer 2 plays when its sample index is not 0. A layer
 *      over a placeholder sample plays nothing.
 *   4. The layer's sample gives the place in sound memory and the pitch; the layer gives the
 *      envelope words, the volume, the pan and the tuning.
 *   5. The flags of the ADPCM blocks decide whether the voice loops or ends by itself; the bank
 *      follows them.
 *
 * Levels. A voice's volume is the product of the layer volume, the velocity, the channel volume
 * and expression, the unit volume and the program volume, each out of 127 and each squared (the
 * original driver module's curve), times full scale of a voice volume word (0x3FFF). The pan of
 * the layer and the pan of the channel add (64 is the centre of both). The pan shares the level
 * between the sides on a quarter circle: all left at 0 and 1, all right at 127, 0.7071 of the level
 * on each side at the centre. In mono output both sides take the centre.
 *
 * Pitch. The voice starts from the sample's pitch value. A key that follows the note moves it by
 * the distance of the note from the sample's root key; the coarse tune adds semitones, the fine
 * tune 1/64 semitone each; pitch bend adds up to its range in semitones (2 at the start) and
 * modulation a vibrato of up to half a semitone at 5.5 Hz. */
#include "x2_sound_internal.h"

#include "zohar/zlog.h"

#include <math.h>
#include <string.h>

X2SndState x2_snd;

#define LEVEL_MAX 127
#define PAN_CENTRE 64
#define BEND_CENTRE 0x2000
#define BEND_RANGE_DEFAULT 2
#define PRIORITY_DEFAULT 64
#define VOICE_VOLUME_FULL 0x3FFF
#define REVERB_DEPTH_FULL 0x7FFF
#define TUNE_STEPS_PER_SEMITONE 64
#define TUNE_STEPS_PER_OCTAVE (12 * TUNE_STEPS_PER_SEMITONE)
#define VIBRATO_RATE_HZ 5.5
#define VIBRATO_DEPTH_STEPS 32 /* half a semitone at modulation 127 */
#define PARAMETER_NONE 0x7F

/* Controllers. */
#define CC_BANK 0
#define CC_MODULATION 1
#define CC_DATA_ENTRY 6
#define CC_VOLUME 7
#define CC_PAN 10
#define CC_EXPRESSION 11
#define CC_REVERB 91
#define CC_NRPN_LSB 98
#define CC_NRPN_MSB 99
#define CC_RPN_LSB 100
#define CC_RPN_MSB 101
#define CC_ALL_SOUND_OFF 120
#define CC_ALL_NOTES_OFF 123

/* The parameters of the effect unit, as the songs number them (non-registered, MSB/LSB). */
#define FX_PARAMETER_MODE_MSB 2
#define FX_PARAMETER_MSB 3
#define FX_PARAMETER_BASE_LSB 16 /* 2/16 mode, 3/16 depth, 3/17 pan, 3/18 delay, 3/19 feedback */

static int log_channel(void) {
    static int channel = -1;

    if (channel < 0)
        channel = zlog_channel("x2.sound");
    return channel;
}

void x2_snd_lock(void) {
    if (x2_snd.bank != NULL)
        za_lock(x2_snd.bank);
}

void x2_snd_unlock(void) {
    if (x2_snd.bank != NULL)
        za_unlock(x2_snd.bank);
}

static bool unit_valid(int unit) {
    return unit >= 0 && unit < X2_SND_UNITS;
}

static bool channel_valid(int channel) {
    return channel >= 0 && channel < X2_SND_CHANNELS;
}

static int clamp_int(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}

/* ---- Voices ---- */

static bool voice_active(int voice) {
    ZaVoiceInfo info;

    za_voice_info(x2_snd.bank, voice, &info);
    return info.active;
}

/* The driver's volume curve: each level of 0 to 127 enters a voice's volume as its square (the
 * Pow2Curve table of the original driver module, 32767 * (n / 127)^2). */
static double level_curve(int level) {
    double x = (double)level / LEVEL_MAX;

    return x * x;
}

static void voice_levels(const X2SndVoice *v, int16_t *left, int16_t *right) {
    const X2SndChannel *ch = &x2_snd.units[v->unit].channels[v->channel];
    double level = VOICE_VOLUME_FULL * level_curve(v->layer_volume) * level_curve(v->velocity) *
                   level_curve(v->program_volume) * level_curve(ch->volume) * level_curve(ch->expression) *
                   level_curve(x2_snd.units[v->unit].volume);
    /* The pan of the layer, the channel and the unit (64) add; 0 and 1 are all left, 127 all right. In
     * mono output the driver takes the centre. The two sides share the level with the angle of a
     * quarter circle (the PanCurve table: cos and sin, 0.7071 each at the centre). */
    int pan = x2_snd.stereo ? clamp_int(v->layer_pan + ch->pan - PAN_CENTRE, 0, LEVEL_MAX) : PAN_CENTRE;
    double angle = (pan <= 1 ? 0 : (pan - 1) / (double)(LEVEL_MAX - 1)) * (3.14159265358979323846 / 2);

    *left = (int16_t)(level * cos(angle));
    *right = (int16_t)(level * sin(angle));
}

static uint16_t voice_pitch(const X2SndVoice *v) {
    const X2SndChannel *ch = &x2_snd.units[v->unit].channels[v->channel];
    double steps = v->tune;
    double pitch;

    steps += (double)((int)ch->bend - BEND_CENTRE) * ch->bend_range * TUNE_STEPS_PER_SEMITONE / BEND_CENTRE;
    if (ch->modulation != 0) {
        double seconds = (double)x2_snd.lfo_frames / ZA_OUTPUT_RATE;

        steps += sin(2.0 * 3.14159265358979323846 * VIBRATO_RATE_HZ * seconds) * VIBRATO_DEPTH_STEPS *
                 ch->modulation / LEVEL_MAX;
    }
    pitch = v->sample_pitch * exp2(steps / TUNE_STEPS_PER_OCTAVE);
    if (pitch > ZA_PITCH_MAX)
        pitch = ZA_PITCH_MAX;
    if (pitch < 0)
        pitch = 0;
    return (uint16_t)pitch;
}

static void voice_apply_volume(int voice) {
    ZaVoiceParams params;

    memset(&params, 0, sizeof(params));
    voice_levels(&x2_snd.voices[voice], &params.volume_left, &params.volume_right);
    za_voice_set(x2_snd.bank, voice, &params, ZA_VOICE_VOLUME_LEFT | ZA_VOICE_VOLUME_RIGHT);
}

static void voice_apply_pitch(int voice) {
    ZaVoiceParams params;

    memset(&params, 0, sizeof(params));
    params.pitch = voice_pitch(&x2_snd.voices[voice]);
    za_voice_set(x2_snd.bank, voice, &params, ZA_VOICE_PITCH);
}

static void switches_apply(int core) {
    za_core_switches(x2_snd.bank, core, 0, 0, x2_snd.reverb_send[core], 0xFFFFFF);
}

static void voice_apply_reverb(int voice) {
    const X2SndVoice *v = &x2_snd.voices[voice];
    int core = voice / ZA_VOICES_PER_CORE;
    uint32_t bit = 1u << (voice % ZA_VOICES_PER_CORE);
    uint32_t before = x2_snd.reverb_send[core];

    if (v->used && x2_snd.units[v->unit].channels[v->channel].reverb != 0)
        x2_snd.reverb_send[core] |= bit;
    else
        x2_snd.reverb_send[core] &= ~bit;
    if (x2_snd.reverb_send[core] != before)
        switches_apply(core);
}

/* Silences a voice at once: its volume goes to 0 and it is released. */
static void voice_silence(int voice) {
    ZaVoiceParams params;

    memset(&params, 0, sizeof(params));
    za_voice_set(x2_snd.bank, voice, &params, ZA_VOICE_VOLUME_LEFT | ZA_VOICE_VOLUME_RIGHT);
    za_voice_key(x2_snd.bank, 0, (uint64_t)1 << voice);
    x2_snd.voices[voice].held = false;
    x2_snd.voices[voice].used = false;
    voice_apply_reverb(voice);
}

static void voice_release(int voice) {
    x2_snd.voices[voice].held = false;
    za_voice_key(x2_snd.bank, 0, (uint64_t)1 << voice);
}

/* Takes a voice for a note of the given priority: an idle voice first, else the one of the lowest
 * priority not above it, released voices before held ones and the oldest among equals. -1 when
 * every voice plays at a higher priority. */
static int voice_allocate(int priority) {
    int best = -1;
    int voice;

    for (voice = 0; voice < X2_SND_VOICES; voice++) {
        if (!x2_snd.voices[voice].used || !voice_active(voice)) {
            x2_snd.voices[voice].used = false;
            return voice;
        }
    }
    for (voice = 0; voice < X2_SND_VOICES; voice++) {
        const X2SndVoice *v = &x2_snd.voices[voice];
        const X2SndVoice *b;

        if (v->priority > priority)
            continue;
        if (best < 0) {
            best = voice;
            continue;
        }
        b = &x2_snd.voices[best];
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

/* Starts one layer of a key. */
static void layer_start(int unit, int channel, int note, int velocity, int slot, const X2SndProgram *program,
                        const X2SndLayer *layer, int layer_index, int player) {
    const X2SndBankSlot *bank = &x2_snd.slots[slot];
    const X2SndChannel *ch = &x2_snd.units[unit].channels[channel];
    const X2SndSample *sample;
    ZaVoiceParams params;
    X2SndVoice *v;
    int voice;

    if (layer->sample >= bank->sample_count)
        return;
    sample = &bank->samples[layer->sample];
    if (sample->silent || sample->size < ZA_BLOCK_BYTES)
        return;
    voice = voice_allocate(ch->priority);
    if (voice < 0)
        return;
    v = &x2_snd.voices[voice];
    memset(v, 0, sizeof(*v));
    v->used = true;
    v->held = true;
    v->one_shot = layer->one_shot != 0;
    v->unit = (uint8_t)unit;
    v->channel = (uint8_t)channel;
    v->note = (uint8_t)note;
    v->slot = (uint8_t)slot;
    v->layer = (uint8_t)layer_index;
    v->player = (int8_t)player;
    v->priority = ch->priority;
    v->velocity = (uint8_t)velocity;
    v->layer_volume = layer->volume;
    v->layer_pan = layer->pan;
    v->program_volume = program->volume;
    v->sample_pitch = sample->pitch;
    v->tune = (layer->key_follow != 0 ? (note - sample->root_key) * TUNE_STEPS_PER_SEMITONE : 0) +
              layer->coarse_tune * TUNE_STEPS_PER_SEMITONE + layer->fine_tune;
    v->age = x2_snd.voice_age++;

    memset(&params, 0, sizeof(params));
    params.sample_start = sample->address;
    params.loop_start = sample->address;
    params.pitch = voice_pitch(v);
    voice_levels(v, &params.volume_left, &params.volume_right);
    params.envelope1 = layer->envelope1;
    params.envelope2 = layer->envelope2;
    za_voice_set(x2_snd.bank, voice, &params, ZA_VOICE_ALL);
    /* The mix group: unit 0 plays the music, units 1 to 4 the sound effects (x2_sound.h). */
    za_voice_set_group(x2_snd.bank, voice, unit == 0 ? ZA_GROUP_MUSIC : ZA_GROUP_EFFECTS);
    voice_apply_reverb(voice);
    za_voice_key(x2_snd.bank, (uint64_t)1 << voice, 0);
}

static void note_off(int unit, int channel, int note) {
    int voice;

    for (voice = 0; voice < X2_SND_VOICES; voice++) {
        X2SndVoice *v = &x2_snd.voices[voice];

        if (!v->used || !v->held || v->unit != unit || v->channel != channel || v->note != note)
            continue;
        v->held = false;
        /* A one-shot key plays to its end. */
        if (!v->one_shot)
            voice_release(voice);
    }
}

static void note_on(int unit, int channel, int note, int velocity, int player) {
    const X2SndChannel *ch = &x2_snd.units[unit].channels[channel];
    const X2SndBankSlot *bank;
    const X2SndProgram *program;
    const X2SndKey *key;
    uint16_t key_index;
    int voice;

    if (velocity == 0) {
        note_off(unit, channel, note);
        return;
    }
    /* A new note cuts the same note of the same channel. */
    for (voice = 0; voice < X2_SND_VOICES; voice++) {
        const X2SndVoice *v = &x2_snd.voices[voice];

        if (v->used && v->unit == unit && v->channel == channel && v->note == note)
            voice_release(voice);
    }
    if (ch->bank >= X2_SND_BANK_SLOTS)
        return;
    bank = &x2_snd.slots[ch->bank];
    if (!bank->has_samples || !bank->has_project || ch->program >= bank->program_count)
        return;
    program = &bank->programs[ch->program];
    key_index = program->note_map[note];
    if (key_index == X2_SND_NOTE_SILENT || key_index >= bank->key_count)
        return;
    key = &bank->keys[key_index];
    layer_start(unit, channel, note, velocity, ch->bank, program, &key->layer[0], 0, player);
    if (key->layer[1].sample != 0)
        layer_start(unit, channel, note, velocity, ch->bank, program, &key->layer[1], 1, player);
}

void x2_snd_release_player(int player) {
    int voice;

    for (voice = 0; voice < X2_SND_VOICES; voice++) {
        X2SndVoice *v = &x2_snd.voices[voice];

        if (v->used && v->held && v->player == player) {
            v->held = false;
            if (!v->one_shot)
                voice_release(voice);
        }
    }
}

/* ---- The effect unit ---- */

static void effect_apply(void) {
    const X2SndEffect *e = &x2_snd.effect;
    ZaReverbParams params;
    int32_t depth;
    int core;

    if (x2_snd.bank == NULL)
        return;
    memset(&params, 0, sizeof(params));
    params.type = e->type >= 0 && e->type < ZA_REVERB_TYPE_COUNT ? e->type : ZA_REVERB_OFF;
    depth = (int32_t)REVERB_DEPTH_FULL * e->level * e->depth / (LEVEL_MAX * LEVEL_MAX);
    params.depth_left = (int16_t)(e->pan <= PAN_CENTRE ? depth : depth * (LEVEL_MAX - e->pan) / (LEVEL_MAX - PAN_CENTRE));
    params.depth_right = (int16_t)(e->pan >= PAN_CENTRE ? depth : depth * e->pan / PAN_CENTRE);
    params.delay = e->delay;
    params.feedback = e->feedback;
    for (core = 0; core < ZA_CORES; core++) {
        za_reverb_set(x2_snd.bank, core, &params);
        za_reverb_enable(x2_snd.bank, core, params.type != ZA_REVERB_OFF);
    }
}

static void effect_parameter(int msb, int lsb, int value) {
    X2SndEffect *e = &x2_snd.effect;

    if (msb == FX_PARAMETER_MODE_MSB && lsb == FX_PARAMETER_BASE_LSB) {
        if (value < ZA_REVERB_TYPE_COUNT)
            e->type = value;
    } else if (msb == FX_PARAMETER_MSB && lsb == FX_PARAMETER_BASE_LSB) {
        e->depth = (uint8_t)value;
    } else if (msb == FX_PARAMETER_MSB && lsb == FX_PARAMETER_BASE_LSB + 1) {
        e->pan = (uint8_t)value;
    } else if (msb == FX_PARAMETER_MSB && lsb == FX_PARAMETER_BASE_LSB + 2) {
        e->delay = (uint8_t)value;
    } else if (msb == FX_PARAMETER_MSB && lsb == FX_PARAMETER_BASE_LSB + 3) {
        e->feedback = (uint8_t)value;
    } else {
        return;
    }
    effect_apply();
}

/* ---- Channels and messages ---- */

static void channel_defaults(X2SndChannel *ch) {
    uint8_t priority = ch->priority;

    memset(ch, 0, sizeof(*ch));
    ch->volume = LEVEL_MAX;
    ch->expression = LEVEL_MAX;
    ch->pan = PAN_CENTRE;
    ch->bend = BEND_CENTRE;
    ch->bend_range = BEND_RANGE_DEFAULT;
    ch->parameter_msb = PARAMETER_NONE;
    ch->parameter_lsb = PARAMETER_NONE;
    ch->priority = priority;
}

typedef enum ChannelUpdate { UPDATE_VOLUME, UPDATE_PITCH, UPDATE_REVERB } ChannelUpdate;

static void channel_update(int unit, int channel, ChannelUpdate what) {
    int voice;

    for (voice = 0; voice < X2_SND_VOICES; voice++) {
        const X2SndVoice *v = &x2_snd.voices[voice];

        if (!v->used || v->unit != unit || v->channel != channel)
            continue;
        if (what == UPDATE_VOLUME)
            voice_apply_volume(voice);
        else if (what == UPDATE_PITCH)
            voice_apply_pitch(voice);
        else
            voice_apply_reverb(voice);
    }
}

static void data_entry(int unit, int channel, int value) {
    X2SndChannel *ch = &x2_snd.units[unit].channels[channel];

    if (ch->parameter_registered) {
        if (ch->parameter_msb == 0 && ch->parameter_lsb == 0) {
            ch->bend_range = (uint8_t)value;
            channel_update(unit, channel, UPDATE_PITCH);
        }
        return;
    }
    effect_parameter(ch->parameter_msb, ch->parameter_lsb, value);
}

static void control_change(int unit, int channel, int controller, int value) {
    X2SndChannel *ch = &x2_snd.units[unit].channels[channel];
    int voice;

    switch (controller) {
    case CC_BANK: ch->bank = (uint8_t)value; break;
    case CC_MODULATION:
        ch->modulation = (uint8_t)value;
        channel_update(unit, channel, UPDATE_PITCH);
        break;
    case CC_DATA_ENTRY: data_entry(unit, channel, value); break;
    case CC_VOLUME:
        ch->volume = (uint8_t)value;
        channel_update(unit, channel, UPDATE_VOLUME);
        break;
    case CC_PAN:
        ch->pan = (uint8_t)value;
        channel_update(unit, channel, UPDATE_VOLUME);
        break;
    case CC_EXPRESSION:
        ch->expression = (uint8_t)value;
        channel_update(unit, channel, UPDATE_VOLUME);
        break;
    case CC_REVERB:
        ch->reverb = (uint8_t)value;
        channel_update(unit, channel, UPDATE_REVERB);
        break;
    case CC_NRPN_LSB:
        ch->parameter_lsb = (uint8_t)value;
        ch->parameter_registered = false;
        break;
    case CC_NRPN_MSB:
        ch->parameter_msb = (uint8_t)value;
        ch->parameter_registered = false;
        break;
    case CC_RPN_LSB:
        ch->parameter_lsb = (uint8_t)value;
        ch->parameter_registered = true;
        break;
    case CC_RPN_MSB:
        ch->parameter_msb = (uint8_t)value;
        ch->parameter_registered = true;
        break;
    case CC_ALL_SOUND_OFF:
        for (voice = 0; voice < X2_SND_VOICES; voice++) {
            const X2SndVoice *v = &x2_snd.voices[voice];

            if (v->used && v->unit == unit && v->channel == channel)
                voice_silence(voice);
        }
        break;
    case CC_ALL_NOTES_OFF:
        for (voice = 0; voice < X2_SND_VOICES; voice++) {
            const X2SndVoice *v = &x2_snd.voices[voice];

            if (v->used && v->held && v->unit == unit && v->channel == channel)
                voice_release(voice);
        }
        break;
    default: break; /* portamento, controller 27 and the others have no effect */
    }
}

void x2_snd_dispatch(int unit, int status, int data1, int data2, int player) {
    int channel = status & 0x0F;
    X2SndChannel *ch;

    if (x2_snd.bank == NULL || !unit_valid(unit))
        return;
    ch = &x2_snd.units[unit].channels[channel];
    data1 &= 0x7F;
    data2 &= 0x7F;
    switch (status & 0xF0) {
    case 0x80: note_off(unit, channel, data1); break;
    case 0x90: note_on(unit, channel, data1, data2, player); break;
    case 0xB0: control_change(unit, channel, data1, data2); break;
    case 0xC0: ch->program = (uint8_t)data1; break;
    case 0xE0:
        ch->bend = (uint16_t)(data1 | (data2 << 7));
        channel_update(unit, channel, UPDATE_PITCH);
        break;
    default: break; /* key and channel pressure are not used */
    }
}

void x2_snd_midi(int unit, uint32_t message) {
    x2_snd_lock();
    x2_snd_dispatch(unit, (int)X2_SND_MIDI_STATUS(message), (int)X2_SND_MIDI_DATA1(message),
                    (int)X2_SND_MIDI_DATA2(message), -1);
    x2_snd_unlock();
}

int x2_snd_midi_queue(int unit, uint32_t message) {
    int result = -1;

    x2_snd_lock();
    if (x2_snd.queue_count < X2_SND_BATCH_MESSAGES && unit_valid(unit)) {
        x2_snd.queue[x2_snd.queue_count].unit = (uint8_t)unit;
        x2_snd.queue[x2_snd.queue_count].message = message;
        x2_snd.queue_count++;
        result = 0;
    }
    x2_snd_unlock();
    return result;
}

void x2_snd_midi_flush(void) {
    int i;

    x2_snd_lock();
    for (i = 0; i < x2_snd.queue_count; i++) {
        uint32_t message = x2_snd.queue[i].message;

        x2_snd_dispatch(x2_snd.queue[i].unit, (int)X2_SND_MIDI_STATUS(message), (int)X2_SND_MIDI_DATA1(message),
                        (int)X2_SND_MIDI_DATA2(message), -1);
    }
    x2_snd.queue_count = 0;
    x2_snd_unlock();
}

void x2_snd_channel_reset(int unit, int channel) {
    if (!unit_valid(unit) || !channel_valid(channel))
        return;
    x2_snd_lock();
    channel_defaults(&x2_snd.units[unit].channels[channel]);
    if (x2_snd.bank != NULL) {
        channel_update(unit, channel, UPDATE_VOLUME);
        channel_update(unit, channel, UPDATE_PITCH);
        channel_update(unit, channel, UPDATE_REVERB);
    }
    x2_snd_unlock();
}

void x2_snd_set_channel_priority(int unit, int channel, int priority) {
    if (!unit_valid(unit) || !channel_valid(channel))
        return;
    x2_snd_lock();
    x2_snd.units[unit].channels[channel].priority = (uint8_t)clamp_int(priority, 0, LEVEL_MAX);
    x2_snd_unlock();
}

/* ---- Units and output ---- */

void x2_snd_set_unit_volume(int unit, int level) {
    int voice;

    if (!unit_valid(unit))
        return;
    x2_snd_lock();
    x2_snd.units[unit].volume = (uint8_t)clamp_int(level, 0, LEVEL_MAX);
    if (x2_snd.bank != NULL) {
        for (voice = 0; voice < X2_SND_VOICES; voice++) {
            if (x2_snd.voices[voice].used && x2_snd.voices[voice].unit == unit)
                voice_apply_volume(voice);
        }
    }
    x2_snd_unlock();
}

/* The game uses effect unit 1. The bank has one reverb per core and the driver's voices are on
 * both cores, so that effect unit sets both; other numbers have nothing to drive. */
#define EFFECT_UNIT 1

void x2_snd_set_effect_volume(int effect, int level) {
    if (effect != EFFECT_UNIT)
        return;
    x2_snd_lock();
    x2_snd.effect.level = (uint8_t)clamp_int(level, 0, LEVEL_MAX);
    effect_apply();
    x2_snd_unlock();
}

void x2_snd_set_effect_type(int effect, int type) {
    if (effect != EFFECT_UNIT)
        return;
    x2_snd_lock();
    x2_snd.effect.type = type >= 0 && type < ZA_REVERB_TYPE_COUNT ? type : ZA_REVERB_OFF;
    effect_apply();
    x2_snd_unlock();
}

void x2_snd_set_stereo(int stereo) {
    int voice;

    x2_snd_lock();
    x2_snd.stereo = stereo != 0;
    if (x2_snd.bank != NULL) {
        for (voice = 0; voice < X2_SND_VOICES; voice++) {
            if (x2_snd.voices[voice].used)
                voice_apply_volume(voice);
        }
    }
    x2_snd_unlock();
}

void x2_snd_all_sound_off(void) {
    int voice;

    if (x2_snd.bank == NULL)
        return;
    x2_snd_lock();
    for (voice = 0; voice < X2_SND_VOICES; voice++) {
        if (x2_snd.voices[voice].used)
            voice_silence(voice);
    }
    x2_snd_unlock();
}

void x2_snd_all_sound_off_except_voice(int unit, int slot, int note) {
    int voice;

    if (x2_snd.bank == NULL)
        return;
    x2_snd_lock();
    for (voice = 0; voice < X2_SND_VOICES; voice++) {
        const X2SndVoice *v = &x2_snd.voices[voice];

        if (!v->used)
            continue;
        if (v->player < 0 && v->unit == unit && v->slot == slot && v->note == note)
            continue;
        voice_silence(voice);
    }
    x2_snd_unlock();
}

/* ---- The tick ---- */

static void voices_tick(void) {
    int voice;

    for (voice = 0; voice < X2_SND_VOICES; voice++) {
        X2SndVoice *v = &x2_snd.voices[voice];

        if (!v->used)
            continue;
        if (!voice_active(voice)) {
            v->used = false;
            v->held = false;
            voice_apply_reverb(voice);
            continue;
        }
        if (x2_snd.units[v->unit].channels[v->channel].modulation != 0)
            voice_apply_pitch(voice);
    }
}

/* Runs inside za_bank_render with the bank's mutex held. */
static void driver_tick(void *user) {
    (void)user;
    x2_snd.lfo_frames += X2_SND_TICK_FRAMES;
    x2_snd_sequences_tick(X2_SND_TICK_FRAMES);
    voices_tick();
}

static void tick_start(void) {
    za_bank_set_tick(x2_snd.bank, X2_SND_TICK_FRAMES, driver_tick, NULL);
}

void x2_snd_suspend(void) {
    if (x2_snd.bank == NULL)
        return;
    x2_snd_lock();
    x2_snd_sequence_stop_all();
    x2_snd_all_sound_off();
    za_bank_set_tick(x2_snd.bank, 0, NULL, NULL);
    x2_snd.suspended = true;
    x2_snd_unlock();
}

void x2_snd_resume(void) {
    if (x2_snd.bank == NULL)
        return;
    x2_snd_lock();
    if (x2_snd.suspended)
        tick_start();
    x2_snd.suspended = false;
    x2_snd_unlock();
}

/* ---- Start and stop ---- */

static void state_reset(void) {
    int unit;
    int channel;

    memset(&x2_snd, 0, sizeof(x2_snd));
    x2_snd.stereo = true;
    x2_snd.effect.depth = LEVEL_MAX;
    x2_snd.effect.pan = PAN_CENTRE;
    for (unit = 0; unit < X2_SND_UNITS; unit++) {
        x2_snd.units[unit].volume = LEVEL_MAX;
        for (channel = 0; channel < X2_SND_CHANNELS; channel++) {
            x2_snd.units[unit].channels[channel].priority = PRIORITY_DEFAULT;
            channel_defaults(&x2_snd.units[unit].channels[channel]);
        }
    }
}

int x2_snd_init_with_bank(ZaBank *bank) {
    int core;

    if (bank == NULL || za_bank_voice_count(bank) < X2_SND_VOICES)
        return -1;
    if (x2_snd.bank != NULL)
        x2_snd_shutdown();
    state_reset();
    x2_snd.scope = zmem_scope_open(ZMEM_PROCESS, "x2 sound");
    za_lock(bank);
    x2_snd.bank = bank;
    for (core = 0; core < ZA_CORES; core++)
        switches_apply(core);
    effect_apply();
    tick_start();
    za_unlock(bank);
    return 0;
}

int x2_snd_init(void) {
    ZaBank *bank;

    if (x2_snd.bank != NULL)
        return 0;
    bank = za_bank_create(ZA_SOUND_MEMORY_SIZE, X2_SND_VOICES);
    if (bank == NULL) {
        zlog_write(log_channel(), ZLOG_ERROR, "the voice bank cannot be created");
        return -1;
    }
    if (x2_snd_init_with_bank(bank) != 0) {
        za_bank_destroy(bank);
        return -1;
    }
    x2_snd.owns_bank = true;
    x2_snd.device = za_dev_open(bank);
    if (x2_snd.device == NULL)
        zlog_write(log_channel(), ZLOG_WARN, "no sound output, the game runs silent");
    return 0;
}

void x2_snd_shutdown(void) {
    ZaBank *bank = x2_snd.bank;

    if (bank == NULL)
        return;
    x2_snd_streams_shutdown();
    za_lock(bank);
    za_bank_set_tick(bank, 0, NULL, NULL);
    x2_snd_sequence_stop_all();
    x2_snd_all_sound_off();
    za_unlock(bank);
    if (x2_snd.device != NULL)
        za_dev_close(x2_snd.device);
    x2_snd_sequences_shutdown();
    x2_snd_banks_shutdown();
    if (x2_snd.owns_bank)
        za_bank_destroy(bank);
    if (x2_snd.scope != NULL)
        zmem_scope_close(x2_snd.scope);
    state_reset();
}

ZaBank *x2_snd_bank(void) {
    return x2_snd.bank;
}

void x2_snd_update(void) {
    x2_snd_streams_update();
}
