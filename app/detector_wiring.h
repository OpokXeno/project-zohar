/* The program's detectors in a session (zohar/zdbg_detectors.h): what only the program can give
 * them (the game's state text, the settings file), the hang watchdog and its heartbeat. All
 * calls are for the main thread. */
#ifndef ZOHAR_APP_DETECTOR_WIRING_H
#define ZOHAR_APP_DETECTOR_WIRING_H

#include "settings_autosave.h"

#include "zohar/zgame.h"

#include <cstdint>

struct DetectorStart {
    const ZGameModule *game = nullptr;
    bool deterministic = false;           /* a --step run or a replay: no real-time judgement */
    bool has_window = false;              /* the close button can be looked for during a hang */
};

/* Registers the detectors and starts the watchdog. */
void detectors_start(const DetectorStart &start);
/* The settings file's writes, once they are followed (null for none). */
void detectors_set_settings(SettingsAutosave *autosave);
/* Once per main turn: the watchdog's heartbeat, and a few times a second the game's state. */
void detectors_turn();
/* In each turn of a pause that the tester asked for: the program answers, so no hang. */
void detectors_held_turn();
/* Around a pause of the main turn that is meant (the window lost the focus, or the system holds
 * it). why says which, for a hang's report: a text that stays valid. */
void detectors_pause(bool paused, const char *why);
/* Logic frames since the game's state text last changed, to within half a second. */
uint64_t detectors_state_frames();
/* At the end of the session, before what follows the game's run. */
void detectors_end();

#endif
