/*
 * OV12 original TU 16: 0x00a10f20..0x00a129c8 (43 functions)
 */
#include <stddef.h>

#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_camera.h"
#include "ov12/rg_char.h"
#include "ov12/rg_draw.h"
#include "ov12/rg_error.h"
#include "ov12/rg_geom.h"
#include "ov12/rg_geom_point.h"
#include "ov12/rg_geom_robot.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_text_info.h"
#include "ov12/xrg_pad.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/xrg_v_log.h"

/* Follow distances RgCameraSetFarMode and the SELECT toggle switch between. */
#define RG_CAMERA_NEAR_DISTANCE 8.0f
#define RG_CAMERA_FAR_DISTANCE 14.0f
#define RG_CAMERA_FAR_THRESHOLD 10.0f

/* Largest sideways drift per frame of the camera yaw (pi / 80). */
#define RG_CAMERA_TURN_STEP 0.039269908f


extern const char x1_cameraDumpRollText[];
extern const char x1_cameraDumpAdvanceText[];
extern const char x1_cameraDumpAttackText[];
extern const char x1_cameraDumpLockAttackText[];
extern const char x1_cameraDumpDashText[];
extern const char x1_cameraDumpInScreenText[];
extern const char x1_cameraDumpLockText[];
extern const char x1_cameraDumpSeeTargetText[];
extern const char x1_cameraDumpAllTrueText[];
extern const char x1_cameraDumpAllFalseText[];
extern const char x1_cameraTextKeyBehindOffset[];
extern const char x1_cameraTextKeyLookDown[];
extern const char x1_cameraTextKeyUpperOffset[];
extern const char x1_cameraTextKeyRollCoef[];
extern const char x1_cameraTextKeyUseMoveDir[];
extern const char x1_cameraTextKeyRollTime[];
extern const char x1_cameraTextKeyCondition1[];
extern const char x1_cameraTextKeyCondition2[];
extern const char x1_cameraTextKeyCondition3[];
extern const char x1_cameraTextKeyCondition4[];
extern const char x1_cameraTextKeyOperator1[];
extern const char x1_cameraTextKeyOperator2[];
extern const char x1_cameraTextKeySubslideStart[];
extern const char x1_cameraTextKeySubslideDegree[];
extern const char x1_cameraTextKeySubslideLength[];
extern const char x1_cameraTextKeySubslideCoef[];
extern const char x1_cameraOperatorAndText[];
extern const char x1_cameraOperatorOrText[];
extern const char x1_cameraUnknownOperatorFormat[];
extern const char x1_cameraUnknownBoolOperatorFormat[];

static int _SetBit(int *flags, int bit, int value);
static void _PassTimeVersion3(RgCamera *camera, float elapsed);
static int _GetVer3TimerID(char *timerName);
static int (*s_apConditionTbl_0[RG_CAMERA_TIMER_COUNT])(RgCamera *);
static void _SetVersion3Extent(RgCamera *camera);
static void _LoadVersion3(RgCamera *camera, struct RgReadText *reader);

const char x1_cameraAssertCamNotNil[] = "pCam != NIL";

const char x1_cameraSourcePath[] = "../rg_camera.euc.c";

const char x1_cameraAssertStudioNotNil[] = "pStudio != NIL";

static const char *s_aszVer3TimerName[RG_CAMERA_TIMER_COUNT] = {
    x1_cameraDumpRollText,    x1_cameraDumpAdvanceText,  x1_cameraDumpAttackText, x1_cameraDumpLockAttackText,
    x1_cameraDumpDashText,    x1_cameraDumpInScreenText, x1_cameraDumpLockText,   x1_cameraDumpSeeTargetText,
    x1_cameraDumpAllTrueText, x1_cameraDumpAllFalseText};

const char x1_cameraVersionErrorFormat[] = "camera version error (%d)";

const char x1_cameraAssertZero[] = "0";

const char x1_cameraAssertRgCamNotNil[] = "pRgCam != NIL";

const char x1_cameraAssertEssenceNotNil[] = "pEssence != NIL";

const char x1_cameraAssertReaderNotNil[] = "pReader != NIL";

const char x1_cameraDumpHeaderFormat[] = "---------- camera dump %p\n";

const char x1_cameraDumpMeEnemyFormat[] = "  me=%p enemy=%p\n";

