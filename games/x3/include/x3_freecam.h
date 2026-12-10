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
 * The event player (x3_eventViewerRunEvent) moves the studio camera itself, without those updates. There the camera is
 * replaced where the pictures of a logic frame get theirs (x3_xglStudioStepShow), which gives the game its own camera
 * back after each picture (x3_xglStudioStepRestore).
 *
 * The model library enters its models for the camera it draws with, so its view rule (the clip test of each model and
 * part, the culling volumes of a map) runs for the free pose. The drawing switches of the controller apply while the
 * pose is replaced: "no culling" makes that rule keep every model and part of the replaced camera, "no filters" leaves
 * out the glow of the frame, and "no fog" draws the models without fog. */
#ifndef X3_FREECAM_H
#define X3_FREECAM_H

#ifdef __cplusplus
extern "C" {
#endif

struct CameraTravel;
struct XglCamera;

/* Registers the game with the controller. */
void x3_freecam_register(void);
/* In an event scene, each logic frame: the pose the scene's camera shows, kept as the game camera's. */
void x3_freecam_scene_pose(struct XglCamera *camera, const float position[3], const float rotation[3], float fov);
/* In an event scene, for a picture: true with the pose to draw with while the free camera is on and not attached. The
 * caller moves the camera to it and calls x3_freecam_scene_end when it gives the game's camera back. */
int x3_freecam_scene_begin(float position[3], float rotation[3], float *fov);
void x3_freecam_scene_end(void);
/* Where a full-screen movie starts: the game shows no world until its camera moves again. */
void x3_freecam_movie(void);
/* Right after the game moved studio camera 0 for the frame (cameraSyncMove): keeps its pose as the game camera's and,
 * while the free camera is on, draws with the controller's pose instead. */
void x3_freecam_apply(struct XglCamera *camera);
/* Before the game's camera update reads its camera: puts the game's pose back. */
void x3_freecam_restore(void);
/* True while the drawing of studio camera 0 runs with the free camera's pose. */
int x3_freecam_replacing(void);
/* While the free camera replaces studio camera 0, copies the game camera's saved position, rotation and field of view
 * into out and returns 1; returns 0 otherwise. */
int x3_freecam_game_camera(struct CameraTravel *out);
/* The controller's drawing switches while the drawing runs with the free camera's pose, 0 otherwise. */
unsigned x3_freecam_draw_switches(void);
/* True while the free camera is on with its switch "no cut scene bars": the camera update draws a window narrowed to
 * a band over the whole picture, with the band's centre (xgl_camera.c). */
int x3_freecam_hide_bars(void);
/* True when the view rule keeps every model and part for camera: the free camera replaces it and its switch
 * "no culling" is on. */
int x3_freecam_draws_all(const struct XglCamera *camera);

#ifdef __cplusplus
}
#endif

#endif
