#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/xgl_studio.h"
#include "main/sefGeometry.h"
#include "engine/zgs_console_float.h"
#include "x3_freecam.h"
#include "x3_step_audit.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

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
 * gives. */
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

struct XglCamera *x3_xglStudioGetCamera2(int camera_index);

/*
 * Layout the asm readers use: the cameras of a studio record start at +0x180 and are 0x600 apart (xglStudioGetCamera2,
 * xglStudioGetActiveCamera, xglStudioSelectGetActiveCamera and xglStudioGetCamera all compute 3*i << 9). StudioLight
 * (0xF0) plus the 0x90 bytes after it put the cameras at +0x180, and XglCamera is 0x600 bytes (a 0x5F8 camera object
 * plus padding). A record in gStudioRecords is 0xD80 bytes: the 0x180-byte light block and two cameras. cameras[8] is
 * only the indexing view of the asm readers; cameras 0 and 1 exist.
 */
typedef struct Studio {
    StudioLight light;
    u8 unmodeled_f0[0x90];
    XglCamera cameras[8];
} Studio;

/* One studio record slot of gStudioRecords (0xD80 bytes; the records are not Studio-sized). Aligned to 16 bytes as
 * the Studio view needs (its cameras hold quadword matrices). */
typedef struct StudioSlot {
    unsigned char unk_0000[0xD80];
} __attribute__((aligned(16))) StudioSlot;

/* Number of studio records in gStudioRecords. */
#define STUDIO_RECORD_COUNT 4

static Studio *pCurrentStudio;

typedef int s32;

extern StudioSlot x3_gStudioRecords[];

/* Makes studio record number studio_index (0xD80 bytes each in gStudioRecords) the current studio. */
void x3_setCurrentStudio(s32 studio_index) {
    Studio *studio;

    studio = (Studio *)&x3_gStudioRecords[studio_index];
    pCurrentStudio = studio;
}

static s32 gSelectedStudioIndex;

/* Stores studio_index as the selected studio (gSelectedStudioIndex). */
void x3_setSelectedStudioIndex(s32 studio_index) {
    gSelectedStudioIndex = studio_index;
}

/* Stores the address of camera camera_index of the current studio in *camera_out. */
void x3_studioCameraAt(XglCamera **camera_out, s32 camera_index) {
    *camera_out = &pCurrentStudio->cameras[camera_index];
}

/* Returns the first active camera (cameras 0 and 1) of the current studio, or 0 when neither is active. */
XglCamera *x3_xglStudioGetActiveCamera(void) {
    XglCamera *camera;
    int camera_index;

    for (camera_index = 0; camera_index < 2; camera_index++) {
        camera = x3_xglStudioGetCamera2(camera_index);
        if (camera->active != 0)
            return camera;
    }
    return 0;
}

/* As xglStudioGetActiveCamera, for studio record studio_index instead of the current studio. */
XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index) {
    XglCamera *camera;
    int camera_index;

    for (camera_index = 0; camera_index < 2; camera_index++) {
        camera = &((Studio *)&x3_gStudioRecords[studio_index])->cameras[camera_index];
        if (camera->active != 0)
            return camera;
    }
    return 0;
}

XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);
void x3_xglCameraInit(XglCamera *camera);
void x3_xglCameraMove(XglCamera *camera);
void x3_xglCameraPadUpdate(XglCamera *camera);
void x3_xglRenderIoEnd(void);
void x3_xglLightPrepare(StudioLight *light);

/* Runs xglCameraMove on the active camera of every studio record. */
void x3_xglStudioFlushActiveCamera(void) {
    XglCamera *camera;
    s32 studio_index;

    for (studio_index = 0; studio_index < STUDIO_RECORD_COUNT; studio_index++) {
        camera = x3_xglStudioSelectGetActiveCamera(studio_index);
        if (camera != 0)
            x3_xglCameraMove(camera);
    }
}

extern s32 x3_gStudioSceneFlag;

/* Clears gStudioSceneFlag. */
void x3_xglStudioClearFlag(void) {
    x3_gStudioSceneFlag = 0;
}

/* Sets gStudioSceneFlag. */
void x3_xglStudioSetFlag(void) {
    x3_gStudioSceneFlag = 1;
}

/* Returns the current studio record. */
Studio *x3_xglStudioGetCurrent(void) {
    return pCurrentStudio;
}

/* Returns camera camera_index of the current studio. */
XglCamera *x3_xglStudioGetCamera2(int camera_index) {
    return &pCurrentStudio->cameras[camera_index];
}

