#ifndef INCLUDE_MAIN_XGL_STUDIO_H
#define INCLUDE_MAIN_XGL_STUDIO_H

#include "shared.h"

/* Functions of src/main/xgl_studio.c that other files call. */

struct XglCamera;

typedef float RgVector[4];

/*
 * The light editor of Xenosaga I (DB_lightWrite, updateLight) indexes these
 * vectors as float[4] rows (component offsets fold into the row's index, not
 * the load displacement), so each vector also has its RgVector row.
 */
typedef struct StudioLightEntry {
    union {
        Vector4 color;
        RgVector color_row;
    };
    union {
        Vector4 direction;
        RgVector direction_row;
    };
} StudioLightEntry;

/* The light block of a studio record, also the light record of an Actor
 * (+0x510). Whole-block copies (game.c GameStateSave/RestoreCameraLight) are
 * ld/sd, while the Studio records holding it are only 8-aligned (xgl_studio
 * .bss): the block is 8-aligned, which the doubleword view of its first vector
 * gives. xglStudioLightReset passes this block to xglLightSetDefault, which writes a whole XglLightSet into it, so the
 * block is the light set of the studio, not only the parameters below. */
typedef struct StudioLight {
    union {
        struct {
            union {
                Vector4 ambient_color;
                RgVector ambient_color_row;
                u64 ambient_color_words[2];
            };
            StudioLightEntry lights[3];
        };
        Vector4 parameters[7]; /* the seven quadwords xglLightCalcMatrix loads: ambient, then three colour/direction
                                  pairs */
    };
    float normal_matrix[4][4];         /* +0x70: map_1.c's MapDrawLight view */
    float color_modifier_matrix[4][4]; /* +0xb0: map_1.c's MapDrawLight view */
} StudioLight;

/* Set while a movie plays: xglStudioUpdate skips the camera and studio moves. */
extern int x2_StudioEntrySkip;

void x2_xglStudioInit(void);
void x2_xglStudioMainCameraInit(void);
void x2_xglStudioChange(int studio_index);
void x2_xglStudioGetCamera(struct XglCamera **camera, int camera_index);
void x2_xglStudioMove(void);
struct XglCamera *x2_xglStudioSelectGetActiveCamera(int studio_index);
/* The picture's width changed from before to now: every camera of every studio takes it. */
void x2_xglStudioPictureWidth(int before, int now);
void x2_xglStudioUpdate(void);
void x2_studioSceneFlagSet(void);
void x2_studioSceneFlagClear(void);
void x2_xglStudioSetActiveIndex(int studio_index);
struct XglCamera *x2_xglStudioGetActiveCamera(void);
struct XglCamera *x2_xglStudioGetCamera2(int camera_index);
StudioLight *x2_xglStudioGetLight2(void);
void x2_xglStudioFlushActiveCamera(void);
void x2_xglStudioDisableCameraUpdate(void);
void x2_xglStudioEnableCameraUpdate(void);
void x2_xglStudioMainCameraMove(void);
void x2_xglStudioSetup(void);
/* PORT: keeps the active camera of each studio as the draws of the map objects see it, and
 * exchanges the kept cameras with the active ones (a second call gives them back), for the draw
 * runs between two logic frames. */
void x2_xglStudioDrawnCamerasKeep(void);
void x2_xglStudioDrawnCamerasSwap(void);
/* PORT: the cameras of the pictures between two logic frames (xgl_studio.c). x2_xglCameraMove
 * tells the studio the pose that a camera's view was made from. At the end of each logic frame of
 * a loop that advances by pieces the active cameras' poses are kept (logic: the number of the
 * logic frame). The picture of a frame shows each camera at the part r of its move in the logic
 * frame, and the render step gives the logic frame's cameras back after it. The audit compares,
 * at the start of the next logic frame, the camera shown at the part reached then with the logic
 * frame's camera (X2_STEP_POSE). */
void x2_xglStudioCameraMoved(const struct XglCamera *camera);
void x2_xglStudioStepKeep(unsigned long long logic);
void x2_xglStudioStepShow(float r);
/* 1 when studio_index's last kept camera move was unpaired (cut or discontinuity). */
int x2_xglStudioStepCut(int studio_index);
/* 1 when a camera's move from `from` to `to` (place x, y, z, turn x, y, z, field of view) is a cut
 * after its move from `before` to `from`, by the rule of x2_xglStudioStepKeep. */
int x2_xglStudioStepCuts(const float before[7], const float from[7], const float to[7]);
void x2_xglStudioStepRestore(void);
/* The logic frame's copy of a camera that the picture shows elsewhere, or the camera itself. */
struct XglCamera *x2_xglStudioStepLogicCamera(struct XglCamera *camera);
void x2_xglStudioStepAudit(unsigned long long logic, float reached);

#endif /* INCLUDE_MAIN_XGL_STUDIO_H */
