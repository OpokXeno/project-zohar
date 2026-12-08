/* Cues of the sound driver (x3_sound.h): tone cues and the item programs of sequence cues with
 * their event streams.
 *
 * The cue table T3 (formats/sound.md): its first byte is the last entry, entry i from 1 on holds the
 * offset of its item list, its group and its flags (kind 8 or 9 in the low nibble). An item list is
 * the last item and the offsets of the items, all counted from T3. The game names a cue by bank slot,
 * kind, group and item index (seBankRegister numbers the entries from the last one down). No bank of
 * the discs has two entries of the same kind and group.
 *
 * A tone cue item (kind 9): c0, then layers "df TT LL XX" (key record TT of T4 at level LL), or
 * "a0 00 80" for a silent item, and ff at the end. Other bytes between the layers are passed over.
 *
 * A sequence cue item (kind 8) is a program of four-byte words after its head (40 00 01 00, the
 * first byte read as the priority of the cue):
 *   0x80A0xxxx  a parameter word, without an effect that is known
 *   0x00oooooo  play the event stream at item + o, then go on with the next word
 *   0x91oooooo  play the event stream at item + o, then end (o = 0 ends at once)
 *   0x90oooooo  go on with the word at item + o (the loops of ambient sounds)
 *
 * An event stream: MIDI-like events with a status byte (note 0x9n, controller 0xBn, program 0xCn,
 * pitch bend 0xEn with one data byte) or running status. When the last data byte of an event has bit
 * 7 set, the bit is dropped and no wait follows, else a wait in milliseconds follows as a MIDI
 * variable-length number. A note of velocity 0 is a note off. ff 2f 00 ends the stream. Events are
 * played on the driver's tick: an event at time T after the stream's start plays at the first tick
 * at or after T. */
#include "x3_sound_internal.h"

#include "zohar/zlog.h"

#include <string.h>

#define ITEM_TONE_START 0xC0
#define ITEM_TONE_LAYER 0xDF
#define ITEM_TONE_SILENT 0xA0
#define ITEM_END 0xFF
#define KIND_SEQUENCE 8
#define KIND_TONE 9

#define WORD_KIND(word) ((word) >> 24)
#define WORD_OFFSET(word) ((word) & 0xFFFFFFu)
#define WORD_PLAY 0x00
#define WORD_PLAY_END 0x91
#define WORD_GOTO 0x90
#define WORD_PARAMETER 0x80

#define CC_DATA_ENTRY 6
#define CC_VOLUME 7
#define CC_PAN 10
#define CC_EXPRESSION 11
#define CC_RPN_LSB 100
#define CC_RPN_MSB 101
#define CC_ALL_SOUND_OFF 120
#define CC_ALL_NOTES_OFF 123
#define PARAMETER_NONE 0x7F
#define BEND_RANGE_DEFAULT 2

/* The most events, and program words, one channel plays in one tick: a bound for data that would
 * loop without a wait. */
#define STEPS_PER_TICK 4096

static const uint8_t *bank_bytes(const X3SndChannel *ch) {
    return x3_snd.slots[ch->slot].table;
}

static uint32_t bank_size(const X3SndChannel *ch) {
    return x3_snd.slots[ch->slot].table_size;
}

void x3_snd_midi_defaults(X3SndChannel *ch) {
    int i;

    for (i = 0; i < X3_SND_MIDI_CHANNELS; i++) {
        X3SndMidiChannel *m = &ch->midi[i];

        memset(m, 0, sizeof(*m));
        m->volume = 127;
        m->expression = 127;
        m->pan = 64;
        m->bend = 64;
        m->bend_range = BEND_RANGE_DEFAULT;
        m->parameter_msb = PARAMETER_NONE;
        m->parameter_lsb = PARAMETER_NONE;
    }
}

bool x3_snd_cue_prepare(int channel) {
    X3SndChannel *ch = &x3_snd.channels[channel];
    const X3SndBankSlot *s = &x3_snd.slots[ch->slot];
    const uint8_t *b = s->table;
    uint32_t t3 = s->t3;
    uint32_t list = 0;
    int last;
    int entry;

    ch->generation = s->generation;
    if (!s->loaded || t3 == 0 || t3 + 4 > s->table_size)
        return false;
    last = b[t3];
    for (entry = last + 1; entry >= 1; entry--) {
        uint32_t at = t3 + 4 * (uint32_t)entry;

        if (at + 4 > s->table_size)
            return false;
        if ((b[at + 3] & 0x0F) == ch->kind && b[at + 2] == ch->group) {
            list = t3 + x3_snd_le16(b + at);
            break;
        }
    }
    if (list == 0 || list + 4 > s->table_size || (uint32_t)ch->index > x3_snd_le32(b + list) ||
        list + 8 + 4 * (uint32_t)ch->index > s->table_size)
        return false;
    ch->item = t3 + x3_snd_le32(b + list + 4 + 4 * (uint32_t)ch->index);
    return ch->item < s->table_size;
}

