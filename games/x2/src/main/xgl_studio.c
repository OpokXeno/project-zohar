#include "common.h"
#include "main/xgl_camera.h"
#include "shared.h"
#include "main/xgl_studio.h"
#include "main/xgl_light.h"
#include "main/sef.h"
#include "x2_freecam.h"
#include "x2_step_audit.h"
#include "main/cfePlugIn.h"
#include "main/game_data.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

/*
 * XglCamera (include/shared.h; config/header-canon.json,
 * decisions.XglCamera) is the active-flag/state/camera-slot layout this
 * TU evidences. xglStudioSelectGetActiveCamera (saveWriteImage +0x970,
 * `lw $3,0($4)` feeding the `bne $3,$0` "camera in use" test) reads +0 as a
 * boolean active flag, and xglStudioMainCameraInit (saveWriteImage +0xA48/
 * saveWriteImage +0xA50, `sw $17,4($2)` / `sw $17,0($2)` with $17=1) stores the same
 * word 1 to both +4 and +0 on init. The same function's
 * `addiu $4,$4,1520` stride (saveWriteImage +0x978) sizes one camera slot at
 * 0x5F0 bytes, not just the 8-byte leading pair. +4 state keeps its name,
 * type and offset, so src/main/game.c's `camera->state == 4` reads the
 * same byte either way.
 */
/*
 * Layout the asm readers use: a studio record is 0x3180 bytes, its cameras
 * start at +0x180 and are 0x600 apart (xglStudioGetCamera2, xglStudioGetActiveCamera,
 * xglStudioSelectGetActiveCamera and xglStudioGetCamera all compute
 * 3*i << 9). StudioLight (0xF0) plus the 0x90 bytes after it put the cameras at +0x180,
 * and XglCamera is 0x600 bytes (a 0x5F8 camera object plus padding).
 */
typedef struct Studio {
    StudioLight light;
    u8 unmodeled_f0[0x90];
    XglCamera cameras[8];
} Studio;

static Studio *pCurrentStudio;

int x2_studioSceneFlag = 0;

void x2_studioSceneFlagSet(void) {
    x2_studioSceneFlag = 1;
}

void x2_studioSceneFlagClear(void) {
    x2_studioSceneFlag = 0;
}

/* The studio records, 0x3180 bytes each: four of them, as one byte array because the code adds
 * studio_index * 0x3180 to the byte pointer. */
_Static_assert(sizeof(Studio) <= 0x3180, "a studio record fits the stride the records are laid at");
static _Alignas(16) unsigned char asStudioSource[4 * 0x3180];

/* Makes studio_index the current studio: pCurrentStudio points at its record. */
void x2_xglStudioChange(int studio_index) {
    pCurrentStudio = (Studio *)(asStudioSource + studio_index * 0x3180);
}

/* The studio index that xglStudioMainCameraMove selects and xglStudioMove compares with. */
static int activeStudioIndex;

void x2_xglStudioSetActiveIndex(int studio_index) {
    activeStudioIndex = studio_index;
}

void x2_xglStudioGetCamera(XglCamera **camera, int camera_index) {
    *camera = &pCurrentStudio->cameras[camera_index];
}

XglCamera *x2_xglStudioGetActiveCamera(void) {
    XglCamera *camera;
    int camera_index;

    for (camera_index = 0; camera_index < 8; camera_index++) {
        camera = x2_xglStudioGetCamera2(camera_index);
        if (camera->active != 0)
            return camera;
    }
    return 0;
}

XglCamera *x2_xglStudioSelectGetActiveCamera(int studio_index) {
    XglCamera *camera;
    int camera_index;

    for (camera_index = 0; camera_index < 8; camera_index++) {
        camera = &((Studio *)(asStudioSource + studio_index * 0x3180))->cameras[camera_index];
        if (camera->active != 0)
            return camera;
    }
    return 0;
}

void x2_xglStudioFlushActiveCamera(void) {
    int studio_index;
    XglCamera *camera;

    for (studio_index = 0; studio_index < 4; studio_index++) {
        camera = x2_xglStudioSelectGetActiveCamera(studio_index);
        if (camera != 0)
            x2_xglCameraMove(camera);
    }
}

int x2_studioCameraUpdateEnabled = 1;

