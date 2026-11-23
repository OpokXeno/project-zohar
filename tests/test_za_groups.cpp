/* The mix groups of the voice bank: the levels scale the voices and streams tagged with a group, ramp
 * without a step, leave the mix as it was when they are at full level, and the master scales
 * everything. */
#include "zohar/za.h"
#include "ztest.h"

#include <cstdint>
#include <cstdlib>
#include <vector>

namespace {

void make_block(uint8_t *out, int flags, int code) {
    out[0] = 0; /* shift 0, filter 0 */
    out[1] = static_cast<uint8_t>(flags);
    for (int i = 0; i < 14; i++)
        out[2 + i] = static_cast<uint8_t>((code & 15) | ((code & 15) << 4));
}

/* A bank with a looping constant sample at address 0 (code 3, then code 5 at address 16), and the
 * two voices keyed: voice 0 is the music, voice 1 an effect with another volume. Interpolation
 * is off so that the voices are constants. */
ZaBank *make_bank(int music_group, int effects_group, bool key_music, bool key_effects) {
    ZaBank *b = za_bank_create(ZA_SOUND_MEMORY_SIZE, ZA_MAX_VOICES);
    za_bank_set_interpolation(b, ZA_INTERPOLATION_NONE);
    uint8_t block[16];
    make_block(block, ZA_BLOCK_LOOP_START | ZA_BLOCK_END | ZA_BLOCK_REPEAT, 3);
    za_bank_write(b, 0, block, 16);
    make_block(block, ZA_BLOCK_LOOP_START | ZA_BLOCK_END | ZA_BLOCK_REPEAT, 5);
    za_bank_write(b, 16, block, 16);
    for (int voice = 0; voice < 2; voice++) {
        ZaVoiceParams p{};
        p.sample_start = static_cast<uint32_t>(voice) * 16;
        p.pitch = 0x1000;
        p.volume_left = voice == 0 ? 0x3000 : 0x2000;
        p.volume_right = p.volume_left;
        p.envelope1 = 0x000F;
        p.envelope2 = 0x1FC0;
        za_voice_set(b, voice, &p, ZA_VOICE_ALL & ~ZA_VOICE_LOOP_START);
    }
    za_voice_set_group(b, 0, music_group);
    za_voice_set_group(b, 1, effects_group);
    za_voice_key(b, (key_music ? 1u : 0u) | (key_effects ? 2u : 0u), 0);
    return b;
}

std::vector<int16_t> render(ZaBank *b, int frames) {
    std::vector<int16_t> out(static_cast<size_t>(frames) * 2);
    za_bank_render(b, out.data(), frames);
    return out;
}

void reset_levels() {
    za_mix_set_master_level(1.0f);
    for (int g = ZA_GROUP_MUSIC; g < ZA_GROUP_COUNT; g++)
        za_mix_set_group_level(g, 1.0f);
}

bool same(const std::vector<int16_t> &a, const std::vector<int16_t> &b, size_t from) {
    for (size_t i = from; i < a.size(); i++) {
        if (a[i] != b[i])
            return false;
    }
    return true;
}

} // namespace

