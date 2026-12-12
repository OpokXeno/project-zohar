/*
 * OV01 original TU 17: 0x00a314b8..0x00a32db8 (36 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov01/data_unit_org_get.h"
#include "ov01/m_cam.h"
#include "main/act_1.h"
#include "main/xgl_thread.h"
#include "quadword.h"
#include "engine/zgs_vec.h"

extern void x1_MOutputDebugStringWarn(const char *format, ...);
/* The message body after the ASCII prefix is encoded in EUC-JP. */
/* Reads: MCamReleaseControl: The camera is not under control */
const char x1_camMCamReleaseControlText[48] =
    "MCamReleaseControl: \xA5\xAB\xA5\xE1\xA5\xE9\xA4\xCF\xC0\xA9\xB8\xE6\xC3\xE6\xA4\xC7\xA4\xCF\xA4\xCA\xA4\xA4";
const char x1_camMCamGetAtkRangeInvalidIDText[40] = "MCamGetAtkRange: Invalid ID (%d)";
const char x1_camMCamGetDefRangeInvalidIDText[40] = "MCamGetDefRange: Invalid ID (%d)";
const char x1_zero_duration_message[40] = "MCamMoveProc_CalcRatio: d == 0 (IP:%d)";
const char x1_invalid_interpolation_message[40] = "MCamMoveProc_CalcRatio: Invalid IPTYPE";

extern const char x1_camMCamStopMoveInvalidPointText[];     /* "MCamStopMove: Invalid point" */
extern const char x1_camMCamIsMovingInvalidPointText[];     /* "MCamIsMoving: Invalid point" */
extern const char x1_camMCamGetActorCoordActorIsNULLText[]; /* "MCamGetActorCoord: actor is NULL" */

/* Helpers of the main program's math library (src/main/m_math.c) and effect code. */
extern Vector4 *x1_MMathCalcOffset(Vector4 *destination, const Vector4 *first, const Vector4 *second);
extern Vector4 *x1_MMathCalcAngleCam(Vector4 *out, Vector4 *source, Vector4 *target);
extern float x1_MMathCalcDistXZ(const Vector4 *first, const Vector4 *second);
extern Vector4 *x1_MMathVectorInterpolation(Vector4 *destination, const Vector4 *first, const Vector4 *second,
                                            float parameter);
extern void x1_sefGetNullPosition(Vector4 *position, Actor *actor, unsigned int index, int flag);
extern Vector4 *x1_MMathCalcOffsetXYZ(Vector4 *destination, const Vector4 *first, const Vector4 *second);
extern Vector4 *x1_MMathCalcDirVector(Vector4 *destination, const Vector4 *source, const Vector4 *target);
extern float x1_MMathCalcDir(const Vector4 *from, const Vector4 *to);
extern Vector4 *x1_MMathCalcAngle(Vector4 *out, Vector4 *source, Vector4 *target);
extern float x1_MMathCalcDist(const Vector4 *first, const Vector4 *second);
extern float x1_MMathCalcRotNear(float first, float second);
extern StudioCamera *x1_xglStudioGetCamera2(int camera_id);
extern void x1_xglCameraInit(StudioCamera *camera);
extern void x1_xglCameraSyncPictureWidth(StudioCamera *camera);
extern const char x1_camMCamTakeControlText[];                /* "MCamTakeControl: ..." */
extern const char x1_camMCamSetInvalidPointText[];            /* "MCamSet: Invalid point" */
extern const char x1_camMCamMoveFrame1AdjustedTo1Text[];      /* "MCamMove: frame < 1, adjusted to 1" */
extern const char x1_camMCamMoveInvalidPointPOVPLABANKText[]; /* "MCamMove: Invalid point" */

/*
 * Linear interpolation state shared by the per-parameter MoveProc callbacks
 * (mode/duration/elapsed feed MCamMoveProc_CalcRatio; start/end/current hold
 * the eased scalar value). The counters are compared unsigned.
 */
typedef struct MCamMoveState {
    MCamIpType mode;
    unsigned int duration;
    unsigned int elapsed;
    float x1_start;
    float end;
    float current;
} MCamMoveState;

/*
 * Shake state advanced by MCamShakeProc: a hold phase oscillating the offset
 * (sine of a wrapped phase, or a sign flip when there is no phase step),
 * then a decay phase that shrinks the amplitude by decayStep per frame.
 */
typedef struct MCamShakeState {
    /* MCamShake's first argument: the rotation axes the offset is added to (CAM_SHAKE_AXIS_). */
    unsigned int mode;
    float amplitude;
    float decayStep;
    float offset;
    float phase;
    float phaseStep;
    unsigned int holdFrames;
    unsigned int decayFrames;
} MCamShakeState;

/*
 * Coordinate move state of one point, filled by MCamMove_Coord: the point
 * records at the start and at the target, the other point's coordinate as
 * pivot, the start, end and current coordinates, then the request's path,
 * mode and duration, and the elapsed frames (cleared). MCamMoveProc_Coord
 * branches on path (0, 1, other), increments elapsed, and passes mode, elapsed
 * and duration to MCamMoveProc_CalcRatio.
 */
typedef struct MCamCoordMove {
    MCamPointParams x1_start;
    MCamPointParams target;
    Vector4 pivot;
    Vector4 startCoord;
    Vector4 endCoord;
    Vector4 currentCoord;
    int path;
    int mode;
    int duration;
    int elapsed;
} MCamCoordMove;

/*
 * The camera's parameters, cleared by MCamInit: the two points, their angles, base
 * coordinates, actor distances and coordinates, the eye direction, the rotation, the bank and
 * the perspective angle, and the state of the moves and of the shake.
 */
