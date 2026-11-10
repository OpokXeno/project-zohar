/* The audio device with the system's dummy output: the bank is pulled and played time advances. */
#include "zohar/za_dev.h"
#include "zohar/zp.h"
#include "ztest.h"

int main() {
    zp_init("zohar-test");
    ZaBank *bank = za_bank_create(2u << 20, 48);
    ZaDevice *device = za_dev_open(bank);
    if (!device) {
        printf("no audio output on this machine, skipped\n");
        return 77;
    }
    za_dev_set_volume(device, 0.5f);
    uint64_t start = zp_time_ns();
    zp_sleep_until_ns(start + 300000000ull);
    uint64_t rendered = za_bank_frames_rendered(bank);
    uint64_t played = za_dev_played_ns(device);
    printf("after 0.3 s: %llu frames rendered, %.3f s played\n", static_cast<unsigned long long>(rendered),
                static_cast<double>(played) / 1e9);
    ZTEST_CHECK(rendered > 4800);        /* the device pulled at least a tenth of a second */
    ZTEST_CHECK(played <= 600000000ull); /* and did not claim more than twice the wall time */
    ZTEST_CHECK_EQ(za_dev_clock_source(device) >= played, 1);
    za_dev_pause(device, true);
    za_dev_close(device);
    za_bank_destroy(bank);
    zp_shutdown();
    ZTEST_END();
}