/* Sets camera 0 of every studio record active (cameraState 1), then makes studio 0 current. */
void x3_xglStudioMainCameraInit(void) {
    XglCamera *camera;
    s32 studio_index;

    for (studio_index = 0; studio_index < STUDIO_RECORD_COUNT; studio_index++) {
        x3_setCurrentStudio(studio_index);
        camera = x3_xglStudioGetCamera2(0);
        camera->active = 1;
        camera->cameraState = 1;
    }
    x3_setCurrentStudio(0);
}

/* Makes the selected studio record current. The camera-0 lookup after it has an unused result; the call is kept. */
void x3_xglStudioSetCurrentSelected(void) {
    x3_setCurrentStudio(gSelectedStudioIndex);
    x3_xglStudioGetCamera2(0);
}

extern s32 x3_gStudioEntrySkip;

/* Resets the studio system: clears the entry skip, prepares each studio light and initialises its first two cameras,
 * then selects studio 0 and sets the scene flag. */
void x3_xglStudioReset(void) {
    s32 studio_index;
    s32 camera_index;

    x3_gStudioEntrySkip = 0;
    x3_xglRenderIoEnd();
    for (studio_index = 0; studio_index < STUDIO_RECORD_COUNT; studio_index++) {
        x3_setCurrentStudio(studio_index);
        x3_xglLightPrepare(&x3_xglStudioGetCurrent()->light);
        for (camera_index = 0; camera_index < 2; camera_index++) {
            x3_xglCameraInit(x3_xglStudioGetCamera2(camera_index));
        }
    }
    x3_setCurrentStudio(0);
    x3_gStudioSceneFlag = 1;
    gSelectedStudioIndex = 0;
}

/* Moves the first two cameras of each studio; the selected studio also takes the pad update while the scene flag is
 * set. Leaves studio 0 current. */
void x3_xglStudioMove(void) {
    XglCamera *camera;
    s32 studio_index;
    s32 camera_index;

    for (studio_index = 0; studio_index < STUDIO_RECORD_COUNT; studio_index++) {
        x3_setCurrentStudio(studio_index);
        for (camera_index = 0; camera_index < 2; camera_index++) {
            camera = x3_xglStudioGetCamera2(camera_index);
            if (camera->active == 1) {
                if (studio_index == gSelectedStudioIndex && x3_gStudioSceneFlag != 0)
                    x3_xglCameraPadUpdate(camera);
                x3_xglCameraMove(camera);
            }
        }
    }
    x3_setCurrentStudio(0);
}

/* Resets every studio, then activates the main cameras. */
void x3_xglStudioInit(void) {
    x3_xglStudioReset();
    x3_xglStudioMainCameraInit();
}

/* Selects the selected studio and moves the studios unless gStudioEntrySkip is set. */
void x3_xglStudioUpdate(void) {
    if (x3_gStudioEntrySkip == 0) {
        x3_xglStudioSetCurrentSelected();
        x3_xglStudioMove();
    }
}

s32 x3_gStudioSceneFlag = 1;
s32 x3_gStudioEntrySkip = 0;
s32 x3_gStudioSpareFlag = 0;
s32 x3_gCullingMapNameTerminator = 0;
StudioSlot x3_gStudioRecords[STUDIO_RECORD_COUNT];

void x3_xglCameraPictureWidth(XglCamera *camera, int before, int now);
void x3_sefGetCameraPos(Matrix4 *destMatrix);

/*
 * PORT: the active camera of each studio as the draws of the map objects saw it in the last logic
 * frame. The field camera moves after those draws (x3_cameraUpdateFrame), so the logic frame tests
 * the map objects against the view, and sorts and fades them by the camera's place, of the logic
 * frame before. A draw run between two logic frames draws them again with the same cameras.
 */
static struct {
    XglCamera *camera;
    XglCamera kept;
} studioDrawnCameras[STUDIO_RECORD_COUNT];

void x3_xglStudioDrawnCamerasKeep(void) {
    int studio_index;

    for (studio_index = 0; studio_index < STUDIO_RECORD_COUNT; studio_index++) {
        XglCamera *camera = x3_xglStudioSelectGetActiveCamera(studio_index);

        studioDrawnCameras[studio_index].camera = camera;
        if (camera != 0)
            studioDrawnCameras[studio_index].kept = *camera;
    }
}

