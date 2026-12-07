#ifndef INCLUDE_MAIN_XGL_STUDIO_H
#define INCLUDE_MAIN_XGL_STUDIO_H

#include "shared.h"

struct XglCamera;

/* Makes studio record number studio_index (0xD80 bytes each in gStudioRecords) the current studio. */
void x3_setCurrentStudio(s32 studio_index);

void x3_xglStudioMainCameraInit(void);

void x3_xglStudioReset(void);

/* The picture became wider or narrower: the cameras take the new width. */
void x3_xglStudioPictureWidth(int before, int now);

/* Stores the address of camera camera_index of the current studio in *camera_out. */
void x3_studioCameraAt(struct XglCamera **camera_out, s32 camera_index);

/* The camera of the current studio that is being drawn. */
struct XglCamera *x3_xglStudioGetActiveCamera(void);

#endif /* INCLUDE_MAIN_XGL_STUDIO_H */
