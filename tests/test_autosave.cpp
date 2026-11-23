/* The clock of the automatic save (app/autosave.h): play time adds up, a save that is due waits for a
 * moment the game allows and is made once the game has allowed it for a second of play, a paused game adds nothing, the switch off forgets the
 * count, a save asked for is made whatever the interval, a failed save is tried again after a minute,
 * and a deterministic run saves only with the test interval. */
#include "autosave.h"
#include "ui_strings.h"

#include "zohar/zcfg.h"
#include "ztest.h"

namespace {

const uint64_t kSecond = 1000000000ull;
const uint64_t kMinute = 60 * kSecond;

struct Game {
    bool ready = true;
    int asked = 0;
};

bool ready(void *user) {
    Game *g = static_cast<Game *>(user);
    g->asked++;
    return g->ready;
}

} // namespace

int main() {
    ui_strings_register();
    ZcfgRegistry *r = zcfg_registry_create();
    AutosaveOptions options;
    autosave_register_options(r, &options);

    /* ---- The interval from the options ---- */
    ZTEST_CHECK_EQ(autosave_interval_ns(options, false), 10 * kMinute); /* on, every 10 minutes */
    ZTEST_CHECK_EQ(zcfg_set_from_text(options.minutes, "30"), Z_OK);
    ZTEST_CHECK_EQ(autosave_interval_ns(options, false), 30 * kMinute);
    ZTEST_CHECK_EQ(zcfg_set_from_text(options.minutes, "5"), Z_OK);
    ZTEST_CHECK_EQ(autosave_interval_ns(options, false), 5 * kMinute);
    ZTEST_CHECK_EQ(autosave_interval_ns(options, true), 0u); /* a deterministic run: off */
    zcfg_set_bool(options.enabled, false);
    ZTEST_CHECK_EQ(autosave_interval_ns(options, false), 0u);
    zcfg_set_int(options.test_seconds, 20); /* the test interval, also in a deterministic run */
    ZTEST_CHECK_EQ(autosave_interval_ns(options, true), 20 * kSecond);
    ZTEST_CHECK_EQ(autosave_interval_ns(options, false), 20 * kSecond);
    zcfg_reset(options.test_seconds);
    zcfg_reset(options.enabled);
    zcfg_reset(options.minutes);

    /* ---- Play time adds up to the interval ---- */
    const uint64_t interval = 10 * kMinute;
    AutosaveTimer t;
    Game game;
    ZTEST_CHECK_EQ(autosave_timer_step(&t, 9 * kMinute, interval, ready, &game), AUTOSAVE_IDLE);
    ZTEST_CHECK_EQ(game.asked, 0); /* the game is not asked before a save is due */
    /* A paused game: turns without play add nothing. */
    for (int i = 0; i < 1000; i++)
        ZTEST_CHECK_EQ(autosave_timer_step(&t, 0, interval, ready, &game), AUTOSAVE_IDLE);
    ZTEST_CHECK_EQ(t.played_ns, 9 * kMinute);
    /* Due, but the game cannot save (a battle, an event): it waits, and the play goes on counting. */
    game.ready = false;
    ZTEST_CHECK_EQ(autosave_timer_step(&t, kMinute, interval, ready, &game), AUTOSAVE_WAIT);
    ZTEST_CHECK(t.waiting);
    ZTEST_CHECK_EQ(autosave_timer_step(&t, 5 * kMinute, interval, ready, &game), AUTOSAVE_WAIT);
    ZTEST_CHECK_EQ(game.asked, 2);
    /* The game allows it again: the save waits for a second of play in that state, a break starts that
     * second again, and then the save is made and the count starts again. */
    game.ready = true;
    ZTEST_CHECK_EQ(autosave_timer_step(&t, kAutosaveSettleNs / 2, interval, ready, &game), AUTOSAVE_WAIT);
    game.ready = false;
    ZTEST_CHECK_EQ(autosave_timer_step(&t, kAutosaveSettleNs / 2, interval, ready, &game), AUTOSAVE_WAIT);
    game.ready = true;
    ZTEST_CHECK_EQ(autosave_timer_step(&t, kAutosaveSettleNs / 2, interval, ready, &game), AUTOSAVE_WAIT);
    ZTEST_CHECK_EQ(autosave_timer_step(&t, kAutosaveSettleNs / 2, interval, ready, &game), AUTOSAVE_NOW);
    autosave_timer_done(&t, true, interval);
    ZTEST_CHECK_EQ(t.played_ns, 0u);
    ZTEST_CHECK(!t.waiting);
    ZTEST_CHECK_EQ(autosave_timer_step(&t, interval - 1, interval, ready, &game), AUTOSAVE_IDLE);

    /* ---- A failed save is tried again after a minute of play ---- */
    ZTEST_CHECK_EQ(autosave_timer_step(&t, 1, interval, ready, &game), AUTOSAVE_WAIT);
    ZTEST_CHECK_EQ(autosave_timer_step(&t, kAutosaveSettleNs, interval, ready, &game), AUTOSAVE_NOW);
    autosave_timer_done(&t, false, interval);
    ZTEST_CHECK_EQ(autosave_timer_step(&t, kMinute - 1, interval, ready, &game), AUTOSAVE_IDLE);
    ZTEST_CHECK_EQ(autosave_timer_step(&t, 1, interval, ready, &game), AUTOSAVE_WAIT);
    ZTEST_CHECK_EQ(autosave_timer_step(&t, kAutosaveSettleNs, interval, ready, &game), AUTOSAVE_NOW);
    autosave_timer_done(&t, true, interval);

    /* ---- Off: nothing counts, and turning it on starts from nothing ---- */
    ZTEST_CHECK_EQ(autosave_timer_step(&t, 9 * kMinute, interval, ready, &game), AUTOSAVE_IDLE);
    ZTEST_CHECK_EQ(autosave_timer_step(&t, 60 * kMinute, 0, ready, &game), AUTOSAVE_IDLE);
    ZTEST_CHECK_EQ(t.played_ns, 0u);
    ZTEST_CHECK_EQ(autosave_timer_step(&t, 9 * kMinute, interval, ready, &game), AUTOSAVE_IDLE);

    /* ---- Asked for: now, whatever the interval, off included; it too waits for the game ---- */
    AutosaveTimer asked;
    asked.asked = true;
    game.ready = false;
    ZTEST_CHECK_EQ(autosave_timer_step(&asked, 0, 0, ready, &game), AUTOSAVE_WAIT);
    game.ready = true;
    ZTEST_CHECK_EQ(autosave_timer_step(&asked, kAutosaveSettleNs, 0, ready, &game), AUTOSAVE_NOW);
    autosave_timer_done(&asked, true, 0);
    ZTEST_CHECK(!asked.asked);
    ZTEST_CHECK_EQ(autosave_timer_step(&asked, 0, 0, ready, &game), AUTOSAVE_IDLE);

    zcfg_registry_destroy(r);
    ZTEST_END();
}