/* ---- Tone cues ---- */

static void tone_cue_start(int channel) {
    X3SndChannel *ch = &x3_snd.channels[channel];
    const X3SndBankSlot *s = &x3_snd.slots[ch->slot];
    const uint8_t *b = s->table;
    uint32_t at = ch->item;
    uint32_t end = s->table_size;

    if (at >= end || b[at] != ITEM_TONE_START)
        return;
    at++;
    while (at < end && b[at] != ITEM_END) {
        if (b[at] == ITEM_TONE_LAYER && at + 4 <= end) {
            int key = b[at + 1];

            if (key < s->key_count)
                x3_snd_voice_start(channel, 0, X3_SND_REFERENCE_NOTE, b[at + 2] & 0x7F, ch->slot, ch->slot,
                                   &s->keys[key], false);
            at += 4;
        } else if (b[at] == ITEM_TONE_SILENT) {
            break;
        } else {
            at++;
        }
    }
}

/* ---- Event streams ---- */

static bool read_wait(const uint8_t *b, uint32_t end, uint32_t *at, uint32_t *value) {
    uint32_t result = 0;
    int i;

    for (i = 0; i < 4; i++) {
        uint8_t byte;

        if (*at >= end)
            return false;
        byte = b[(*at)++];
        result = (result << 7) | (byte & 0x7F);
        if (!(byte & 0x80)) {
            *value = result;
            return true;
        }
    }
    return false;
}

/* Silences a voice at once: its volume goes to 0 and it is released. */
static void voice_silence(int voice) {
    ZaVoiceParams params;

    memset(&params, 0, sizeof(params));
    za_voice_set(x3_snd.bank, voice, &params, ZA_VOICE_VOLUME_LEFT | ZA_VOICE_VOLUME_RIGHT);
    za_voice_key(x3_snd.bank, 0, (uint64_t)1 << voice);
    x3_snd.voices[voice].used = false;
    x3_snd.voices[voice].held = false;
}

static void control_change(int channel, int midi, int controller, int value) {
    X3SndMidiChannel *m = &x3_snd.channels[channel].midi[midi];

    switch (controller) {
    case CC_VOLUME:
        m->volume = (uint8_t)value;
        x3_snd_channel_levels(channel, midi);
        break;
    case CC_PAN:
        m->pan = (uint8_t)value;
        x3_snd_channel_levels(channel, midi);
        break;
    case CC_EXPRESSION:
        m->expression = (uint8_t)value;
        x3_snd_channel_levels(channel, midi);
        break;
    case CC_RPN_LSB: m->parameter_lsb = (uint8_t)value; break;
    case CC_RPN_MSB: m->parameter_msb = (uint8_t)value; break;
    case CC_DATA_ENTRY:
        if (m->parameter_msb == 0 && m->parameter_lsb == 0) {
            m->bend_range = (uint8_t)value;
            x3_snd_channel_pitch(channel, midi);
        }
        break;
    case CC_ALL_SOUND_OFF: {
        int voice;

        for (voice = 0; voice < X3_SND_VOICES; voice++) {
            const X3SndVoice *v = &x3_snd.voices[voice];

            if (v->used && v->sequence && v->channel == channel && v->midi == midi)
                voice_silence(voice);
        }
        break;
    }
    case CC_ALL_NOTES_OFF: {
        int note;

        for (note = 0; note < 128; note++)
            x3_snd_voice_note_off(channel, midi, note);
        break;
    }
    default: break; /* controller 38 (data entry LSB) and the others have no effect */
    }
}

static void note_on(int channel, int midi, int note, int velocity) {
    X3SndChannel *ch = &x3_snd.channels[channel];
    const X3SndTone *tone;
    int sample_slot;

    /* A new note cuts the same note of the same stream channel. */
    x3_snd_voice_note_off(channel, midi, note);
    if (velocity == 0)
        return;
    tone = x3_snd_bank_program(ch->slot, ch->midi[midi].program, &sample_slot);
    if (tone != NULL)
        x3_snd_voice_start(channel, midi, note, velocity, ch->slot, sample_slot, tone, true);
}