void x2_xglStudioDisableCameraUpdate(void) {
    x2_studioCameraUpdateEnabled = 0;
}

void x2_xglStudioEnableCameraUpdate(void) {
    x2_studioCameraUpdateEnabled = 1;
}

StudioLight *x2_xglStudioGetLight2(void) {
    return &pCurrentStudio->light;
}

XglCamera *x2_xglStudioGetCamera2(int camera_index) {
    return &pCurrentStudio->cameras[camera_index];
}

void x2_xglStudioMainCameraInit(void) {
    XglCamera *camera;
    int studio_index;

    for (studio_index = 0; studio_index < 4; studio_index++) {
        x2_xglStudioChange(studio_index);
        camera = x2_xglStudioGetCamera2(0);
        camera->active = 1;
        camera->state = 1;
    }
    x2_xglStudioChange(0);
}

void x2_xglStudioMainCameraMove(void) {
    XglCamera *camera;

    x2_xglStudioChange(activeStudioIndex);
    /* xglStudioGetCamera2(0) is the active studio's first camera; the value is not used here. */
    camera = x2_xglStudioGetCamera2(0);
}

int x2_StudioEntrySkip = 0;

/* Resets every studio: its light block and its eight cameras, then selects studio 0. */
void x2_xglStudioInit(void) {
    int studio_index;
    int camera_index;

    x2_StudioEntrySkip = 0;
    x2_studioSceneFlagClear();
    for (studio_index = 0; studio_index < 4; studio_index++) {
        x2_xglStudioChange(studio_index);
        x2_xglStudioLightReset(x2_xglStudioGetLight2());
        for (camera_index = 0; camera_index < 8; camera_index++) {
            x2_xglCameraInit(x2_xglStudioGetCamera2(camera_index));
        }
    }
    x2_xglStudioChange(0);
    x2_studioCameraUpdateEnabled = 1;
    activeStudioIndex = 0;
}

void x2_xglStudioMove(void) {
    XglCamera *camera;
    int studio_index;
    int camera_index;

    for (studio_index = 0; studio_index < 4; studio_index++) {
        x2_xglStudioChange(studio_index);
        for (camera_index = 0; camera_index < 8; camera_index++) {
            camera = x2_xglStudioGetCamera2(camera_index);
            if (camera->active == 1) {
                if (studio_index == activeStudioIndex && x2_studioCameraUpdateEnabled)
                    x2_xglCameraTravelProc(camera);
                x2_xglCameraMove(camera);
            }
        }
    }
    x2_xglStudioChange(0);
}

void x2_xglStudioSetup(void) {
    x2_xglStudioInit();
    x2_xglStudioMainCameraInit();
}

void x2_xglStudioUpdate(void) {
    if (x2_StudioEntrySkip == 0) {
        x2_xglStudioMainCameraMove();
        x2_xglStudioMove();
    }
}

/*
 * PORT: the active camera of each studio as the draws of the map objects saw it in the last logic
 * frame. The field camera moves after those draws (x2_cameraUpdateFrame), so the logic frame tests
 * the map objects against the view, and sorts and fades them by the camera's place, of the logic
 * frame before. A draw run between two logic frames draws them again with the same cameras.
 */
static struct {
    XglCamera *camera;
    XglCamera kept;
} studioDrawnCameras[4];

void x2_xglStudioDrawnCamerasKeep(void) {
    int studio_index;

    for (studio_index = 0; studio_index < 4; studio_index++) {
        XglCamera *camera = x2_xglStudioSelectGetActiveCamera(studio_index);

        studioDrawnCameras[studio_index].camera = camera;
        if (camera != 0)
            studioDrawnCameras[studio_index].kept = *camera;
    }
}

void x2_xglStudioDrawnCamerasSwap(void) {
    int studio_index;

    for (studio_index = 0; studio_index < 4; studio_index++) {
        XglCamera *camera = studioDrawnCameras[studio_index].camera;
        XglCamera now;

        if (camera == 0 || x2_xglStudioSelectGetActiveCamera(studio_index) != camera)
            continue;
        now = *camera;
        *camera = studioDrawnCameras[studio_index].kept;
        studioDrawnCameras[studio_index].kept = now;
    }
}

