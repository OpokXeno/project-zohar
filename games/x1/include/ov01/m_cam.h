#ifndef INCLUDE_OV01_M_CAM_H
#define INCLUDE_OV01_M_CAM_H

#include "shared.h"

struct Actor;

/*
 * The battle camera (src/ov01/m_cam.c). It takes over studio camera 0 and places it from
 * two points: point 0 is the eye, point 1 the point looked at. Each point is computed every
 * frame from its parameters, and moves carry a point, the bank or the perspective angle to a
 * new value over a number of frames.
 */

/* The selector of MCamSet, MCamMove, MCamStopMove and MCamIsMoving. */
enum MCamPoint { MCAM_POINT_COORD = 0, MCAM_POINT_TARGET = 1, MCAM_POINT_BANK = 2, MCAM_POINT_PERS = 3 };

/* How a point's base coordinate is found (MCamPointParams.mode). */
enum MCamBaseMode {
    MCAM_BASE_FIXED = 0, /* fixedCoord */
    MCAM_BASE_ACTOR = 1, /* one actor's point (actor, partSelector) */
    MCAM_BASE_RATIO = 2, /* between actorA and actorB at ratio */
    MCAM_BASE_RANGE = 3  /* between actorA and actorB where the attack range of atkUnitId and the
                          * defence range of defUnitId meet */
};

/* How the offset is added to the base coordinate (MCamCoordOffset.mode). */
typedef enum MCamOffsetMode { MCAM_OFFSET_NONE, MCAM_OFFSET_XYZ, MCAM_OFFSET_POLAR } MCamOffsetMode;

/* The interpolation curve of a move (MCamMoveRequest.mode): linear, (1 - cos(pi r)) / 2,
 * 1 - cos(pi r / 2) and sin(pi r / 2) of the ratio r of the frames gone by. */
typedef enum MCamIpType {
    MCAM_IP_LINEAR = 0,
    MCAM_IP_SINE_IN_OUT = 1,
    MCAM_IP_SINE_IN = 2,
    MCAM_IP_SINE_OUT = 3
} MCamIpType;

/* The offset of a point: a position added to x, y and z, or a distance at a pitch and a yaw
 * from the base coordinate. */
typedef struct MCamCoordOffset {
    int mode; /* MCamOffsetMode */
    Vector4 offset;
    float distance;
    float pitch;
    float yaw;
} MCamCoordOffset;

/*
 * The parameters of a point. MCamSet copies everything but bank and perspectiveAngle into the
 * point it sets. bank is read by MCamSet and MCamMove for the bank (MCAM_POINT_BANK),
 * perspectiveAngle, in degrees, for the perspective (MCAM_POINT_PERS, zero means 40 degrees).
 * A runtime record: the actors are pointers. The effect scheduler fills the same record
 * (SdvCameraPoint of src/main/sdv.h).
 */
typedef struct MCamPointParams {
    int mode; /* enum MCamBaseMode */
    Vector4 fixedCoord;
    struct Actor *actor;
    int unitId;
    int partSelector; /* 0 the actor's position, n the actor's point n - 1 (sefGetNullPosition) */
    struct Actor *actorA;
    int atkUnitId;
    int partSelectorA;
    struct Actor *actorB;
    int defUnitId;
    int partSelectorB;
    float ratio;
    MCamCoordOffset coordOffset;
    float bank;
    float perspectiveAngle;
} MCamPointParams;

/* A move: the target parameters, the path (0 straight, 1 an arc around the other point), the
 * curve (MCamIpType), the frames it lasts and whether the point stays fixed where it arrives. */
typedef struct MCamMoveRequest {
    MCamPointParams target;
    int path;
    int mode;
    int duration;
    short fixOnArrival;
} MCamMoveRequest;

void *x1_MCamGetSysCam(void);
Vector4 *x1_MCamGetCurrentBaseCoord(Vector4 *baseCoord, int point);
Vector4 *x1_MCamGetCurrentCoord(Vector4 *coord, int point);
Vector4 *x1_MCamGetCurrentAngle(Vector4 *angle, int point);
Vector4 *x1_MCamGetCurrentEye(Vector4 *eye);
float x1_MCamGetLengthActor(int selector);
void x1_MCamInit(void);
void x1_MCamExec(void);
void x1_MCamDumpDisabled(short disable);
int x1_MCamTakeControl(void);
int x1_MCamReleaseControl(void);
void x1_MCamStoreParams(void);
int x1_MCamIsActive(void);
void x1_MCamSet(unsigned int point, MCamPointParams *params);
void x1_MCamMove(unsigned int point, MCamMoveRequest *request);
void x1_MCamStopMove(unsigned int point);
int x1_MCamIsMoving(unsigned int point);
void x1_MCamShake(unsigned int mode, unsigned int amplitude, unsigned int phaseStep, unsigned int holdFrames,
                  unsigned int decayFrames);
int x1_MCamIsShaking(void);

#endif /* INCLUDE_OV01_M_CAM_H */
