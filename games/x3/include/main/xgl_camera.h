/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_XGL_CAMERA_H
#define INCLUDE_MAIN_XGL_CAMERA_H

/* Declarations owned by main/xgl_camera. */

#include "shared.h"

struct XglCamera;

extern const AlignedVector4 x3_gDefaultSpringOffset; /* (0, 0, 0, 1) */

/* The picture became wider or narrower: the cameras take the new width. */
void x3_xglCameraPictureWidth(struct XglCamera *camera, int before, int now);

/* The camera as the scene renderer takes it (Episode II's xgl_camera.c). */
struct ZrViewCamera;
struct ZrViewParams;
void x3_xglCameraViewRecord(const struct XglCamera *camera, struct ZrViewCamera *out);
void x3_xglCameraViewParams(const struct XglCamera *camera, unsigned int id, struct ZrViewParams *view);

/* Stores the sdv camera hold flag (gSdvCameraHold): while it is nonzero the camera's focus steps stay still. */
void x3_sdvStoreValue(s32 storedValue);

/* Sets the camera pad port; ports 2 and above fall back to port 1. */
void x3_xglCameraSetPadPort(struct XglCamera *camera, s32 port);

void x3_xglCameraMove(struct XglCamera *camera);

#endif
