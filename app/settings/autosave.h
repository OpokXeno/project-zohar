/* The automatic save: every few minutes of play the game's own save data is written into the
 * autosave slot of the game's store, at the first moment after that the game could save by itself.
 *
 * The program keeps the clock and the options; the game module says when it can save and writes
 * its save data (ZGameModule.autosave_wait_reason and autosave_write, zgame.h). Play time is the
 * time of the game's logic frames: it stands still while the game is paused, also when the window is
 * in the background, and goes with the game's speed. A deterministic run (--step, --replay) saves
 * only when a test asks for it, with saves.autosave_test_seconds or the debug action
 * saves.autosave, and then counts its time in logic frames. */
#ifndef ZOHAR_APP_AUTOSAVE_H
#define ZOHAR_APP_AUTOSAVE_H

#include "zohar/zcfg.h"
#include "zohar/zdbg.h"
#include "zohar/zgame.h"

#include <cstdint>

struct AutosaveOptions {
    ZcfgOption *enabled = nullptr;      /* saves.autosave */
    ZcfgOption *minutes = nullptr;      /* saves.autosave_minutes: one of kAutosaveMinutes */
    ZcfgOption *notice = nullptr;       /* saves.autosave_notice */
    ZcfgOption *test_seconds = nullptr; /* saves.autosave_test_seconds, not listed: 0, or the interval for tests */
    ZcfgOption *save_anywhere = nullptr; /* saves.save_anywhere: the game's menu offers its save screen anywhere */
};
void autosave_register_options(ZcfgRegistry *r, AutosaveOptions *out);

/* The interval of the options in nanoseconds of play: 0 when the automatic save is off. A
 * deterministic run saves only with the test interval. */
uint64_t autosave_interval_ns(const AutosaveOptions &options, bool deterministic);

/* What the clock says at a turn. */
enum AutosaveStep {
    AUTOSAVE_IDLE = 0, /* nothing to do */
    AUTOSAVE_WAIT,     /* a save is due and waits for a moment the game can save */
    AUTOSAVE_NOW       /* save now */
};

/* The clock of the automatic save, apart from the session so that tests drive it. */
struct AutosaveTimer {
    uint64_t played_ns = 0; /* play since the last save, or since the automatic save was turned on */
    uint64_t ready_ns = 0;  /* play since the game last said it could not save, while a save is due */
    bool asked = false;     /* a save asked for now (the debug action), whatever the interval */
    bool waiting = false;   /* the last step was AUTOSAVE_WAIT */
};
/* A due save is made once the game has allowed it for this long without a break, so that it is not
 * taken on the first frame after a battle, a scene or a place change, while the field settles. */
const uint64_t kAutosaveSettleNs = 1000000000ull;
/* Adds the play since the last turn and says what to do. interval_ns 0 (off) forgets the play counted
 * and leaves only a save asked for. ready: the game could save now (asked only when a save is due;
 * pass a function so that the game is not asked otherwise). A due save waits until the game has been
 * ready for kAutosaveSettleNs of play. */
AutosaveStep autosave_timer_step(AutosaveTimer *t, uint64_t played_ns, uint64_t interval_ns, bool (*ready)(void *),
                                 void *user);
/* After a save: a good one starts the count again; a failed one is tried again after a minute of play. */
void autosave_timer_done(AutosaveTimer *t, bool ok, uint64_t interval_ns);
const uint64_t kAutosaveRetryNs = 60ull * 1000000000ull;

/* The automatic save of a session. */
struct AutosaveRuntime;
/* notify (may be null) shows a short line to the player over the picture when a save was written and the
 * notice option allows: the session's own notice, the one of the profile switches and the gamepads. */
AutosaveRuntime *autosave_start(const ZGameModule *game, const AutosaveOptions &options, bool deterministic,
                                void (*notify)(void *user, const char *text), void *notify_user, int log);
/* At the main turn, after the debug actions: counts the logic frames that ran since the last turn
 * and saves when one is due and the game allows it. */
void autosave_turn(AutosaveRuntime *a);
/* Asks for a save now (the debug action saves.autosave): it is made at the first moment the game
 * allows, the interval and the switch aside. False for a game without the automatic save. */
bool autosave_ask(AutosaveRuntime *a);
/* Whether the automatic save is on now: its options give it an interval. */
bool autosave_enabled(const AutosaveRuntime *a);
/* The saves written and the ones that failed in this session. */
int autosave_count(const AutosaveRuntime *a, int *failed);

#endif
