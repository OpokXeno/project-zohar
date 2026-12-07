#ifndef INCLUDE_MAIN_GAME_CAMERA_H
#define INCLUDE_MAIN_GAME_CAMERA_H

#include "shared.h"

/* End of the frame: hands camera 0 of the studio to xglCameraMove, which builds the view matrix, the frustum and the
 * clip planes. */
void x3_cameraSyncMove(void);

void x3_cameraSlotsSelect(void);

struct CameraObject;
/* The entry of the current camera, or the fallback entry gCameraFallbackEntry when that entry is empty (motion kind 0).
 * The result of cameraGetEntry is not tested for 0 (camera numbers 40 and above). */
struct CameraObject *x3_cameraPendingEntry(void);

/* Resets the camera system: clears the mode state and the camera block, prepares the probe object and resource,
 * selects the studio camera slots, registers the natives and clears the work tables; the init mode becomes 6. */
void x3_cameraInit(void);

/* Captures the camera slots (captureCamera != 0) or restores them (captureCamera == 0). */
void x3_cameraStepPending(s32 captureCamera);

void x3_cameraCaptureOrRestoreSlots(s32 captureCamera);

#endif /* INCLUDE_MAIN_GAME_CAMERA_H */