typedef struct MCamParameterStorage {
    MCamPointParams point[2];
    Vector4 angle[2];
    Vector4 baseCoord[2];
    float actorLength[2];
    Vector4 coord[2];
    Vector4 eye;
    Vector4 rotation;
    float bank;
    float perspectiveStart;
    MCamCoordMove coordMove[2];
    MCamMoveState bankMove;
    MCamMoveState perspectiveMove;
    MCamShakeState shake;
} MCamParameterStorage;

static StudioCamera *sysCam;
/* MCamTakeControl saves the StudioCamera returned by xglStudioGetCamera2. */
static StudioCamera sysCamBuff;

/* Bits of camFlags. MCamMove_Coord ORs in CAM_FLAG_FIX_COORD (point 0) or
 * CAM_FLAG_FIX_TARGET (point 1) when the request's fixOnArrival halfword is
 * nonzero, after the move bit. */
enum CamFlag {
    CAM_FLAG_ACTIVE = 0x1,
    CAM_FLAG_DUMP_DISABLED = 0x10,
    CAM_FLAG_MOVE_COORD = 0x100,
    CAM_FLAG_MOVE_TARGET = 0x200,
    CAM_FLAG_MOVE_BANK = 0x400,
    CAM_FLAG_MOVE_PERS = 0x800,
    CAM_FLAG_FIX_COORD = 0x2000,
    CAM_FLAG_FIX_TARGET = 0x4000
};
#define CAM_SHAKE_BIT 12

/* MCamShake's mode selects the rotation axes the shake offsets (rotation[0..2]). */
#define CAM_SHAKE_AXIS_X 0x1
#define CAM_SHAKE_AXIS_Y 0x10
#define CAM_SHAKE_AXIS_Z 0x100

/* Angle constants: degrees to radians, the 40 degree default perspective, and 2 pi. */
#define CAM_DEG_TO_RAD 0.017453292f
#define CAM_DEFAULT_PERSPECTIVE 0.6981317f
#define CAM_TWO_PI 6.283185f

static enum CamFlag camFlags;
static MCamParameterStorage camParams;

/*
 * The camera between logic frames. Its moves advance once per logic frame (MCamExec), and the
 * picture at the end of that logic frame shows where they got. A picture inside the logic frame
 * shows each move that ran in it at its fraction of that step (MCamShow): the elapsed count
 * less one plus the part of the logic frame reached, so the last step of a move that ended
 * also shows its way. A sine shake moves its offset in a straight line from the value before the
 * step to the value after it, a square shake (no phase step) flips at the step. What the logic reads
 * (camParams) stays the logic's: the shown values go to the studio camera only.
 */
enum { CAM_SHOWN_COORD, CAM_SHOWN_TARGET, CAM_SHOWN_BANK, CAM_SHOWN_PERS, CAM_SHOWN_COUNT };
static uint64_t camMoveFrame[CAM_SHOWN_COUNT]; /* the logic frame each move last ran in, plus one */
static float camShakePrev;                     /* the shake offset before the last shake step */
static uint64_t camShakeFrame;                 /* the logic frame the shake last stepped in, plus one */
static int camOutputValid;                     /* camOutput holds the output of the last MCamExec */
static struct {
    DoublewordVector4 position;
    DoublewordVector4 rotation;
    float fov;
} camOutput;

/* Original local labels are interior views in camParams, not extra storage. */
#define camActorLengthFirst (camParams.actorLength[0])
#define camActorLengthSecond (camParams.actorLength[1])
#define camPerspectiveMove (camParams.perspectiveMove)

void *x1_MCamGetSysCam(void) {
    return sysCam;
}

/* Copies the base coordinate of point 0 or 1 into baseCoord and returns it. Other
 * values give zero. */
Vector4 *x1_MCamGetCurrentBaseCoord(Vector4 *baseCoord, int point) {
    QuadwordZero(baseCoord);
    switch (point) {
    case 0: QuadwordCopy(baseCoord, &camParams.baseCoord[0]); break;
    case 1: QuadwordCopy(baseCoord, &camParams.baseCoord[1]); break;
    }
    return baseCoord;
}

/*
 * Copies the current coordinate of point 0 or 1 into coord and returns it, with w
 * set to 1.0f. For other values the result is the constant (0, 0, 0, 1).
 */
Vector4 *x1_MCamGetCurrentCoord(Vector4 *coord, int point) {
    *coord = zgs_vec_origin();
    switch (point) {
    case 0: QuadwordCopy(coord, &camParams.coord[0]); break;
    case 1: QuadwordCopy(coord, &camParams.coord[1]); break;
    }
    coord->w = 1.0f;
    return coord;
}

/* Copies the angle of point 0 or 1 into angle and returns it. Other values give zero. */
Vector4 *x1_MCamGetCurrentAngle(Vector4 *angle, int point) {
    QuadwordZero(angle);
    switch (point) {
    case 0: QuadwordCopy(angle, &camParams.angle[0]); break;
    case 1: QuadwordCopy(angle, &camParams.angle[1]); break;
    }
    return angle;
}

Vector4 *x1_MCamGetCurrentEye(Vector4 *eye) {
    QuadwordCopy(eye, &camParams.eye);
    return eye;
}

/* Returns the length of actor 0 or 1, or 0 for other selectors. */
float x1_MCamGetLengthActor(int selector) {
    float length = 0.0f;

    switch (selector) {
    case 0: length = camActorLengthFirst; break;
    case 1: length = camActorLengthSecond; break;
    }
    return length;
}

