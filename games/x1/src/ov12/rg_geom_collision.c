/*
 * OV12 original TU 58: 0x00a2f650..0x00a303a8 (15 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_colidata.h"
#include "ov12/rg_geom.h"
#include "ov12/rg_geom_ball.h"
#include "ov12/rg_geom_collision.h"
#include "ov12/rg_geom_pillar.h"
#include "ov12/rg_geom_point.h"
#include "ov12/rg_geom_poly.h"
#include "ov12/rg_geom_tray.h"
#include "ov12/xrg_rand_int.h"
#include "engine/zgs_vec.h"

/* The 16 floats of an RgMatrix applied to a vector, all four lanes (the vector's w lane included). */
static inline Vector4 rgApplyMatrix(const float *matrix, Vector4 vector) {
    return zgs_vec_apply((const float(*)[4])matrix, vector);
}

/* Defined here: this TU's own .rodata. */
const char x1_geomCollisionSourcePath[32] = "../rg_geom_collision.euc.c";

const char x1_geomCollisionAssertArgNotNil[16] = "pArg != NIL";

/* Declared here: defined in another file. */
extern const char x1_geomCollisionAssertRobot1NotNil[]; /* "pRobot1 != NIL" */
extern const char x1_geomCollisionAssertPoly2NotNil[];  /* "pPoly2 != NIL" */

/*
 * The record the handlers of rg_handler.c read through the pointer the callbacks receive
 * (RgBgCollision): the contact point, the hit normal and the other collider.
 */
typedef struct {
    RgVector contact;  /* +0x00 */
    RgVector normal;   /* +0x10 */
    void *otherObject; /* +0x20 */
} RgGeomColiHit;

/*
 * Runs a pair callback with the colliding geometry (each geometry record begins with its
 * RgGeom header) and the hit record that begins at the contact point.
 */
static inline void rgGeomColiNotify(RgGeomColiCallback callback, void *object, float *contact) {
    callback((RgGeom *)object, (struct RgBgCollision *)(void *)contact);
}

/* Handler table indexed by the [typeA][typeB] geometry types of a pair. */
typedef int (*RgGeomCollisionHandler)(RgGeomCollisionPair *pPair);
static RgGeomCollisionHandler s_apJobFuncTbl[RG_GEOM_TYPE_COUNT][RG_GEOM_TYPE_COUNT];

/*
 * Collides two balls. When both may be pushed out, the balls are separated in
 * proportion to their weights. The contact point is reported to both callbacks.
 */
