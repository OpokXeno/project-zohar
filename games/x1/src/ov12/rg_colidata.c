/*
 * OV12 original TU 62: 0x00a31970..0x00a32688 (14 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_colidata.h"
#include "ov12/rg_heap.h"
#include "ov12/xrg_rand_int.h"
#include "x1_vecmath.h"

struct RgColiTriangle {
    RgVector m_vertices[3];
    RgVector m_plane;
    RgMatrix m_planeMatrix;
};

/* Per-triangle result of the ball and segment tests: a hit, or the reason
 * the triangle was missed (any negative value). */
enum {
    RG_COLI_HIT = 1,
    RG_COLI_MISS_OUT_OF_RANGE = -1,
    RG_COLI_MISS_OUTSIDE_TRIANGLE = -2,
    RG_COLI_MISS_BEYOND_SEGMENT = -3,
    RG_COLI_MISS_NOT_FACING = -4
};

/* Tolerance of the segment test's side and facing comparisons. */
#define RG_COLI_EPSILON 1e-4f

/* The quad prism template: 8 vertices and 6 quads, 2 triangles each. */
#define RG_COLI_PRISM_VERTICES 8
#define RG_COLI_PRISM_QUADS 6
#define RG_COLI_PRISM_TRIANGLES (RG_COLI_PRISM_QUADS * 2)

/*
 * Quad prism template: 0x00a55590 holds eight vertices, and 0x00a55610 holds
 * six quads of four vertex indices each.
 */
typedef struct RgColiQuadVertices {
    DoublewordAlignedVector4 m_vertices[RG_COLI_PRISM_VERTICES];
} RgColiQuadVertices;

typedef union RgColiQuadIndices {
    DoublewordAlignedVector4 m_vectors[RG_COLI_PRISM_QUADS];
    int m_quads[RG_COLI_PRISM_QUADS][4];
} RgColiQuadIndices;

extern const RgColiQuadVertices x1_coliDataQuadPrismVertexTable;
extern const RgColiQuadIndices x1_coliDataQuadPrismIndexTable;

const char x1_coliDataAssertDataNotNil[] = "pData != NIL";

const char x1_coliDataSourcePath[] = "../rg_colidata.euc.c";

const char x1_coliDataAssertCapacityPositive[] = "nCapa > 0";

const char x1_coliDataAssertTrianglesNotNil[] = "pData->m_pTriangles != NIL";

const char x1_coliDataAssertTriangleCountPositive[] = "nNumOfTriangles > 0";

const char x1_coliDataAssertTriangleCapacityLeftOver[] = "pData->m_nCapaOfTri > pData->m_nNumOfTri";

const char x1_coliDataAssertBallArgumentsNotNil[48] = "pPoly != NIL && pArg != NIL && pResult != NIL";

/*
 * Stores the three vertices of a triangle and its face plane, and sets up the
 * three edge side planes and the face plane as the columns of m_planeMatrix.
 */
static void _InitTriColi(RgColiTriangle *triangle, void *pV0, void *pV1, void *pV2) {
    RgVector edge;
    RgVector cross;
    RgVector facePlane;
    RgVector sidePlanes[3];
    int component;
    int plane;

    x1_XrgUnitMatrix(triangle->m_planeMatrix);
    x1_XrgClearVector(triangle->m_vertices[0]);
    x1_XrgClearVector(triangle->m_vertices[1]);
    x1_XrgClearVector(triangle->m_vertices[2]);
    x1_XrgCopyVectorXYZ(triangle->m_vertices[0], pV0);
    x1_XrgCopyVectorXYZ(triangle->m_vertices[1], pV1);
    x1_XrgCopyVectorXYZ(triangle->m_vertices[2], pV2);
    x1_XrgCalcPlane(facePlane, pV0, pV1, pV2);
    x1_XrgCopyVector(triangle->m_plane, facePlane);

    x1_XrgSubVector(edge, pV1, pV0);
    x1_XrgOuterVector(cross, facePlane, edge);
    x1_XrgNormalizeVector(sidePlanes[0], cross);
    sidePlanes[0][3] = -x1_XrgInnerVector(sidePlanes[0], pV0);

    x1_XrgSubVector(edge, pV2, pV1);
    x1_XrgOuterVector(cross, facePlane, edge);
    x1_XrgNormalizeVector(sidePlanes[1], cross);
    sidePlanes[1][3] = -x1_XrgInnerVector(sidePlanes[1], pV1);

    x1_XrgSubVector(edge, pV0, pV2);
    x1_XrgOuterVector(cross, facePlane, edge);
    x1_XrgNormalizeVector(sidePlanes[2], cross);
    sidePlanes[2][3] = -x1_XrgInnerVector(sidePlanes[2], pV2);

    for (plane = 0; plane < 3; plane++) {
        for (component = 0; component < 4; component++) {
            triangle->m_planeMatrix[component * 4 + plane] = sidePlanes[plane][component];
        }
    }
    for (plane = 0; plane < 4; plane++) {
        triangle->m_planeMatrix[plane * 4 + 3] = facePlane[plane];
    }
}