void x1_MCamInit(void) {
    camFlags = 0;
    memset(&camParams, 0, sizeof(camParams));
}

static void MCamExec_Control(void);
static void MCamExec_SetParams(void);
static void MCamExec_DispParams(void);

void x1_MCamExec(void) {
    if (camFlags & CAM_FLAG_ACTIVE) {
        MCamExec_Control();
        MCamExec_SetParams();
        MCamExec_DispParams();
        camOutput.position = sysCam->position;
        camOutput.rotation = sysCam->rotation;
        camOutput.fov = sysCam->fov;
        camOutputValid = 1;
    }
}

void x1_MCamDumpDisabled(short disable) {
    if (disable != 0) {
        camFlags |= CAM_FLAG_DUMP_DISABLED;
    } else {
        camFlags &= ~CAM_FLAG_DUMP_DISABLED;
    }
}

/*
 * Saves the studio camera and starts from it: point 0 sits at the camera's
 * position, point 1 one unit along the direction its rotation gives. The
 * perspective starts at 40 degrees (0.6981317 radians).
 */
int x1_MCamTakeControl(void) {
    StudioCamera *saved;
    Vector4 direction;
    float sinY;
    float cosX;
    float sinX;
    float cosY;
    float cosX2;

    if (camFlags & CAM_FLAG_ACTIVE) {
        x1_MOutputDebugStringWarn(x1_camMCamTakeControlText);
        return 0;
    }
    sysCam = x1_xglStudioGetCamera2(0);
    camOutputValid = 0;
    memset(camMoveFrame, 0, sizeof(camMoveFrame));
    camShakeFrame = 0;
    saved = &sysCamBuff;
    memcpy(&sysCamBuff, sysCam, sizeof(sysCamBuff));
    x1_xglCameraInit(sysCam);
    sysCam->active = 1;
    sysCam->state = 1;
    memset(&camParams, 0, sizeof(camParams));
    camParams.point[0].mode = MCAM_BASE_FIXED;
    camParams.point[0].fixedCoord = saved->position.vector;
    camParams.point[0].coordOffset.mode = MCAM_OFFSET_NONE;
    sinY = zgs_vec_sin(saved->rotation.vector.y);
    cosX = zgs_vec_cos(saved->rotation.vector.x);
    direction.x = -sinY * cosX;
    sinX = zgs_vec_sin(saved->rotation.vector.x);
    direction.y = sinX;
    cosY = zgs_vec_cos(saved->rotation.vector.y);
    cosX2 = zgs_vec_cos(saved->rotation.vector.x);
    direction.z = -cosY * cosX2;
    direction = zgs_vec_add_xyz(direction, zgs_vec_load(&saved->position));
    camFlags |= CAM_FLAG_ACTIVE;
    camParams.perspectiveStart = CAM_DEFAULT_PERSPECTIVE;
    camParams.point[1].fixedCoord = direction;
    camParams.point[1].coordOffset.mode = MCAM_OFFSET_NONE;
    camParams.point[1].mode = MCAM_BASE_FIXED;
    return 1;
}

int x1_MCamReleaseControl(void) {
    if (!(camFlags & CAM_FLAG_ACTIVE)) {
        x1_MOutputDebugStringWarn(x1_camMCamReleaseControlText);
        return 0;
    }

    memcpy(sysCam, &sysCamBuff, sizeof(sysCamBuff));
    x1_xglCameraSyncPictureWidth(sysCam);
    camFlags &= ~CAM_FLAG_ACTIVE;
    camOutputValid = 0;
    return 1;
}

void x1_MCamStoreParams(void) {
    StudioCamera *camera;
    MCamParameterStorage *params;
    float bank;
    float perspective;

    QuadwordCopyXyzT0(&sysCamBuff.position, &camParams.coord[0]);
    QuadwordCopyXyzT0(&sysCamBuff.rotation, &camParams.rotation);
    camera = &sysCamBuff;
    params = &camParams;
    bank = params->bank;
    perspective = params->perspectiveStart;
    camera->fov = perspective;
    camera->rotation.vector.z = bank;
}

int x1_MCamIsActive(void) {
    return camFlags & CAM_FLAG_ACTIVE;
}

static void MCamExec_SetParams_Base(void);

/* Copies a point's parameters except the bank and the perspective angle, which MCamSet
 * reads for the bank and the perspective instead. */
static void MCamCopyPointBase(MCamPointParams *destination, const MCamPointParams *source) {
    float bank = destination->bank;
    float perspectiveAngle = destination->perspectiveAngle;

    *destination = *source;
    destination->bank = bank;
    destination->perspectiveAngle = perspectiveAngle;
}

/*
 * Sets a point from params (MCAM_POINT_COORD, MCAM_POINT_TARGET), the bank, or the
 * perspective angle converted from degrees to radians (0.6981317 radians, 40 degrees, when
 * the angle is zero), then recomputes the points.
 */
void x1_MCamSet(unsigned int point, MCamPointParams *params) {
    switch (point) {
    case MCAM_POINT_COORD: MCamCopyPointBase(&camParams.point[0], params); break;
    case MCAM_POINT_TARGET: MCamCopyPointBase(&camParams.point[1], params); break;
    case MCAM_POINT_BANK: camParams.bank = params->bank; break;
    case MCAM_POINT_PERS:
        if (params->perspectiveAngle != 0.0f) {
            camParams.perspectiveStart = params->perspectiveAngle * CAM_DEG_TO_RAD;
        } else {
            camParams.perspectiveStart = CAM_DEFAULT_PERSPECTIVE;
        }
        break;
    default: x1_MOutputDebugStringWarn(x1_camMCamSetInvalidPointText); return;
    }
    MCamExec_SetParams_Base();
}

