/* The free camera in the drawing of Episode III (zohar/zdbg_freecam.h has the controller).
 *
 * The game's camera code goes on unchanged: every frame the camera update of the field (cameraUpdateFrame), of the
 * battle (battleCameraUpdate) or of the minigame writes the travel record of studio camera 0 (position, rotation, field
 * of view) and moves the camera (cameraSyncMove, xglCameraMove), which builds the view and projection matrices the
 * drawing reads. While the free camera is on and not attached, x3_freecam_apply, called at the end of cameraSyncMove,
 * replaces the travel with the controller's pose and moves the camera again, so that the whole drawing takes the free
 * pose. x3_freecam_restore, called where the field's, the battle's and the minigame's camera updates begin, puts the
 * game's travel back first, so that the game's own code reads its camera as without the free camera.
 *
 * A cut scene whose camera another path moves (the event camera's own xglCameraMove) is not replaced.
 *
 * The controller's drawing switches (no culling, no filters, no fog) are not wired into Episode III's drawing yet:
 * x3_freecam_draw_switches gives them while the pose is replaced, for the drawing code to read. */
#ifndef X3_FREECAM_H
#define X3_FREECAM_H

#ifdef __cplusplus
extern "C" {
#endif

struct XglCamera;

/* Registers the game with the controller. */
void x3_freecam_register(void);
/* Right after the game moved studio camera 0 for the frame (cameraSyncMove): keeps its pose as the game camera's and,
 * while the free camera is on, draws with the controller's pose instead. */
void x3_freecam_apply(struct XglCamera *camera);
/* Before the game's camera update reads its camera: puts the game's pose back. */
void x3_freecam_restore(void);
/* True while the drawing of studio camera 0 runs with the free camera's pose. */
int x3_freecam_replacing(void);
/* The controller's drawing switches while the drawing runs with the free camera's pose, 0 otherwise. */
unsigned x3_freecam_draw_switches(void);

#ifdef __cplusplus
}
#endif

#endif
