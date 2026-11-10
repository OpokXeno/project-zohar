/*
 * OV12 original TU 55: 0x00a2d900..0x00a2dd58 (10 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_colidata.h"
#include "ov12/rg_geom.h"
#include "ov12/rg_geom_poly.h"
#include "ov12/rg_heap.h"
#include "ov12/xrg_rand_int.h"
#include "x1_vecmath.h"

const char x1_geomPolyAssertDataNotNil[16] = "pData != NIL";

const char x1_geomPolySourcePath[24] = "../rg_geom_poly.euc.c";

const char x1_geomPolyAssertPolyNotNil[16] = "pPoly != NIL";

const char x1_geomPolyAssertCollisionArgumentsNotNil[56] = "pPoly != NIL && pOrgArg != NIL && pResult != NIL";

/* Sets up a poly geometry with no collision data and identity local matrices. */
static void _InitRgGeomPoly(RgGeom *geom) {
    RgGeomPoly *poly = (RgGeomPoly *)geom;

    if (geom == 0) {
        x1_assert_prog(x1_geomPolyAssertDataNotNil, x1_geomPolySourcePath, 21);
    }
    x1_RgGeomInit(geom);
    x1_RgGeomSetType(geom, RG_GEOM_TYPE_POLY);
    poly->coliData = 0;
    x1_XrgUnitMatrix(poly->local);
    x1_XrgUnitMatrix(poly->inverseLocal);
}

/*
 * Allocates and initializes a poly geometry. The failed-allocation assert uses the
 * "pData != NIL" text, not the "pPoly != NIL" text the other checks here use.
 */
RgGeom *x1_CreateRgGeomPoly(void) {
    RgGeom *geom;

    geom = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGeomPoly), x1_geomPolySourcePath, 36);
    if (geom == 0) {
        x1_assert_prog(x1_geomPolyAssertDataNotNil, x1_geomPolySourcePath, 37);
    }
    _InitRgGeomPoly(geom);
    return geom;
}

/* Initializes an existing poly geometry. */
void x1_InitRgGeomPoly(RgGeom *geom) {
    if (geom == 0) {
        x1_assert_prog(x1_geomPolyAssertPolyNotNil, x1_geomPolySourcePath, 44);
    }
    _InitRgGeomPoly(geom);
}

void x1_RgGeomPolySetColiData(RgGeom *geom, RgColiData *coliData) {
    if (geom == 0) {
        x1_assert_prog(x1_geomPolyAssertPolyNotNil, x1_geomPolySourcePath, 55);
    }
    ((RgGeomPoly *)geom)->coliData = coliData;
}

/* Sets the local matrix and its inverse. A null geometry is ignored. */
void x1_RgGeomPolySetLocal(RgGeom *geom, const RgMatrix local) {
    RgGeomPoly *poly = (RgGeomPoly *)geom;

    if (geom != 0) {
        x1_XrgCopyMatrix(poly->local, local);
        x1_XrgInvMatrix(poly->inverseLocal, local);
    }
}

RgColiData *x1_RgGeomPolyGetData(const RgGeom *geom) {
    if (geom == 0) {
        x1_assert_prog(x1_geomPolyAssertPolyNotNil, x1_geomPolySourcePath, 77);
    }
    return ((const RgGeomPoly *)geom)->coliData;
}

/* Copies the local matrix to destination, or the identity when geom is null. */
void x1_RgGeomPolyGetLocal(const RgGeom *geom, RgMatrix destination) {
    const RgGeomPoly *poly = (const RgGeomPoly *)geom;

    if (geom != 0) {
        x1_XrgCopyMatrix(destination, poly->local);
    } else {
        x1_XrgUnitMatrix(destination);
    }
}

/* Copies the inverse local matrix to destination, or the identity when geom is null. */
void x1_RgGeomPolyGetInvLocal(const RgGeom *geom, RgMatrix destination) {
    const RgGeomPoly *poly = (const RgGeomPoly *)geom;

    if (geom != 0) {
        x1_XrgCopyMatrix(destination, poly->inverseLocal);
    } else {
        x1_XrgUnitMatrix(destination);
    }
}

