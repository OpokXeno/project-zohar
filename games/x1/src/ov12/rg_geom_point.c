/*
 * OV12 original TU 52: 0x00a2c288..0x00a2ca28 (18 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_geom.h"
#include "ov12/rg_geom_point.h"
#include "ov12/rg_heap.h"
#include "ov12/xrg_rand_int.h"
#include "engine/zgs_console_float.h"
#include "engine/zgs_vec.h"

const char x1_rg_point_assert_expression[16] = "pPoint != NIL";
const char x1_geomPointSourcePath[24] = "../rg_geom_point.euc.c";
const char x1_geomPointAssertWeightPositive[32] = "fWeight > RG_FCONST(0.0)";
const char x1_geomPointAssertGeomNotNil[16] = "pGeom != NIL";

float x1_RgGetGeomGravity(void) {
    return RG_GEOM_GRAVITY;
}

/* The geometry pass-time slot passes the geometry record, which begins the point. */
static void x1_RgGeomPointPassTimeMethod(void *geom, float deltaTime) {
    x1_RgGeomPointPassTime(geom, deltaTime);
}

/* Initializes a point geometry with the given weight, cleared vectors and no horizontal speed limit. */
void x1_InitRgGeomPoint(RgGeomPoint *point, float weight) {
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, x1_geomPointSourcePath, 32);
    }
    if (!(weight > 0.0f)) {
        x1_assert_prog(x1_geomPointAssertWeightPositive, x1_geomPointSourcePath, 33);
    }
    x1_RgGeomInit(&point->geom);
    x1_RgGeomSetType(&point->geom, RG_GEOM_TYPE_POINT);
    x1_RgGeomSetPassTimeMeshod(&point->geom, x1_RgGeomPointPassTimeMethod);
    x1_XrgClearVector(point->position);
    x1_XrgClearVector(point->velocity);
    x1_XrgClearVector(point->force);
    x1_XrgClearVector(point->oldPosition);
    point->moveResist = 0.0f;
    point->maxXYSpd = RG_GEOM_NO_LIMIT;
}

/* Allocates and initializes a point geometry with the given weight. */
RgGeomPoint *x1_CreateRgGeomPoint(float weight) {
    RgGeomPoint *point;

    point = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGeomPoint), x1_geomPointSourcePath, 50);
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, x1_geomPointSourcePath, 51);
    }
    x1_InitRgGeomPoint(point, weight);
    return point;
}

/* Sets the position and the old position to the same value. */
void x1_RgGeomPointSetPos(RgGeomPoint *point, RgVector position) {
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, x1_geomPointSourcePath, 64);
    }
    x1_XrgCopyVector(point->position, position);
    x1_XrgCopyVector(point->oldPosition, position);
}

/* Moves the position and leaves the old position unchanged. */
void x1_RgGeomPointMovePos(RgGeomPoint *point, RgVector position) {
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, x1_geomPointSourcePath, 71);
    }
    x1_XrgCopyVector(point->position, position);
}

/* Sets the old position to the current position. */
void x1_RgGeomPointResetPos(RgGeomPoint *point) {
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, x1_geomPointSourcePath, 77);
    }
    x1_XrgCopyVector(point->oldPosition, point->position);
}

void x1_RgGeomPointSetVel(RgGeomPoint *point, RgVector velocity) {
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, x1_geomPointSourcePath, 84);
    }
    x1_XrgCopyVector(point->velocity, velocity);
}

/* Adds force to the force accumulated for the next time step. */
void x1_RgGeomPointAddForce(RgGeomPoint *point, RgVector force) {
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, x1_geomPointSourcePath, 92);
    }
    x1_XrgAddVectorXYZ(point->force, point->force, force);
}

/* Sets the weight, which must be positive. */
void x1_RgGeomPointSetWeight(RgGeomPoint *point, float weight) {
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, x1_geomPointSourcePath, 99);
    }
    if (!(weight > 0.0f)) {
        x1_assert_prog(x1_geomPointAssertWeightPositive, x1_geomPointSourcePath, 100);
    }
    point->weight = weight;
}

void x1_RgGeomPointSetMoveResist(RgGeomPoint *point, float moveResist) {
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, x1_geomPointSourcePath, 107);
    }
    point->moveResist = moveResist;
}

/*
 * The pointer-validation assert uses the "pGeom != NIL" text, not
 * "pPoint != NIL"; the parameter stays an RgGeomPoint, the object every
 * other setter here validates.
 */