/* MCamMove clamps a zero duration to 1. mode is the MCamIpType the bank and perspective
 * moves copy to their MCamMoveState. */
static void MCamMove_Coord(unsigned int pointSelector, MCamMoveRequest *request);
static void MCamMove_Bank(MCamMoveRequest *request);
static void MCamMove_Pers(MCamMoveRequest *request);

void x1_MCamMove(unsigned int point, MCamMoveRequest *request) {
    if (request->duration == 0) {
        x1_MOutputDebugStringWarn(x1_camMCamMoveFrame1AdjustedTo1Text);
        request->duration = 1;
    }
    switch (point) {
    case MCAM_POINT_COORD: MCamMove_Coord(MCAM_POINT_COORD, request); break;
    case MCAM_POINT_TARGET: MCamMove_Coord(MCAM_POINT_TARGET, request); break;
    case MCAM_POINT_BANK: MCamMove_Bank(request); break;
    case MCAM_POINT_PERS: MCamMove_Pers(request); break;
    default: x1_MOutputDebugStringWarn(x1_camMCamMoveInvalidPointPOVPLABANKText); break;
    }
}

void x1_MCamStopMove(unsigned int point) {
    int moveFlag;

    switch (point) {
    case MCAM_POINT_COORD: moveFlag = CAM_FLAG_MOVE_COORD; break;
    case MCAM_POINT_TARGET: moveFlag = CAM_FLAG_MOVE_TARGET; break;
    case MCAM_POINT_BANK: moveFlag = CAM_FLAG_MOVE_BANK; break;
    case MCAM_POINT_PERS: moveFlag = CAM_FLAG_MOVE_PERS; break;
    default: x1_MOutputDebugStringWarn(x1_camMCamStopMoveInvalidPointText); return;
    }
    camFlags &= ~moveFlag;
}

int x1_MCamIsMoving(unsigned int point) {
    int moveFlag;

    switch (point) {
    case MCAM_POINT_COORD: moveFlag = CAM_FLAG_MOVE_COORD; break;
    case MCAM_POINT_TARGET: moveFlag = CAM_FLAG_MOVE_TARGET; break;
    case MCAM_POINT_BANK: moveFlag = CAM_FLAG_MOVE_BANK; break;
    case MCAM_POINT_PERS: moveFlag = CAM_FLAG_MOVE_PERS; break;
    default: x1_MOutputDebugStringWarn(x1_camMCamIsMovingInvalidPointText); return 0;
    }
    return (camFlags & moveFlag) != 0;
}

/* Starts a camera shake with the given mode and amplitude. A zero amplitude turns it off. */
void x1_MCamShake(unsigned int mode, unsigned int amplitude, unsigned int phaseStep, unsigned int holdFrames,
               unsigned int decayFrames) {
    MCamShakeState *shake = &camParams.shake;
    float piOverStep;
    float decayStep;

    if (amplitude == 0) {
        camFlags &= ~(1 << CAM_SHAKE_BIT);
        return;
    }

    /* CAM_DEG_TO_RAD is pi/180 (degrees to radians) and 0.5f halves the result;
     * 1.5707964f is pi/2, divided by phaseStep to give the per-frame phase step. */
    camShakeFrame = 0;
    shake->mode = mode;
    shake->amplitude = (float)amplitude * CAM_DEG_TO_RAD * 0.5f;
    shake->decayStep = 0.0f;
    shake->offset = 0.0f;
    shake->phase = 0.0f;
    if (phaseStep != 0) {
        piOverStep = 1.5707964f / (float)phaseStep;
        shake->phaseStep = piOverStep;
    } else {
        shake->phaseStep = 0.0f;
    }
    shake->holdFrames = holdFrames;
    shake->decayFrames = decayFrames;
    if (decayFrames != 0) {
        decayStep = shake->amplitude / (float)decayFrames;
        shake->decayStep = decayStep;
    }

    camFlags |= 1 << CAM_SHAKE_BIT;
}

int x1_MCamIsShaking(void) {
    /* The arithmetic shift needs the int cast: enum CamFlag is unsigned. */
    return ((int)camFlags >> CAM_SHAKE_BIT) & 1;
}

/*
 * Writes the position of an actor part into coord and returns it. Part 0 is the
 * actor's own position, other parts come from sefGetNullPosition. w is the actor's
 * rotation.y plus pi, modulo 2 pi. A NULL actor leaves coord zeroed.
 */
static Vector4 *MCamGetActorCoord(Vector4 *coord, Actor *x1_actor, int part) {
    QuadwordZero(coord);
    if (x1_actor == 0) {
        x1_MOutputDebugStringWarn(x1_camMCamGetActorCoordActorIsNULLText);
        return coord;
    }
    if (part == 0) {
        QuadwordCopy(coord, &x1_actor->position);
    } else {
        x1_sefGetNullPosition(coord, x1_actor, part - 1, 0);
    }
    coord->w = fmodf(x1_actor->rotation.y + 3.1415927f, CAM_TWO_PI);
    return coord;
}

static float MCamGetAtkRange(int id);
static float MCamGetDefRange(int id);

/* The bearing in the XZ plane from from to to. */
static float MCamCalcDir(const Vector4 *from, const Vector4 *to) {
    return x1_MMathCalcDir(from, to);
}

/*
 * Computes a point's base coordinate into coord, selected by point->mode. Returns
 * the XZ distance between the two actors for the ratio and range modes, else 0.
 */
