/* The camera shots a tester saves from the free camera: one entry per shot in camera_shots.toml in the
 * data folder, with what it takes to see the same picture again, and the picture itself in camera_shots/.
 * The picture tells the exact frame of a cut scene, whose frames a player's buttons and loads shift. */
#ifndef ZOHAR_APP_CAMERA_SHOTS_H
#define ZOHAR_APP_CAMERA_SHOTS_H

#include "zohar/zdbg_freecam.h"
#include "zohar/zgame.h"

#include <cstdint>
#include <functional>
#include <string>

struct CameraShot {
    std::string game, saved, where, state, picture; /* the game's id, the local time, the game's own two sentences */
    uint64_t frame = 0;                             /* the logic frame of the session */
    uint64_t state_frames = 0;                      /* logic frames since the game's state last changed */
    ZdbgFreecamPose pose = {};
    unsigned switches = 0; /* ZDBG_FREECAM_ */
    bool hide_interface = false; /* render.option hide_interface was on: the picture has no text or radar */
};

/* The entry of the file. Its command puts the free camera there again in the debug console. */
std::string camera_shot_text(const CameraShot &shot);
/* Adds the pose to the file and has the game's picture written to a path. result gets the sentence for the
 * notice. Main thread. */
int camera_shot_save(const ZGameModule *game, const ZdbgFreecamPose &pose, bool hide_interface,
                     const std::function<bool(const std::string &path)> &write_picture, std::string *result);

#endif
