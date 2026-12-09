/* The free camera in the drawing (x3_freecam.h), and the game's side of its controller (zohar/zdbg_freecam.h): the
 * game camera's pose and the point "go to the player" goes to. */
#include "x3_freecam.h"

#include "x3_battle_tools.h"
#include "x3_boot.h"
#include "x3_frame.h"
#include "main/rg_dispmodel.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"
#include "ov02/unit_tbl.h"

#include "zohar/zdbg_freecam.h"

#include <string.h>

void x3_xglCameraMove(XglCamera *camera);

/* The camera the pose below was taken from, the pose the game's camera update wrote (position, the angles about x, y
 * and z in radians and the field of view of the travel record, as the controller's pitch, yaw and roll), and whether
 * the drawing of this frame replaced it. */
static XglCamera *sCamera;
static struct {
    float position[3];
    float rotation[3];
    float fov;
} sGame;
static int sGameValid;
static int sReplaced;
static int sWasReplaced;
/* The picture being drawn shows an event scene with the free pose (x3_freecam_scene_begin). */
static int sScene;

/* The game's camera move on the camera. It works on the game's matrix stack, which is put back as it was, so that the
 * drawing code that follows finds the stack as it left it. */
static void move_camera(XglCamera *camera) {
    XglMatrixStack saved;

    memcpy(&saved, &x3_xglMatrixStack, sizeof(saved));
    x3_xglCameraMove(camera);
    memcpy(&x3_xglMatrixStack, &saved, sizeof(saved));
}

void x3_freecam_restore(void) {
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
    sReplaced = 0;
}

void x3_freecam_apply(XglCamera *camera) {
    ZdbgFreecamView view;
    CameraTravel *travel;

    if (camera == 0)
        return;
    sReplaced = 0;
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
    if (!zdbg_freecam_active() || !zdbg_freecam_view(&view) || view.attached) {
        if (sWasReplaced) {
            x3_frame_camera_cut();
            sWasReplaced = 0;
        }
        return;
    }
    if (!sWasReplaced)
        x3_frame_camera_cut();
    travel->position.x = view.pose.position[0];
    travel->position.y = view.pose.position[1];
    travel->position.z = view.pose.position[2];
    travel->rotation.x = view.pose.pitch;
    travel->rotation.y = view.pose.yaw;
    travel->rotation.z = view.pose.roll;
    travel->fov = view.pose.fov;
    move_camera(camera);
    sReplaced = 1;
    sWasReplaced = 1;
}

void x3_freecam_scene_pose(XglCamera *camera, const float position[3], const float rotation[3], float fov) {
    sCamera = camera;
    memcpy(sGame.position, position, sizeof(sGame.position));
    memcpy(sGame.rotation, rotation, sizeof(sGame.rotation));
    sGame.fov = fov;
    sGameValid = 1;
}

int x3_freecam_scene_begin(float position[3], float rotation[3], float *fov) {
    ZdbgFreecamView view;
    const int replace = zdbg_freecam_active() && zdbg_freecam_view(&view) && !view.attached;

    if (replace != sWasReplaced) {
        x3_frame_camera_cut();
        sWasReplaced = replace;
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

void x3_freecam_scene_end(void) {
    sScene = 0;
}

int x3_freecam_replacing(void) {
    return sReplaced || sScene;
}

int x3_freecam_game_camera(CameraTravel *out) {
    if (!x3_freecam_replacing() || !sGameValid || out == 0)
        return 0;
    memset(out, 0, sizeof(*out));
    out->position.x = sGame.position[0];
    out->position.y = sGame.position[1];
    out->position.z = sGame.position[2];
    out->rotation.x = sGame.rotation[0];
    out->rotation.y = sGame.rotation[1];
    out->rotation.z = sGame.rotation[2];
    out->fov = sGame.fov;
    return 1;
}

int x3_freecam_hide_bars(void) {
    return (zdbg_freecam_switches() & ZDBG_FREECAM_NO_BARS) != 0;
}

unsigned x3_freecam_draw_switches(void) {
    return x3_freecam_replacing() ? zdbg_freecam_switches() : 0u;
}

int x3_freecam_draws_all(const XglCamera *camera) {
    return camera != 0 && camera == sCamera && (x3_freecam_draw_switches() & ZDBG_FREECAM_NO_CULLING) != 0;
}

void x3_freecam_movie(void) {
    sGameValid = 0;
}

/* ---- What the controller asks ---- */

static bool game_pose(void *user, ZdbgFreecamPose *out) {
    (void)user;
    if (!x3_boot_in_game() || !sGameValid)
        return false;
    memcpy(out->position, sGame.position, sizeof(out->position));
    out->pitch = sGame.rotation[0];
    out->yaw = sGame.rotation[1];
    out->roll = sGame.rotation[2];
    out->fov = sGame.fov;
    return true;
}

/* The player's feet in the field, or the first living party unit's in a battle. */
static bool player_point(void *user, float out[3]) {
    const XenoActor *actor = 0;

    (void)user;
    if (!x3_boot_in_game())
        return false;
    if (x3_battle_tools_in_battle()) {
        int slot;

        for (slot = 0; slot < 3 && !actor; slot++) {
            const BattleUnit *unit = x3_battle_tools_unit_at(slot);

            if (unit && unit->motionActor && !(unit->targetingFlags & BATTLE_UNIT_UNTARGETABLE))
                actor = unit->motionActor;
        }
    } else {
        const RgDispModel *player = x3_RgDispModelFindByKey(0);

        if (player && (player->modelFlags & 1))
            actor = player->actor;
    }
    if (!actor)
        return false;
    out[0] = actor->position.x;
    out[1] = actor->position.y;
    out[2] = actor->position.z;
    return true;
}

void x3_freecam_register(void) {
    ZdbgFreecamGame game;

    memset(&game, 0, sizeof(game));
    game.game_pose = game_pose;
    game.player_point = player_point;
    zdbg_freecam_set_game(&game);
}