static void _AllocDataMemory(RgColiData *pData, int nCapa) {
    if (pData == 0) {
        x1_assert_prog(x1_coliDataAssertDataNotNil, x1_coliDataSourcePath, 0xAC);
    }
    if (nCapa <= 0) {
        x1_assert_prog(x1_coliDataAssertCapacityPositive, x1_coliDataSourcePath, 0xAD);
    }
    pData->m_pTriangles =
        x1_RgHeapAlloc(x1_InstanceOfRgHeap(), nCapa * sizeof(RgColiTriangle), x1_coliDataSourcePath, 0xAE);
    if (pData->m_pTriangles == 0) {
        x1_assert_prog(x1_coliDataAssertTrianglesNotNil, x1_coliDataSourcePath, 0xAF);
    }
    pData->m_nCapacity = nCapa;
    pData->m_nTriangles = 0;
}

/*
 * Adds up the push-out correction of every triangle the ball overlaps into
 * pHit. Returns 1 when at least one triangle was hit, 0 otherwise.
 */
static int _CheckIntersectBall(RgColiData *pPoly, RgColiBall *pArg, RgColiBallResult *pHit) {
    int i;

    if (pPoly->m_pTriangles == 0 || pPoly->m_nTriangles <= 0) {
        return 0;
    }

    x1_XrgClearVector(pHit->m_correction);
    pHit->m_nHits = 0;
    for (i = 0; i < pPoly->m_nTriangles; i++) {
        RgVector delta;
        AlignedVector4 planeDistance;
        AlignedVector4 ball;
        RgColiTriangle *pTriangle;
        int status;
        float *pMatrix;
        float radius;

        pTriangle = &pPoly->m_pTriangles[i];
        pMatrix = pTriangle->m_planeMatrix;
        radius = pArg->m_radius;
        x1_vu0_lqc2(31, pArg);
        x1_vu0_sqc2(31, &ball);
        ball.w = 1.0f;
        /* Signed distances from the ball centre to the triangle's four planes. */
        x1_vu0_lqc2(2, &ball);
        x1_vu0_lqc2(3, pTriangle->m_planeMatrix);
        x1_vu0_lqc2(4, x1_offset_const(pTriangle->m_planeMatrix, 16));
        x1_vu0_lqc2(5, x1_offset_const(pTriangle->m_planeMatrix, 32));
        x1_vu0_lqc2(6, x1_offset_const(pTriangle->m_planeMatrix, 48));
        x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 2, X1_LANE_X);
        x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 2, X1_LANE_Y);
        x1_vu0_vmadda_bc(X1_VU0_XYZW, 5, 2, X1_LANE_Z);
        x1_vu0_vmadd_bc(X1_VU0_XYZW, 2, 6, 2, X1_LANE_W);
        x1_vu0_sqc2(2, &planeDistance);
        if (!(planeDistance.w < -radius || radius < planeDistance.w)) {
            status = RG_COLI_MISS_OUTSIDE_TRIANGLE;
            if (planeDistance.x >= 0.0f && planeDistance.y >= 0.0f && planeDistance.z >= 0.0f) {
                delta[0] = pMatrix[3] * (radius - planeDistance.w);
                delta[1] = pMatrix[7] * (radius - planeDistance.w);
                delta[2] = pMatrix[11] * (radius - planeDistance.w);
                delta[3] = 0.0f;
                status = RG_COLI_HIT;
            }
        } else {
            status = RG_COLI_MISS_OUT_OF_RANGE;
        }
        if (status >= 0) {
            x1_XrgAddVector(pHit->m_correction, pHit->m_correction, delta);
            pHit->m_nHits++;
        }
    }
    if (pHit->m_nHits != 0) {
        return 1;
    }
    return 0;
}