static int _SetBit(int *flags, int bit, int value) {
    if (value != 0) {
        *flags |= 1 << bit;
    } else {
        *flags &= ~(1 << bit);
    }
    return *flags;
}

static int _CheckBit(int flags, int bit) {
    int isSet;

    isSet = flags & (1 << bit);
    return isSet != 0;
}

static void _NonJobMethod(void) {}

/* Stores the studio and resets the fields every camera type shares. */
static void _InitAbstructCamera(RgCamera *camera, RgDrawStudio *studio) {
    if (camera == 0) {
        x1_assert_prog(x1_cameraAssertCamNotNil, x1_cameraSourcePath, 86);
    }
    if (studio == 0) {
        x1_assert_prog(x1_cameraAssertStudioNotNil, x1_cameraSourcePath, 87);
    }
    camera->studio = studio;
    x1_XrgClearVector(camera->eye);
    /*
     * cc1 2.96 -O2 reorders an unbroken run of independent stores to the
     * same base register by moving the last one to the front; grouping the
     * leading calls and stores in their own scope keeps this in the
     * original order (docs/compiler-patterns.md CP-0234/CP-0242).
     */
    do {
        x1_XrgClearVector(camera->target);
        x1_XrgCopyVector(camera->up, x1_XrgVectorY());
        camera->turnRate = 0.0f;
        camera->actionFlags = 0;
        camera->snapToTarget = 1;
        camera->me = 0;
        camera->enemy = 0;
    } while (0);
    camera->setCamera = 0;
    camera->loadText = 0;
}

/*
 * Points the studio view at the camera eye, with pitch and yaw taken from
 * the target direction and roll from the turn rate.
 */
static void _SetView(RgCamera *camera) {
    float direction[3];
    RgDrawView *view;
    float pitch;
    float yaw;
    float roll;

    x1_XrgCopyVectorXYZ(direction, camera->target);
    direction[1] = 0.0f;
    pitch = atan2f(camera->target[1], x1_XrgLengthVector(direction));
    yaw = atan2f(direction[0], direction[2]) + XRG_PI;
    if (yaw > XRG_PI) {
        yaw -= XRG_TWO_PI;
        while (yaw > XRG_PI) {
            yaw -= XRG_TWO_PI;
        }
    }
    if (yaw < -XRG_PI) {
        do {
            yaw += XRG_TWO_PI;
        } while (yaw < -XRG_PI);
    }
    roll = camera->turnRate;
    view = x1_RgDrawStudioGetView(camera->studio);
    x1_RgDrawViewSetPosition(view, camera->eye);
    x1_RgDrawViewSetRotateX(view, pitch);
    x1_RgDrawViewSetRotateY(view, yaw);
    x1_RgDrawViewSetRotateZ(view, roll);
}

/* Returns the index of timerName in the version 3 timer name table, or -1. */
static int _GetVer3TimerID(char *timerName) {
    unsigned int timerIndex;

    for (timerIndex = 0; timerIndex < 10; timerIndex++) {
        if (strcmp(s_aszVer3TimerName[timerIndex], timerName) == 0) {
            return timerIndex;
        }
    }
    return -1;
}

static int _IsActionRoll(RgCamera *camera) {
    return _CheckBit(camera->actionFlags, RG_CAMERA_ACTION_ROLL);
}

static int _IsActionAdvance(RgCamera *camera) {
    return _CheckBit(camera->actionFlags, RG_CAMERA_ACTION_ADVANCE);
}

static int _IsActionAttack(RgCamera *camera) {
    return _CheckBit(camera->actionFlags, RG_CAMERA_ACTION_ATTACK);
}

static int _IsActionSeeTarget(RgCamera *camera) {
    return _CheckBit(camera->actionFlags, RG_CAMERA_ACTION_SEE_TARGET);
}

static int _IsActionLockAndAttack(RgCamera *camera) {
    int result;

    result = 0;
    if (_CheckBit(camera->actionFlags, RG_CAMERA_ACTION_ATTACK)) {
        result = _CheckBit(camera->actionFlags, RG_CAMERA_ACTION_LOCKED_ON) != 0;
    }
    return result;
}

static int _IsActionLockOn(RgCamera *camera) {
    return _CheckBit(camera->actionFlags, RG_CAMERA_ACTION_LOCKED_ON);
}

static int _IsActionDash(RgCamera *camera) {
    return _CheckBit(camera->actionFlags, RG_CAMERA_ACTION_DASH);
}

