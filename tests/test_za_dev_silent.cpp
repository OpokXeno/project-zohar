/* The silent output of hidden runs: with the environment asking for a sound system that does not
 * exist, a silent device still opens, on the platform library's null output, and takes the sound
 * at the real rate. */
#include "zohar/za_dev.h"
#include "zohar/zp.h"
#include "ztest.h"

#include <SDL3/SDL.h>
#include <cstring>

int main() {
    /* Without the silent choice this name would make every output fail to open. */
    SDL_setenv_unsafe("SDL_AUDIODRIVER", "no-such-sound-system", 1);
    zp_init("zohar-test");
    za_dev_set_silent(true);
    ZaBank *bank = za_bank_create(2u << 20, 48);
    ZaDevice *device = za_dev_open(bank);
    ZTEST_CHECK(device != nullptr);
    if (!device)
        ZTEST_END();
    const char *driver = SDL_GetCurrentAudioDriver();
    printf("output driver: %s\n", driver ? driver : "(none)");
    ZTEST_CHECK(driver != nullptr && std::strcmp(driver, "dummy") == 0);
    uint64_t start = zp_time_ns();
    zp_sleep_until_ns(start + 500000000ull);
    uint64_t played = za_dev_played_ns(device);
    uint64_t rendered = za_bank_frames_rendered(bank);
    printf("after 0.5 s: %llu frames rendered, %.3f s played\n", static_cast<unsigned long long>(rendered),
           static_cast<double>(played) / 1e9);
    /* The real rate: neither stopped nor running ahead of the wall clock. */
    ZTEST_CHECK(played >= 200000000ull);
    ZTEST_CHECK(played <= 800000000ull);
    za_dev_close(device);
    za_bank_destroy(bank);
    zp_shutdown();
    ZTEST_END();
}
