/* The sound codecs that the games' editable forms of sound share (zgame.h, ZGameModding): WAV files
 * with their loop, the console's 4-bit ADPCM of the sound chip, the ADX streams of Episode II, and a
 * resampler.
 *
 * WAV. A form is a 16-bit PCM WAV file with a "smpl" chunk that holds the loop: start and end in
 * frames, the end inclusive as the chunk counts it (Sound holds it exclusive). The reader takes PCM of
 * 8, 16, 24 and 32 bits and 32-bit float, also in the extensible form, and turns it into 16 bits
 * (float by rounding x * 32768, which gives a 16-bit file saved as float back unchanged).
 *
 * ADPCM. A block of 16 bytes holds 28 samples: byte 0 the shift (bits 0 to 3) and the filter (bits
 * 4 to 7), byte 1 the flags (za.h ZA_BLOCK_END, ZA_BLOCK_REPEAT, ZA_BLOCK_LOOP_START), then 14 bytes of
 * 4-bit values, the low nibble first. The decoder is the voice bank's (base/audio/za_voice_bank.cpp),
 * value for value. A sample of a sound bank is the blocks from its start up to the block with the end
 * flag: with the repeat flag too it loops from the block with the loop start flag, without it the
 * voice stops there.
 *
 * ADX. A frame of 18 bytes holds 32 samples of one channel: a 16-bit scale (big-endian) and 4-bit
 * values, the high nibble first, each sample nibble * scale plus a prediction from the two samples
 * before it, as Episode II's stream player decodes it (games/x2/port/x2_sound_adx.c).
 *
 * The encoders choose, block by block or frame by frame, the parameters whose decoded samples lie
 * nearest to the input. Re-encoding what a decoder gave is lossy, so the encoders of sound data keep
 * every block or frame of the original whose decoded samples equal the new ones: a form exported and
 * imported back unedited gives the original bytes, and an edit re-encodes only what it changed. */
#ifndef ZOHAR_ZGC_SOUND_H
#define ZOHAR_ZGC_SOUND_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace zgc {

/* Sound as a WAV file holds it. */
struct Sound {
    uint32_t rate = 0;
    int channels = 0;
    std::vector<int16_t> samples; /* interleaved, frames() * channels values */
    /* The loop, in frames, the end exclusive. */
    bool looped = false;
    uint32_t loop_start = 0, loop_end = 0;
    /* Read: whether the file had a "smpl" chunk. Without one the caller decides what the loop is. */
    bool has_loop_chunk = false;

    size_t frames() const { return channels > 0 ? samples.size() / static_cast<size_t>(channels) : 0; }
};

/* A 16-bit PCM WAV file, with a "smpl" chunk when the sound loops. */
void wav_write(const Sound &sound, std::vector<uint8_t> &out);
/* False, with the reason, for a file that is no WAV file or holds a format the reader does not take. */
bool wav_read(const void *data, size_t size, Sound &out, std::string &error);

/* ---- ADPCM of the sound chip ---- */

constexpr size_t kAdpcmBlockBytes = 16;
constexpr size_t kAdpcmBlockSamples = 28;
constexpr uint8_t kAdpcmEnd = 0x01;
constexpr uint8_t kAdpcmRepeat = 0x02;
constexpr uint8_t kAdpcmLoopStart = 0x04;

struct AdpcmHistory {
    int32_t previous1 = 0, previous2 = 0;
};

void adpcm_decode_block(const uint8_t *block, int16_t *out, AdpcmHistory &history);
/* Writes the block of 28 samples whose decoding lies nearest to in, with the given flags, and moves
 * the history on as the decoder will. */
void adpcm_encode_block(const int16_t *in, uint8_t flags, AdpcmHistory &history, uint8_t *out);

/* Encodes channel (blocks * 28 samples) into blocks with flags[i] for block i. Block i of the
 * original (original_blocks of them, original_pcm their decoded samples) is kept as it is when its
 * flags equal flags[i] and its decoded samples equal those of the input. */
void adpcm_encode_keeping(const int16_t *channel, size_t blocks, const uint8_t *flags, const uint8_t *original,
                          size_t original_blocks, const int16_t *original_pcm, std::vector<uint8_t> &out);

/* A sample of a sound bank: its blocks up to the one with the end flag. */
struct AdpcmSample {
    std::vector<uint8_t> blocks; /* a multiple of 16 bytes, the end flag on the last block */
    bool looped = false;         /* the end block has the repeat flag */
    size_t loop_block = 0;       /* the first block with the loop start flag, when looped */
    /* The block that carries the loop start flag without a loop (the banks of both games mark one),
     * or -1. */
    long start_mark = -1;
};

/* The sample at data: false when no block up to size has the end flag. */
bool adpcm_sample_read(const uint8_t *data, size_t size, AdpcmSample &out);
/* The decoded samples, 28 per block, from a history of zeros (a voice starts so). */
void adpcm_sample_decode(const AdpcmSample &sample, std::vector<int16_t> &out);
/* The sample of a mono sound in place of original, which was decoded into original_pcm. The loop
 * comes from the sound's "smpl" chunk, or, when it has none, the original's loop start stays and the
 * loop runs to the new end. A loop must end at the end of the sample: what follows the loop's end is
 * left out. A loop that does not start at a multiple of 28 samples is moved there by silence before
 * the sound; a loop whose length is no multiple of 28 is refused. False with the reason. */
bool adpcm_sample_encode(const AdpcmSample &original, const std::vector<int16_t> &original_pcm, const Sound &sound,
                         AdpcmSample &out, std::string &error);
/* Whether the mono sound is the one that the sample decodes to, with the same loop. */
bool adpcm_sample_same(const AdpcmSample &sample, const std::vector<int16_t> &pcm, const Sound &sound);

/* ---- ADX ---- */

constexpr size_t kAdxFrameBytes = 18;
constexpr size_t kAdxFrameSamples = 32;

/* The prediction coefficients of a high-pass cutoff at a rate, as the stream player computes them. */
void adx_coefficients(int cutoff, uint32_t rate, int16_t out[2]);
/* history[0] is the last sample, history[1] the one before. */
void adx_decode_frame(const uint8_t *frame, const int16_t coefficient[2], int16_t history[2], int16_t *out);
void adx_encode_frame(const int16_t *in, const int16_t coefficient[2], int16_t history[2], uint8_t *out);

/* ---- Rates ---- */

/* The sound at another rate, by cubic interpolation; the loop moves with it. */
void resample(const Sound &in, uint32_t rate, Sound &out);

} // namespace zgc

#endif
