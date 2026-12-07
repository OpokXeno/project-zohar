#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"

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

/* The picture's width changed from before to now: both cameras of every studio record take it. */
void x3_xglStudioPictureWidth(int before, int now) {
    int studio_index;
    int camera_index;

    for (studio_index = 0; studio_index < STUDIO_RECORD_COUNT; studio_index++) {
        Studio *studio = (Studio *)&x3_gStudioRecords[studio_index];

        for (camera_index = 0; camera_index < 2; camera_index++) {
            x3_xglCameraPictureWidth(&studio->cameras[camera_index], before, now);
        }
    }
}