/*
 * The original is a void function stored in the int predicate table. Its last call is
 * RgDrawViewIsPointInView and nothing touches $v0 after it, so the timer reads that
 * call's result: whether the enemy is in view.
 */
static int _IsActionTargetInScrn(RgCamera *camera) {
    RgVector position;

    x1___RgGeomPointGetPos(camera->enemy, position, x1_cameraSourcePath, 220);
    return x1_RgDrawViewIsPointInView(x1_RgDrawStudioGetView(camera->studio), position, 0.0f);
}

static int _IsActionTrue(RgCamera *camera) {
    return 1;
}

static int _IsActionFalse(RgCamera *camera) {
    return 0;
}

static void _InitVer3Timer(RgVer3Timer *timer, int (*predicate)(RgCamera *), float duration) {
    timer->predicate = predicate;
    timer->duration = duration;
    timer->remaining = 0.0f;
}

static void _PreJobVer3Timer(RgVer3Timer *timer, RgCamera *camera) {
    if (timer->predicate != 0 && timer->predicate(camera) != 0) {
        timer->remaining = timer->duration;
    }
}

static void _PastVer3Timer(RgVer3Timer *timer, float elapsed) {
    float remaining;

    remaining = timer->remaining - elapsed;
    timer->remaining = remaining;
    if (remaining <= 0.0f) {
        timer->remaining = 0.0f;
    }
}

static int _IsVer3TimerActive(RgVer3Timer *timer) {
    return timer->remaining > 0.0f;
}

static void _SettingVersion3(RgCamera *camera, RgGeomPoint **points) {}

/* Sets the default version 3 follow parameters and initializes the timers. */
static void _SetVersion3Extent(RgCamera *camera) {
    int timerIndex;
    int three;
    int five;
    float one;
    float ten;
    float twelve;
    float half;
    float pi4;
    float point3;

    x1_XrgClearVector(camera->extent);
    twelve = 12.0f;
    one = 1.0f;
    ten = 10.0f;
    half = 0.5f;
    pi4 = XRG_QUARTER_PI;
    point3 = 0.3f;
    camera->lookDown = one;
    camera->upperOffset = one;
    camera->farDistance = twelve;
    camera->lookDown = one;
    camera->upperOffset = one;
    camera->rollCoef = half;
    camera->selectableFar = -1;
    camera->lockAngle = pi4;
    camera->useMoveDir = 0;
    camera->conditionInvertMask = 0;
    camera->enemyRange = ten;
    camera->pullBack = ten;
    camera->distanceSmoothing = point3;
    camera->distance = 0;
    for (timerIndex = 0; timerIndex < RG_CAMERA_TIMER_COUNT; timerIndex++) {
        _InitVer3Timer(&camera->timers[timerIndex], s_apConditionTbl_0[timerIndex], 0.5f);
    }
    three = 3;
    five = 5;
    do {
        camera->conditionTimer[3] = three;
        camera->conditionTimer[0] = five;
    } while (0);
    do {
        camera->decisionIsAnd[0] = 0;
        camera->decisionIsAnd[1] = 0;
    } while (0);
    do {
        camera->conditionTimer[1] = three;
        camera->conditionTimer[2] = 0;
    } while (0);
}

