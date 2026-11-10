/*
 * OV12 original TU 48: 0x00a2ab70..0x00a2af20 (8 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/rg_bgobj.h"
#include "ov12/rg_geom.h"
#include "ov12/rg_geom_point.h"
#include "ov12/rg_handler.h"
#include "ov12/rg_robot.h"
#include "ov12/rg_robot_spec.h"
#include "ov12/rg_shot.h"
#include "ov12/rg_weapon.h"
#include "ov12/xrg_rand_int.h"

/* Force scale of a body hit (damaging) and of a plain push (no damage) between robots. */
#define RG_HANDLER_BODY_HIT_FORCE 600000.0f

#define RG_HANDLER_PUSH_FORCE 3000000.0f

/* Seconds a background object stays hidden after the camera passes through it. */
#define RG_HANDLER_CAMERA_HIDE_TIME 0.5f

/* Applies the body contact of two robots in both directions: flag 0x400 hits with the body damage, flag 0x100 only
 * pushes. */
void x1_RgHandlerRobotVsRobot(RgGeom *robotGeom, RgBgCollision *collision) {
    RgStatus *robotAStatus;
    RgStatus *robotBStatus;
    unsigned int flagsA;
    unsigned int flagsB;
    RgRobotSpec *specA;
    RgRobotSpec *specB;
    float robotAPower;
    float robotBPower;
    RgVector negatedDirection;

    robotAStatus = x1_RgGeomGetParent(robotGeom);
    robotBStatus = x1_RgGeomGetParent(collision->geom);
    flagsA = x1_RgRobotGetStatusFlags(robotAStatus);
    flagsB = x1_RgRobotGetStatusFlags(robotBStatus);
    specA = x1_RgRobotGetSpec(robotAStatus);
    specB = x1_RgRobotGetSpec(robotBStatus);
    robotAPower = specA->bodyAttackDamage;
    robotBPower = specB->bodyAttackDamage;
    if (flagsB & 0x400) {
        x1_RgRobotHitByBody(robotAStatus, collision->hitDirection, collision->direction, robotBPower,
                         RG_HANDLER_BODY_HIT_FORCE);
    } else if (flagsB & 0x100) {
        x1_RgRobotHitByBody(robotAStatus, collision->hitDirection, collision->direction, 0.0f, RG_HANDLER_PUSH_FORCE);
    }
    x1_XrgNegateVector(negatedDirection, collision->direction);
    if (flagsA & 0x400) {
        x1_RgRobotHitByBody(robotBStatus, collision->hitDirection, negatedDirection, robotAPower,
                         RG_HANDLER_BODY_HIT_FORCE);
    }
    if (flagsA & 0x100) {
        x1_RgRobotHitByBody(robotBStatus, collision->hitDirection, negatedDirection, 0.0f, RG_HANDLER_PUSH_FORCE);
    }
}

/*
 * The shot handlers pass the collision's hit direction (its first member, so
 * the record's own address) as the position; the weapon handlers pass that
 * same address where the callee declares an int damage.
 */
void x1_RgHandlerShotVsRobot(RgGeom *shotGeom, RgBgCollision *collision) {
    void *shot;

    shot = x1_RgGeomGetParent(shotGeom);
    x1_RgShotHitRobot(shot, x1_RgGeomGetParent(collision->geom), collision->hitDirection);
}

void x1_RgHandlerWeaponVsRobot(RgGeom *weaponGeom, RgBgCollision *collision) {
    void *weapon;

    weapon = x1_RgGeomGetParent(weaponGeom);
    x1_RgWeaponHitRobot(weapon, x1_RgGeomGetParent(collision->geom), collision->hitDirection);
}

void x1_RgHandlerShotVsBG(RgGeom *shotGeom, RgBgCollision *collision) {
    void *shot;

    shot = x1_RgGeomGetParent(shotGeom);
    x1_RgShotHitBg(shot, x1_RgGeomGetParent(collision->geom), collision->hitDirection);
}

void x1_RgHandlerWeaponVsBG(RgGeom *weaponGeom, RgBgCollision *collision) {
    void *weapon;

    weapon = x1_RgGeomGetParent(weaponGeom);
    x1_RgWeaponHitBG(weapon, x1_RgGeomGetParent(collision->geom), collision->hitDirection);
}

/* Hides the background object the camera passes through, for a short time. */
void x1_RgHandlerCameraVsBG(RgGeom *cameraGeom, RgBgCollision *collision) {
    void *bgObject;

    bgObject = x1_RgGeomGetParent(collision->geom);
    if (bgObject != 0) {
        x1_RgBgObjSetHide(bgObject, RG_HANDLER_CAMERA_HIDE_TIME);
    }
}

/* The robot's geometry is a point: its RgGeom head leads the RgGeomPoint. */
/* Reports a background contact to the robot and, when a background object is hit, applies a body attack from the robot
 * weight and speed. */
void x1_RgHandlerRobotVsBG(RgGeom *robotGeom, RgBgCollision *collision) {
    RgGeomPoint *point = (RgGeomPoint *)robotGeom;
    void *robot;
    void *bgObject;
    float weight;
    float speed;

    robot = x1_RgGeomGetParent(robotGeom);
    bgObject = x1_RgGeomGetParent(collision->geom);
    x1_RgRobotHitBG(robot, collision->direction);
    if (bgObject != 0) {
        weight = x1_RgGeomPointGetWeight(point);
        speed = x1_RgGeomPointGetSpeed(point);
        x1_RgBgObjTryToBodyAttack(bgObject, weight * 0.5f * speed * speed);
    }
}

void x1_RgHandlerRobotAdvVsBG(RgGeom *robotGeom, RgBgCollision *collision) {
    x1_RgRobotNearBG(x1_RgGeomGetParent(robotGeom), collision->direction);
}
