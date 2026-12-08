#ifndef INCLUDE_MAIN_CFEPLUGIN_H
#define INCLUDE_MAIN_CFEPLUGIN_H

/* Functions of src/main/cfePlugIn.c that other files call. */

#include "main/cfe_list.h"

void x2_cfeRegisterPlugIn(void);
/* PORT: draws again what the event scene's frame of this logic frame drew (the light, the fog,
 * the actors and the effects' hooks), for a draw run between two logic frames (x2_StepDrawRun).
 * Returns 0 when no frame of the event scene ran in this logic frame. */
int x2_cfeDrawAgain(void);
/* PORT: 1 when the active event scene cut on the current logic frame (so draw runs snap to 1.0f). */
int x2_cfeStepIsCut(void);
/* PORT: the event scene in a picture that shows a part of a logic frame: the values that only the
 * draw reads, as the scene's tracks give them at the picture's moment. x2_cfeStepShowPut before the
 * draws of the scene's frame and of a draw run, x2_cfeStepShowRender before the render step (the
 * colour scale and the monitors), x2_cfeStepShowTake after it (the logic frame's values back).
 * x2_cfeStepCameraCurve adds to a camera's pose between two logic frames the bend of the scene's
 * camera tracks. x2_cfeStepAudit is the pose check (X2_STEP_POSE). */
struct XglCamera;
void x2_cfeStepShowPut(void);
void x2_cfeStepShowRender(void);
void x2_cfeStepShowTake(void);
void x2_cfeStepCameraCurve(const struct XglCamera *camera, float r, float position[3], float rotation[3], float *fov);
void x2_cfeStepAudit(unsigned long long logic, float reached);
/* PORT: the requests of the scene's screen-effect slots as their tracks give them at the picture's
 * moment, written again into the draw records just before the records draw (record_render.c). */
void x2_cfeStepShowSlots(void);
void x2_cfeDirectionFromAngles(float *result, const float *angles);

/* One 0x50-byte sound record of cfeSndRecords: the name is copied to offset 0 and the tween
   fields sit at +0x40..+0x4C (cfeEvaluate.c's cfeSndRecordEvaluate tweens them). */
typedef struct CfeSndRecord {
    char name[0x40];
    int value;              /* +0x40: moves toward the target */
    int duration;           /* +0x44 */
    CfeTrackNode *track[2]; /* +0x48: CFE_SND_TRACK_* (cfe.stKySnd sets them by this index) */
} CfeSndRecord;

/* The tracks of a sound record: value, then duration. */
enum CfeSndTrack { CFE_SND_TRACK_VALUE, CFE_SND_TRACK_DURATION };

/* Sound records in use: cfeSndRecordCount of them. */
extern CfeSndRecord x2_cfeSndRecords[];
extern int x2_cfeSndRecordCount;

#endif /* INCLUDE_MAIN_CFEPLUGIN_H */