/* Reads the version 3 camera parameters, condition names and operators. */
static void _LoadVersion3(RgCamera *camera, struct RgReadText *reader) {
    char text[6][64];
    char *operatorText = text[4];
    struct RgTextInfoEntry table[] = {
        {RG_TEXT_INFO_FLOAT_OFFSET, x1_cameraTextKeyBehindOffset, (void *)offsetof(RgCamera, farDistance), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, x1_cameraTextKeyLookDown, (void *)offsetof(RgCamera, lookDown), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, x1_cameraTextKeyUpperOffset, (void *)offsetof(RgCamera, upperOffset), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, x1_cameraTextKeyRollCoef, (void *)offsetof(RgCamera, rollCoef), 0},
        {RG_TEXT_INFO_BOOL_OFFSET, x1_cameraTextKeyUseMoveDir, (void *)offsetof(RgCamera, useMoveDir), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, s_aszVer3TimerName[0], (void *)offsetof(RgCamera, timers[0].duration), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, s_aszVer3TimerName[1], (void *)offsetof(RgCamera, timers[1].duration), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, s_aszVer3TimerName[2], (void *)offsetof(RgCamera, timers[2].duration), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, s_aszVer3TimerName[3], (void *)offsetof(RgCamera, timers[3].duration), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, s_aszVer3TimerName[4], (void *)offsetof(RgCamera, timers[4].duration), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, s_aszVer3TimerName[5], (void *)offsetof(RgCamera, timers[5].duration), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, s_aszVer3TimerName[6], (void *)offsetof(RgCamera, timers[6].duration), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, s_aszVer3TimerName[7], (void *)offsetof(RgCamera, timers[7].duration), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, x1_cameraTextKeyRollTime, (void *)offsetof(RgCamera, timers[0].duration), 0},
        {RG_TEXT_INFO_STRING_ADDRESS, x1_cameraTextKeyCondition1, text[0], 0},
        {RG_TEXT_INFO_STRING_ADDRESS, x1_cameraTextKeyCondition2, text[1], 0},
        {RG_TEXT_INFO_STRING_ADDRESS, x1_cameraTextKeyCondition3, text[2], 0},
        {RG_TEXT_INFO_STRING_ADDRESS, x1_cameraTextKeyCondition4, text[3], 0},
        {RG_TEXT_INFO_STRING_ADDRESS, x1_cameraTextKeyOperator1, text[4], 0},
        {RG_TEXT_INFO_STRING_ADDRESS, x1_cameraTextKeyOperator2, text[5], 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, x1_cameraTextKeySubslideStart, (void *)offsetof(RgCamera, enemyRange), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, x1_cameraTextKeySubslideDegree, (void *)offsetof(RgCamera, lockAngle), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, x1_cameraTextKeySubslideLength, (void *)offsetof(RgCamera, pullBack), 0},
        {RG_TEXT_INFO_FLOAT_OFFSET, x1_cameraTextKeySubslideCoef, (void *)offsetof(RgCamera, distanceSmoothing), 0},
        {RG_TEXT_INFO_END}};
    int *timerId;
    int *operatorIsAnd;
    int i;
    int id;
    char *name;
    char *operator;

    for (i = 3; i >= 0; i--) {
        text[i][0] = 0;
    }
    operatorText[64] = 0;
    operatorText[0] = 0;
    /* Reads the numeric keys into the camera fields and the names into text. */
    x1_RgTextInfoRead(reader, table, (char *)camera);

    camera->lockAngle = camera->lockAngle * XRG_PI / 180.0f;

    /* A leading '!' inverts the condition; the rest is looked up as a timer name. */
    timerId = camera->conditionTimer;
    for (i = 0; i < 4; i++) {
        name = text[i];

        if (name[0] == '!') {
            name++;
            camera->conditionInvertMask |= 1 << i;
        }
        id = _GetVer3TimerID(name);
        if (id >= 0) {
            timerId[i] = id;
        }
    }

    /* An empty operator leaves the decision unchanged. */
    operatorIsAnd = camera->decisionIsAnd;
    operator = operatorText;
    for (i = 0; i < 2; i++) {
        if (strcmp(operator, x1_cameraOperatorAndText) == 0) {
            *operatorIsAnd = 1;
        } else if (strcmp(operator, x1_cameraOperatorOrText) == 0) {
            *operatorIsAnd = 0;
        } else if (strlen(operator) != 0) {
            x1_RgError(x1_cameraUnknownOperatorFormat, x1_cameraSourcePath, 429, operator);
        }
        operatorIsAnd++;
        operator += 64;
    }
}

/*
 * Advances a version 3 camera by one frame: evaluates its timers, picks the
 * desired yaw and distance, and writes the eye, target and up vectors.
 */