/*
 * Tests a ball against the poly. The ball centre is moved into local space with
 * inverseLocal as a point, and on a hit the correction vector is moved back out
 * with the local matrix as a direction.
 */
int x1_RgGeomPolyCheckBall(RgGeom *pPoly, RgColiBall *pOrgArg, RgColiBallResult *pResult) {
    RgGeomPoly *poly = (RgGeomPoly *)pPoly;
    RgColiBall ball;

    if (pPoly == 0 || pOrgArg == 0 || pResult == 0) {
        x1_assert_prog(x1_geomPolyAssertCollisionArgumentsNotNil, x1_geomPolySourcePath, 108);
    }

    if (poly->coliData == 0) {
        return 0;
    }

    pOrgArg->m_center[3] = 1.0f;
    x1_XrgApplyVector(ball.m_center, poly->inverseLocal, pOrgArg->m_center);
    ball.m_radius = pOrgArg->m_radius;

    if (x1_RgColiDataVsBall(poly->coliData, &ball, pResult) == 0) {
        return 0;
    }

    pResult->m_correction[3] = 0.0f;
    x1_XrgApplyVector(pResult->m_correction, poly->local, pResult->m_correction);
    return 1;
}

/*
 * Tests a segment against the poly. The start and vector are moved into local
 * space with inverseLocal, and on a hit the hit plane is moved back out with the
 * local matrix.
 */
int x1_RgGeomPolyCheckRay(RgGeom *pPoly, RgColiSegment *pOrgArg, RgColiSegmentHit *pResult) {
    RgGeomPoly *poly = (RgGeomPoly *)pPoly;
    RgColiSegment ray;

    if (pPoly == 0 || pOrgArg == 0 || pResult == 0) {
        x1_assert_prog(x1_geomPolyAssertCollisionArgumentsNotNil, x1_geomPolySourcePath, 134);
    }

    if (poly->coliData == 0) {
        return 0;
    }

    pOrgArg->m_start[3] = 1.0f;
    pOrgArg->m_vector[3] = 0.0f;
    /* Transforms the segment start and then its vector by inverseLocal on VU0. */
    x1_vu0_lqc2(2, pOrgArg->m_start);
    x1_vu0_lqc2(3, poly->inverseLocal);
    x1_vu0_lqc2(4, x1_offset_const(poly->inverseLocal, 16));
    x1_vu0_lqc2(5, x1_offset_const(poly->inverseLocal, 32));
    x1_vu0_lqc2(6, x1_offset_const(poly->inverseLocal, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 2, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 2, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 5, 2, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 2, 6, 2, X1_LANE_W);
    x1_vu0_sqc2(2, ray.m_start);
    x1_vu0_lqc2(2, pOrgArg->m_vector);
    x1_vu0_lqc2(3, poly->inverseLocal);
    x1_vu0_lqc2(4, x1_offset_const(poly->inverseLocal, 16));
    x1_vu0_lqc2(5, x1_offset_const(poly->inverseLocal, 32));
    x1_vu0_lqc2(6, x1_offset_const(poly->inverseLocal, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 2, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 2, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 5, 2, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 2, 6, 2, X1_LANE_W);
    x1_vu0_sqc2(2, ray.m_vector);

    /* Tests the local segment against the collision data. */
    if (x1_RgColiDataVsRay(poly->coliData, &ray, pResult) == 0) {
        return 0;
    }

    pResult->m_plane[3] = 0.0f;
    /* Moves the hit plane back out with the local matrix. */
    x1_vu0_lqc2(2, pResult->m_plane);
    x1_vu0_lqc2(3, poly->local);
    x1_vu0_lqc2(4, x1_offset_const(poly->local, 16));
    x1_vu0_lqc2(5, x1_offset_const(poly->local, 32));
    x1_vu0_lqc2(6, x1_offset_const(poly->local, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 2, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 2, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 5, 2, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 2, 6, 2, X1_LANE_W);
    x1_vu0_sqc2(2, pResult->m_plane);
    return 1;
}