/*
 * PORT: the cameras of the pictures between two logic frames, for a loop that advances by pieces
 * (x2_xglSleepFrame). Every studio camera keeps the travel pose that its view was last made from
 * (x2_xglCameraMove). At the end of a logic frame the pose of the active camera of each studio is
 * kept with the one of the logic frame before. A picture that shows the part r of the logic frame
 * shows the camera on its way from the pose before to the pose of the logic frame: the place, the
 * turn (the shorter way round) and the field of view at r. The picture at the end of the logic
 * frame (r 1) shows the logic frame's own camera, as the original does, and the game's code only
 * ever sees the logic frame's cameras: the render step gives them back after the picture.
 *
 * A camera that cuts is shown at once: another camera, the first logic frame after a loop of whole
 * frames, or a move that is far larger than the camera's move in the logic frame before (twice it
 * and a small step more), such as a camera that stood still and jumps.
 */
#define STUDIO_CAMERAS (4 * 8)
#define STUDIO_STEP_PLACE 4.0f
#define STUDIO_STEP_TURN 0.05f
#define STUDIO_STEP_FOV 0.02f
#define STUDIO_PI 3.14159265f

typedef struct StudioPose {
    float position[3];
    float rotation[3];
    float fov;
} StudioPose;

typedef struct StudioMove {
    float place;
    float turn;
    float fov;
} StudioMove;

static StudioPose studioMovedPose[STUDIO_CAMERAS];

static struct {
    XglCamera *camera;
    StudioPose now;
    StudioPose before;
    StudioMove move;
    int pair;
    int shown;
    StudioPose movedLogic;
    XglCamera logic;
} studioStep[4];
static unsigned long long studioStepLogic = ~0ull;
/* The effects' copy of the camera (x2_sefCameraMatrix) when a picture began to show other cameras. */
static Matrix4 studioStepSefCamera;
static int studioStepShowing;
static unsigned int studioStepChecks;

static int studioCameraIndex(const XglCamera *camera) {
    const unsigned char *at = (const unsigned char *)camera;
    size_t offset, inside;

    if (at < asStudioSource || at >= asStudioSource + sizeof(asStudioSource))
        return -1;
    offset = (size_t)(at - asStudioSource);
    inside = offset % 0x3180;
    if (inside < offsetof(Studio, cameras) || (inside - offsetof(Studio, cameras)) % sizeof(XglCamera) != 0)
        return -1;
    return (int)(offset / 0x3180) * 8 + (int)((inside - offsetof(Studio, cameras)) / sizeof(XglCamera));
}

void x2_xglStudioCameraMoved(const XglCamera *camera) {
    int index = studioCameraIndex(camera);
    StudioPose *pose;

    if (index < 0)
        return;
    pose = &studioMovedPose[index];
    pose->position[0] = camera->travel.position.x;
    pose->position[1] = camera->travel.position.y;
    pose->position[2] = camera->travel.position.z;
    pose->rotation[0] = camera->travel.rotation.x;
    pose->rotation[1] = camera->travel.rotation.y;
    pose->rotation[2] = camera->travel.rotation.z;
    pose->fov = camera->travel.fov;
}

/* An angle's change along the shorter way round. */
static float studioTurn(float from, float to) {
    float turn = fmodf(to - from, 2.0f * STUDIO_PI);

    if (turn > STUDIO_PI)
        turn -= 2.0f * STUDIO_PI;
    else if (turn < -STUDIO_PI)
        turn += 2.0f * STUDIO_PI;
    return turn;
}

static StudioMove studioMoveBetween(const StudioPose *from, const StudioPose *to) {
    StudioMove move;
    float dx = to->position[0] - from->position[0];
    float dy = to->position[1] - from->position[1];
    float dz = to->position[2] - from->position[2];
    int i;

    move.place = sqrtf(dx * dx + dy * dy + dz * dz);
    move.turn = 0.0f;
    for (i = 0; i < 3; i++) {
        float turn = fabsf(studioTurn(from->rotation[i], to->rotation[i]));

        if (turn > move.turn)
            move.turn = turn;
    }
    move.fov = fabsf(to->fov - from->fov);
    return move;
}

static StudioPose studioPoseAt(const StudioPose *from, const StudioPose *to, float r) {
    StudioPose pose;
    int i;

    for (i = 0; i < 3; i++) {
        pose.position[i] = from->position[i] * (1.0f - r) + to->position[i] * r;
        pose.rotation[i] = from->rotation[i] + studioTurn(from->rotation[i], to->rotation[i]) * r;
    }
    pose.fov = from->fov * (1.0f - r) + to->fov * r;
    return pose;
}

