#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/TiMotionSolver.h"

void x3_assertFailed(const char *message, const char *file, int line);

/* Camera animation record: the version float at +4 picks the layout of the curve data that starts at +0xC; the frame
 * range of its playback is at +8 and +0xA. */
typedef struct TiCameraRecord {
    unsigned char unmodeled_00[4];
    f32 version;
    unsigned short frameStart; /* +8 */
    unsigned short frameEnd;   /* +0xA */
    u8 curveData[0];
} TiCameraRecord;

void x3_tiCameraReadRecord(XglCamera *camera, TiCameraRecord *cameraRecord, f32 curveParam);
void x3_xglEulerFromRotation(Vector4 *euler, Vector4 *rotation);

/* kept: the scalar and angle readers zero fovVelocity and scale with integer stores; as float members they would be
 * stored as 0.0f and change the code. */
typedef struct TiCameraChannel {
    unsigned char unmodeled_00[4];
    float fov;       /* travel.fov */
    int fovVelocity; /* travel.fov_velocity */
    int scale;       /* travel.scale */
} TiCameraChannel;

void x3_xacEvalJointPose(f32 *values, u8 **ppJointHeader, f32 curveParam);
void x3_xacEvalJointValue(f32 curveParam, f32 *values, u8 **ppJointHeader);

/* Field of view in degrees from a focal length in millimetres and a frame size in inches (0.03937 converts mm to inch).
 */
f32 x3_tiCameraFovDegrees(f32 focalLengthMm, f32 frameSize) {
    f32 halfFrame;

    halfFrame = frameSize * 0.5f;
    return 2.0f * atanf(halfFrame / (focalLengthMm * 0.03937f)) * 57.29578f;
}

/* Reads a joint pose (three positions, then three rotation angles) into the camera's travel block. */
void x3_tiCameraReadPose(XglCamera *camera, u8 **ppData, f32 curveParam) {
    f32 pose[6];
    Vector4 rotation;
    /* kept: unused local, removing it changes the stack frame and the .text bytes. */
    Vector4 unusedFrameSlot;

    if (ppData == 0) {
        x3_assertFailed("pData", "TiCameraSolver.euc.c", 28);
    }
    if (camera == 0) {
        x3_assertFailed("pCam", "TiCameraSolver.euc.c", 29);
    }
    x3_xacEvalJointPose(pose, ppData, curveParam);
    camera->travel.position.x = pose[0];
    camera->travel.position.y = pose[1];
    camera->travel.position.z = pose[2];
    rotation.x = pose[3];
    rotation.y = pose[4];
    rotation.z = pose[5];
    x3_xglEulerFromRotation(&camera->travel.rotation, &rotation);
}

/* Reads one scalar channel into the camera field of view and clears the two integer words that follow it. */
void x3_tiCameraReadScalar(XglCamera *camera, u8 **ppData, f32 curveParam) {
    f32 sample;
    TiCameraChannel *channel;

    if (ppData == 0) {
        x3_assertFailed("pData", "TiCameraSolver.euc.c", 56);
    }
    if (camera == 0) {
        x3_assertFailed("pCam", "TiCameraSolver.euc.c", 57);
    }
    x3_xacEvalJointValue(curveParam, &sample, ppData);
    channel = (TiCameraChannel *)&camera->travel;
    channel->fovVelocity = channel->scale = 0;
    channel->fov = sample;
}

/* Reads one angle channel in degrees into the camera field of view (converted to radians) and clears the two integer
 * words. */
void x3_tiCameraReadAngle(XglCamera *camera, u8 **ppData, f32 curveParam) {
    f32 sample;
    TiCameraChannel *channel;

    if (ppData == 0) {
        x3_assertFailed("pData", "TiCameraSolver.euc.c", 76);
    }
    if (camera == 0) {
        x3_assertFailed("pCam", "TiCameraSolver.euc.c", 77);
    }
    x3_xacEvalJointValue(curveParam, &sample, ppData);
    channel = (TiCameraChannel *)&camera->travel;
    channel->scale = 0;
    channel->fovVelocity = 0;
    channel->fov = sample * 3.1415927f / 180.0f;
}

/* Plays one camera animation record: version < 1.1 reads a pose and a scalar, otherwise a pose and an angle. */
void x3_tiCameraReadRecord(XglCamera *camera, TiCameraRecord *cameraRecord, f32 curveParam) {
    u8 *stream;

    stream = cameraRecord->curveData;
    if (cameraRecord->version < 1.1f) {
        x3_tiCameraReadPose(camera, &stream, curveParam);
        x3_tiCameraReadScalar(camera, &stream, curveParam);
        return;
    }
    x3_tiCameraReadPose(camera, &stream, curveParam);
    x3_tiCameraReadAngle(camera, &stream, curveParam);
}

