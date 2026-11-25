/*
 * OV12 original TU 54: 0x00a2d290..0x00a2d900 (14 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_geom.h"
#include "ov12/rg_geom_ball.h"
#include "ov12/rg_geom_point.h"
#include "ov12/rg_geom_robot.h"
#include "ov12/rg_heap.h"
#include "ov12/xrg_rand_int.h"

/* Collision radius of a robot's ball. */
#define RG_GEOM_ROBOT_RADIUS 1.5f

/* A robot starts with gravity, move resistance, rotation damping and
 * push-out. */
#define RG_GEOM_ROBOT_STATUS                                                                                           \
    (RG_GEOM_STATUS_GRAVITY | RG_GEOM_STATUS_MOVE_RESIST | RG_GEOM_STATUS_ROT_DAMPING | RG_GEOM_STATUS_PUSH_OUT)

const char x1_geomRobotAssertGeomNotNil[] = "pGeom != NIL";
const char x1_geomRobotSourcePath[] = "../rg_geom_robot.euc.c";
const char x1_geomRobotAssertRobotNotNil[] = "pRobot != NIL";

/* The geometry pass-time slot passes the geometry record, which begins the robot geometry. */
static void x1_RgGeomRobotPassTimeMethod(void *geom, float deltaTime) {
    x1_RgGeomRobotPassTime(geom, deltaTime);
}

/* Sets up a robot geometry: its ball, type, status and rotation fields. */
static void _InitRgGeomRobot(RgGeom *geom) {
    RgGeomRobot *robot = (RgGeomRobot *)geom;

    if (geom == 0) {
        x1_assert_prog(x1_geomRobotAssertGeomNotNil, x1_geomRobotSourcePath, 30);
    }
    x1_InitRgGeomBall(&robot->ball, RG_GEOM_ROBOT_RADIUS, 1.0f);
    x1_RgGeomSetType(geom, RG_GEOM_TYPE_ROBOT);
    x1_RgGeomSetStatus(geom, RG_GEOM_ROBOT_STATUS);
    robot->rotate = 0.0f;
    robot->rotVel = 0.0f;
    robot->maxRotVel = RG_GEOM_NO_LIMIT;
    robot->rotForce = 0.0f;
    robot->rotResist = 0.0f;
    x1_RgGeomSetPassTimeMeshod(geom, x1_RgGeomRobotPassTimeMethod);
}

/* Allocates a robot geometry and initializes it. */
RgGeom *x1_CreateRgGeomRobot(void) {
    RgGeom *geom;

    geom = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGeomRobot), x1_geomRobotSourcePath, 51);
    if (geom == 0) {
        x1_assert_prog(x1_geomRobotAssertGeomNotNil, x1_geomRobotSourcePath, 52);
    }
    _InitRgGeomRobot(geom);
    return geom;
}

/* Initializes an existing robot geometry. */
void x1_InitRgGeomRobot(RgGeom *geom) {
    if (geom == 0) {
        x1_assert_prog(x1_geomRobotAssertRobotNotNil, x1_geomRobotSourcePath, 59);
    }
    _InitRgGeomRobot(geom);
}

void x1_RgGeomRobotSetRotate(RgGeom *geom, float rotate) {
    RgGeomRobot *robot = (RgGeomRobot *)geom;
    if (geom == 0) {
        x1_assert_prog(x1_geomRobotAssertGeomNotNil, x1_geomRobotSourcePath, 68);
    }
    robot->rotate = rotate;
}

/* Sets the rotation from the X and Z components of direction. */
void x1_RgGeomRobotSetDir(RgGeom *geom, RgVector direction) {
    x1_RgGeomRobotSetRotate(geom, ZGS_DOUBLE_TO_FLOAT(atan2(direction[0], direction[2])));
}

void x1_RgGeomRobotSetRotVel(RgGeom *geom, float rotVel) {
    RgGeomRobot *robot = (RgGeomRobot *)geom;
    if (geom == 0) {
        x1_assert_prog(x1_geomRobotAssertGeomNotNil, x1_geomRobotSourcePath, 80);
    }
    robot->rotVel = rotVel;
}

void x1_RgGeomRobotAddRotForce(RgGeom *geom, float force) {
    RgGeomRobot *robot = (RgGeomRobot *)geom;
    if (geom == 0) {
        x1_assert_prog(x1_geomRobotAssertGeomNotNil, x1_geomRobotSourcePath, 86);
    }
    robot->rotForce += force;
}