static void _InitColiData(RgColiData *pData) {
    if (pData == 0) {
        x1_assert_prog(x1_coliDataAssertDataNotNil, x1_coliDataSourcePath, 0xEB);
    }
    pData->m_pTriangles = 0;
    pData->m_nTriangles = 0;
    pData->m_nCapacity = 0;
}

static void _DisposeColiData(RgColiData *pData) {
    if (pData == 0) {
        x1_assert_prog(x1_coliDataAssertDataNotNil, x1_coliDataSourcePath, 243);
    }
    if (pData->m_pTriangles != 0) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), pData->m_pTriangles, x1_coliDataSourcePath, 245);
    }
    _InitColiData(pData);
}

/* Replaces the triangle array with an empty array of nCapa entries. */
static void _InitTriangles(RgColiData *pData, int nCapa) {
    if (pData == 0) {
        x1_assert_prog(x1_coliDataAssertDataNotNil, x1_coliDataSourcePath, 252);
    }
    if (nCapa <= 0) {
        x1_assert_prog(x1_coliDataAssertTriangleCountPositive, x1_coliDataSourcePath, 253);
    }

    _DisposeColiData(pData);
    _AllocDataMemory(pData, nCapa);
}

/* Appends a triangle built from three vertices. The array must have room left. */
static void _AddTriangle(RgColiData *pData, void *pV0, void *pV1, void *pV2) {
    /* separate load keeps the new triangle's index in its own register */
    int nIndex;
    int nTriangles;

    nIndex = pData->m_nTriangles;
    nTriangles = nIndex;

    if (pData->m_pTriangles == 0) {
        x1_assert_prog(x1_coliDataAssertTrianglesNotNil, x1_coliDataSourcePath, 264);
        nTriangles = pData->m_nTriangles;
    }

    if (nTriangles >= pData->m_nCapacity) {
        x1_assert_prog(x1_coliDataAssertTriangleCapacityLeftOver, x1_coliDataSourcePath, 265);
    }

    _InitTriColi(&pData->m_pTriangles[nIndex], pV0, pV1, pV2);
    pData->m_nTriangles++;
}

RgColiData *x1_CreateRgColiData(void) {
    RgColiData *pData;

    pData = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgColiData), x1_coliDataSourcePath, 275);
    _InitColiData(pData);
    return pData;
}

/*
 * Creates a collision set of the quad prism template, scaled to width in x
 * and z and to height in y.
 */
RgColiData *x1_CreateRgColiDataQuadPrism(float width, float height) {
    RgColiData *pData;
    RgColiQuadVertices vertices;
    RgColiQuadIndices indices;
    int *pIndex;
    float *pCoord;
    int i;

    pData = x1_CreateRgColiData();
    vertices = x1_coliDataQuadPrismVertexTable;
    pIndex = indices.m_quads[0];
    indices = x1_coliDataQuadPrismIndexTable;
    x1_RgColiDataInitTriangles(pData, RG_COLI_PRISM_TRIANGLES);
    pCoord = &vertices.m_vertices[0].z;
    for (i = RG_COLI_PRISM_VERTICES - 1; i >= 0; i--, pCoord += 4) {
        pCoord[-2] *= width;
        pCoord[-1] *= height;
        pCoord[0] *= width;
    }
    pIndex += 1;
    for (i = RG_COLI_PRISM_QUADS - 1; i >= 0; i--, pIndex += 4) {
        x1_RgColiDataAddTriangle(pData, &vertices.m_vertices[pIndex[-1]], &vertices.m_vertices[pIndex[1]],
                                 &vertices.m_vertices[pIndex[0]]);
        x1_RgColiDataAddTriangle(pData, &vertices.m_vertices[pIndex[0]], &vertices.m_vertices[pIndex[1]],
                                 &vertices.m_vertices[pIndex[2]]);
    }
    return pData;
}