static float MCamCalcBaseCoord(Vector4 *coord, MCamPointParams *point) {
    Vector4 coordA, coordB;
    float length = 0.0f;

    QuadwordZero(coord);
    switch (point->mode) {
    case MCAM_BASE_FIXED:
        QuadwordCopy(coord, &point->fixedCoord);
        coord->w = 0.0f;
        break;
    case MCAM_BASE_ACTOR: MCamGetActorCoord(coord, point->actor, point->partSelector); break;
    case MCAM_BASE_RATIO:
        MCamGetActorCoord(&coordA, point->actorA, point->partSelectorA);
        MCamGetActorCoord(&coordB, point->actorB, point->partSelectorB);
        x1_MMathVectorInterpolation(coord, &coordA, &coordB, point->ratio);
        length = x1_MMathCalcDistXZ(&coordA, &coordB);
        coord->w = MCamCalcDir(&coordB, &coordA);
        break;
    case MCAM_BASE_RANGE: {
        float atkRange, defRange, numerator;

        MCamGetActorCoord(&coordA, point->actorA, point->partSelectorA);
        MCamGetActorCoord(&coordB, point->actorB, point->partSelectorB);
        length = x1_MMathCalcDistXZ(&coordA, &coordB);
        atkRange = MCamGetAtkRange(point->atkUnitId);
        defRange = MCamGetDefRange(point->defUnitId);
        numerator = (length + atkRange - defRange) * 0.5f;
        if (length == 0.0f || numerator == 0.0f) {
            QuadwordCopy(coord, &coordA);
        } else {
            x1_MMathVectorInterpolation(coord, &coordA, &coordB, zgs_console_div(numerator, length));
        }
        coord->w = MCamCalcDir(&coordB, &coordA);
        break;
    }
    }
    return length;
}

/* Computes a point's base coordinate, then applies its coordinate offset. Returns the base length. */
static float MCamCalcCoord(Vector4 *coord, MCamPointParams *point) {
    MCamCoordOffset *coordOffset = &point->coordOffset;
    Vector4 polar;
    float length;

    length = MCamCalcBaseCoord(coord, point);
    switch (coordOffset->mode) {
    case MCAM_OFFSET_NONE: break;
    case MCAM_OFFSET_XYZ: x1_MMathCalcOffsetXYZ(coord, coord, &coordOffset->offset); break;
    case MCAM_OFFSET_POLAR:
        polar.x = coordOffset->pitch;
        polar.y = coordOffset->yaw;
        polar.w = coordOffset->distance;
        x1_MMathCalcOffset(coord, coord, &polar);
        break;
    }
    return length;
}

static float MCamGetAtkRange(int id) {
    UnitInitData *unit = x1_dataUnitInitGet(id);

    if (unit == 0) {
        x1_MOutputDebugStringWarn(x1_camMCamGetAtkRangeInvalidIDText, id);
        return 0.0f;
    }
    return (float)unit->atkRange / 100.0f;
}

static float MCamGetDefRange(int id) {
    UnitInitData *unit = x1_dataUnitInitGet(id);

    if (unit == 0) {
        x1_MOutputDebugStringWarn(x1_camMCamGetDefRangeInvalidIDText, id);
        return 0.0f;
    }
    return (float)unit->defRange / 100.0f;
}

static int MCamMoveProc_Coord(MCamCoordMove *move);
static int MCamMoveProc_Bank(MCamMoveState *state);
static int MCamMoveProc_Pers(MCamMoveState *state);
static void MCamShakeProc(void);

/* Nonzero while a move of the camera's points, bank or perspective runs. */
int x1_MCamMoveRunning(void) {
    return (camFlags & (CAM_FLAG_MOVE_COORD | CAM_FLAG_MOVE_TARGET | CAM_FLAG_MOVE_BANK | CAM_FLAG_MOVE_PERS)) != 0;
}

/*
 * Advances every running move. While a coordinate move runs, its point
 * follows the move's current coordinate; when it ends, the target goes to
 * MCamSet and, with the fix flag, the point is pinned to the camera's own
 * coordinate with no offset.
 */
static void MCamExec_Control(void) {
    const uint64_t frame = x1_xglStepLogicFrame() + 1;

    if (camFlags & CAM_FLAG_MOVE_COORD) {
        MCamCoordMove *move = &camParams.coordMove[0];

        camMoveFrame[CAM_SHOWN_COORD] = frame;
        if (MCamMoveProc_Coord(move)) {
            camParams.point[0].fixedCoord = camParams.coordMove[0].currentCoord;
        } else {
            x1_MCamSet(0, &move->target);
            if (camFlags & CAM_FLAG_FIX_COORD) {
                camParams.point[0].mode = MCAM_BASE_FIXED;
                QuadwordCopy(&camParams.point[0].fixedCoord, &camParams.coord[0]);
                camParams.point[0].coordOffset.mode = MCAM_OFFSET_NONE;
            }
            camFlags &= ~(CAM_FLAG_MOVE_COORD | CAM_FLAG_FIX_COORD);
        }
    }
    if (camFlags & CAM_FLAG_MOVE_TARGET) {
        MCamCoordMove *move = &camParams.coordMove[1];

        camMoveFrame[CAM_SHOWN_TARGET] = frame;
        if (MCamMoveProc_Coord(move)) {
            camParams.point[1].fixedCoord = camParams.coordMove[1].currentCoord;
        } else {
            x1_MCamSet(1, &move->target);
            if (camFlags & CAM_FLAG_FIX_TARGET) {
                camParams.point[1].mode = MCAM_BASE_FIXED;
                QuadwordCopy(&camParams.point[1].fixedCoord, &camParams.coord[1]);
                camParams.point[1].coordOffset.mode = MCAM_OFFSET_NONE;
            }
            camFlags &= ~(CAM_FLAG_MOVE_TARGET | CAM_FLAG_FIX_TARGET);
        }
    }
    if (camFlags & CAM_FLAG_MOVE_BANK) {
        camMoveFrame[CAM_SHOWN_BANK] = frame;
        if (!MCamMoveProc_Bank(&camParams.bankMove)) {
            camFlags &= ~CAM_FLAG_MOVE_BANK;
        }
        camParams.bank = camParams.bankMove.current;
    }
    if (camFlags & CAM_FLAG_MOVE_PERS) {
        camMoveFrame[CAM_SHOWN_PERS] = frame;
        if (!MCamMoveProc_Pers(&camParams.perspectiveMove)) {
            camFlags &= ~CAM_FLAG_MOVE_PERS;
        }
        camParams.perspectiveStart = camParams.perspectiveMove.current;
    }
    if (camFlags & (1 << CAM_SHAKE_BIT)) {
        camShakePrev = camParams.shake.offset;
        camShakeFrame = frame;
        MCamShakeProc();
    }
}