static void _PassTimeVersion3(RgCamera *camera, float elapsed) {
    RgGeomPoint *me;
    RgGeomPoint *enemy;
    RgVector pos;
    RgVector enemyPos;
    RgVector mePos;
    RgVector yAxis;
    RgVector eyeCopy;
    RgVector upCopy;
    RgVector targetCopy;
    int timerActive[10];
    int localFlag[4];
    int outFlag[2];
    int mask;
    RgVector dirVec;
    RgVector delta;
    RgVector vel;
    RgVector outer;
    int prevInt50;
    RgVector *eye;
    RgVector *up;
    RgVector *target;
    RgVer3Timer *timers;
    int i;
    float yaw;
    float desiredYaw;
    float enemyYaw;
    float robotRot;
    float dist;
    float ratio;
    float diff;
    float limit;
    float targetDist;
    float excess;
    float yawDelta;
    float turnRate;
    float smoothVel;
    float smoothedDist;

    me = camera->me;
    enemy = camera->enemy;
    prevInt50 = camera->snapToTarget;
    camera->snapToTarget = 0;

    /* Pad toggle between the near and far follow distances. */
    if (camera->selectableFar >= 0) {
        x1_XrgPadSetID(camera->selectableFar);
        if (x1_XrgPadIsSelect()) {
            if (camera->farDistance >= RG_CAMERA_FAR_THRESHOLD) {
                camera->farDistance = RG_CAMERA_NEAR_DISTANCE;
            } else {
                camera->farDistance = RG_CAMERA_FAR_DISTANCE;
            }
        }
    }

    eye = &camera->eye;
    x1_XrgCopyVector(eyeCopy, *eye);
    up = &camera->up;
    x1_XrgCopyVector(upCopy, *up);
    target = &camera->target;
    x1_XrgCopyVector(targetCopy, *target);
    yaw = atan2f(targetCopy[0], targetCopy[2]);
    smoothVel = camera->turnRate;

    targetDist = camera->farDistance;
    x1___RgGeomPointGetPos(me, pos, x1_cameraSourcePath, 494);
    if (enemy != 0) {
        x1___RgGeomPointGetPos(enemy, enemyPos, x1_cameraSourcePath, 496);
    } else {
        x1_XrgClearVector(enemyPos);
    }
    x1_XrgSubVector(delta, enemyPos, pos);
    dist = x1_XrgLengthVector(delta);
    robotRot = x1_RgGeomRobotGetRotate(&me->geom);
    enemyYaw = atan2f(delta[0], delta[2]);

    /* Arm the timers whose predicate holds, then build the condition and decision flags. */
    timers = camera->timers;
    for (i = 0; i < RG_CAMERA_TIMER_COUNT; i++) {
        _PreJobVer3Timer(&timers[i], camera);
        timerActive[i] = _IsVer3TimerActive(&timers[i]);
    }

    mask = camera->conditionInvertMask;
    for (i = 0; i <= 3; i++) {
        int bit = 1 << i;
        int active = timerActive[camera->conditionTimer[i]];

        localFlag[i] = active;
        if (mask & bit) {
            localFlag[i] = (active == 0);
        }
    }

    for (i = 0; i < 2; i++) {
        switch (camera->decisionIsAnd[i]) {
        case 1: outFlag[i] = localFlag[i * 2] && localFlag[i * 2 + 1]; break;
        case 0: outFlag[i] = localFlag[i * 2] || localFlag[i * 2 + 1]; break;
        default: x1_RgError(x1_cameraUnknownBoolOperatorFormat, x1_cameraSourcePath, 525, camera->decisionIsAnd[i], i); break;
        }
    }

    /* Desired yaw: the enemy direction, the current yaw, the move direction or the robot rotation. */
    x1_XrgCopyVector(mePos, pos);
    if (outFlag[0] != 0) {
        if (outFlag[1] != 0) {
            x1_XrgSubVector(dirVec, enemyPos, mePos);
            desiredYaw = atan2f(dirVec[0], dirVec[2]);
        } else {
            desiredYaw = yaw;
        }
    } else if (camera->useMoveDir != 0) {
        x1_RgGeomPointGetVel(me, dirVec);
        desiredYaw = atan2f(dirVec[0], dirVec[2]);
    } else {
        desiredYaw = x1_RgGeomRobotGetRotate(&me->geom);
    }

    x1_XrgCopyVector(yAxis, x1_XrgVectorY());

    ratio = zgs_console_div(camera->enemyRange - dist, camera->enemyRange);
    diff = enemyYaw - robotRot;
    while (diff > XRG_PI) {
        diff -= XRG_TWO_PI;
    }
    while (diff < -XRG_PI) {
        diff += XRG_TWO_PI;
    }
    if (diff < 0.0f) {
        diff = -diff;
    }
    limit = camera->lockAngle;
    limit = zgs_console_div(limit, XRG_PI - limit);
    excess = diff - limit;
    if (ratio > 0.0f) {
        if (excess > 0.0f) {
            targetDist = camera->farDistance + camera->pullBack * ratio;
        }
    }

    turnRate = 0.0f;
    if (timerActive[4] != 0) {
        x1_RgGeomPointGetVel(me, vel);
        x1_XrgOuterVector(outer, *target, *up);
        if (0.0f < x1_XrgInnerVector(outer, vel)) {
            turnRate = RG_CAMERA_TURN_STEP;
        } else {
            turnRate = -RG_CAMERA_TURN_STEP;
        }
    }

    /* Snap to the desired yaw and distance after snapToTarget was set; otherwise ease toward them. */
    if (prevInt50 != 0) {
        camera->distance = targetDist;
        yaw = desiredYaw;
        smoothVel = smoothVel * 0.9f + turnRate * 0.1f;
        eyeCopy[0] = mePos[0] - sinf(yaw) * camera->distance;
        eyeCopy[1] = mePos[1] + camera->upperOffset;
        eyeCopy[2] = mePos[2] - cosf(yaw) * camera->distance;
        x1_XrgCopyVector(upCopy, yAxis);
    } else {
        yawDelta = desiredYaw - yaw;
        while (yawDelta > XRG_PI) {
            yawDelta -= XRG_TWO_PI;
        }
        while (yawDelta < -XRG_PI) {
            yawDelta += XRG_TWO_PI;
        }
        yaw += yawDelta * camera->rollCoef;
        smoothedDist = targetDist * camera->distanceSmoothing + camera->distance * (1.0f - camera->distanceSmoothing);
        camera->distance = smoothedDist;
        smoothVel = smoothVel * 0.9f + turnRate * 0.1f;
        eyeCopy[0] = mePos[0] - sinf(yaw) * camera->distance;
        eyeCopy[1] = mePos[1] + camera->upperOffset;
        eyeCopy[2] = mePos[2] - cosf(yaw) * camera->distance;
        x1_XrgCopyVector(upCopy, yAxis);
    }

    delta[0] = sinf(yaw) * camera->farDistance;
    delta[1] = -camera->lookDown;
    delta[2] = cosf(yaw) * camera->farDistance;
    x1_XrgCopyVectorXYZ(*target, delta);
    x1_XrgCopyVectorXYZ(*eye, eyeCopy);
    x1_XrgCopyVectorXYZ(*up, upCopy);
    camera->turnRate = smoothVel;

    _SetView(camera);
    for (i = 0; i < RG_CAMERA_TIMER_COUNT; i++) {
        _PastVer3Timer(&camera->timers[i], elapsed);
    }
    x1_RgCameraResetAction(camera);
}

