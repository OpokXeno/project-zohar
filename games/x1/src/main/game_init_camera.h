#ifndef SRC_MAIN_GAME_INIT_CAMERA_H
#define SRC_MAIN_GAME_INIT_CAMERA_H

#include "shared.h"
#include "main/act_1.h"
#include "main/tcamera.h"
#include "camera.h"

/* The engine's camera table (main/act_2.c) and the actor table (main/act_1.c). */
extern CameraWork x1_tcamera[8];
extern Actor x1_actor[ACTOR_COUNT];

extern void x1_xglStudioGetCamera(StudioCamera **camera_out, int camera_index);

#endif