/*
 * Writes the frame to the studio camera: eye direction from the two points,
 * then coordinate, rotation (with the shake offset on the axes shake.mode
 * selects: bits 0, 4 and 8) and field of view.
 */
static void MCamExec_SetParams(void) {
    float rotation[3];
    int axes;

    MCamExec_SetParams_Base();
    x1_MMathCalcDirVector(&camParams.eye, &camParams.coord[0], &camParams.coord[1]);
    QuadwordCopyXyzT0(rotation, &camParams.rotation);
    if (camFlags & (1 << CAM_SHAKE_BIT)) {
        axes = camParams.shake.mode;
        if (axes & CAM_SHAKE_AXIS_X) {
            rotation[0] += camParams.shake.offset;
        }
        if (axes & CAM_SHAKE_AXIS_Y) {
            rotation[1] += camParams.shake.offset;
        }
        if (axes & CAM_SHAKE_AXIS_Z) {
            rotation[2] += camParams.shake.offset;
        }
    }
    QuadwordCopyXyzT0(&sysCam->position, &camParams.coord[0]);
    QuadwordCopyXyzT0(&sysCam->rotation, rotation);
    sysCam->fov = camParams.perspectiveStart;
}

/*
 * Recomputes the base coordinates, coordinates and angles of both points, then the
 * rotation from the first angle with the bank applied to z.
 */
static void MCamExec_SetParams_Base(void) {
    camParams.actorLength[0] = MCamCalcBaseCoord(&camParams.baseCoord[0], &camParams.point[0]);
    camParams.actorLength[1] = MCamCalcBaseCoord(&camParams.baseCoord[1], &camParams.point[1]);
    MCamCalcCoord(&camParams.coord[0], &camParams.point[0]);
    MCamCalcCoord(&camParams.coord[1], &camParams.point[1]);
    x1_MMathCalcAngleCam(&camParams.angle[0], &camParams.coord[0], &camParams.coord[1]);
    QuadwordCopy(&camParams.rotation, &camParams.angle[0]);
    camParams.rotation.z = camParams.bank;
    x1_MMathCalcAngleCam(&camParams.angle[1], &camParams.coord[1], &camParams.coord[0]);
}

static void MCamExec_DispParams(void) {}

/*
 * Starts a coordinate move of point 0 or 1 from its current coordinate to the
 * request's target. fixOnArrival sets the matching fix flag.
 */
static void MCamMove_Coord(unsigned int pointSelector, MCamMoveRequest *request) {
    MCamCoordMove *move;
    MCamPointParams *params;
    MCamPointParams *other;
    int moveFlag;
    int fixFlag;
    int path;
    int mode;
    int duration;

    if (pointSelector == 0) {
        moveFlag = CAM_FLAG_MOVE_COORD;
        move = &camParams.coordMove[0];
        fixFlag = CAM_FLAG_FIX_COORD;
        other = &camParams.point[1];
        params = &camParams.point[0];
    } else {
        moveFlag = CAM_FLAG_MOVE_TARGET;
        move = &camParams.coordMove[1];
        fixFlag = CAM_FLAG_FIX_TARGET;
        other = &camParams.point[0];
        params = &camParams.point[1];
    }

    move->x1_start = *params;
    move->target = request->target;
    MCamCalcCoord(&move->pivot, other);
    MCamCalcCoord(&move->startCoord, &move->x1_start);
    MCamCalcCoord(&move->endCoord, &move->target);
    QuadwordCopy(&move->currentCoord, &move->startCoord);
    duration = request->duration;
    path = request->path;
    mode = request->mode;
    move->path = path;
    move->mode = mode;
    move->duration = duration;
    move->elapsed = 0;

    /* Start the point as a fixed coordinate at the current one, with no offset. */
    params->mode = MCAM_BASE_FIXED;
    QuadwordCopy(&params->fixedCoord, &move->currentCoord);
    params->coordOffset.mode = MCAM_OFFSET_NONE;
    camFlags |= moveFlag;
    if (request->fixOnArrival != 0) {
        camFlags |= fixFlag;
    }
}