void x3_xglStudioDrawnCamerasSwap(void) {
    int studio_index;

    for (studio_index = 0; studio_index < STUDIO_RECORD_COUNT; studio_index++) {
        XglCamera *camera = studioDrawnCameras[studio_index].camera;
        XglCamera now;

        if (camera == 0 || x3_xglStudioSelectGetActiveCamera(studio_index) != camera)
            continue;
        now = *camera;
        *camera = studioDrawnCameras[studio_index].kept;
        studioDrawnCameras[studio_index].kept = now;
    }
}

/*
 * PORT: the cameras of the pictures between two logic frames, for a loop that advances by pieces
 * (x3_xglSleepFrame). Every studio camera keeps the travel pose that its view was last made from
 * (x3_xglCameraMove). At the end of a logic frame the pose of the active camera of each studio is
 * kept with the one of the logic frame before. A picture that shows the part r of the logic frame
 * shows the camera on its way from the pose before to the pose of the logic frame: the place, the
 * turn (the shorter way round) and the field of view at r. The picture at the end of the logic
 * frame (r 1) shows the logic frame's own camera, as the original does, and the game's code only
 * ever sees the logic frame's cameras: the frame boundary gives them back after the picture.
 *
 * A camera that cuts is shown at once: another camera, the first logic frame after a loop of whole
 * frames, or a move that is far larger than the camera's move in the logic frame before (twice it
 * and a small step more), such as a camera that stood still and jumps.
 */
#define STUDIO_CAMERAS (STUDIO_RECORD_COUNT * 2)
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
} studioStep[STUDIO_RECORD_COUNT];
static unsigned long long studioStepLogic = ~0ull;
/* The effects' copy of the camera (x3_sefCameraMatrix) when a picture began to show other cameras. */
static Matrix4 studioStepSefCamera;
static int studioStepShowing;
static unsigned int studioStepChecks;

static int studioCameraIndex(const XglCamera *camera) {
    const unsigned char *base = (const unsigned char *)x3_gStudioRecords;
    const unsigned char *at = (const unsigned char *)camera;
    size_t offset, inside;

    if (at < base || at >= base + sizeof(x3_gStudioRecords))
        return -1;
    offset = (size_t)(at - base);
    inside = offset % sizeof(StudioSlot);
    if (inside < offsetof(Studio, cameras) || (inside - offsetof(Studio, cameras)) % sizeof(XglCamera) != 0)
        return -1;
    return (int)(offset / sizeof(StudioSlot)) * 2 + (int)((inside - offsetof(Studio, cameras)) / sizeof(XglCamera));
}