static int _BallVsBall(RgGeomCollisionPair *pArg) {
    int result;
    RgGeomBall *ball1;
    RgGeomBall *ball2;
    RgGeomBallContact check;
    RgVector shift;
    RgVector newPosition;
    RgGeomColiHit hit;
    int type1;
    int type2;
    float weight1;
    float weight2;
    float totalWeight;
    unsigned int bothStatus;
    unsigned int ball2Status;

    ball1 = (RgGeomBall *)pArg->pGeom1;
    ball2 = (RgGeomBall *)pArg->pGeom2;
    type1 = x1_RgGeomGetType(&ball1->point.geom);
    type2 = x1_RgGeomGetType(&ball2->point.geom);
    if (type1 == RG_GEOM_TYPE_ROBOT && type2 == type1) {
        result = x1_RgGeomBallCheckBallDist(ball1, ball2, &check);
    } else if (type1 != type2 && (type1 == RG_GEOM_TYPE_ROBOT || type2 == RG_GEOM_TYPE_ROBOT)) {
        result = x1_RgGeomBallCheckBall(ball1, ball2, &check);
    } else {
        result = x1_RgGeomBallCheckBallDist(ball1, ball2, &check);
    }
    if (result != 0) {
        ball2Status = ball2->point.geom.status;
        bothStatus = ball1->point.geom.status & ball2Status;
        weight1 = x1_RgGeomPointGetWeight(&ball1->point);
        bothStatus &= RG_GEOM_STATUS_PUSH_OUT;
        weight2 = x1_RgGeomPointGetWeight(&ball2->point);
        /* Push both balls apart in proportion to their weights. A ball whose owner set no weight
         * keeps the 0 of its allocation (see rg_geom_point.c), so two such balls give 0 / 0:
         * the console's division gives the largest value, and each ball is pushed out by the
         * penetration times it (a product that the game threads' rounding toward zero keeps
         * finite). */
        if (bothStatus != 0) {
            totalWeight = weight1 + weight2;
            x1_XrgScaleVector(shift, check.penetration, zgs_console_div(weight2, totalWeight));
            x1_XrgAddVector(newPosition, check.position1, shift);
            x1_RgGeomPointSetPos(&ball1->point, newPosition);
            x1_XrgScaleVector(shift, check.penetration, zgs_console_div(weight1, totalWeight));
            x1_XrgSubVector(newPosition, check.position2, shift);
            x1_RgGeomPointSetPos(&ball2->point, newPosition);
        }
        /* Contact point: midpoint of the two positions. */
        zgs_vec_store(hit.contact, zgs_vec_add(zgs_vec_load(check.position1), zgs_vec_load(check.position2)));
        hit.contact[0] *= 0.5f;
        hit.contact[1] *= 0.5f;
        hit.contact[2] *= 0.5f;
        hit.contact[3] *= 0.5f;
        x1_XrgCopyVector(hit.normal, check.penetration);
        if (pArg->callback1 != 0) {
            hit.otherObject = ball2;
            rgGeomColiNotify(pArg->callback1, ball1, hit.contact);
        }
        if (pArg->callback2 != 0) {
            x1_XrgNegateVector(hit.normal, hit.normal);
            hit.otherObject = ball1;
            rgGeomColiNotify(pArg->callback2, ball2, hit.contact);
        }
        return 1;
    }
    return 0;
}

/*
 * Casts the ball's movement ray against a polygon. On a hit, the hit point and the
 * plane normal are reported to the callbacks.
 */
static int _BallVsPoly(RgGeomCollisionPair *pArg) {
    RgGeomBall *ball;
    RgGeomPoly *poly;
    RgColiSegment ray;
    RgColiSegmentHit rayHit;
    RgVector localOldPosition;
    RgVector localPosition;
    float *contactPtr;
    RgGeomColiHit hit;

    ball = (RgGeomBall *)pArg->pGeom1;
    poly = (RgGeomPoly *)pArg->pGeom2;
    /* Positions are copied into the polygon's local space; the local copies are not read again. */
    zgs_vec_store(localPosition, zgs_vec_load(ball->point.position));
    zgs_vec_store(localOldPosition, zgs_vec_load(ball->point.oldPosition));
    localPosition[3] = 1.0f;
    localOldPosition[3] = 1.0f;
    zgs_vec_store(localPosition, rgApplyMatrix(poly->inverseLocal, zgs_vec_load(localPosition)));
    zgs_vec_store(localOldPosition, rgApplyMatrix(poly->inverseLocal, zgs_vec_load(localOldPosition)));
    zgs_vec_store(ray.m_start, zgs_vec_load(ball->point.oldPosition));
    zgs_vec_store(ray.m_vector, zgs_vec_sub(zgs_vec_load(ball->point.position), zgs_vec_load(ball->point.oldPosition)));
    if (x1_RgGeomPolyCheckRay(&poly->geom, &ray, &rayHit) == 0) {
        return 0;
    }
    hit.contact[0] = ray.m_vector[0] * rayHit.m_fraction;
    hit.contact[1] = ray.m_vector[1] * rayHit.m_fraction;
    hit.contact[2] = ray.m_vector[2] * rayHit.m_fraction;
    hit.contact[3] = ray.m_vector[3] * rayHit.m_fraction;
    contactPtr = hit.contact;
    zgs_vec_store(contactPtr, zgs_vec_add(zgs_vec_load(contactPtr), zgs_vec_load(ray.m_start)));
    zgs_vec_store(hit.normal, zgs_vec_load(rayHit.m_plane));
    hit.normal[3] = 1.0f;
    if (pArg->callback1 != 0) {
        hit.otherObject = poly;
        rgGeomColiNotify(pArg->callback1, ball, contactPtr);
    }
    if (pArg->callback2 != 0) {
        x1_XrgNegateVector(hit.normal, hit.normal);
        hit.otherObject = ball;
        rgGeomColiNotify(pArg->callback2, poly, contactPtr);
    }
    return 1;
}