static StudioPose studioPoseFrom(const float values[7]) {
    StudioPose pose;
    int i;

    for (i = 0; i < 3; i++) {
        pose.position[i] = values[i];
        pose.rotation[i] = values[3 + i];
    }
    pose.fov = values[6];
    return pose;
}

/* A move of a camera from `from` to `to` (place, turn and field of view) is a cut after the move
 * from `before` to `from` by the rule of x2_xglStudioStepKeep. */
int x2_xglStudioStepCuts(const float before[7], const float from[7], const float to[7]) {
    StudioPose a = studioPoseFrom(before);
    StudioPose b = studioPoseFrom(from);
    StudioPose c = studioPoseFrom(to);
    StudioMove last = studioMoveBetween(&a, &b);
    StudioMove move = studioMoveBetween(&b, &c);

    return !(move.place <= 2.0f * last.place + STUDIO_STEP_PLACE && move.turn <= 2.0f * last.turn + STUDIO_STEP_TURN &&
             move.fov <= 2.0f * last.fov + STUDIO_STEP_FOV);
}

void x2_xglStudioStepKeep(unsigned long long logic) {
    int studio_index;

    if (logic == studioStepLogic)
        return;

    for (studio_index = 0; studio_index < 4; studio_index++) {
        XglCamera *camera = x2_xglStudioSelectGetActiveCamera(studio_index);
        int index = camera != 0 ? studioCameraIndex(camera) : -1;
        StudioMove move = {0.0f, 0.0f, 0.0f};
        StudioPose pose;
        int pair = 0;

        if (index < 0) {
            studioStep[studio_index].camera = 0;
            studioStep[studio_index].move = move;
            studioStep[studio_index].pair = 0;
            continue;
        }
        pose = studioMovedPose[index];
        if (camera == studioStep[studio_index].camera && logic == studioStepLogic + 1) {
            const StudioMove *last = &studioStep[studio_index].move;

            move = studioMoveBetween(&studioStep[studio_index].now, &pose);
            pair = move.place <= 2.0f * last->place + STUDIO_STEP_PLACE &&
                   move.turn <= 2.0f * last->turn + STUDIO_STEP_TURN && move.fov <= 2.0f * last->fov + STUDIO_STEP_FOV;
        }
        if (!pair) {
            if (move.place > STUDIO_STEP_PLACE)
                move.place = STUDIO_STEP_PLACE;
            if (move.turn > STUDIO_STEP_TURN * 4.0f)
                move.turn = STUDIO_STEP_TURN * 4.0f;
            if (move.fov > STUDIO_STEP_FOV)
                move.fov = STUDIO_STEP_FOV;
        }
        studioStep[studio_index].camera = camera;
        studioStep[studio_index].before = studioStep[studio_index].now;
        studioStep[studio_index].now = pose;
        studioStep[studio_index].move = move;
        studioStep[studio_index].pair = pair;
        if (studio_index == 0 && (x2_gameWork.control & CONTROL_CFE_SCENE))
            x2_freecam_scene_pose(camera, pose.position, pose.rotation, pose.fov);
    }
    studioStepLogic = logic;
}

int x2_xglStudioStepCut(int studio_index) {
    if (studio_index < 0 || studio_index >= 4)
        return 0;
    return !studioStep[studio_index].pair;
}

