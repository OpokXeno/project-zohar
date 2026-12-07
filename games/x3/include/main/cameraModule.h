#ifndef INCLUDE_MAIN_CAMERAMODULE_H
#define INCLUDE_MAIN_CAMERAMODULE_H

typedef float f32;

/* Two camera fade fractions (0.31 and 0.62 after cameraInitModule); not an offset of the camera pose. */
extern f32 x3_gCameraFalloffFractions[];

void x3_cameraPendingClear(void);

/* Resets the falloff (field at +0x98) to 1.0 on every actor in display class 0x8006. */
void x3_cameraActorFalloffReset(void);

/* Camera module init: default actor falloff fractions 0.31 and 0.62, reset of the actor falloffs, then the native
 * registration. */
void x3_cameraInitModule(void);

#endif /* INCLUDE_MAIN_CAMERAMODULE_H */
