/* The game's side of the free camera's controller (zohar/zdbg_freecam.h): the game camera's pose
 * and the point the camera goes to for "go to the player". */
#include "x1_freecam.h"

#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"

#include "zohar/zdbg_freecam.h"
#include "zohar/zrt.h"

#include <string.h>

extern StudioCamera *x1_xglStudioSelectGetActiveCamera(int studio_index);
extern int x1_debug_world_reference_point(float out[3]);
extern void x1_xglCameraMove(StudioCamera *camera);

/* The game's camera move on the debug copy. It works on the game's matrix stack, which is put
 * back as it was, so that the drawing code that follows finds the stack as it left it. */
static void move_camera(StudioCamera *camera) {
    XglMatrixStack saved;

    memcpy(&saved, &x1_xglMatrixStack, sizeof(saved));
    x1_xglCameraMove(camera);
    memcpy(&x1_xglMatrixStack, &saved, sizeof(saved));
}

/* The logic frame after the last one that a full-screen movie showed, 0 for none. */
static uint64_t sMovieEnd;

void x1_freecam_movie_frame(void) {
    sMovieEnd = zrt_clock_frame_count() + 1;
}

/* ---- What the controller asks ---- */

static bool game_pose(void *user, ZdbgFreecamPose *out) {
    const StudioCamera *camera = x1_xglStudioSelectGetActiveCamera(0);

    (void)user;
    if (camera == 0 || zrt_clock_frame_count() <= sMovieEnd)
        return false;
    out->position[0] = camera->position.vector.x;
    out->position[1] = camera->position.vector.y;
    out->position[2] = camera->position.vector.z;
    out->pitch = camera->rotation.vector.x;
    out->yaw = camera->rotation.vector.y;
    out->roll = camera->rotation.vector.z;
    out->fov = camera->fov;
    return true;
}

/* The player's chest in a field, the battle camera's target in a battle. */
static bool player_point(void *user, float out[3]) {
    (void)user;
    if (!x1_debug_world_reference_point(out))
        return false;
    out[1] += 1.0f;
    return true;
}

void x1_freecam_register(void) {
    ZdbgFreecamGame game;

    memset(&game, 0, sizeof(game));
    game.game_pose = game_pose;
    game.player_point = player_point;
    zdbg_freecam_set_game(&game);
    x1_freecam_set_camera_functions(x1_xglStudioSelectGetActiveCamera, move_camera);
}
