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

#endif /* INCLUDE_MAIN_XGL_CAMERA_H */
