/* The free camera in the game's drawing (zohar/zdbg_freecam.h has the controller).
 *
 * The free camera is a view of another camera than the game's: the game's logic, its camera and
 * the entry of every model (the model library's view rule, its level of detail and its sort)
 * keep the game camera, and the render step draws what was entered with the free camera. While
 * the free camera is on, the drawing passes of the render step run inside a drawing scope
 * (x1_freecam_scope_begin and _end). Inside it the studio camera getters (xgl_studio.c) return a
 * debug copy of studio 0's active camera, rebuilt once per frame with the game's own camera move
 * from the controller's pose, in place of the game camera. The views the flush opens with it are
 * not the game camera's, so the scene tests every block against its frustum, also the blocks the
 * game's view rule left out (zr_scene_cull_block), and the flush sorts the alpha groups again from
 * where it stands. Everything outside the scopes sees the game camera, which keeps running
 * unchanged. With the free camera off, a scope is one branch and a getter one comparison. */
#ifndef X1_FREECAM_H
#define X1_FREECAM_H

typedef struct StudioCamera StudioCamera;

/* The game camera the current scope replaces, null outside a scope. */
extern StudioCamera *x1_freecam_replaced;
/* The debug copy the getters return in its place. */
extern StudioCamera x1_freecam_camera;
/* The controller's drawing switches (ZDBG_FREECAM_*) inside a scope, 0 outside. */
extern unsigned x1_freecam_draw_switches;

static inline StudioCamera *x1_freecam_swap(StudioCamera *camera) {
    return camera != 0 && camera == x1_freecam_replaced ? &x1_freecam_camera : camera;
}

/* The game camera behind a camera a getter returned: for the few drawing steps that keep state
 * from frame to frame for the game camera, which must go on as without the free camera. */
static inline StudioCamera *x1_freecam_game_camera(StudioCamera *camera) {
    return camera == &x1_freecam_camera && x1_freecam_replaced != 0 ? x1_freecam_replaced : camera;
}

/* Scopes nest. Every begin is matched by an end on the same thread, with no task switch between. */
void x1_freecam_scope_begin(void);
void x1_freecam_scope_end(void);
/* At the hand-over of a frame: the next scope builds the copy again. */
void x1_freecam_frame_end(void);
/* The camera of the frame the game draws now, which the program's turn shows its overlay with:
 * the debug copy built for it, or the copy of the frame before when none is built yet. Null
 * while the free camera is off or has drawn nothing. For the world layers, main thread. */
const StudioCamera *x1_freecam_view_camera(void);
/* Each frame of a full-screen movie: the game shows no world (x1_freecam_game.c). */
void x1_freecam_movie_frame(void);
/* Registers the game with the controller (x1_freecam_game.c). */
void x1_freecam_register(void);
/* The game's getter of a studio's active camera, used outside a scope, and its camera move, which
 * leaves the matrix stack as it found it. Given by x1_freecam_register. */
void x1_freecam_set_camera_functions(StudioCamera *(*active_camera)(int studio_index),
                                     void (*move_camera)(StudioCamera *camera));

#endif