void x3_xglStudioCameraMoved(const XglCamera *camera) {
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
    float turn = zgs_console_fmod(to - from, 2.0f * STUDIO_PI);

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

    move.place = zgs_console_sqrt(dx * dx + dy * dy + dz * dz);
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
 * from `before` to `from` by the rule of x3_xglStudioStepKeep. */
int x3_xglStudioStepCuts(const float before[7], const float from[7], const float to[7]) {
    StudioPose a = studioPoseFrom(before);
    StudioPose b = studioPoseFrom(from);
    StudioPose c = studioPoseFrom(to);
    StudioMove last = studioMoveBetween(&a, &b);
    StudioMove move = studioMoveBetween(&b, &c);

    return !(move.place <= 2.0f * last.place + STUDIO_STEP_PLACE && move.turn <= 2.0f * last.turn + STUDIO_STEP_TURN &&
             move.fov <= 2.0f * last.fov + STUDIO_STEP_FOV);
}

/* An event scene runs: its camera takes the debug tools' free pose here (x3_freecam.h). */
static int studioStepScene;

void x3_xglStudioStepScene(int on) {
    if (on)
        x3_freecam_restore();
    studioStepScene = on;
}

void x3_xglStudioStepKeep(unsigned long long logic) {
    int studio_index;

    if (logic == studioStepLogic)
        return;

    for (studio_index = 0; studio_index < STUDIO_RECORD_COUNT; studio_index++) {
        XglCamera *camera = x3_xglStudioSelectGetActiveCamera(studio_index);
        int index = camera != 0 ? studioCameraIndex(camera) : -1;
        StudioMove move = {0.0f, 0.0f, 0.0f};
        StudioPose pose;
        int pair = 0;

        if (index < 0) {
            studioStep[studio_index].camera = 0;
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
        if (studio_index == 0 && studioStepScene)
            x3_freecam_scene_pose(camera, pose.position, pose.rotation, pose.fov);
    }
    studioStepLogic = logic;
}

int x3_xglStudioStepCut(int studio_index) {
    if (studio_index < 0 || studio_index >= STUDIO_RECORD_COUNT)
        return 0;
    return !studioStep[studio_index].pair;
}

void x3_xglStudioStepShow(float r) {
    int studio_index;

    if (r >= 1.0f && !studioStepScene)
        return;
    for (studio_index = 0; studio_index < STUDIO_RECORD_COUNT; studio_index++) {
        XglCamera *camera = studioStep[studio_index].camera;
        StudioPose pose;
        int index;
        int freePose;

        if (studioStep[studio_index].shown || camera == 0 ||
            x3_xglStudioSelectGetActiveCamera(studio_index) != camera)
            continue;
        freePose =
            studioStepScene && studio_index == 0 && x3_freecam_scene_begin(pose.position, pose.rotation, &pose.fov);
        if (!freePose && (r >= 1.0f || !studioStep[studio_index].pair))
            continue;
        index = studioCameraIndex(camera);
        if (!studioStepShowing) {
            studioStepShowing = 1;
            memcpy(studioStepSefCamera, x3_sefCameraMatrix[0], sizeof(Matrix4));
        }
        studioStep[studio_index].logic = *camera;
        studioStep[studio_index].movedLogic = studioMovedPose[index];
        studioStep[studio_index].shown = 1;
        if (!freePose)
            pose = studioPoseAt(&studioStep[studio_index].before, &studioStep[studio_index].now, r);
        camera->travel.position.x = pose.position[0];
        camera->travel.position.y = pose.position[1];
        camera->travel.position.z = pose.position[2];
        camera->travel.rotation.x = pose.rotation[0];
        camera->travel.rotation.y = pose.rotation[1];
        camera->travel.rotation.z = pose.rotation[2];
        camera->travel.fov = pose.fov;
        x3_xglCameraMove(camera);
    }
}

XglCamera *x3_xglStudioStepLogicCamera(XglCamera *camera) {
    int studio_index;

    for (studio_index = 0; studio_index < STUDIO_RECORD_COUNT; studio_index++) {
        if (studioStep[studio_index].shown && studioStep[studio_index].camera == camera)
            return &studioStep[studio_index].logic;
    }
    return camera;
}

void x3_xglStudioStepRestore(void) {
    int studio_index;

    x3_freecam_scene_end();
    for (studio_index = 0; studio_index < STUDIO_RECORD_COUNT; studio_index++) {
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
        if (memcmp(studioStepSefCamera, x3_sefCameraMatrix[0], sizeof(Matrix4)) != 0) {
            if (x3_xglStudioGetActiveCamera() != 0)
                x3_sefGetCameraPos(x3_sefCameraMatrix);
            else
                memcpy(x3_sefCameraMatrix[0], studioStepSefCamera, sizeof(Matrix4));
        }
    }
}

void x3_xglStudioStepAudit(unsigned long long logic, float reached) {
    int studio_index;

    if (logic != studioStepLogic + 1)
        return;
    for (studio_index = 0; studio_index < STUDIO_RECORD_COUNT; studio_index++) {
        StudioPose shown;
        StudioMove apart;

        if (!studioStep[studio_index].pair)
            continue;
        shown = studioPoseAt(&studioStep[studio_index].before, &studioStep[studio_index].now,
                             reached >= 1.0f ? 1.0f : reached);
        apart = studioMoveBetween(&shown, &studioStep[studio_index].now);
        studioStepChecks++;
        if (fabsf(reached - 1.0f) > 1.0e-4f || apart.place > 1.0e-3f || apart.turn > 1.0e-5f || apart.fov > 1.0e-5f)
            x3_step_pose_mismatch(X3_STEP_POSE_CAMERA, studio_index, studioStepLogic, reached, apart.place,
                                  apart.turn);
    }
    x3_step_pose_count(X3_STEP_POSE_CAMERA, studioStepChecks);
}

/* The picture's width changed from before to now: both cameras of every studio record take it,
 * along with any saved logic/drawn camera copies so restoring them cannot revert the width. */
void x3_xglStudioPictureWidth(int before, int now) {
    int studio_index;
    int camera_index;

    for (studio_index = 0; studio_index < STUDIO_RECORD_COUNT; studio_index++) {
        Studio *studio = (Studio *)&x3_gStudioRecords[studio_index];

        for (camera_index = 0; camera_index < 2; camera_index++) {
            x3_xglCameraPictureWidth(&studio->cameras[camera_index], before, now);
        }
        if (studioStep[studio_index].shown != 0) {
            x3_xglCameraPictureWidth(&studioStep[studio_index].logic, before, now);
        }
        if (studioDrawnCameras[studio_index].camera != 0) {
            x3_xglCameraPictureWidth(&studioDrawnCameras[studio_index].kept, before, now);
        }
    }
}
