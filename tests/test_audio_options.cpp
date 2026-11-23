/* The sound options: start values that change nothing, the levels reaching the mixer at once, the
 * muting while the window is in the background, the choice of device and its notices. */
#include "audio_options.h"

#include "zohar/za.h"
#include "zohar/za_dev.h"
#include "zohar/zdbg_problems.h"
#include "zohar/zp.h"
#include "ztest.h"

#include <cstring>

int main() {
    zp_init("zohar-test");
    ZcfgRegistry *r = zcfg_registry_create();
    AudioOptions o;
    audio_register_options(r, &o);

    /* The start values: full levels, the default device, the library's buffer, no muting. */
    ZTEST_CHECK_EQ(zcfg_get_int(o.master), 100);
    ZTEST_CHECK_EQ(zcfg_get_int(o.music), 100);
    ZTEST_CHECK_EQ(zcfg_get_int(o.effects), 100);
    ZTEST_CHECK_EQ(zcfg_get_int(o.voices), 100);
    ZTEST_CHECK_EQ(zcfg_get_int(o.movies), 100);
    ZTEST_CHECK(!zcfg_get_bool(o.mute_unfocused));
    ZTEST_CHECK_EQ(std::strcmp(zcfg_get_string(o.device), ""), 0);
    ZTEST_CHECK_EQ(zcfg_get_int(o.latency), ZA_DEV_LATENCY_NORMAL);
    ZTEST_CHECK_EQ(audio_group_of_key("audio.volume.music"), ZA_GROUP_MUSIC);
    ZTEST_CHECK_EQ(audio_group_of_key("audio.volume.master"), -1);
    ZTEST_CHECK_EQ(audio_group_of_key("video.vsync"), -1);

    AudioRuntime *a = audio_start(o, 0);
    ZTEST_CHECK(za_mix_master_level() == 1.0f);
    for (int g = ZA_GROUP_MUSIC; g < ZA_GROUP_COUNT; g++)
        ZTEST_CHECK(za_mix_group_level(g) == 1.0f);

    /* A change reaches the mixer at once. */
    zcfg_set_int(o.music, 40);
    zcfg_set_int(o.voices, 0);
    zcfg_set_int(o.master, 75);
    ZTEST_CHECK(za_mix_group_level(ZA_GROUP_MUSIC) > 0.399f && za_mix_group_level(ZA_GROUP_MUSIC) < 0.401f);
    ZTEST_CHECK(za_mix_group_level(ZA_GROUP_VOICES) == 0.0f);
    ZTEST_CHECK(za_mix_group_level(ZA_GROUP_EFFECTS) == 1.0f);
    ZTEST_CHECK(za_mix_master_level() > 0.749f && za_mix_master_level() < 0.751f);

    /* The muting follows the window's focus, only when asked for, and keeps the groups' own levels. */
    audio_turn(a, true);
    ZTEST_CHECK(za_mix_master_level() > 0.749f); /* not asked for: no muting */
    audio_turn(a, false);
    zcfg_set_bool(o.mute_unfocused, true);
    ZTEST_CHECK(za_mix_master_level() > 0.749f); /* the window has not lost the focus yet */
    audio_turn(a, true);
    ZTEST_CHECK(za_mix_master_level() == 0.0f);
    ZTEST_CHECK(za_mix_group_level(ZA_GROUP_MUSIC) > 0.399f);
    audio_turn(a, false);
    ZTEST_CHECK(za_mix_master_level() > 0.749f);

    /* A device that is not there: the default plays and the notice is a problem of the hub. */
    ZaBank *bank = za_bank_create(2u << 20, 48);
    ZaDevice *device = za_dev_open(bank);
    if (device) {
        int before[3];
        zdbg_problem_counts(before);
        zcfg_set_string(o.device, "There is no such device");
        audio_turn(a, false);
        int after[3];
        zdbg_problem_counts(after);
        ZTEST_CHECK_EQ(after[ZDBG_WARNING], before[ZDBG_WARNING] + 1);
        zcfg_set_string(o.device, "");
        zcfg_set_int(o.latency, ZA_DEV_LATENCY_LOW);
        audio_turn(a, false);
        za_dev_close(device);
    }
    za_bank_destroy(bank);

    audio_stop(a);
    /* After the session the options do nothing to the mixer. */
    zcfg_set_int(o.music, 10);
    ZTEST_CHECK(za_mix_group_level(ZA_GROUP_MUSIC) > 0.399f);
    zcfg_registry_destroy(r);
    zp_shutdown();
    ZTEST_END();
}