/* Assert strings read by tiCameraReadXstTrack (asm), in address order. */
extern const char x3_gXstTagErrorText[24];

extern const char x3_gClusterTagErrorText[32];

extern const char x3_gXstCharErrorText[40];

extern const char x3_gElementTagErrorText[40];

/* Little-endian four-cc tags of the XST camera file: "XST ", "CLST" and the element tag 0x4D414345 ("ECAM" in memory;
 * the assert text of tiCameraReadXstTrack says "ECHR", which the code does not test). */
#define TI_CAMERA_TAG_XST 0x20545358
#define TI_CAMERA_TAG_CLST 0x54534C43
#define TI_CAMERA_TAG_ECAM 0x4D414345
/* kept: 176 is added after cluster->stride in the cluster walk; its meaning is not proven. */
#define TI_CAMERA_CLUSTER_HEADER_SIZE 176
/* Byte address of a field offset counted from a header or cluster base. */
#define TI_CAMERA_BYTES_AT(base, offset) ((u8 *)(base) + (offset))

typedef struct TiCameraCluster {
    unsigned int tag;       /* +0 */
    int startFrame;         /* +4 */
    int endFrame;           /* +8 */
    int stride;             /* +0xC */
    int clusterKind;        /* +0x10 */
    int curveElementOffset; /* +0x14 */
} TiCameraCluster;

typedef struct TiCameraXst {
    unsigned int tag;
    unsigned char unmodeled_04[4];
    unsigned int clusterCount; /* +8 */
    unsigned char unmodeled_0c[0x34];
    TiCameraCluster clusters[0]; /* +0x40 */
} TiCameraXst;

typedef struct TiCameraElement {
    unsigned int tag; /* +0 */
    unsigned char unmodeled_04[0x1c];
    unsigned char curveData[0]; /* +0x20 */
} TiCameraElement;

const char x3_gXstTagErrorText[24] = "*** Xst is not \"XST \"\n";
const char x3_gClusterTagErrorText[32] = "*** Cluster is not \"CLST\"\n";
const char x3_gXstCharErrorText[40] = "*** Xst has illegal character %d\n";
const char x3_gElementTagErrorText[40] = "*** Element is not \"ECHR\" %c%c%c%c\n";

/* Plays the camera track of an XST file for curveParam: finds the cluster whose frame range holds it, checks the
 * element tag and reads six pose values and the field of view from that element. */
void x3_tiCameraReadXstTrack(XglCamera *camera, TiCameraXst *xst, f32 curveParam) {
    Vector4 rotation;
    f32 pose[6];
    u8 *stream;
    TiCameraCluster *cluster;
    TiCameraElement *curveElement;
    int frameOffset;
    const u8 *tagBytes;
    int i;

    if (xst == 0) {
        return;
    }
    if (xst->tag != TI_CAMERA_TAG_XST) {
        printf(x3_gXstTagErrorText);
        return;
    }
    curveElement = 0;
    cluster = xst->clusters;
    for (i = 0; i < xst->clusterCount; i++) {
        if (cluster->tag != TI_CAMERA_TAG_CLST) {
            printf(x3_gClusterTagErrorText);
            return;
        }
        if (cluster->clusterKind != 1) {
            printf(x3_gXstCharErrorText, cluster->clusterKind);
            return;
        }
        if ((f32)cluster->startFrame <= curveParam && curveParam <= (f32)cluster->endFrame) {
            frameOffset = (int)(curveParam - (f32)cluster->startFrame);
            curveElement = (TiCameraElement *)TI_CAMERA_BYTES_AT(xst, cluster->curveElementOffset);
            if (curveElement->tag != TI_CAMERA_TAG_ECAM) {
                tagBytes = (const u8 *)curveElement;
                printf(x3_gElementTagErrorText, tagBytes[0], tagBytes[1], tagBytes[2], tagBytes[3]);
                curveElement = 0;
            }
            break;
        }
        cluster = (TiCameraCluster *)TI_CAMERA_BYTES_AT(cluster, cluster->stride + TI_CAMERA_CLUSTER_HEADER_SIZE);
    }
    if (curveElement == 0) {
        return;
    }
    stream = curveElement->curveData;
    x3_tiMotionReadAnimatedValues(pose, &stream, frameOffset, 6);
    camera->travel.position.x = pose[0];
    camera->travel.position.y = pose[1];
    camera->travel.position.z = pose[2];
    rotation.x = pose[3];
    rotation.y = pose[4];
    rotation.z = pose[5];
    x3_xglEulerFromRotation(&camera->travel.rotation, &rotation);
    x3_tiMotionReadAnimatedValues(pose, &stream, frameOffset, 1);
    camera->travel.fov = pose[0];
}