/* Starts the bank move from the current bank to the request's target bank. */
static void MCamMove_Bank(MCamMoveRequest *request) {
    MCamMoveState *state = &camParams.bankMove;
    float x1_start;
    int duration;
    MCamIpType mode;
    float end;

    x1_start = camParams.bank;
    state->x1_start = x1_start;
    mode = request->mode;
    duration = request->duration;
    end = request->target.bank;
    state->mode = mode;
    state->duration = duration;
    state->end = end;
    state->elapsed = 0;
    state->current = x1_start;
    camFlags |= CAM_FLAG_MOVE_BANK;
}

/*
 * Starts the perspective move from the current angle to the request's target
 * angle. A zero target angle means the default 40 degrees.
 */
static void MCamMove_Pers(MCamMoveRequest *request) {
    MCamMoveState *state = &camPerspectiveMove;
    MCamIpType mode;
    int duration;
    float angle;
    float angleRad;
    float savedStart;

    mode = request->mode;
    duration = request->duration;
    /* The start is the perspective angle the camera currently uses. */
    state->x1_start = camParams.perspectiveStart;
    state->mode = mode;
    angle = request->target.perspectiveAngle;
    state->duration = duration;
    state->elapsed = 0;
    if (angle != 0.0f) {
        angleRad = angle * CAM_DEG_TO_RAD;
    } else {
        angleRad = CAM_DEFAULT_PERSPECTIVE;
    }
    savedStart = state->x1_start;
    state->end = angleRad;
    state->current = savedStart;
    camFlags |= CAM_FLAG_MOVE_PERS;
}

static float MCamMoveProc_Ease(unsigned int mode, float ratio);

/*
 * Maps elapsed/duration to the ratio of the move's interpolation mode (MCamIpType).
 * A zero duration warns and returns 0.
 */
static float MCamMoveProc_CalcRatio(unsigned int mode, unsigned int elapsed, unsigned int duration) {
    float ratio;

    if (duration == 0) {
        x1_MOutputDebugStringWarn(x1_zero_duration_message, mode);
        return 0.0f;
    }

    ratio = (float)elapsed / (float)duration;
    return MCamMoveProc_Ease(mode, ratio);
}

/* The ratio of the move's interpolation mode (MCamIpType) for the linear ratio given. */
static float MCamMoveProc_Ease(unsigned int mode, float ratio) {
    /* The sine cases evaluate their curve with the sine routine of the vector unit's
     * resident program. */
    switch (mode) {
    case MCAM_IP_SINE_IN_OUT: {
        float sine1;
        ratio = ratio * 3.14159265f + 4.712389f;
        sine1 = zgs_vec_sin(ratio);
        ratio = (sine1 + 1.0f) * 0.5f;
        break;
    }
    case MCAM_IP_LINEAR: break;
    case MCAM_IP_SINE_IN: {
        float sine2;
        ratio = ratio * 1.57079633f + 4.712389f;
        sine2 = zgs_vec_sin(ratio);
        ratio = sine2 + 1.0f;
        break;
    }
    case MCAM_IP_SINE_OUT: {
        float sine3;
        ratio = ratio * 1.57079633f;
        sine3 = zgs_vec_sin(ratio);
        ratio = sine3;
        break;
    }
    default: x1_MOutputDebugStringWarn(x1_invalid_interpolation_message); break;
    }

    return ratio;
}

/* The current coordinate of a move: the path's point plus the target's drift. */
static __inline__ void MCamAddDrift(MCamCoordMove *move, Vector4 *coord, Vector4 *drift) {
    move->currentCoord = zgs_vec_add_xyz(*coord, *drift);
}

/*
 * The coordinate of a move at an eased ratio. The target may itself be moving: the
 * difference between its current and its stored end coordinate, scaled by the
 * eased ratio, is added to the path's point. Path 0 is straight, path 1 an arc
 * around the pivot's x, y and z.
 */
static void MCamMoveCoordAt(MCamCoordMove *move, float ratio) {
    Vector4 drift;
    Vector4 origin;
    Vector4 coord;
    Vector4 difference;
    Vector4 offset;

    MCamCalcCoord(&coord, &move->target);
    difference = zgs_vec_sub_xyz(coord, move->endCoord);
    drift = zgs_vec_scale_xyz(difference, ratio);
    switch (move->path) {
    case 0:
        x1_MMathVectorInterpolation(&coord, &move->startCoord, &move->endCoord, ratio);
        MCamAddDrift(move, &coord, &drift);
        break;
    case 1:
        QuadwordZero(&origin);
        QuadwordCopyXyzT0(&origin, &move->pivot);
        x1_MMathCalcAngle(&coord, &origin, &move->startCoord);
        coord.w = x1_MMathCalcDist(&origin, &move->startCoord);
        x1_MMathCalcAngle(&difference, &origin, &move->endCoord);
        difference.w = x1_MMathCalcDist(&origin, &move->endCoord);
        QuadwordZero(&offset);
        offset.x = coord.x + x1_MMathCalcRotNear(coord.x, difference.x) * ratio;
        offset.y = coord.y + x1_MMathCalcRotNear(coord.y, difference.y) * ratio;
        offset.w = coord.w + (difference.w - coord.w) * ratio;
        x1_MMathCalcOffset(&coord, &origin, &offset);
        MCamAddDrift(move, &coord, &drift);
        break;
    }
}

/* One frame of a coordinate move. Returns nonzero while frames remain. */
static int MCamMoveProc_Coord(MCamCoordMove *move) {
    float ratio;

    ratio = MCamMoveProc_CalcRatio(move->mode, ++move->elapsed, move->duration);
    MCamMoveCoordAt(move, ratio);
    return (unsigned int)move->elapsed < (unsigned int)move->duration;
}

