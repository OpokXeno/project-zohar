/* The free camera in the game's drawing (zohar/zdbg_freecam.h has the controller).
 *
 * While the free camera is on, the game's drawing passes run inside a drawing scope
 * (x1_freecam_scope_begin and _end). Inside it the studio camera getters (xgl_studio.c) return a
 * debug copy of studio 0's active camera, rebuilt once per frame with the game's own camera move
 * from the controller's pose, in place of the game camera. Everything outside the scopes (the
 * game's logic, the camera's own update, scripts and effects that drive or read the camera) sees
 * the game camera, which keeps running unchanged. With the free camera off, a scope is one
 * branch and a getter one comparison. */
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

/* Inside a scope: whether the free view's camera jumped since the frame before, by the test the
 * game makes for its own camera (nmlModelAskNonLinearCamera) between the copy and the one that
 * drew the frame before: 1 or 0, -1 when unknown (the first frame of the free camera). */
int x1_freecam_view_warped(void);
/* The free view's copy of an actor's far-cull bits (renderLevel 0x100), which the game keeps in
 * the actor for its own camera. A new entry starts with stored_bits and sets *known to 0. Null
 * when the table is full. */
unsigned *x1_freecam_actor_bits(const void *actor, unsigned stored_bits, int *known);

/* Scopes nest. Every begin is matched by an end on the same thread, with no task switch between. */
void x1_freecam_scope_begin(void);
void x1_freecam_scope_end(void);
/* At the hand-over of a frame: the next scope builds the copy again. */
void x1_freecam_frame_end(void);
/* The camera of the frame the game draws now, which the program's turn shows its overlay with:
 * the debug copy built for it, or the copy of the frame before when none is built yet. Null
 * while the free camera is off or has drawn nothing. For the world layers, main thread. */
const StudioCamera *x1_freecam_view_camera(void);
/* Registers the game with the controller (x1_freecam_game.c). */
void x1_freecam_register(void);
/* The game's getter of a studio's active camera, used outside a scope, its camera move, which
 * leaves the matrix stack as it found it, and its test of a camera jump. Given by
 * x1_freecam_register. */
void x1_freecam_set_camera_functions(StudioCamera *(*active_camera)(int studio_index),
                                     void (*move_camera)(StudioCamera *camera),
                                     int (*jumped)(const StudioCamera *before, const StudioCamera *now));

#endif
