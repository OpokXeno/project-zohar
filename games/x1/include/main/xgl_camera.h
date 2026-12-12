#ifndef INCLUDE_MAIN_XGL_CAMERA_H
#define INCLUDE_MAIN_XGL_CAMERA_H

#include "shared.h"
#include "zohar/zr_scene.h"

/* Functions and data used by other translation units. */
void x1_xglCameraInit(StudioCamera *camera);
void x1_xglCameraMove(StudioCamera *camera);
/* The camera's view and projection apart, as its last move computed them, for the renderer's
 * camera record: the view matrix (inverseTransform), the position, the tangent of half the field
 * of view, the aspect, the guard band and the clip range. The id, the cut count and the jump
 * distance are the caller's. The projection's fields are marked valid only once the camera has
 * a guard band: its first move after init computes none. */
void x1_xglCameraViewRecord(const StudioCamera *camera, ZrViewCamera *out);
/* The camera's part of a scene view: its record (x1_xglCameraViewRecord) with the given id, the
 * game's cut count and the jump distance of the original's own test, and the screen scale and
 * offset of x, y and z. The clip matrix, the drawing origin and the rest are the caller's. */
void x1_xglCameraViewParams(const StudioCamera *camera, unsigned int id, ZrViewParams *view);
/* The camera's screen window (left, top, right, bottom in picture coordinates). */
void x1_xglCameraWindow(const StudioCamera *camera, Vector4 *out);
/* Updates a camera's screen width/window when the picture width changes from before to now. */
void x1_xglCameraPictureWidth(StudioCamera *camera, int before, int now);
/* Syncs a camera (such as a restored snapshot) to the current render picture width. */
void x1_xglCameraSyncPictureWidth(StudioCamera *camera);

#endif /* INCLUDE_MAIN_XGL_CAMERA_H */