void x1_DisposeRgColiData(RgColiData *pData) {
    if (pData == 0) {
        x1_assert_prog(x1_coliDataAssertDataNotNil, x1_coliDataSourcePath, 0x145);
    }
    _DisposeColiData(pData);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pData, x1_coliDataSourcePath, 0x147);
}

void x1_RgColiDataInitTriangles(RgColiData *pData, int nCapa) {
    if (pData == 0) {
        x1_assert_prog(x1_coliDataAssertDataNotNil, x1_coliDataSourcePath, 0x150);
    }
    _InitTriangles(pData, nCapa);
}

void x1_RgColiDataAddTriangle(RgColiData *pData, void *pV0, void *pV1, void *pV2) {
    if (pData == 0) {
        x1_assert_prog(x1_coliDataAssertDataNotNil, x1_coliDataSourcePath, 0x156);
    }
    _AddTriangle(pData, pV0, pV1, pV2);
}

int x1_RgColiDataVsBall(RgColiData *pPoly, RgColiBall *pBall, RgColiBallResult *pResult) {
    if (pPoly == 0 || pBall == 0 || pResult == 0) {
        x1_assert_prog(x1_coliDataAssertBallArgumentsNotNil, x1_coliDataSourcePath, 0x18D);
    }
    return _CheckIntersectBall(pPoly, pBall, pResult);
}

extern const char x1_coliDataAssertSegmentNotNil[];
extern const char x1_coliDataAssertRayResultNotNil[];

/*
 * Finds the first triangle, in array order, that the segment enters through its
 * front face. On a hit, stores the triangle's plane and the hit fraction in
 * pResult and returns 1; returns 0 when no triangle is hit.
 */
