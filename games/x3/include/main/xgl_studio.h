#ifndef INCLUDE_MAIN_XGL_STUDIO_H
#define INCLUDE_MAIN_XGL_STUDIO_H

#include "shared.h"

struct XglCamera;

/* Makes studio record number studio_index (0xD80 bytes each in gStudioRecords) the current studio. */
void x3_setCurrentStudio(s32 studio_index);

void x3_xglStudioInit(void);
void x3_xglStudioMainCameraInit(void);
void x3_xglStudioReset(void);
void x3_xglStudioUpdate(void);

/* The picture became wider or narrower: the cameras take the new width. */
void x3_xglStudioPictureWidth(int before, int now);

/* Stores the address of camera camera_index of the current studio in *camera_out. */
void x3_studioCameraAt(struct XglCamera **camera_out, s32 camera_index);

/* The camera of the current studio that is being drawn. */
struct XglCamera *x3_xglStudioGetActiveCamera(void);
struct XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);
struct XglCamera *x3_xglStudioGetCamera2(int camera_index);

/* PORT: keeps the active camera of each studio as the draws of the map objects see it, and
 * exchanges the kept cameras with the active ones (a second call gives them back), for the draw
 * runs between two logic frames. */
void x3_xglStudioDrawnCamerasKeep(void);
void x3_xglStudioDrawnCamerasSwap(void);

/* PORT: the cameras of the pictures between two logic frames (xgl_studio.c). x3_xglCameraMove
 * tells the studio the pose that a camera's view was made from. At the end of each logic frame of
 * a loop that advances by pieces the active cameras' poses are kept (logic: the number of the
 * logic frame). The picture of a frame shows each camera at the part r of its move in the logic
 * frame, and the frame boundary gives the logic frame's cameras back after it. The audit compares,
 * at the start of the next logic frame, the camera shown at the part reached then with the logic
 * frame's camera (X3_STEP_POSE). */
void x3_xglStudioCameraMoved(const struct XglCamera *camera);
void x3_xglStudioStepKeep(unsigned long long logic);
void x3_xglStudioStepShow(float r);
/* 1 when studio_index's last kept camera move was unpaired (cut or discontinuity). */
int x3_xglStudioStepCut(int studio_index);
/* 1 when a camera's move from `from` to `to` (place x, y, z, turn x, y, z, field of view) is a cut
 * after its move from `before` to `from`, by the rule of x3_xglStudioStepKeep. */
int x3_xglStudioStepCuts(const float before[7], const float from[7], const float to[7]);
void x3_xglStudioStepRestore(void);
/* Around the event player's loop: the free camera may draw the scene (x3_freecam.h). */
void x3_xglStudioStepScene(int on);
/* The logic frame's copy of a camera that the picture shows elsewhere, or the camera itself. */
struct XglCamera *x3_xglStudioStepLogicCamera(struct XglCamera *camera);
void x3_xglStudioStepAudit(unsigned long long logic, float reached);

#endif /* INCLUDE_MAIN_XGL_STUDIO_H */