void x1_RgGeomPointSetMaxXYSpd(RgGeomPoint *point, float maxXYSpd) {
    if (point == 0) {
        x1_assert_prog(x1_geomPointAssertGeomNotNil, x1_geomPointSourcePath, 114);
    }
    if (maxXYSpd <= 0.0f) {
        maxXYSpd = 1.0f;
    }
    point->maxXYSpd = maxXYSpd;
}

/* Copies the position into destination. source_file and source_line give the caller's location for the assert. */
void x1___RgGeomPointGetPos(RgGeomPoint *point, RgVector destination, const char *source_file, int source_line) {
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, source_file, source_line);
    }
    x1_XrgCopyVector(destination, point->position);
}

/* Copies the old position into destination. source_file and source_line give the caller's location for the assert. */
void x1___RgGeomPointGetOldPos(RgGeomPoint *point, RgVector destination, const char *source_file, int source_line) {
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, source_file, source_line);
    }
    x1_XrgCopyVector(destination, point->oldPosition);
}

void x1_RgGeomPointGetVel(RgGeomPoint *point, RgVector velocity) {
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, x1_geomPointSourcePath, 139);
    }
    x1_XrgCopyVector(velocity, point->velocity);
}

float x1_RgGeomPointGetSpeed(RgGeomPoint *point) {
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, x1_geomPointSourcePath, 145);
    }
    return x1_XrgLengthVector(point->velocity);
}

float x1_RgGeomPointGetWeight(RgGeomPoint *point) {
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, x1_geomPointSourcePath, 152);
    }
    return point->weight;
}

float x1_RgGeomPointGetMoveResist(RgGeomPoint *point) {
    if (point == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, x1_geomPointSourcePath, 159);
    }
    return point->moveResist;
}

/*
 * Advances the point by deltaTime: integrates force into velocity, limits
 * horizontal speed, applies gravity, moves the position and applies move
 * resistance.
 */
void x1_RgGeomPointPassTime(RgGeomPoint *pPoint, float deltaTime) {
    RgVector delta;

    if (pPoint == 0) {
        x1_assert_prog(x1_rg_point_assert_expression, x1_geomPointSourcePath, 172);
    }

    /* Copies position to oldPosition as a 16-byte copy before the position is integrated. */
    zgs_vec_store(pPoint->oldPosition, zgs_vec_load(pPoint->position));

    /* InitRgGeomPoint checks the weight but does not store it, so a point whose owner sets no
     * weight (the ball of a shot) keeps the zero of its allocation. On the console the division
     * gives the largest float instead of an infinity and the zero force times it stays zero; IEEE
     * arithmetic would give NaN here and the shot's model matrix would become NaN. */
    {
        float scale = zgs_console_div(deltaTime, pPoint->weight);

        delta[0] = zgs_console_mul(pPoint->force[0], scale);
        delta[1] = zgs_console_mul(pPoint->force[1], scale);
        delta[2] = zgs_console_mul(pPoint->force[2], scale);
        delta[3] = zgs_console_mul(pPoint->force[3], scale);
    }
    x1_XrgAddVectorXYZ(pPoint->velocity, pPoint->velocity, delta);

    if (pPoint->velocity[0] * pPoint->velocity[0] + pPoint->velocity[2] * pPoint->velocity[2] >
        pPoint->maxXYSpd * pPoint->maxXYSpd) {
        RgVector horizontal;

        /* Copies the velocity to horizontal (all four lanes) so its horizontal part can be clamped. */
        zgs_vec_store(horizontal, zgs_vec_load(pPoint->velocity));
        horizontal[1] = 0.0f;
        x1_XrgNormalizeVector(horizontal, horizontal);
        horizontal[0] *= pPoint->maxXYSpd;
        horizontal[1] *= pPoint->maxXYSpd;
        horizontal[2] *= pPoint->maxXYSpd;
        horizontal[3] *= pPoint->maxXYSpd;
        pPoint->velocity[0] = horizontal[0];
        pPoint->velocity[2] = horizontal[2];
    }

    if (pPoint->geom.status & RG_GEOM_STATUS_GRAVITY) {
        pPoint->velocity[1] -= RG_GEOM_GRAVITY * deltaTime;
    }

    x1_XrgScaleVector(delta, pPoint->velocity, deltaTime);
    x1_XrgAddVectorXYZ(pPoint->position, pPoint->position, delta);

    if (x1_RgGeomGetStatus(&pPoint->geom) & RG_GEOM_STATUS_MOVE_RESIST) {
        float damping = pPoint->moveResist * deltaTime;

        pPoint->velocity[0] -= pPoint->velocity[0] * damping;
        pPoint->velocity[2] -= pPoint->velocity[2] * damping;
    }

    x1_XrgClearVector(pPoint->force);
}