int x1_RgColiDataVsRay(RgColiData *pData, RgColiSegment *pSegment, RgColiSegmentHit *pResult) {
    int i;
    int status;
    float fraction;
    AlignedVector4 edges[3];
    AlignedVector4 cross;
    AlignedVector4 offset;

    if (pData == 0) {
        x1_assert_prog(x1_coliDataAssertDataNotNil, x1_coliDataSourcePath, 411);
    }
    if (pSegment == 0) {
        x1_assert_prog(x1_coliDataAssertSegmentNotNil, x1_coliDataSourcePath, 412);
    }
    if (pResult == 0) {
        x1_assert_prog(x1_coliDataAssertRayResultNotNil, x1_coliDataSourcePath, 413);
    }
    if (pData->m_pTriangles == 0 || pData->m_nTriangles <= 0) {
        return 0;
    }

    for (i = 0; i < pData->m_nTriangles; i++) {
        RgColiTriangle *pTriangle = &pData->m_pTriangles[i];
        float *pPlane = pTriangle->m_plane;
        float *pVector = pSegment->m_vector;
        float dot;
        float denom;
        float t;
        float *pVertex1 = pTriangle->m_vertices[1];

        /* Triangle edge vectors; the side tests below use them. */
        x1_vu0_lqc2(30, pVertex1);
        x1_vu0_lqc2(31, pTriangle->m_vertices[0]);
        x1_vu0_vsub(X1_VU0_XYZW, 30, 30, 31);
        x1_vu0_sqc2(30, &edges[0]);
        x1_vu0_lqc2(30, pTriangle->m_vertices[2]);
        x1_vu0_lqc2(31, pVertex1);
        x1_vu0_vsub(X1_VU0_XYZW, 30, 30, 31);
        x1_vu0_sqc2(30, &edges[1]);
        x1_vu0_lqc2(30, pTriangle->m_vertices[0]);
        x1_vu0_lqc2(31, pTriangle->m_vertices[2]);
        x1_vu0_vsub(X1_VU0_XYZW, 30, 30, 31);
        x1_vu0_sqc2(30, &edges[2]);

        x1_vu0_lqc2(30, &edges[0]);
        x1_vu0_lqc2(31, pVector);
        x1_vu0_vopmula(X1_VU0_XYZ, 30, 31);
        x1_vu0_vopmsub(X1_VU0_XYZ, 30, 31, 30);
        x1_vu0_sqc2(30, &cross);
        x1_vu0_lqc2(30, pSegment->m_start);
        x1_vu0_lqc2(31, pTriangle->m_vertices[0]);
        x1_vu0_vsub(X1_VU0_XYZW, 30, 30, 31);
        x1_vu0_sqc2(30, &offset);
        if (offset.x * cross.x + offset.y * cross.y + offset.z * cross.z <= -RG_COLI_EPSILON) {
            status = RG_COLI_MISS_OUTSIDE_TRIANGLE;
        } else {
            x1_vu0_lqc2(30, &edges[1]);
            x1_vu0_lqc2(31, pVector);
            x1_vu0_vopmula(X1_VU0_XYZ, 30, 31);
            x1_vu0_vopmsub(X1_VU0_XYZ, 30, 31, 30);
            x1_vu0_sqc2(30, &cross);
            x1_vu0_lqc2(30, pSegment->m_start);
            x1_vu0_lqc2(31, pVertex1);
            x1_vu0_vsub(X1_VU0_XYZW, 30, 30, 31);
            x1_vu0_sqc2(30, &offset);
            if (offset.x * cross.x + offset.y * cross.y + offset.z * cross.z <= -RG_COLI_EPSILON) {
                status = RG_COLI_MISS_OUTSIDE_TRIANGLE;
            } else {
                x1_vu0_lqc2(30, &edges[2]);
                x1_vu0_lqc2(31, pVector);
                x1_vu0_vopmula(X1_VU0_XYZ, 30, 31);
                x1_vu0_vopmsub(X1_VU0_XYZ, 30, 31, 30);
                x1_vu0_sqc2(30, &cross);
                x1_vu0_lqc2(30, pSegment->m_start);
                x1_vu0_lqc2(31, pTriangle->m_vertices[2]);
                x1_vu0_vsub(X1_VU0_XYZW, 30, 30, 31);
                x1_vu0_sqc2(30, &offset);
                if (offset.x * cross.x + offset.y * cross.y + offset.z * cross.z <= -RG_COLI_EPSILON) {
                    status = RG_COLI_MISS_OUTSIDE_TRIANGLE;
                } else {
                    /* Facing test, then the parameter t where the segment meets the plane. */
                    denom = pPlane[0] * pVector[0] + pPlane[1] * pVector[1] + pPlane[2] * pVector[2];
                    if (denom >= -RG_COLI_EPSILON) {
                        status = RG_COLI_MISS_NOT_FACING;
                    } else {
                        t = -(pPlane[0] * pSegment->m_start[0] + pPlane[1] * pSegment->m_start[1] +
                              pPlane[2] * pSegment->m_start[2] + pPlane[3]) /
                            denom;
                        if (0.0f <= t && t <= 1.0f) {
                            fraction = t;
                            status = RG_COLI_HIT;
                        } else {
                            status = RG_COLI_MISS_BEYOND_SEGMENT;
                        }
                    }
                }
            }
        }
        if (status >= 0) {
            x1_vu0_lqc2(31, pPlane);
            x1_vu0_sqc2(31, pResult);
            pResult->m_fraction = fraction;
            return 1;
        }
    }
    return 0;
}

const RgColiQuadVertices x1_coliDataQuadPrismVertexTable = {{{-1.0f, 0.0f, -1.0f, 1.0f},
                                                             {1.0f, 0.0f, -1.0f, 1.0f},
                                                             {-1.0f, 0.0f, 1.0f, 1.0f},
                                                             {1.0f, 0.0f, 1.0f, 1.0f},
                                                             {-1.0f, 1.0f, -1.0f, 1.0f},
                                                             {1.0f, 1.0f, -1.0f, 1.0f},
                                                             {-1.0f, 1.0f, 1.0f, 1.0f},
                                                             {1.0f, 1.0f, 1.0f, 1.0f}}};

const RgColiQuadIndices x1_coliDataQuadPrismIndexTable = {
    .m_quads = {{1, 0, 3, 2}, {4, 5, 6, 7}, {5, 4, 1, 0}, {7, 5, 3, 1}, {6, 7, 2, 3}, {4, 6, 0, 2}}};

const char x1_coliDataAssertSegmentNotNil[16] = "pArg != NIL";

const char x1_coliDataAssertRayResultNotNil[16] = "pResult != NIL";
