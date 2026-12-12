/* The sound system of Episode III (games/x3/port/x3_sound*.c) on a voice bank of the test, rendered offline with
 * za_bank_render and no device.
 *
 * The test builds a DTPK bank in memory (formats/sound.md): one looping sample of 4-bit ADPCM, a tone for the
 * sequence cues, a key record for the tone cues, and a cue table with a tone cue (kind 9) and a sequence cue (kind 8)
 * whose event stream plays one note for 100 ms. It also builds a stereo ADX stream. It checks:
 *   - a bank larger than its slot's share is refused, a bank within it is registered
 *   - a tone cue sounds once its calls are drained, reports itself playing, and its key off releases it to silence
 *   - a sequence cue plays its note and ends by itself when its stream ends
 *   - the pause command holds the voices and the resume command gives them back
 *   - the effect return keeps the value written, cut to 16 bits as the original's registers do
 *   - an ADX stream started from memory with a size of 0 takes its size from its header, plays and ends, and its
 *     play time counts in hundredths of a second */
#include "x3_sound.h"
#include "zohar/za.h"
#include "zohar/zmem.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, #condition);                                                      \
        }                                                                                                              \
    } while (0)

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (long long)(actual);                                                                  \
        long long expected_value = (long long)(expected);                                                              \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value, expected_value);    \
        }                                                                                                              \
    } while (0)

#define CHUNK_FRAMES 480
#define AUDIBLE 400
#define SILENT 4

#define BANK_SLOT 1
#define CHANNEL 1
#define KIND_SEQUENCE 8
#define KIND_TONE 9
#define GROUP_TONE 2
#define GROUP_SEQUENCE 3

/* The bank: the tables up to TABLE_SIZE, then the sample area. */
#define TABLE_SIZE 0x300
#define T3_AT 0xC0
#define T4_AT 0x120
#define T8_AT 0x200
#define T1_AT 0x240
#define SAMPLE_BLOCKS 32
#define VAGD_BYTES 0x10
#define SAMPLE_AREA (VAGD_BYTES + SAMPLE_BLOCKS * 16)
#define BANK_BYTES (TABLE_SIZE + SAMPLE_AREA)
/* The envelope of the tone and the key: the fastest attack, a full sustain level, held, a fast release. */
#define ENVELOPE1 0x000F
#define ENVELOPE2 0x1FC0

static ZaBank *bank;