/* Plays one event. Returns false at the end of the stream. */
static bool stream_event(int channel) {
    X3SndChannel *ch = &x3_snd.channels[channel];
    const uint8_t *b = bank_bytes(ch);
    uint32_t end = bank_size(ch);
    uint8_t status;
    int data[2] = {0, 0};
    int count;
    int midi;
    int i;
    bool wait = true;

    if (ch->stream >= end)
        return false;
    status = b[ch->stream];
    if (status & 0x80) {
        ch->stream++;
    } else {
        status = ch->running_status;
        if (!(status & 0x80))
            return false;
    }
    if (status == 0xFF)
        return false; /* ff 2f 00, the only meta event of the streams */
    ch->running_status = status;
    count = (status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0 || (status & 0xF0) == 0xE0 ? 1 : 2;
    for (i = 0; i < count; i++) {
        if (ch->stream >= end)
            return false;
        data[i] = b[ch->stream++];
        if (data[i] & 0x80) {
            data[i] &= 0x7F;
            wait = false;
            break;
        }
    }
    midi = status & 0x0F;
    switch (status & 0xF0) {
    case 0x80: x3_snd_voice_note_off(channel, midi, data[0]); break;
    case 0x90: note_on(channel, midi, data[0], data[1]); break;
    case 0xB0: control_change(channel, midi, data[0], data[1]); break;
    case 0xC0: ch->midi[midi].program = (uint8_t)data[0]; break;
    case 0xE0:
        ch->midi[midi].bend = (uint8_t)data[0];
        x3_snd_channel_pitch(channel, midi);
        break;
    default: break;
    }
    if (wait) {
        uint32_t ms;

        if (!read_wait(b, end, &ch->stream, &ms))
            return false;
        ch->event_ms += ms;
    }
    return true;
}

static void stream_begin(X3SndChannel *ch, uint32_t at, bool end_after) {
    ch->stream_active = true;
    ch->end_after_stream = end_after;
    ch->stream = at;
    ch->running_status = 0;
    ch->clock_ms = 0;
    ch->event_ms = 0;
}

/* Runs the item program and the stream of a channel up to its clock. */
static void program_run(int channel) {
    X3SndChannel *ch = &x3_snd.channels[channel];
    const uint8_t *b = bank_bytes(ch);
    uint32_t end = bank_size(ch);
    int steps = 0;

    while (ch->running && steps++ < STEPS_PER_TICK) {
        uint32_t word;

        if (ch->stream_active) {
            if (ch->event_ms > ch->clock_ms)
                return;
            if (stream_event(channel))
                continue;
            ch->stream_active = false;
            if (ch->end_after_stream)
                ch->running = false;
            continue;
        }
        if (ch->word + 4 > end) {
            ch->running = false;
            break;
        }
        word = x3_snd_le32(b + ch->word);
        ch->word += 4;
        switch (WORD_KIND(word)) {
        case WORD_PLAY:
            if (WORD_OFFSET(word) != 0)
                stream_begin(ch, ch->item + WORD_OFFSET(word), false);
            break;
        case WORD_PLAY_END:
            if (WORD_OFFSET(word) == 0)
                ch->running = false;
            else
                stream_begin(ch, ch->item + WORD_OFFSET(word), true);
            break;
        case WORD_GOTO: ch->word = ch->item + WORD_OFFSET(word); break;
        case WORD_PARAMETER: break;
        default: ch->running = false; break;
        }
    }
}

void x3_snd_cue_start(int channel) {
    X3SndChannel *ch = &x3_snd.channels[channel];
    const uint8_t *b = bank_bytes(ch);

    ch->running = false;
    ch->stream_active = false;
    x3_snd_midi_defaults(ch);
    if (ch->kind == KIND_TONE) {
        ch->priority = 64;
        tone_cue_start(channel);
        return;
    }
    if (ch->kind != KIND_SEQUENCE || ch->item + 4 > bank_size(ch))
        return;
    /* The first byte of the head as the priority of the cue: 0x40 in every item. Assumption until
     * compared with the original's sound. */
    ch->priority = b[ch->item] & 0x7F;
    ch->word = ch->item + 4;
    ch->running = true;
    program_run(channel);
}

void x3_snd_sequences_tick(void) {
    int channel;

    for (channel = 1; channel < X3_SND_CHANNELS; channel++) {
        X3SndChannel *ch = &x3_snd.channels[channel];

        if (!ch->running || ch->paused)
            continue;
        if (!x3_snd.slots[ch->slot].loaded || x3_snd.slots[ch->slot].generation != ch->generation) {
            x3_snd_channel_release(channel);
            ch->running = false;
            ch->stream_active = false;
            continue;
        }
        if (ch->stream_active)
            ch->clock_ms += X3_SND_TICK_MS;
        program_run(channel);
    }
}

bool x3_snd_cue_running(int channel) {
    return x3_snd.channels[channel].running;
}