static int _PolyVsBall(RgGeomCollisionPair *pArg) {
    RgGeomCollisionPair reordered;
    RgGeom *geom1;
    RgGeom *geom2;
    RgGeomColiCallback callback1;
    RgGeomColiCallback callback2;

    geom2 = pArg->pGeom2;
    geom1 = pArg->pGeom1;
    callback2 = pArg->callback2;
    callback1 = pArg->callback1;
    reordered.pGeom1 = geom2;
    reordered.pGeom2 = geom1;
    reordered.callback1 = callback2;
    reordered.callback2 = callback1;
    return _BallVsPoly(&reordered);
}

/*
 * Pushes a robot ball out of a polygon along the correction vector and removes the
 * velocity component along that normal. Returns 0 when there is no contact.
 */
static int _RobotVsPoly(RgGeomCollisionPair *pArg) {
    RgGeomRobot *robot;
    RgGeom *poly;
    RgColiBall ball;
    RgColiBallResult results;
    RgGeomColiHit hit;
    RgVector position;
    RgVector normal;
    RgVector offset;
    RgVector velocity;
    float *contactPtr;
    float dot;

    robot = (RgGeomRobot *)pArg->pGeom1;
    poly = pArg->pGeom2;
    if (robot == 0) {
        x1_assert_prog(x1_geomCollisionAssertRobot1NotNil, x1_geomCollisionSourcePath, 161);
    }
    if (poly == 0) {
        x1_assert_prog(x1_geomCollisionAssertPoly2NotNil, x1_geomCollisionSourcePath, 162);
    }
    x1___RgGeomPointGetPos(&robot->ball.point, ball.m_center, x1_geomCollisionSourcePath, 164);
    ball.m_radius = x1_RgGeomBallGetRadius(&robot->ball);
    if (x1_RgGeomPolyCheckBall(poly, &ball, &results) == 0) {
        return 0;
    }
    contactPtr = hit.contact;
    x1_XrgNormalizeVector(hit.normal, results.m_correction);
    if (pArg->callback1 != 0) {
        hit.otherObject = poly;
        rgGeomColiNotify(pArg->callback1, robot, contactPtr);
    }
    if (pArg->callback2 != 0) {
        hit.otherObject = robot;
        rgGeomColiNotify(pArg->callback2, poly, contactPtr);
    }
    if ((robot->ball.point.geom.status & RG_GEOM_STATUS_PUSH_OUT) != 0) {
        x1___RgGeomPointGetPos(&robot->ball.point, position, x1_geomCollisionSourcePath, 185);
        zgs_vec_store(offset, zgs_vec_load(results.m_correction));
        x1_XrgAddVector(position, position, offset);
        x1_RgGeomPointSetPos(&robot->ball.point, position);
    }
    x1_XrgNormalizeVector(normal, results.m_correction);
    x1_RgGeomPointGetVel(&robot->ball.point, velocity);
    dot = x1_XrgInnerVector(normal, velocity);
    x1_XrgScaleVector(position, normal, dot);
    x1_XrgSubVector(robot->ball.point.velocity, robot->ball.point.velocity, position);
    return 1;
}

static int _PolyVsRobot(RgGeomCollisionPair *pArg) {
    RgGeomCollisionPair reordered;
    RgGeom *geom1;
    RgGeom *geom2;
    RgGeomColiCallback callback1;
    RgGeomColiCallback callback2;

    geom2 = pArg->pGeom2;
    geom1 = pArg->pGeom1;
    callback2 = pArg->callback2;
    callback1 = pArg->callback1;
    reordered.pGeom1 = geom2;
    reordered.pGeom2 = geom1;
    reordered.callback1 = callback2;
    reordered.callback2 = callback1;
    return _RobotVsPoly(&reordered);
}

