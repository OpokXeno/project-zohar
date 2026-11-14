/* The free camera in the game's drawing (x1_freecam.h).
 *
 * The debug copy is the game's own StudioCamera of studio 0, copied whole, with the travel
 * position, rotation and field of view of the controller's pose, moved with the game's own
 * x1_xglCameraMove. It therefore keeps the game camera's screen window, resolution, clip range and
 * port effect, and every matrix and plane set the drawing code reads comes out as the game would
 * compute it for that pose. While the controller follows the game camera (attached) the copy
 * keeps the game camera's own travel, and the copy must then equal the game camera to the bit:
 * that is what the check of the redirect compares.
 *
 * The camera move works on the game's matrix stack, which is saved and put back around it, so
 * that the drawing code that follows finds the stack as it left it (x1_freecam_game.c).
 *
 * The copy is built at the first scope after a frame was handed over and kept for the frame. The
 * frame's game thread passes come first (they run in one round of the game's threads and the
 * render step that flushes them in the next), so both see one pose. */
#include "x1_freecam.h"

#include "common.h"
#include "shared.h"

#include "zohar/zdbg_freecam.h"

#include <string.h>
#include "x1_frame.h"

/* The game's camera functions, given at registration (x1_freecam_game.c), so that the drawing
 * code that calls the scopes needs no more of the game than it has. */
static StudioCamera *(*sActiveCamera)(int studio_index);
static void (*sMoveCamera)(StudioCamera *camera);
static int (*sJumped)(const StudioCamera *before, const StudioCamera *now);

/* The game camera's travel record inside the StudioCamera (src/main/xgl_camera.h CameraTravel):
 * the angles about x, y and z in radians, the eye position and the field of view. Its rotation
 * is applied y, then x, then z, and the view looks along -z: the angles are the controller's
 * pitch, yaw and roll as they are. */

static int sDepth;
static int sBuilt;              /* the copy is built for the frame being drawn */
static StudioCamera *sBuiltFor; /* the game camera it was built from */
static int sUsed;               /* a scope of this frame drew with the copy */
static StudioCamera sDrawn;     /* the copy that drew the frame handed over last */
static int sHasDrawn;
static int sViewWarp = -1;      /* x1_freecam_view_warped of the frame being drawn */

/* The free view's own far-cull bits of the actors (x1_freecam_actor_bits), kept while the free
 * camera draws frame after frame and forgotten when it stops. */
#define ACTOR_BITS 256
static struct {
    const void *actor;
    unsigned bits;
} sActorBits[ACTOR_BITS];
static int sActorBitCount;

static void build(StudioCamera *game) {
    ZdbgFreecamView view;

    memcpy(&x1_freecam_camera, game, sizeof(x1_freecam_camera));
    if (zdbg_freecam_view(&view) && !view.attached) {
        x1_freecam_camera.position.vector.x = view.pose.position[0];
        x1_freecam_camera.position.vector.y = view.pose.position[1];
        x1_freecam_camera.position.vector.z = view.pose.position[2];
        x1_freecam_camera.rotation.vector.x = view.pose.pitch;
        x1_freecam_camera.rotation.vector.y = view.pose.yaw;
        x1_freecam_camera.rotation.vector.z = view.pose.roll;
        x1_freecam_camera.fov = view.pose.fov;
    }
    sMoveCamera(&x1_freecam_camera);
    sBuilt = 1;
    sBuiltFor = game;
    sViewWarp = sHasDrawn ? sJumped(&sDrawn, &x1_freecam_camera) : -1;
}

int x1_freecam_view_warped(void) {
    return sViewWarp;
}

unsigned *x1_freecam_actor_bits(const void *actor, unsigned stored_bits, int *known) {
    int i;

    for (i = 0; i < sActorBitCount; i++) {
        if (sActorBits[i].actor == actor) {
            *known = 1;
            return &sActorBits[i].bits;
        }
    }
    *known = 0;
    if (sActorBitCount == ACTOR_BITS)
        return 0;
    sActorBits[sActorBitCount].actor = actor;
    sActorBits[sActorBitCount].bits = stored_bits;
    return &sActorBits[sActorBitCount++].bits;
}

void x1_freecam_scope_begin(void) {
    StudioCamera *game;

    if (!zdbg_freecam_active() || sActiveCamera == 0) {
        /* The game camera draws again after the free camera drew the frame before: a cut. */
        if (sHasDrawn)
            x1_frame_camera_cut();
        return;
    }
    if (sDepth++ > 0)
        return;
    game = sActiveCamera(0);
    if (game == 0)
        return;
    if (!sBuilt || sBuiltFor != game) {
        /* The free camera draws in the game camera's place from this frame on: a cut. */
        if (!sHasDrawn)
            x1_frame_camera_cut();
        build(game);
    }
    x1_freecam_replaced = game;
    x1_freecam_draw_switches = zdbg_freecam_switches();
    sUsed = 1;
}

void x1_freecam_scope_end(void) {
    if (sDepth == 0)
        return;
    if (--sDepth == 0) {
        x1_freecam_replaced = 0;
        x1_freecam_draw_switches = 0;
    }
}

void x1_freecam_frame_end(void) {
    if (sUsed)
        memcpy(&sDrawn, &x1_freecam_camera, sizeof(sDrawn));
    else
        sActorBitCount = 0;
    sHasDrawn = sUsed;
    sUsed = 0;
    sBuilt = 0;
}

void x1_freecam_set_camera_functions(StudioCamera *(*active_camera)(int studio_index),
                                     void (*move_camera)(StudioCamera *camera),
                                     int (*jumped)(const StudioCamera *before, const StudioCamera *now)) {
    sActiveCamera = active_camera;
    sMoveCamera = move_camera;
    sJumped = jumped;
}

const StudioCamera *x1_freecam_view_camera(void) {
    if (!zdbg_freecam_active())
        return 0;
    if (sBuilt)
        return &x1_freecam_camera;
    return sHasDrawn ? &sDrawn : 0;
}