static void _InitVersion3(RgCamera *camera, RgDrawStudio *studio) {
    if (camera == 0) {
        x1_assert_prog(x1_cameraAssertCamNotNil, x1_cameraSourcePath, 652);
    }
    _InitAbstructCamera(camera, studio);
    camera->setCamera = _SettingVersion3;
    camera->loadText = _LoadVersion3;
    _SetVersion3Extent(camera);
}

/* Creates a camera of RG_CAMERA_VERSION3; other versions report an error and return 0. */
RgCamera *x1_CreateRgCamera(int cameraVersion, RgDrawStudio *studio) {
    RgCamera *camera;

    camera = 0;
    if (cameraVersion == 0) {
        x1_RgError(x1_cameraVersionErrorFormat, x1_cameraSourcePath, 676, cameraVersion);
    } else if (cameraVersion == 1) {
        x1_RgError(x1_cameraVersionErrorFormat, x1_cameraSourcePath, 679, cameraVersion);
    } else if (cameraVersion == RG_CAMERA_VERSION3) {
        RgCamera *allocatedCamera;

        allocatedCamera = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgCamera), x1_cameraSourcePath, 683);
        if (allocatedCamera == 0) {
            x1_assert_prog(x1_cameraAssertCamNotNil, x1_cameraSourcePath, 684);
        }
        _InitVersion3(allocatedCamera, studio);
        camera = allocatedCamera;
    } else {
        x1_assert_prog(x1_cameraAssertZero, x1_cameraSourcePath, 689);
    }
    return camera;
}

void x1_DisposeRgCamera(RgCamera *pRgCam) {
    if (pRgCam == 0) {
        x1_assert_prog(x1_cameraAssertRgCamNotNil, x1_cameraSourcePath, 697);
    }
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pRgCam, x1_cameraSourcePath, 698);
}

