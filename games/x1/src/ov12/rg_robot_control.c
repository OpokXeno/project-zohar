/*
 * OV12 original TU 5: 0x00a09480..0x00a09ba0 (9 functions)
 */
#include "common.h"
#include "rg_robot_control.h"
#include "init_xrg_input.h"
#include "ov12/rg_camera.h"
#include "ov12/rg_equip_type.h"
#include "ov12/rg_geom_robot.h"
#include "ov12/rg_get_frame_time.h"
#include "ov12/rg_heap.h"
#include "ov12/assert_prog.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/rg_robot.h"

/* Action bits of XrgInput.flags without a name in init_xrg_input.h: both
 * sticks pushed apart (brake) and pushed together (target). */
#define RG_CONTROL_INPUT_BREAK 0x20
#define RG_CONTROL_INPUT_TARGETTING 0x40

static void _InitControlInput(RgControlInput *pInput, RgStatus *pRobot, struct RgCamera *pCamera, int padId);
static void _jobControlInput(RgRobotControl *pControl);

const char x1_robotControlAssertControlNotNil[] = "pControl != NIL";
const char x1_robotControlSourcePath[] = "../rg_robot_control.euc.c";
const char x1_robotControlAssertCameraNotNil[] = "pCam != NIL";

/*
 * Per-frame job of an input control: reads the pad, then turns the sticks into
 * acceleration, rotation, dashes, shots, breaks, targeting and weapon drops.
 */
static void _jobControlInput(RgRobotControl *pControl) {
    RgControlInput *controlInput;
    XrgInput *input;
    RgStatus *robot;
    struct RgCamera *camera;
    unsigned int flags;
    RgVector firstStick;
    RgVector secondStick;
    RgVector movement;
    RgMatrix cameraMatrix;
    RgVector dashDirection;
    RgGeomPoint *geometry;
    float firstSine;
    float secondSine;
    float secondCosine;
    float firstMagnitude;
    float secondMagnitude;
    float cosineDifference;
    float heading;
    float rotation;
    float absoluteDifference;
    float absoluteRotation;
    int hasMovement;

    controlInput = (RgControlInput *)pControl;
    input = controlInput->buffer;
    robot = pControl->robot;
    camera = controlInput->camera;
    flags = input->flags;
    hasMovement = 0;
    rotation = 0.0f;

    /* Refreshes the pad state for this frame before the sticks are read. */
    x1_XrgInputDeviceCheck(input, x1_RgGetFrameTime());

    x1_XrgClearVector(firstStick);
    firstSine = sinf(input->angle[0]);
    firstStick[2] = cosf(input->angle[0]);
    firstStick[0] = firstSine;

    x1_XrgClearVector(secondStick);
    secondSine = sinf(input->angle[1]);
    secondCosine = cosf(input->angle[1]);
    secondStick[0] = secondSine;
    secondStick[2] = secondCosine;

    firstMagnitude = input->magnitude[0];
    secondMagnitude = input->magnitude[1];
    x1_XrgClearVector(movement);
    movement[0] = (firstStick[0] * firstMagnitude) + (secondStick[0] * secondMagnitude);
    movement[2] = (firstStick[2] * firstMagnitude) + (secondStick[2] * secondMagnitude);

    /* Combines both sticks into one movement vector and rotates it by the camera matrix. */
    if (x1_XrgNormalizeVector(movement, movement) > 0.5f) {
        hasMovement = 1;
        x1_RgCameraLocal(camera, cameraMatrix);
        x1_XrgApplyVector(movement, cameraMatrix, movement);
        movement[1] = rotation;
    }

    if (hasMovement != 0) {
        x1_RgRobotAccelarate(robot, movement);
    }

    if ((flags & XRG_INPUT_FLAG_STICK_CLICK) != 0) {
        if (hasMovement != 0) {
            x1_RgRobotDash(robot, movement);
        } else {
            geometry = x1_RgRobotGetGeom(robot);
            heading = x1_RgGeomRobotGetRotate(&geometry->geom);
            x1_XrgSetVectorXYZ(dashDirection, sinf(heading), 0.0f, cosf(heading));
            x1_RgRobotDash(robot, dashDirection);
        }
    }
    if ((flags & XRG_INPUT_FLAG_BOTH_STICK_CLICKS) != 0) {
        x1_RgRobotDashContinue(robot);
    }

    /* With both sticks active, a large difference between their directions sets the rotation. */
    if ((firstMagnitude > 0.0f) && (secondMagnitude > 0.0f)) {
        cosineDifference = firstStick[2] - secondStick[2];
        absoluteDifference = cosineDifference;
        if (cosineDifference < 0.0f) {
            absoluteDifference = -cosineDifference;
        }
        if (absoluteDifference > 0.7853982f) {
            rotation = cosineDifference;
        }
    }
    absoluteRotation = rotation;
    if (rotation < 0.0f) {
        absoluteRotation = -rotation;
    }
    if (absoluteRotation > 0.0f) {
        x1_RgRobotAccelarateRotate(robot, rotation);
    }

    /* Shoulder flags fire shots; the action bits and pair flags break, target and drop weapons. */
    if ((flags & XRG_INPUT_FLAG_LEFT_SHOULDER) != 0) {
        x1_RgRobotShot(robot, RG_EQUIP_TYPE_LEFT);
    }
    if ((flags & XRG_INPUT_FLAG_RIGHT_SHOULDER) != 0) {
        x1_RgRobotShot(robot, RG_EQUIP_TYPE_RIGHT);
    }
    if ((flags & XRG_INPUT_FLAG_BOTH_SHOULDERS) != 0) {
        x1_RgRobotShot(robot, RG_EQUIP_TYPE_BACK);
    }
    if ((flags & RG_CONTROL_INPUT_BREAK) != 0) {
        x1_RgRobotBreak(robot);
    }
    if ((flags & RG_CONTROL_INPUT_TARGETTING) != 0) {
        x1_RgRobotTargetting(robot);
    }
    if ((flags & XRG_INPUT_FLAG_LEFT_PAIR) != 0) {
        x1_RgRobotDropWeapon(robot, RG_EQUIP_TYPE_LEFT);
    }
    if ((flags & XRG_INPUT_FLAG_RIGHT_PAIR) != 0) {
        x1_RgRobotDropWeapon(robot, RG_EQUIP_TYPE_RIGHT);
    }
    if ((flags & XRG_INPUT_FLAG_BOTH_PAIRS) != 0) {
        x1_RgRobotDropWeapon(robot, RG_EQUIP_TYPE_BACK);
    }
}