int main() {
    const int frames = 2000;
    reset_levels();
    /* The references: the music alone, the effect alone, both, all untagged. */
    ZaBank *only_music = make_bank(ZA_GROUP_NONE, ZA_GROUP_NONE, true, false);
    ZaBank *only_effect = make_bank(ZA_GROUP_NONE, ZA_GROUP_NONE, false, true);
    ZaBank *plain = make_bank(ZA_GROUP_NONE, ZA_GROUP_NONE, true, true);
    const std::vector<int16_t> ref_music = render(only_music, frames);
    const std::vector<int16_t> ref_effect = render(only_effect, frames);
    const std::vector<int16_t> ref_plain = render(plain, frames);
    ZTEST_CHECK(ref_music[frames] != 0);
    ZTEST_CHECK(ref_effect[frames] != 0);

    /* Tagged voices at full levels: the mix is the untagged one, sample for sample. */
    {
        ZaBank *tagged = make_bank(ZA_GROUP_MUSIC, ZA_GROUP_EFFECTS, true, true);
        ZTEST_CHECK(same(render(tagged, frames), ref_plain, 0));
        za_bank_destroy(tagged);
    }

    /* The level of one group silences its voices after the ramp and leaves the others as they were. */
    {
        ZaBank *tagged = make_bank(ZA_GROUP_MUSIC, ZA_GROUP_EFFECTS, true, true);
        za_mix_set_group_level(ZA_GROUP_MUSIC, 0.0f);
        const std::vector<int16_t> out = render(tagged, frames);
        /* The ramp from full to silence takes about 480 frames. The first frame has not moved a whole
         * step: it is between the mix with and without the music. */
        const size_t at = 20 * 2; /* after the voices' attack */
        const int first = out[at], with = ref_plain[at], without = ref_effect[at];
        ZTEST_CHECK(first <= with && first >= without);
        ZTEST_CHECK(first > without); /* not a jump */
        ZTEST_CHECK(same(out, ref_effect, 600 * 2));
        /* Monotonic: the music's share only goes down. */
        bool monotonic = true;
        for (int i = 21; i < 500; i++)
            monotonic = monotonic && out[static_cast<size_t>(i) * 2] <= out[static_cast<size_t>(i - 1) * 2];
        ZTEST_CHECK(monotonic);
        ZTEST_CHECK(za_bank_group_level_now(tagged, ZA_GROUP_MUSIC) == 0.0f);
        ZTEST_CHECK(za_bank_group_level_now(tagged, ZA_GROUP_EFFECTS) == 1.0f);
        /* Back to full: the plain mix again, bit for bit, once the ramp is done. */
        za_mix_set_group_level(ZA_GROUP_MUSIC, 1.0f);
        const std::vector<int16_t> back = render(tagged, frames);
        ZTEST_CHECK(same(back, ref_plain, 600 * 2));
        za_bank_destroy(tagged);
    }
    reset_levels();

    /* A half level halves the voice. */
    {
        ZaBank *tagged = make_bank(ZA_GROUP_MUSIC, ZA_GROUP_EFFECTS, true, false);
        za_mix_set_group_level(ZA_GROUP_MUSIC, 0.5f);
        const std::vector<int16_t> out = render(tagged, frames);
        const int expected = ref_music[static_cast<size_t>(frames) * 2 - 2] / 2;
        ZTEST_CHECK(std::abs(out[static_cast<size_t>(frames) * 2 - 2] - expected) <= 2);
        za_bank_destroy(tagged);
    }
    reset_levels();

    /* A group level does not touch untagged voices, and the master level scales everything. */
    {
        ZaBank *untagged = make_bank(ZA_GROUP_NONE, ZA_GROUP_NONE, true, true);
        for (int g = ZA_GROUP_MUSIC; g < ZA_GROUP_COUNT; g++)
            za_mix_set_group_level(g, 0.0f);
        ZTEST_CHECK(same(render(untagged, frames), ref_plain, 0));
        za_bank_destroy(untagged);
        reset_levels();
        ZaBank *both = make_bank(ZA_GROUP_MUSIC, ZA_GROUP_NONE, true, true);
        za_mix_set_master_level(0.0f);
        const std::vector<int16_t> silent = render(both, frames);
        ZTEST_CHECK(same(silent, std::vector<int16_t>(silent.size(), 0), 600 * 2));
        za_bank_destroy(both);
    }
    reset_levels();

    /* A stream tagged with a group follows it; its volume word and the level multiply. */
    {
        ZaBank *b = za_bank_create(ZA_SOUND_MEMORY_SIZE, ZA_MAX_VOICES);
        std::vector<int16_t> samples(static_cast<size_t>(frames) * 2, 4000);
        za_pcm_stream_write(b, 1, samples.data(), 1000);
        za_pcm_stream_set_group(b, 1, ZA_GROUP_MOVIES);
        za_mix_set_group_level(ZA_GROUP_MOVIES, 0.0f);
        za_pcm_stream_write(b, 1, samples.data(), 1000);
        const std::vector<int16_t> out = render(b, frames);
        ZTEST_CHECK(out[0] != 0); /* the first frames are still ramping down */
        ZTEST_CHECK(out[static_cast<size_t>(frames) * 2 - 2] == 0);
        /* A group value outside the list is no group. */
        za_voice_set_group(b, 0, 99);
        za_pcm_stream_set_group(b, 0, -3);
        za_bank_destroy(b);
    }
    reset_levels();

    ZTEST_CHECK(za_mix_group_level(ZA_GROUP_NONE) == 1.0f);
    za_mix_set_group_level(ZA_GROUP_VOICES, 2.0f);
    ZTEST_CHECK(za_mix_group_level(ZA_GROUP_VOICES) == 1.0f); /* limited to 0..1 */
    za_mix_set_group_level(ZA_GROUP_VOICES, -1.0f);
    ZTEST_CHECK(za_mix_group_level(ZA_GROUP_VOICES) == 0.0f);
    reset_levels();

    za_bank_destroy(only_music);
    za_bank_destroy(only_effect);
    za_bank_destroy(plain);
    ZTEST_END();
}