/* The eased ratio of a move at the part reached of the logic frame of its last step. */
static float MCamShownRatio(unsigned int mode, unsigned int elapsed, unsigned int duration, float reached) {
    if (duration == 0 || elapsed == 0) {
        return 0.0f;
    }
    return MCamMoveProc_Ease(mode, ((float)(elapsed - 1) + reached) / (float)duration);
}

/*
 * Writes to the studio camera the camera that the picture shows at the part reached of the
 * logic frame. At the end of the logic frame that is MCamExec's own output.
 */
void x1_MCamShow(float reached) {
    MCamParameterStorage logic;
    const uint64_t frame = x1_xglStepLogicFrame() + 1;
    int i;

    if (!(camFlags & CAM_FLAG_ACTIVE) || !camOutputValid) {
        return;
    }
    if (reached >= 1.0f) {
        sysCam->position = camOutput.position;
        sysCam->rotation = camOutput.rotation;
        sysCam->fov = camOutput.fov;
        return;
    }
    logic = camParams;
    for (i = 0; i < 2; i++) {
        MCamCoordMove *move = &camParams.coordMove[i];

        if (camMoveFrame[CAM_SHOWN_COORD + i] != frame) {
            continue;
        }
        MCamMoveCoordAt(move, MCamShownRatio(move->mode, move->elapsed, move->duration, reached));
        camParams.point[i].mode = MCAM_BASE_FIXED;
        camParams.point[i].fixedCoord = move->currentCoord;
        camParams.point[i].coordOffset.mode = MCAM_OFFSET_NONE;
    }
    if (camMoveFrame[CAM_SHOWN_BANK] == frame) {
        MCamMoveState *state = &camParams.bankMove;
        float ratio = MCamShownRatio(state->mode, state->elapsed, state->duration, reached);

        camParams.bank = state->x1_start + (state->end - state->x1_start) * ratio;
    }
    if (camMoveFrame[CAM_SHOWN_PERS] == frame) {
        MCamMoveState *state = &camParams.perspectiveMove;
        float ratio = MCamShownRatio(state->mode, state->elapsed, state->duration, reached);

        camParams.perspectiveStart = state->x1_start + (state->end - state->x1_start) * ratio;
    }
    if (camShakeFrame == frame && (camFlags & (1 << CAM_SHAKE_BIT)) && camParams.shake.phaseStep != 0.0f) {
        camParams.shake.offset = camShakePrev + (camParams.shake.offset - camShakePrev) * reached;
    }
    MCamExec_SetParams();
    camParams = logic;
}

/* Advances the bank move one frame. Returns nonzero while frames remain. */
static int MCamMoveProc_Bank(MCamMoveState *state) {
    float x1_start;
    float ratio;

    ratio = MCamMoveProc_CalcRatio(state->mode, ++state->elapsed, state->duration);
    x1_start = state->x1_start;
    state->current = x1_start + (state->end - x1_start) * ratio;
    return state->elapsed < state->duration;
}

/* Advances the perspective move one frame. Returns nonzero while frames remain. */
static int MCamMoveProc_Pers(MCamMoveState *state) {
    float x1_start;
    float ratio;

    ratio = MCamMoveProc_CalcRatio(state->mode, ++state->elapsed, state->duration);
    x1_start = state->x1_start;
    state->current = x1_start + (state->end - x1_start) * ratio;
    return state->elapsed < state->duration;
}

/*
 * Advances the shake one frame: the hold phase oscillates the offset, the decay
 * phase shrinks the amplitude, and after both the offset is zeroed and the shake
 * bit is cleared.
 */
static void MCamShakeProc(void) {
    MCamShakeState *shake = &camParams.shake;

    if (shake->holdFrames != 0) {
        shake->holdFrames--;
        if (shake->phaseStep != 0.0f) {
            shake->phase = fmodf(shake->phase + shake->phaseStep, CAM_TWO_PI);
            shake->offset = shake->amplitude * sinf(shake->phase);
        } else {
            /* No phase step: flip the offset to the other side. */
            shake->offset = (shake->offset < 0.0f) ? shake->amplitude : -shake->amplitude;
        }
    } else if (shake->decayFrames != 0) {
        shake->decayFrames--;
        shake->amplitude -= shake->decayStep;
        if (shake->phaseStep != 0.0f) {
            shake->phase = fmodf(shake->phase + shake->phaseStep, CAM_TWO_PI);
            shake->offset = shake->amplitude * sinf(shake->phase);
        } else {
            /* No phase step: flip the offset to the other side. */
            shake->offset = (shake->offset < 0.0f) ? shake->amplitude : -shake->amplitude;
        }
    } else {
        shake->offset = 0.0f;
        camFlags &= ~(1 << CAM_SHAKE_BIT);
    }
}

const char x1_camMCamTakeControlText[40] =
    "MCamTakeControl: \264\373\244\313\245\253\245\341\245\351\244\317\300\251\270\346\303\346";

const char x1_camMCamSetInvalidPointText[24] = "MCamSet: Invalid point";

const char x1_camMCamMoveFrame1AdjustedTo1Text[40] = "MCamMove: frame < 1, adjusted to 1";

const char x1_camMCamMoveInvalidPointPOVPLABANKText[56] =
    "MCamMove: Invalid point\000POV\000\000\000\000\000PLA\000\000\000\000\000BANK\000\000\000\000PERS";

const char x1_camMCamStopMoveInvalidPointText[32] = "MCamStopMove: Invalid point";

const char x1_camMCamIsMovingInvalidPointText[32] = "MCamIsMoving: Invalid point";

const char x1_camMCamGetActorCoordActorIsNULLText[40] = "MCamGetActorCoord: actor is NULL";