/* Collides a ball with a tray, using the averaged normal when several hits occur. */
static int _BallVsTray(RgGeomCollisionPair *pArg) {
    RgGeomTrayContact check;
    RgGeomColiHit hit;
    RgGeomBall *point;
    RgGeomTray *tray;
    float *contactPtr;
    RgVector accumulated;
    unsigned int i;
    int result;

    point = (RgGeomBall *)pArg->pGeom1;
    tray = (RgGeomTray *)pArg->pGeom2;
    result = x1_RgGeomTrayCheckBall(tray, point, &check);
    if (result == 0) {
        return 0;
    }
    contactPtr = hit.contact;
    zgs_vec_store(contactPtr, zgs_vec_load(check.last_contact));
    if (check.hit_count >= 2) {
        x1_XrgClearVector(accumulated);
        for (i = 0; i < check.hit_count; i++) {
            zgs_vec_store(accumulated, zgs_vec_add(zgs_vec_load(accumulated), zgs_vec_load(check.normals[i])));
        }
        x1_XrgNormalizeVector(hit.normal, accumulated);
    } else {
        zgs_vec_store(hit.normal, zgs_vec_load(check.normals[0]));
    }
    if (pArg->callback1 != 0) {
        hit.otherObject = tray;
        rgGeomColiNotify(pArg->callback1, point, contactPtr);
    }
    if (pArg->callback2 != 0) {
        x1_XrgNegateVector(hit.normal, hit.normal);
        hit.otherObject = point;
        rgGeomColiNotify(pArg->callback2, tray, contactPtr);
    }
    return 1;
}

static int _TrayVsBall(RgGeomCollisionPair *pArg) {
    RgGeomCollisionPair reordered;
    RgGeom *geom1;
    RgGeom *geom2;
    RgGeomColiCallback callback1;
    RgGeomColiCallback callback2;

    geom2 = pArg->pGeom2;
    geom1 = pArg->pGeom1;
    callback2 = pArg->callback2;
    callback1 = pArg->callback1;
    reordered.pGeom1 = geom2;
    reordered.pGeom2 = geom1;
    reordered.callback1 = callback2;
    reordered.callback2 = callback1;
    return _BallVsTray(&reordered);
}

/* Collides a ball with a pillar and reports the contact with a +Y hit normal. */
static int _BallVsPillar(RgGeomCollisionPair *pArg) {
    RgGeomBall *point;
    RgGeomTray *pillar;
    float *hitContactPtr;
    RgGeomColiHit hit;
    RgGeomColiCallback callback;
    int result;

    point = (RgGeomBall *)pArg->pGeom1;
    pillar = (RgGeomTray *)pArg->pGeom2;
    result = x1_RgGeomPillarCheckPoint(pillar, point, hit.contact);
    hitContactPtr = hit.contact;
    if (result != 0) {
        x1_XrgClearVector(hit.normal);
        callback = pArg->callback1;
        hit.normal[1] = 1.0f;
        if (callback != 0) {
            hit.otherObject = pillar;
            rgGeomColiNotify(callback, point, hitContactPtr);
        }
        callback = pArg->callback2;
        if (callback != 0) {
            hit.otherObject = point;
            rgGeomColiNotify(callback, pillar, hitContactPtr);
        }
        result = 1;
    }
    return result;
}

static int _PillarVsBall(RgGeomCollisionPair *pArg) {
    RgGeomCollisionPair reordered;
    RgGeom *geom1;
    RgGeom *geom2;
    RgGeomColiCallback callback1;
    RgGeomColiCallback callback2;

    geom2 = pArg->pGeom2;
    geom1 = pArg->pGeom1;
    callback2 = pArg->callback2;
    callback1 = pArg->callback1;
    reordered.pGeom1 = geom2;
    reordered.pGeom2 = geom1;
    reordered.callback1 = callback2;
    reordered.callback2 = callback1;
    return _BallVsPillar(&reordered);
}