/* Stores the robot and enemy points from essence and runs the version's setup hook. */
void x1_RgCameraSetting(RgCamera *camera, RgGeomPoint **essence) {
    void (*setCamera)(RgCamera *, RgGeomPoint **);

    if (camera == 0) {
        x1_assert_prog(x1_cameraAssertCamNotNil, x1_cameraSourcePath, 709);
    }
    if (essence == 0) {
        x1_assert_prog(x1_cameraAssertEssenceNotNil, x1_cameraSourcePath, 710);
    }
    setCamera = camera->setCamera;
    camera->me = essence[0];
    camera->enemy = essence[1];
    if (setCamera != 0) {
        setCamera(camera, essence);
    }
    x1_RgDrawViewInit(x1_RgDrawStudioGetView(camera->studio));
}

void x1_RgCameraLoadText(RgCamera *pCam, struct RgReadText *pReader) {
    void (*loadText)(RgCamera *, struct RgReadText *);

    if (pCam == 0) {
        x1_assert_prog(x1_cameraAssertCamNotNil, x1_cameraSourcePath, 726);
    }
    if (pReader == 0) {
        x1_assert_prog(x1_cameraAssertReaderNotNil, x1_cameraSourcePath, 727);
    }
    loadText = pCam->loadText;
    if (loadText != 0) {
        loadText(pCam, pReader);
    }
}

void x1_RgCameraSetFarMode(RgCamera *pCam, int enable) {
    if (pCam == 0) {
        x1_assert_prog(x1_cameraAssertCamNotNil, x1_cameraSourcePath, 737);
    }
    if (enable != 0) {
        pCam->farDistance = RG_CAMERA_FAR_DISTANCE;
    } else {
        pCam->farDistance = RG_CAMERA_NEAR_DISTANCE;
    }
}

/* Sets the pad slot for the far-distance toggle; a level of 2 or more turns it off. */
void x1_RgCameraSelectableFar(RgCamera *pCam, int level) {
    if (pCam == 0) {
        x1_assert_prog(x1_cameraAssertCamNotNil, x1_cameraSourcePath, 750);
    }
    if (level >= 2) {
        level = -1;
    }
    pCam->selectableFar = level;
}

/* Builds the local matrix from the camera eye, target and up vectors. */
void x1_RgCameraLocal(RgCamera *pCam, RgMatrix matrix) {
    if (pCam == 0) {
        x1_assert_prog(x1_cameraAssertCamNotNil, x1_cameraSourcePath, 762);
    }
    x1_RgCalcLocalForChar(matrix, pCam->eye, pCam->target, pCam->up);
}

void x1_RgCameraGetTarget(RgCamera *pCam, RgVector position) {
    if (pCam == 0) {
        x1_assert_prog(x1_cameraAssertCamNotNil, x1_cameraSourcePath, 771);
    }
    x1___RgGeomPointGetPos(pCam->me, position, x1_cameraSourcePath, 772);
}

RgDrawStudio *x1_RgCameraGetStudio(RgCamera *pCam) {
    if (pCam == 0) {
        x1_assert_prog(x1_cameraAssertCamNotNil, x1_cameraSourcePath, 779);
    }
    return pCam->studio;
}

void x1_RgCameraResetAction(RgCamera *pRgCam) {
    if (pRgCam == 0) {
        x1_assert_prog(x1_cameraAssertRgCamNotNil, x1_cameraSourcePath, 789);
    }
    pRgCam->actionFlags = 0;
}

void x1_RgCameraSetActionLockedOn(RgCamera *pRgCam, int enable) {
    if (pRgCam == 0) {
        x1_assert_prog(x1_cameraAssertRgCamNotNil, x1_cameraSourcePath, 797);
    }
    _SetBit(&pRgCam->actionFlags, RG_CAMERA_ACTION_LOCKED_ON, enable);
}

void x1_RgCameraSetActionAdvance(RgCamera *pRgCam, int enable) {
    if (pRgCam == 0) {
        x1_assert_prog(x1_cameraAssertRgCamNotNil, x1_cameraSourcePath, 805);
    }
    _SetBit(&pRgCam->actionFlags, RG_CAMERA_ACTION_ADVANCE, enable);
}

void x1_RgCameraSetActionRoll(RgCamera *pRgCam, int enable) {
    if (pRgCam == 0) {
        x1_assert_prog(x1_cameraAssertRgCamNotNil, x1_cameraSourcePath, 813);
    }
    _SetBit(&pRgCam->actionFlags, RG_CAMERA_ACTION_ROLL, enable);
}