static void put16(uint8_t *p, unsigned value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void put32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static void put16be(uint8_t *p, unsigned value) {
    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

static void put32be(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

/* Renders frames output frames and returns the largest absolute sample. */
static int render_peak(int frames) {
    static int16_t buffer[CHUNK_FRAMES * 2];
    int peak = 0;

    while (frames > 0) {
        int n = frames < CHUNK_FRAMES ? frames : CHUNK_FRAMES;
        int i;

        za_bank_render(bank, buffer, n);
        for (i = 0; i < n * 2; i++) {
            int v = abs(buffer[i]);

            if (v > peak)
                peak = v;
        }
        frames -= n;
    }
    return peak;
}

static int active_voices(void) {
    int count = 0;
    int voice;

    for (voice = 0; voice < X3_SND_VOICES; voice++) {
        ZaVoiceInfo info;

        za_voice_info(bank, voice, &info);
        if (info.active)
            count++;
    }
    return count;
}

/* ---- The bank ---- */

/* A square wave: 14 samples high, 14 low, filter 0. The first block starts the loop, the last ends it. */
static void square_block(uint8_t *block, int flags) {
    block[0] = 4;
    block[1] = (uint8_t)flags;
    memset(block + 2, 0x77, 7);
    memset(block + 9, 0x99, 7);
}

static void build_bank(uint8_t *b) {
    int i;

    memset(b, 0, BANK_BYTES);
    memcpy(b, "ps2_DTPK", 8);
    put32(b + 0x08, 0x4C02);
    put32(b + 0x0C, BANK_BYTES);
    put32(b + 0x10, TABLE_SIZE);
    put32(b + 0x18, SAMPLE_AREA);
    put32(b + 0x1C, TABLE_SIZE);
    memcpy(b + 0x60, "ps2_TBLD", 8);
    put32(b + 0x84, 0x1234);
    put32(b + 0x98 + 4 * 1, T1_AT);
    put32(b + 0x98 + 4 * 3, T3_AT);
    put32(b + 0x98 + 4 * 4, T4_AT);
    put32(b + 0x98 + 4 * 8, T8_AT);

    /* T3: two entries, each with a list of one item. */
    b[T3_AT] = 1;
    put16(b + T3_AT + 4, 0x10);
    b[T3_AT + 6] = GROUP_TONE;
    b[T3_AT + 7] = KIND_TONE;
    put16(b + T3_AT + 8, 0x18);
    b[T3_AT + 10] = GROUP_SEQUENCE;
    b[T3_AT + 11] = KIND_SEQUENCE;
    put32(b + T3_AT + 0x10, 0);
    put32(b + T3_AT + 0x14, 0x20);
    put32(b + T3_AT + 0x18, 0);
    put32(b + T3_AT + 0x1C, 0x30);
    {
        /* The tone cue item: key record 0 at full level. */
        static const uint8_t tone[] = {0xC0, 0xDF, 0x00, 0x7F, 0x00, 0xFF};
        /* The sequence cue item: its head, a word that plays the stream at +8 and ends, and the stream: program
         * 0, note 60 for 100 ms, its note off (running status), the end. */
        static const uint8_t sequence[] = {0x40, 0x00, 0x01, 0x00, 0x08, 0x00, 0x00, 0x91, 0xC0, 0x00, 0x00,
                                           0x90, 0x3C, 0x7F, 0x64, 0x3C, 0x00, 0x00, 0xFF, 0x2F, 0x00};

        memcpy(b + T3_AT + 0x20, tone, sizeof(tone));
        memcpy(b + T3_AT + 0x30, sequence, sizeof(sequence));
    }

    /* T4: one key record (+0x0C = 0 as in E.S. movement banks, voice-limit group 0 max 1). */
    b[T4_AT + 0x10] = 0;
    b[T4_AT + 0x30 + 0x02] = 0;
    b[T4_AT + 0x30 + 0x0C] = 0;
    put16(b + T4_AT + 0x30 + 0x0E, ENVELOPE1);
    put16(b + T4_AT + 0x30 + 0x10, ENVELOPE2);
    b[T4_AT + 0x30 + 0x14] = 0x81;
    b[T4_AT + 0x30 + 0x15] = 0x00;
    b[T4_AT + 0x30 + 0x17] = 0x01;

    /* T8: one looping sample right after the header of the sample area. */
    put32(b + T8_AT, 0);
    put32(b + T8_AT + 4, VAGD_BYTES);
    put16(b + T8_AT + 4 + 8, 4);
    put16(b + T8_AT + 4 + 10, 48000);
    put32(b + T8_AT + 4 + 12, SAMPLE_BLOCKS * 16);

    /* T1: one tone in use. */
    put16(b + T1_AT + 2, 4);
    put16(b + T1_AT + 4, 0);
    put16(b + T1_AT + 6, 0x10);
    b[T1_AT + 4 + 0x10 + 0x30] = 127;
    b[T1_AT + 4 + 0x10 + 0x32] = 0;
    b[T1_AT + 4 + 0x10 + 0x33] = 1;
    put16(b + T1_AT + 4 + 0x10 + 0x3E, ENVELOPE1);
    put16(b + T1_AT + 4 + 0x10 + 0x40, ENVELOPE2);

    memcpy(b + TABLE_SIZE, "ps2_VAGD", 8);
    put32(b + TABLE_SIZE + 8, 0x4C02);
    put32(b + TABLE_SIZE + 12, SAMPLE_AREA);
    for (i = 0; i < SAMPLE_BLOCKS; i++)
        square_block(b + TABLE_SIZE + VAGD_BYTES + 16 * i, i == 0 ? 0x06 : i == SAMPLE_BLOCKS - 1 ? 0x03 : 0x02);
}

/* The shares of the bank slots: slot BANK_SLOT gets room for the bank, or too little when small. */
static void set_shares(int small) {
    int32_t keys[X3_SND_BANK_SLOTS];
    int32_t values[X3_SND_BANK_SLOTS];

    memset(keys, 0, sizeof(keys));
    memset(values, 0, sizeof(values));
    keys[0] = 0x4000;
    values[0] = 0x10000;
    keys[BANK_SLOT] = small ? 0x100 : 0x400;
    values[BANK_SLOT] = 0x1000;
    CHECK_INT(x3_sndf_pair_table(keys, values), 0);
}

static void start_cue(int kind, int group) {
    CHECK_INT(x3_sndf_channel_start(CHANNEL, BANK_SLOT, kind, group, 0), 0);
    CHECK_INT(x3_sndf_note_on(CHANNEL), 0);
    CHECK_INT(x3_sndf_volume(CHANNEL, 127), 0);
    CHECK_INT(x3_sndf_centre(CHANNEL), 0);
    x3_sndf_drain();
}

static void test_cues(void) {
    static uint8_t data[BANK_BYTES];
    int peak;

    build_bank(data);
    {
        /* A slot with a {0, 0} share is unallocated in the layout mode and stays idle when skipped. */
        int32_t keys[X3_SND_BANK_SLOTS];
        int32_t values[X3_SND_BANK_SLOTS];

        memset(keys, 0, sizeof(keys));
        memset(values, 0, sizeof(values));
        keys[0] = 0x4000;
        values[0] = 0x10000;
        CHECK_INT(x3_sndf_pair_table(keys, values), 0);
        CHECK(x3_sndf_bank_register(BANK_SLOT, data) < 0);
        CHECK_INT(x3_sndf_bank_status(BANK_SLOT), X3_SNDF_BANK_IDLE);
    }
    set_shares(1);
    CHECK(x3_sndf_bank_register(BANK_SLOT, data) < 0);
    CHECK_INT(x3_sndf_bank_status(BANK_SLOT), X3_SNDF_BANK_ERROR);
    set_shares(0);
    CHECK_INT(x3_sndf_bank_register(BANK_SLOT, data), 0);
    CHECK_INT(x3_sndf_bank_status(BANK_SLOT), X3_SNDF_BANK_DONE);

    /* A tone cue holds its looping sample until its key off. */
    start_cue(KIND_TONE, GROUP_TONE);
    peak = render_peak(4800);
    printf("tone cue: peak %d, %d voices\n", peak, active_voices());
    CHECK(peak > AUDIBLE);
    CHECK_INT(active_voices(), 1);
    CHECK_INT(x3_sndf_playing(CHANNEL), 1);
    CHECK(render_peak(24000) > AUDIBLE);

    /* Pause and resume. */
    x3_sndf_command(0, 0xA0000500, 0);
    x3_sndf_drain();
    render_peak(480);
    CHECK(render_peak(4800) <= SILENT);
    x3_sndf_command(CHANNEL, 0xA0000600, 0);
    x3_sndf_drain();
    CHECK(render_peak(4800) > AUDIBLE);

    CHECK_INT(x3_sndf_key_off(CHANNEL), 0);
    x3_sndf_drain();
    render_peak(48000);
    CHECK(render_peak(4800) <= SILENT);
    CHECK_INT(active_voices(), 0);
    CHECK_INT(x3_sndf_playing(CHANNEL), 0);

    /* A second channel in the same T4 voice-limit group (max 1) releases the first channel's loop. */
    start_cue(KIND_TONE, GROUP_TONE);
    CHECK(render_peak(4800) > AUDIBLE);
    CHECK_INT(x3_sndf_playing(CHANNEL), 1);
    CHECK_INT(x3_sndf_channel_start(CHANNEL + 1, BANK_SLOT, KIND_TONE, GROUP_TONE, 0), 0);
    CHECK_INT(x3_sndf_note_on(CHANNEL + 1), 0);
    CHECK_INT(x3_sndf_volume(CHANNEL + 1, 127), 0);
    CHECK_INT(x3_sndf_centre(CHANNEL + 1), 0);
    x3_sndf_drain();
    render_peak(48000);
    CHECK_INT(x3_sndf_playing(CHANNEL), 0);
    CHECK_INT(x3_sndf_playing(CHANNEL + 1), 1);
    CHECK_INT(x3_sndf_key_off(CHANNEL + 1), 0);
    x3_sndf_drain();
    render_peak(48000);
    CHECK_INT(active_voices(), 0);

    /* A sequence cue plays its note for 100 ms and ends by itself. */
    start_cue(KIND_SEQUENCE, GROUP_SEQUENCE);
    peak = render_peak(2400);
    printf("sequence cue: peak %d\n", peak);
    CHECK(peak > AUDIBLE);
    render_peak(48000);
    CHECK(render_peak(4800) <= SILENT);
    CHECK_INT(x3_sndf_playing(CHANNEL), 0);

    /* A cue the bank does not have plays nothing. */
    start_cue(KIND_TONE, 7);
    CHECK(render_peak(4800) <= SILENT);

    CHECK_INT(x3_sndf_bank_release(BANK_SLOT), 0);
}

static void test_effect_return(void) {
    x3_snd_effect_return_write(0, 0, 0x3000);
    CHECK_INT(x3_snd_effect_return_read(0, 0), 0x3000);
    /* A value wider than the 16-bit register reads back cut to 16 bits, as the register reads. */
    x3_snd_effect_return_write(1, 1, 0x180FE);
    CHECK_INT(x3_snd_effect_return_read(1, 1), 0x80FE);
}

/* ---- ADX ---- */

#define ADX_SAMPLES 9600
#define ADX_FRAMES ((ADX_SAMPLES + 31) / 32)
#define ADX_DATA 0x28

/* A stereo stream of loud frames without a loop: every nibble alternates between 7 and -8. */
static size_t build_adx(uint8_t *out) {
    size_t position = ADX_DATA;
    int frame;

    memset(out, 0, ADX_DATA);
    put16be(out + 0x00, 0x8000);
    put16be(out + 0x02, ADX_DATA - 4);
    out[0x04] = 3;
    out[0x05] = 18;
    out[0x06] = 4;
    out[0x07] = 2;
    put32be(out + 0x08, 48000);
    put32be(out + 0x0C, ADX_SAMPLES);
    put16be(out + 0x10, 500);
    out[0x12] = 4;
    memcpy(out + 0x22, "(c)CRI", 6);
    for (frame = 0; frame < ADX_FRAMES * 2; frame++) {
        put16be(out + position, 200);
        memset(out + position + 2, 0x78, 16);
        position += 18;
    }
    put16be(out + position, 0x8001);
    put16be(out + position + 2, 14);
    memset(out + position + 4, 0, 14);
    return position + 18;
}

static void test_adx(void) {
    static uint8_t adx[ADX_DATA + ADX_FRAMES * 36 + 18];
    X3SndStream *stream;
    int hundredths;

    CHECK_INT(build_adx(adx), sizeof(adx));
    stream = x3_snd_stream_create();
    CHECK(stream != NULL);
    if (stream == NULL)
        return;
    x3_snd_stream_set_volume(stream, 0);
    CHECK_INT(x3_snd_stream_start_memory(stream, adx, 0), 0);
    CHECK_INT(x3_snd_stream_status(stream), X3_SND_STREAM_PLAYING);
    CHECK(render_peak(4800) > AUDIBLE);
    hundredths = x3_snd_stream_time_hundredths(stream);
    printf("adx stream: %d hundredths after 4800 frames\n", hundredths);
    CHECK(hundredths >= 8 && hundredths <= 11);
    render_peak(9600);
    CHECK_INT(x3_snd_stream_status(stream), X3_SND_STREAM_PLAYEND);
    CHECK(render_peak(4800) <= SILENT);
    /* Bytes that are not ADX have no size to take. */
    CHECK(x3_snd_stream_start_memory(stream, "not a stream at all", 0) < 0);
    x3_snd_stream_destroy(stream);
}

int main(void) {
    CHECK_INT(zmem_reserve((size_t)64 << 20), Z_OK);
    bank = za_bank_create(ZA_SOUND_MEMORY_SIZE, X3_SND_VOICES);
    CHECK(bank != NULL);
    if (bank == NULL)
        return 1;
    za_bank_set_interpolation(bank, ZA_INTERPOLATION_NONE);
    CHECK_INT(x3_snd_init_with_bank(bank), 0);
    CHECK(x3_snd_bank() == bank);
    CHECK_INT(x3_sndf_bank_register(BANK_SLOT, "ps2_DTPK"), X3_SNDF_ERROR_NOT_STARTED);
    x3_sndf_setup(0x35100, 0x1D9000);
    x3_sndf_start();

    test_cues();
    test_effect_return();
    test_adx();

    x3_snd_shutdown();
    CHECK(x3_snd_bank() == NULL);
    za_bank_destroy(bank);
    zmem_release();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