/*
 * Collides a robot with a tray, reports the contact and pushes the robot out to the
 * clipped position. Velocity is reduced along each contact normal that opposes it.
 */
static int _RobVsTray(RgGeomCollisionPair *pArg) {
    RgGeomTrayContact check;
    RgGeomColiHit hit;
    RgGeomTray *tray;
    RgGeomRobot *robot;
    float *contactPtr;
    RgVector scratch;
    unsigned int i;
    int result;

    robot = (RgGeomRobot *)pArg->pGeom1;
    tray = (RgGeomTray *)pArg->pGeom2;
    result = x1_RgGeomTrayCheckBall(tray, &robot->ball, &check);
    if (result == 0) {
        return 0;
    }
    contactPtr = hit.contact;
    zgs_vec_store(contactPtr, zgs_vec_load(check.last_contact));
    if (check.hit_count >= 2) {
        x1_XrgClearVector(scratch);
        for (i = 0; i < check.hit_count; i++) {
            zgs_vec_store(scratch, zgs_vec_add(zgs_vec_load(scratch), zgs_vec_load(check.normals[i])));
        }
        x1_XrgNormalizeVector(hit.normal, scratch);
    } else {
        zgs_vec_store(hit.normal, zgs_vec_load(check.normals[0]));
    }
    if (pArg->callback1 != 0) {
        hit.otherObject = tray;
        rgGeomColiNotify(pArg->callback1, robot, contactPtr);
    }
    if (pArg->callback2 != 0) {
        hit.otherObject = robot;
        rgGeomColiNotify(pArg->callback2, tray, contactPtr);
    }
    if ((robot->ball.point.geom.status & RG_GEOM_STATUS_PUSH_OUT) != 0) {
        x1_RgGeomPointSetPos(&robot->ball.point, check.clipped_position);
    }
    for (i = 0; i < check.hit_count; i++) {
        RgVector velocity;
        float *point;
        float dot;

        point = check.normals[i];
        zgs_vec_store(velocity, zgs_vec_load(robot->ball.point.velocity));
        dot = point[0] * velocity[0] + point[1] * velocity[1] + point[2] * velocity[2];
        if (dot < 0.0f) {
            x1_XrgScaleVector(scratch, point, dot);
            x1_XrgSubVector(robot->ball.point.velocity, robot->ball.point.velocity, scratch);
        }
    }
    return 1;
}

/* Robot-versus-tray table entry: forwards to _TrayVsBall. */
static int _TrayVsRob(RgGeomCollisionPair *pArg) {
    return _TrayVsBall(pArg);
}

/*
 * Collides a robot with a pillar, reports the contact and removes the velocity
 * component along the pillar normal when the velocity opposes it.
 */
static int _RobVsPillar(RgGeomCollisionPair *pArg) {
    RgGeomTray *pillar;
    RgGeomRobot *robot;
    RgVector results[3];
    RgGeomColiHit hit;
    RgVector normalComponent;
    RgVector velocity;
    float *contactPtr;
    float *normalPtr;
    float dot;
    int result;

    robot = (RgGeomRobot *)pArg->pGeom1;
    pillar = (RgGeomTray *)pArg->pGeom2;
    result = x1_RgGeomPillarCheckBall(pillar, &robot->ball, results);
    if (result == 0) {
        return 0;
    }
    contactPtr = hit.contact;
    zgs_vec_store(contactPtr, zgs_vec_load(results[0]));
    normalPtr = hit.normal;
    zgs_vec_store(normalPtr, zgs_vec_load(results[2]));
    if (pArg->callback1 != 0) {
        hit.otherObject = pillar;
        rgGeomColiNotify(pArg->callback1, robot, contactPtr);
    }
    if (pArg->callback2 != 0) {
        x1_XrgNegateVector(hit.normal, hit.normal);
        hit.otherObject = robot;
        rgGeomColiNotify(pArg->callback2, pillar, contactPtr);
    }
    if ((robot->ball.point.geom.status & RG_GEOM_STATUS_PUSH_OUT) != 0) {
        x1_RgGeomPointSetPos(&robot->ball.point, results[1]);
    }
    x1_XrgCopyVector(velocity, robot->ball.point.velocity);
    dot = x1_XrgInnerVector(results[2], velocity);
    if (dot < 0.0f) {
        x1_XrgScaleVector(normalComponent, results[2], dot);
        x1_XrgSubVector(robot->ball.point.velocity, robot->ball.point.velocity, normalComponent);
    }
    return 1;
}