void x1_RgGeomRobotSetRotResist(RgGeom *geom, float resist) {
    RgGeomRobot *robot = (RgGeomRobot *)geom;
    if (geom == 0) {
        x1_assert_prog(x1_geomRobotAssertGeomNotNil, x1_geomRobotSourcePath, 94);
    }
    robot->rotResist = resist;
}

void x1_RgGeomRobotSetMaxRotVel(RgGeom *geom, float maxRotVel) {
    RgGeomRobot *robot = (RgGeomRobot *)geom;
    if (geom == 0) {
        x1_assert_prog(x1_geomRobotAssertGeomNotNil, x1_geomRobotSourcePath, 101);
    }
    robot->maxRotVel = maxRotVel;
}

float x1_RgGeomRobotGetRotate(const RgGeom *geom) {
    const RgGeomRobot *robot = (const RgGeomRobot *)geom;
    if (geom == 0) {
        x1_assert_prog(x1_geomRobotAssertGeomNotNil, x1_geomRobotSourcePath, 111);
    }
    return robot->rotate;
}

float x1_RgGeomRobotGetRotVel(const RgGeom *geom) {
    const RgGeomRobot *robot = (const RgGeomRobot *)geom;
    if (geom == 0) {
        x1_assert_prog(x1_geomRobotAssertGeomNotNil, x1_geomRobotSourcePath, 117);
    }
    return robot->rotVel;
}

float x1_RgGeomRobotGetRotForce(const RgGeom *geom) {
    const RgGeomRobot *robot = (const RgGeomRobot *)geom;
    if (geom == 0) {
        x1_assert_prog(x1_geomRobotAssertGeomNotNil, x1_geomRobotSourcePath, 123);
    }
    return robot->rotForce;
}

/* Builds the local matrix from the rotation, with the position in its translation row. */
void x1_RgGeomRobotCalcLocal(RgGeom *geom, RgMatrix matrix) {
    RgGeomRobot *robot = (RgGeomRobot *)geom;
    RgVector position;
    RgVector direction;
    float rotate;

    if (geom == 0) {
        x1_assert_prog(x1_geomRobotAssertGeomNotNil, x1_geomRobotSourcePath, 135);
    }
    x1___RgGeomPointGetPos(&robot->ball.point, position, x1_geomRobotSourcePath, 137);
    rotate = robot->rotate;
    x1_XrgClearVector(direction);
    direction[0] = -sinf(rotate);
    direction[2] = -cosf(rotate);
    x1_XrgCalcMatrixYtoZ(matrix, direction, x1_XrgVectorY());
    x1_XrgCopyVectorXYZ(&matrix[12], position);
}

#define RG_GEOM_ROBOT_PI 3.1415927f
#define RG_GEOM_ROBOT_TWO_PI 6.2831855f

/*
 * Advances the robot by deltaTime: applies the rotation force divided by the
 * point weight, clamps the angular velocity, wraps the angle into [-PI, PI],
 * and damps the velocity when the damping status is set.
 */
void x1_RgGeomRobotPassTime(RgGeom *geom, float deltaTime) {
    RgGeomRobot *robot = (RgGeomRobot *)geom;
    float resistance;
    float angle;
    float angularIncrement;

    if (geom == 0) {
        x1_assert_prog(x1_geomRobotAssertGeomNotNil, x1_geomRobotSourcePath, 157);
    }
    x1_RgGeomBallPassTime(&robot->ball, deltaTime);

    angularIncrement = zgs_console_div(robot->rotForce * deltaTime, x1_RgGeomPointGetWeight(&robot->ball.point));
    robot->rotVel += angularIncrement;
    if (robot->rotVel < -robot->maxRotVel) {
        robot->rotVel = -robot->maxRotVel;
    } else if (robot->maxRotVel < robot->rotVel) {
        robot->rotVel = robot->maxRotVel;
    }

    angularIncrement = robot->rotVel * deltaTime;
    angle = robot->rotate + angularIncrement;
    while (angle > RG_GEOM_ROBOT_PI) {
        angle -= RG_GEOM_ROBOT_TWO_PI;
    }
    while (angle < -RG_GEOM_ROBOT_PI) {
        angle += RG_GEOM_ROBOT_TWO_PI;
    }
    robot->rotate = angle;

    if ((x1_RgGeomGetStatus(geom) & RG_GEOM_STATUS_ROT_DAMPING) != 0) {
        resistance = robot->rotResist;
        robot->rotVel -= robot->rotVel * (resistance * deltaTime);
    }
    robot->rotForce = 0.0f;
}
