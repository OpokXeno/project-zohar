/* The camera shots a tester saves from the free camera: one entry per shot in camera_shots.toml in the
 * data folder, with what it takes to see the same picture again. */
#ifndef ZOHAR_APP_CAMERA_SHOTS_H
#define ZOHAR_APP_CAMERA_SHOTS_H

#include "zohar/zdbg_freecam.h"
#include "zohar/zgame.h"

#include <cstdint>
#include <string>

struct CameraShot {
    std::string game, saved, where, state; /* the game's id, the local time, the game's own two sentences */
    uint64_t frame = 0;                    /* the logic frame of the session */
    uint64_t state_frames = 0;             /* logic frames since the game's state last changed */
    ZdbgFreecamPose pose = {};
    unsigned switches = 0; /* ZDBG_FREECAM_ */
};

/* The entry of the file. Its command puts the free camera there again in the debug console. */
std::string camera_shot_text(const CameraShot &shot);
/* Adds the pose drawn now to the file. result gets the sentence for the notice. Main thread. */
int camera_shot_save(const ZGameModule *game, const ZdbgFreecamPose &pose, std::string *result);

#endif
