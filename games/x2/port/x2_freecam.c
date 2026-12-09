/* The free camera in the drawing of the field (x2_freecam.h), and the game's side of its
 * controller (zohar/zdbg_freecam.h): the game camera's pose and the point "go to the player"
 * goes to. */
#include "x2_freecam.h"

#include "x2_boot.h"
#include "x2_debug_world.h"
#include "x2_frame.h"
#include "main/xgl_2.h"
#include "main/xgl_camera.h"
#include "main/xgl_studio.h"

#include "zohar/zdbg_freecam.h"

#include <string.h>

/* The camera the pose below was taken from, the pose the game's camera update wrote (position,
 * the angles about x, y and z in radians and the field of view of the camera's travel record, as
 * the controller's pitch, yaw and roll, which have the same meaning), and whether the drawing
 * of this frame replaced it. */
static XglCamera *sCamera;
static struct {
    float position[3];
    float rotation[3];
    float fov;
} sGame;
static int sGameValid;
static int sReplaced;
static int sWasReplacing;
/* The picture being drawn shows a cut scene with the free pose (x2_freecam_scene_begin). */
static int sScene;

/* The game's camera move on the camera. It works on the game's matrix stack, which is put back
 * as it was, so that the drawing code that follows finds the stack as it left it. */
static void move_camera(XglCamera *camera) {
    XglMatrixStack saved;

    memcpy(&saved, &x2_xglMatrixStack, sizeof(saved));
    x2_xglCameraMove(camera);
    memcpy(&x2_xglMatrixStack, &saved, sizeof(saved));
}

void x2_freecam_apply(XglCamera *camera) {
    ZdbgFreecamView view;
    CameraTravel *travel;

    if (camera == 0)
        return;
    travel = &camera->travel;
    sCamera = camera;
    sGame.position[0] = travel->position.x;
    sGame.position[1] = travel->position.y;
    sGame.position[2] = travel->position.z;
    sGame.rotation[0] = travel->rotation.x;
    sGame.rotation[1] = travel->rotation.y;
    sGame.rotation[2] = travel->rotation.z;
    sGame.fov = travel->fov;
    sGameValid = 1;
    sReplaced = 0;
    if (!zdbg_freecam_active() || !zdbg_freecam_view(&view) || view.attached) {
        if (sWasReplacing) {
            x2_frame_camera_cut();
            sWasReplacing = 0;
        }
        return;
    }
    if (!sWasReplacing) {
        x2_frame_camera_cut();
        sWasReplacing = 1;
    }
    travel->position.x = view.pose.position[0];
    travel->position.y = view.pose.position[1];
    travel->position.z = view.pose.position[2];
    travel->rotation.x = view.pose.pitch;
    travel->rotation.y = view.pose.yaw;
    travel->rotation.z = view.pose.roll;
    travel->fov = view.pose.fov;
    move_camera(camera);
    sReplaced = 1;
}

void x2_freecam_restore(void) {
    CameraTravel *travel;

    if (!sReplaced || sCamera == 0)
        return;
    travel = &sCamera->travel;
    travel->position.x = sGame.position[0];
    travel->position.y = sGame.position[1];
    travel->position.z = sGame.position[2];
    travel->rotation.x = sGame.rotation[0];
    travel->rotation.y = sGame.rotation[1];
    travel->rotation.z = sGame.rotation[2];
    travel->fov = sGame.fov;
    move_camera(sCamera);
    sReplaced = 0;
    if (!zdbg_freecam_active() && sWasReplacing) {
        x2_frame_camera_cut();
        sWasReplacing = 0;
    }
}

void x2_freecam_scene_pose(XglCamera *camera, const float position[3], const float rotation[3], float fov) {
    sCamera = camera;
    memcpy(sGame.position, position, sizeof(sGame.position));
    memcpy(sGame.rotation, rotation, sizeof(sGame.rotation));
    sGame.fov = fov;
    sGameValid = 1;
}

int x2_freecam_scene_begin(float position[3], float rotation[3], float *fov) {
    ZdbgFreecamView view;
    const int replace = zdbg_freecam_active() && zdbg_freecam_view(&view) && !view.attached;

    if (replace != sWasReplacing) {
        x2_frame_camera_cut();
        sWasReplacing = replace;
    }
    if (!replace)
        return 0;
    memcpy(position, view.pose.position, sizeof(view.pose.position));
    rotation[0] = view.pose.pitch;
    rotation[1] = view.pose.yaw;
    rotation[2] = view.pose.roll;
    *fov = view.pose.fov;
    sScene = 1;
    return 1;
}

void x2_freecam_scene_end(void) {
    sScene = 0;
}

int x2_freecam_replacing(void) {
    return sReplaced || sScene;
}

unsigned x2_freecam_draw_switches(void) {
    return x2_freecam_replacing() ? zdbg_freecam_switches() : 0u;
}

int x2_freecam_draws_all(const XglCamera *camera) {
    return camera != 0 && camera == sCamera && (x2_freecam_draw_switches() & ZDBG_FREECAM_NO_CULLING) != 0;
}

void x2_freecam_movie(void) {
    sGameValid = 0;
}

/* ---- What the controller asks ---- */

static bool game_pose(void *user, ZdbgFreecamPose *out) {
    (void)user;
    if (!x2_boot_in_game() || !sGameValid)
        return false;
    memcpy(out->position, sGame.position, sizeof(out->position));
    out->pitch = sGame.rotation[0];
    out->yaw = sGame.rotation[1];
    out->roll = sGame.rotation[2];
    out->fov = sGame.fov;
    return true;
}

/* The player's chest. */
static bool player_point(void *user, float out[3]) {
    (void)user;
    if (!x2_debug_world_reference_point(out))
        return false;
    out[1] += 1.0f;
    return true;
}

void x2_freecam_register(void) {
    ZdbgFreecamGame game;

    memset(&game, 0, sizeof(game));
    game.game_pose = game_pose;
    game.player_point = player_point;
    zdbg_freecam_set_game(&game);
}