void x1_RgCameraSetActionDash(RgCamera *pRgCam, int enable) {
    if (pRgCam == 0) {
        x1_assert_prog(x1_cameraAssertRgCamNotNil, x1_cameraSourcePath, 821);
    }
    _SetBit(&pRgCam->actionFlags, RG_CAMERA_ACTION_DASH, enable);
}

void x1_RgCameraSetActionAttack(RgCamera *pRgCam, int enable) {
    if (pRgCam == 0) {
        x1_assert_prog(x1_cameraAssertRgCamNotNil, x1_cameraSourcePath, 829);
    }
    _SetBit(&pRgCam->actionFlags, RG_CAMERA_ACTION_ATTACK, enable);
}

void x1_RgCameraSetActionSeeTarget(RgCamera *pRgCam, int enable) {
    if (pRgCam == 0) {
        x1_assert_prog(x1_cameraAssertRgCamNotNil, x1_cameraSourcePath, 837);
    }
    _SetBit(&pRgCam->actionFlags, RG_CAMERA_ACTION_SEE_TARGET, enable);
}

void x1_RgCameraControl(RgCamera *pCam, float elapsed) {
    if (pCam == 0) {
        x1_assert_prog(x1_cameraAssertCamNotNil, x1_cameraSourcePath, 846);
    }
    _PassTimeVersion3(pCam, elapsed);
}

/* Writes the camera pointer and its me and enemy points to the debug log. */
void x1_RgCameraDump(RgCamera *pRgCam) {
    if (pRgCam == 0) {
        x1_assert_prog(x1_cameraAssertRgCamNotNil, x1_cameraSourcePath, 854);
    }
    x1_XrgLog(x1_cameraDumpHeaderFormat, x1_cameraSourcePath, 858, pRgCam);
    x1_XrgLog(x1_cameraDumpMeEnemyFormat, x1_cameraSourcePath, 859, pRgCam->me, pRgCam->enemy);
}

const char x1_cameraDumpAllFalseText[16] = "all-false";

const char x1_cameraDumpAllTrueText[16] = "all-true";

const char x1_cameraDumpSeeTargetText[16] = "see-target";

const char x1_cameraDumpLockText[8] = "lock";

const char x1_cameraDumpInScreenText[8] = "in-scrn";

const char x1_cameraDumpDashText[8] = "dash";

const char x1_cameraDumpLockAttackText[16] = "lock-attack";

const char x1_cameraDumpAttackText[8] = "attack";

const char x1_cameraDumpAdvanceText[8] = "advance";

const char x1_cameraDumpRollText[8] = "roll";

static int (*s_apConditionTbl_0[RG_CAMERA_TIMER_COUNT])(RgCamera *) = {
    _IsActionRoll,          _IsActionAdvance,   _IsActionAttack,
    _IsActionLockAndAttack, _IsActionDash,      _IsActionTargetInScrn,
    _IsActionLockOn,        _IsActionSeeTarget, _IsActionTrue,
    _IsActionFalse};

const char x1_cameraTextKeyBehindOffset[16] = "behind-offset";

const char x1_cameraTextKeyLookDown[16] = "look-down";

const char x1_cameraTextKeyUpperOffset[16] = "upper-offset";

const char x1_cameraTextKeyRollCoef[16] = "roll-coef";

const char x1_cameraTextKeyUseMoveDir[16] = "use-move-dir";

const char x1_cameraTextKeyRollTime[16] = "roll-time";

const char x1_cameraTextKeyCondition1[8] = "cond-1";

const char x1_cameraTextKeyCondition2[8] = "cond-2";

const char x1_cameraTextKeyCondition3[8] = "cond-3";

const char x1_cameraTextKeyCondition4[8] = "cond-4";

const char x1_cameraTextKeyOperator1[8] = "ope-1";

const char x1_cameraTextKeyOperator2[8] = "ope-2";

const char x1_cameraTextKeySubslideStart[16] = "subslide-start";

const char x1_cameraTextKeySubslideDegree[16] = "subslide-degree";

const char x1_cameraTextKeySubslideLength[16] = "subslide-len";

const char x1_cameraTextKeySubslideCoef[16] = "subslide-coef";

const char x1_cameraOperatorAndText[8] = "and";

const char x1_cameraOperatorOrText[8] = "or";

const char x1_cameraUnknownOperatorFormat[32] = "unknown operator name '%s'";

const char x1_cameraUnknownBoolOperatorFormat[40] = "unknown bool operator %d (index %d)";