void x2_xglStudioStepShow(float r) {
    const int scene = (x2_gameWork.control & CONTROL_CFE_SCENE) != 0;
    int studio_index;

    if (r >= 1.0f && !scene)
        return;
    for (studio_index = 0; studio_index < 4; studio_index++) {
        XglCamera *camera = studioStep[studio_index].camera;
        StudioPose pose;
        int index;
        int freePose;

        if (studioStep[studio_index].shown || camera == 0 ||
            x2_xglStudioSelectGetActiveCamera(studio_index) != camera)
            continue;
        /* The debug tools' free camera in a cut scene (x2_freecam.h). */
        freePose = scene && studio_index == 0 && x2_freecam_scene_begin(pose.position, pose.rotation, &pose.fov);
        if (!freePose && (r >= 1.0f || !studioStep[studio_index].pair))
            continue;
        index = studioCameraIndex(camera);
        if (!studioStepShowing) {
            studioStepShowing = 1;
            memcpy(studioStepSefCamera, x2_sefCameraMatrix[0], sizeof(Matrix4));
        }
        studioStep[studio_index].logic = *camera;
        studioStep[studio_index].movedLogic = studioMovedPose[index];
        studioStep[studio_index].shown = 1;
        if (!freePose) {
            pose = studioPoseAt(&studioStep[studio_index].before, &studioStep[studio_index].now, r);
            /* A camera that follows curves of time (the event scene's) bends along them. */
            x2_cfeStepCameraCurve(camera, r, pose.position, pose.rotation, &pose.fov);
        }
        camera->travel.position.x = pose.position[0];
        camera->travel.position.y = pose.position[1];
        camera->travel.position.z = pose.position[2];
        camera->travel.rotation.x = pose.rotation[0];
        camera->travel.rotation.y = pose.rotation[1];
        camera->travel.rotation.z = pose.rotation[2];
        camera->travel.fov = pose.fov;
        x2_xglCameraMove(camera);
    }
}

XglCamera *x2_xglStudioStepLogicCamera(XglCamera *camera) {
    int studio_index;

    for (studio_index = 0; studio_index < 4; studio_index++) {
        if (studioStep[studio_index].shown && studioStep[studio_index].camera == camera)
            return &studioStep[studio_index].logic;
    }
    return camera;
}

void x2_xglStudioStepRestore(void) {
    int studio_index;

    x2_freecam_scene_end();
    for (studio_index = 0; studio_index < 4; studio_index++) {
        XglCamera *camera = studioStep[studio_index].camera;

        if (!studioStep[studio_index].shown)
            continue;
        studioStep[studio_index].shown = 0;
        *camera = studioStep[studio_index].logic;
        studioMovedPose[studioCameraIndex(camera)] = studioStep[studio_index].movedLogic;
    }
    /* The render step's effect passes keep the camera they drew with, and the effects' code of the
     * next logic frame reads it: it is made again from the logic frame's camera. */
    if (studioStepShowing) {
        studioStepShowing = 0;
        if (memcmp(studioStepSefCamera, x2_sefCameraMatrix[0], sizeof(Matrix4)) != 0)
            x2_sefCalcInvView(x2_sefCameraMatrix);
    }
}

void x2_xglStudioStepAudit(unsigned long long logic, float reached) {
    int studio_index;

    if (logic != studioStepLogic + 1)
        return;
    for (studio_index = 0; studio_index < 4; studio_index++) {
        StudioPose shown;
        StudioMove apart;

        if (!studioStep[studio_index].pair)
            continue;
        shown = studioPoseAt(&studioStep[studio_index].before, &studioStep[studio_index].now,
                             reached >= 1.0f ? 1.0f : reached);
        apart = studioMoveBetween(&shown, &studioStep[studio_index].now);
        studioStepChecks++;
        if (fabsf(reached - 1.0f) > 1.0e-4f || apart.place > 1.0e-3f || apart.turn > 1.0e-5f || apart.fov > 1.0e-5f)
            x2_step_pose_mismatch(X2_STEP_POSE_CAMERA, studio_index, studioStepLogic, reached, apart.place,
                                  apart.turn);
    }
    x2_step_pose_count(X2_STEP_POSE_CAMERA, studioStepChecks);
}

/* The picture's width changed from before to now: every camera of every studio takes it,
 * along with any saved logic/drawn camera copies so restoring them cannot revert the width. */
void x2_xglStudioPictureWidth(int before, int now) {
    int studio_index;
    int camera_index;

    for (studio_index = 0; studio_index < 4; studio_index++) {
        Studio *studio = (Studio *)(asStudioSource + studio_index * 0x3180);

        for (camera_index = 0; camera_index < 8; camera_index++) {
            x2_xglCameraPictureWidth(&studio->cameras[camera_index], before, now);
        }
        if (studioStep[studio_index].shown != 0) {
            x2_xglCameraPictureWidth(&studioStep[studio_index].logic, before, now);
        }
        if (studioDrawnCameras[studio_index].camera != 0) {
            x2_xglCameraPictureWidth(&studioDrawnCameras[studio_index].kept, before, now);
        }
    }
}