void x1_RgRobotControlSetRobot(RgRobotControl *pControl, RgStatus *pRobot) {
    if (pControl == 0) {
        x1_assert_prog(x1_robotControlAssertControlNotNil, x1_robotControlSourcePath, 175);
    }
    pControl->robot = pRobot;
}

/* Frees the XrgInput buffer owned by an input control. */
static void _DestructControlInput(RgRobotControl *pControl) {
    RgControlInput *pInput;

    if (pControl == 0) {
        x1_assert_prog(x1_robotControlAssertControlNotNil, x1_robotControlSourcePath, 185);
    }
    pInput = (RgControlInput *)pControl;
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pInput->buffer, x1_robotControlSourcePath, 186);
}

/* Sets the robot and clears the job and destruct methods. */
void x1_InitRgRobotControlCommon(RgRobotControl *pControl, RgStatus *pRobot) {
    if (pControl == 0) {
        x1_assert_prog(x1_robotControlAssertControlNotNil, x1_robotControlSourcePath, 195);
    }
    pControl->robot = pRobot;
    pControl->jobMethod = 0;
    pControl->destructMethod = 0;
}

/* Initializes an input control: its methods, the XrgInput buffer for padId, and the camera. */
static void _InitControlInput(RgControlInput *pInput, RgStatus *pRobot, struct RgCamera *pCamera, int padId) {
    void *pBuffer;

    if (pInput == 0) {
        x1_assert_prog(x1_robotControlAssertControlNotNil, x1_robotControlSourcePath, 204);
    }
    if (pCamera == 0) {
        x1_assert_prog(x1_robotControlAssertCameraNotNil, x1_robotControlSourcePath, 205);
    }
    x1_InitRgRobotControlCommon(&pInput->control, pRobot);
    pInput->control.destructMethod = _DestructControlInput;
    pInput->control.jobMethod = _jobControlInput;
    pBuffer = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(XrgInput), x1_robotControlSourcePath, 213);
    pInput->buffer = pBuffer;
    x1_InitXrgInput(pBuffer, padId);
    pInput->camera = pCamera;
}

/* Allocates a control that reads no input. */
RgRobotControl *x1_CreateRgRobotControlNul(RgStatus *pRobot) {
    RgRobotControl *pControl;

    pControl = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgRobotControl), x1_robotControlSourcePath, 224);
    if (pControl == 0) {
        x1_assert_prog(x1_robotControlAssertControlNotNil, x1_robotControlSourcePath, 225);
    }
    x1_InitRgRobotControlCommon(pControl, pRobot);
    return pControl;
}

/* Allocates an input-driven control for padId that uses pCamera. */
RgRobotControl *x1_CreateRgRobotControlInput(RgStatus *pRobot, struct RgCamera *pCamera, int padId) {
    RgControlInput *pInput;

    pInput = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgControlInput), x1_robotControlSourcePath, 233);
    if (pInput == 0) {
        x1_assert_prog(x1_robotControlAssertControlNotNil, x1_robotControlSourcePath, 234);
    }
    _InitControlInput(pInput, pRobot, pCamera, padId);
    return &pInput->control;
}

/* Runs the destruct method, if set, and frees the control. */
void x1_DisposeRgRobotControl(RgRobotControl *pControl) {
    if (pControl == 0) {
        x1_assert_prog(x1_robotControlAssertControlNotNil, x1_robotControlSourcePath, 242);
    }
    if (pControl->destructMethod != 0) {
        pControl->destructMethod(pControl);
    }
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pControl, x1_robotControlSourcePath, 245);
}

/* Runs the job method, if set. */
void x1_RgRobotControlJob(RgRobotControl *pControl) {
    if (pControl == 0) {
        x1_assert_prog(x1_robotControlAssertControlNotNil, x1_robotControlSourcePath, 253);
    }
    if (pControl->jobMethod != 0) {
        pControl->jobMethod(pControl);
    }
}