static int _PillarVsRob(RgGeomCollisionPair *pArg) {
    RgGeomCollisionPair reordered;
    RgGeom *geom1;
    RgGeom *geom2;
    RgGeomColiCallback callback1;
    RgGeomColiCallback callback2;

    geom2 = pArg->pGeom2;
    geom1 = pArg->pGeom1;
    callback2 = pArg->callback2;
    callback1 = pArg->callback1;
    reordered.pGeom1 = geom2;
    reordered.pGeom2 = geom1;
    reordered.callback1 = callback2;
    reordered.callback2 = callback1;
    return _RobVsPillar(&reordered);
}

/* Clears the geometry and callback fields of a collision pair. */
void x1_InitRgGeomColiArg(RgGeomCollisionPair *pArg) {
    if (pArg == 0) {
        x1_assert_prog(x1_geomCollisionAssertArgNotNil, x1_geomCollisionSourcePath, 465);
    }
    pArg->pGeom1 = 0;
    pArg->callback1 = 0;
    pArg->pGeom2 = 0;
    pArg->callback2 = 0;
}

/*
 * Runs the handler for the pair's geometry types. When the handler reports a hit,
 * both geometries get their event flag set.
 */
int x1_RgGeomCollisionJob(RgGeomCollisionPair *pArg) {
    RgGeomCollisionHandler handler;
    RgGeom *objA;
    RgGeom *objB;
    int typeA;
    int typeB;
    int result;

    result = 0;
    if (pArg == 0) {
        x1_assert_prog(x1_geomCollisionAssertArgNotNil, x1_geomCollisionSourcePath, 480);
    }
    objA = pArg->pGeom1;
    if (objA == 0 || (objB = pArg->pGeom2) == 0) {
        return 0;
    } else {
        if ((objA->status & objB->status & 1) == 0) {
            return 0;
        }
        typeA = x1_RgGeomGetType(objA);
        typeB = x1_RgGeomGetType(pArg->pGeom2);
        if (typeA >= 0 && typeB >= 0) {
            handler = s_apJobFuncTbl[typeA][typeB];
            if (handler != 0) {
                result = handler(pArg);
            }
            if (result != 0) {
                RgGeom *hitA;
                RgGeom *hitB;

                hitA = pArg->pGeom1;
                hitB = pArg->pGeom2;
                hitA->eventFlag = 1;
                hitB->eventFlag = 1;
            }
        }
    }
    return result;
}

static RgGeomCollisionHandler s_apJobFuncTbl[RG_GEOM_TYPE_COUNT][RG_GEOM_TYPE_COUNT] = {
    {0, 0, 0, 0, 0, 0},
    {0, _BallVsBall, _BallVsBall, _BallVsPoly, _BallVsTray, _BallVsPillar},
    {0, _BallVsBall, _BallVsBall, _RobotVsPoly, _RobVsTray, _RobVsPillar},
    {0, _PolyVsBall, _PolyVsRobot, 0, 0, 0},
    {0, _TrayVsBall, _TrayVsRob, 0, 0, 0},
    {0, _PillarVsBall, _PillarVsRob, 0, 0, 0}};

const char x1_geomCollisionAssertRobot1NotNil[16] = "pRobot1 != NIL";

const char x1_geomCollisionAssertPoly2NotNil[16] = "pPoly2 != NIL";
