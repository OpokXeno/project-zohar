/* The free camera in the drawing of the field (zohar/zdbg_freecam.h has the controller).
 *
 * The game camera's records (gameWork.camera and its range) go on unchanged: the camera update
 * writes the studio camera's travel (position, rotation, field of view) from them every frame
 * and moves the camera, which builds the view and projection matrices the drawing reads. While
 * the free camera is on and not attached, x2_freecam_apply, called right after that move,
 * replaces the travel with the controller's pose and moves the camera again, so that the whole
 * drawing (models, map, effects, shadows) takes the free pose. x2_freecam_restore, called where
 * the next update begins, puts the game's travel back first, so that the game's own code reads its
 * camera as without the free camera (the stick directions of the player turn with the game's
 * camera, not the free one). The game's pose before the replacement is kept for the controller.
 *
 * Only the camera update of the field and of a scene loop go through this: a cut scene whose
 * camera the cut scene evaluator moves itself is not replaced. The drawing switches of the
 * controller (no culling, no filters, no fog) are not carried out. */
#ifndef X2_FREECAM_H
#define X2_FREECAM_H

struct XglCamera;

/* Registers the game with the controller. */
void x2_freecam_register(void);
/* Right after the game moved the studio camera of the frame: keeps its pose as the game camera's
 * and, while the free camera is on, draws with the controller's pose instead. */
void x2_freecam_apply(struct XglCamera *camera);
/* Before the game's camera update reads its camera: puts the game's pose back. */
void x2_freecam_restore(void);
/* True while the drawing of the studio camera runs with the free camera's pose. */
int x2_freecam_replacing(void);

#endif
