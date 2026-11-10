/*
 * OV12 original TU 57: 0x00a2e698..0x00a2f650 (12 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_geom.h"
#include "ov12/rg_geom_pillar.h"
#include "ov12/rg_geom_tray.h"
#include "ov12/xrg_rand_int.h"
#include "x1_vecmath.h"

static int CheckBallBoxCollision(RgVector contact, RgVector *corners[4], int flag);
static int _CheckPillarBall(const RgVector localPosition, RgVector localNormal, RgVector localContact,
                            RgVector localCorrection, float halfWidth, float halfDepth, float radius);

/* Assertion and source strings referenced by InitRgGeomPillar. */
const char x1_geomPillarAssertPillarNotNil[16] = "pPillar != NIL";

const char x1_geomPillarSourcePath[32] = "../rg_geom_pillar.euc.c";

/* Both diagonal corners of the test box are given the same fixed local Y;
 * only their X and Z carry the pillar's own half-extents. */
#define RG_GEOM_PILLAR_CORNER_Y 3.0f

/* The pillar's footprint as a 3x3 grid of cells around the box, numbered
 * x cell (low 0, middle 1, high 2) plus 3 per z row (low 0, middle 1, high
 * 2) by _CheckPillarBall. */
enum {
    RG_PILLAR_CELL_NEG_X_NEG_Z_CORNER = 0,
    RG_PILLAR_CELL_NEG_Z_FACE = 1,
    RG_PILLAR_CELL_POS_X_NEG_Z_CORNER = 2,
    RG_PILLAR_CELL_NEG_X_FACE = 3,
    RG_PILLAR_CELL_INSIDE = 4,
    RG_PILLAR_CELL_POS_X_FACE = 5,
    RG_PILLAR_CELL_NEG_X_POS_Z_CORNER = 6,
    RG_PILLAR_CELL_POS_Z_FACE = 7,
    RG_PILLAR_CELL_POS_X_POS_Z_CORNER = 8
};

/*
 * Initialises the pillar: asserts the geometry handle is non-null, then
 * reuses the tray's own initialiser and marks the type as a pillar.
 */
void x1_InitRgGeomPillar(RgGeom *pPillar) {
    if (pPillar == 0) {
        x1_assert_prog(x1_geomPillarAssertPillarNotNil, x1_geomPillarSourcePath, 0x15);
    }
    x1_InitRgGeomTray(pPillar);
    x1_RgGeomSetType(pPillar, RG_GEOM_TYPE_PILLAR);
}

/* Allocates and initialises a tray, then re-tags it as a pillar. */
RgGeom *x1_CreateRgGeomPillar(void) {
    RgGeom *pillar;

    pillar = x1_CreateRgGeomTray();
    x1_RgGeomSetType(pillar, RG_GEOM_TYPE_PILLAR);
    return pillar;
}

/*
 * Tests the point's path this frame, from its old position to its current one,
 * against the pillar's local box. On a hit, maps the contact point back from
 * local to world space.
 */
int x1_RgGeomPillarCheckPoint(RgGeomTray *pillar, RgGeomBall *ball, RgVector contact) {
    static RgVector aFrom;
    static RgVector aTo;
    static RgVector aLeftC;
    static RgVector aRightC;
    RgVector *corners[4];
    int hit;

    x1_vu0_lqc2(31, ball->point.oldPosition);
    x1_vu0_sqc2(31, aFrom);
    x1_vu0_lqc2(31, ball->point.position);
    x1_vu0_sqc2(31, aTo);

    {
        float *inverseLocal = pillar->inverseLocal;

        aTo[3] = 1.0f;
        aFrom[3] = 1.0f;
        x1_XrgApplyVector(aFrom, inverseLocal, aFrom);
        x1_XrgApplyVector(aTo, inverseLocal, aTo);
    }
    aFrom[3] = ball->radius;
    aTo[3] = ball->radius;

    x1_XrgSetVectorXYZ(aLeftC, -pillar->width, RG_GEOM_PILLAR_CORNER_Y, -pillar->height);
    x1_XrgSetVectorXYZ(aRightC, pillar->width, RG_GEOM_PILLAR_CORNER_Y, pillar->height);

    corners[0] = &aLeftC;
    corners[1] = &aRightC;
    corners[2] = &aFrom;
    corners[3] = &aTo;
    hit = CheckBallBoxCollision(contact, corners, 0);

    if (hit != 0) {
        float *local = pillar->local;

        contact[3] = 1.0f;
        x1_vu0_lqc2(2, contact);
        x1_vu0_lqc2(3, local);
        x1_vu0_lqc2(4, x1_offset_const(local, 16));
        x1_vu0_lqc2(5, x1_offset_const(local, 32));
        x1_vu0_lqc2(6, x1_offset_const(local, 48));
        x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 2, X1_LANE_X);
        x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 2, X1_LANE_Y);
        x1_vu0_vmadda_bc(X1_VU0_XYZW, 5, 2, X1_LANE_Z);
        x1_vu0_vmadd_bc(X1_VU0_XYZW, 2, 6, 2, X1_LANE_W);
        x1_vu0_sqc2(2, contact);
    }
    return hit;
}

/* Swaps the two float values that left and right point to. */
static void swapf(float *left, float *right) {
    float value = *left;

    *left = *right;
    *right = value;
}

static int CheckIntersect(const RgVector lineStart, const RgVector lineEnd, const RgVector lower,
                          const RgVector upper) {
    float determinant;
    float lineDz;
    float cross;
    float endX;
    float upperZ;
    float lowerZ;
    float upperX;
    float lowerX;
    float endZ;
    float startZ;
    float originDx;
    float originDz;
    int reverse;
    int result;

    determinant = (upper[0] - lower[0]) * (lineEnd[2] - lineStart[2]);
    cross = (lineEnd[0] - lineStart[0]) * (upper[2] - lower[2]);
    if (determinant == cross) {
        return 0;
    }

    determinant -= cross;
    if (determinant < 0.0f) {
        reverse = 1;
        determinant = -determinant;
    } else {
        reverse = 0;
    }

    endX = lineEnd[0];
    upperZ = upper[2];
    lowerZ = lower[2];
    upperX = upper[0];
    lowerX = lower[0];
    endZ = lineEnd[2];
    startZ = lineStart[2];
    originDx = lower[0] - lineStart[0];
    originDz = lowerZ - startZ;
    lineDz = endZ - startZ;
    cross = originDz * (endX - lineStart[0]) - originDx * lineDz;
    if (reverse) {
        cross = -cross;
    }
    if (cross < 0.0f || determinant < cross) {
        return 0;
    }

    cross = originDz * (upperX - lowerX) - originDx * (upperZ - lowerZ);
    if (reverse) {
        cross = -cross;
    }
    result = 0;
    if (!(cross < 0.0f)) {
        result = 1;
        if (determinant < cross) {
            result = 0;
        }
    }
    return result;
}

static int GetIntersectionPointLineX(float *intersection, const float *line_start, const float *line_end, float x) {
    if (line_start[0] == line_end[0]) {
        *intersection = 0;
        return 0;
    }

    *intersection = (x - line_start[0]) / (line_end[0] - line_start[0]);
    return 1;
}

static int GetIntersectionPointLineZ(float *intersection, const RgVector lineStart, const RgVector lineEnd, float z) {
    if (lineStart[2] == lineEnd[2]) {
        *intersection = 0.0f;
        return 0;
    }

    *intersection = (z - lineStart[2]) / (lineEnd[2] - lineStart[2]);
    return 1;
}

/* Returns the sign of the cross product of the XZ directions p0->p1 and p2->p3, or 0 when it is zero. */
static int CheckSlope(const RgVector p0, const RgVector p1, const RgVector p2, const RgVector p3) {
    float cross = (p1[0] - p0[0]) * (p3[2] - p2[2]) - (p1[2] - p0[2]) * (p3[0] - p2[0]);

    if (cross == 0.0f) {
        return 0;
    }
    if (cross > 0.0f) {
        return 1;
    }
    return -1;
}

/* Returns 1 when point lies strictly inside the XZ extent of the box from lower to upper. */
static int CheckInBox(const RgVector point, const RgVector lower, const RgVector upper) {
    if (point[0] < upper[0] && lower[0] < point[0] && point[2] < upper[2] && lower[2] < point[2]) {
        return 1;
    }
    return 0;
}

/* Which side of the test box the segment start lies on, and whether the hit
 * is on a Z face. */
enum { RG_SIDE_Z_LOW = 1, RG_SIDE_Z_HIGH = 2, RG_SIDE_X_LOW = 4, RG_SIDE_X_HIGH = 8, RG_SIDE_HIT_Z = 16 };

/* The 16 bytes after the two bounds corners are never accessed by CheckBallBoxCollision. */
typedef struct RgBoundsFrame {
    RgVector bounds[2];
    unsigned char unmodeled_20[16];
} RgBoundsFrame;

/*
 * Tests segment corners[2]-corners[3] against the box spanned by corners[0] and
 * corners[1], grown by the radius in corners[2][3]. Returns 1 on a hit, 0 otherwise;
 * a hit writes the contact point to contact when it is non-null.
 */
static int CheckBallBoxCollision(RgVector contact, RgVector *corners[4], int flag) {
    RgBoundsFrame frame;
    float *cornerA = corners[0][0];
    float *cornerB = corners[1][0];
    float fraction;
    int side;
    int slope;
    int intersection;

    fraction = corners[2][0][3];
    if (cornerA[0] > cornerB[0]) {
        frame.bounds[1][0] = cornerA[0] + fraction;
        frame.bounds[0][0] = cornerB[0] - fraction;
    } else {
        frame.bounds[1][0] = cornerB[0] + fraction;
        frame.bounds[0][0] = cornerA[0] - fraction;
    }
    if (cornerA[2] > cornerB[2]) {
        frame.bounds[1][2] = cornerA[2] + fraction;
        frame.bounds[0][2] = cornerB[2] - fraction;
    } else {
        frame.bounds[1][2] = cornerB[2] + fraction;
        frame.bounds[0][2] = cornerA[2] - fraction;
    }

    if (CheckInBox(corners[2][0], frame.bounds[0], frame.bounds[1])) {
        if (contact) {
            x1_vu0_lqc2(31, corners[2][0]);
            x1_vu0_sqc2(31, contact);
        }
        return 1;
    }
    if (!CheckInBox(corners[3][0], frame.bounds[0], frame.bounds[1]) &&
        !CheckIntersect(corners[2][0], corners[3][0], frame.bounds[0], frame.bounds[1])) {
        swapf(&frame.bounds[0][0], &frame.bounds[1][0]);
        if (!CheckIntersect(corners[2][0], corners[3][0], frame.bounds[0], frame.bounds[1])) {
            return 0;
        }
        swapf(&frame.bounds[0][0], &frame.bounds[1][0]);
    }

    side = 0;
    if (corners[2][0][2] <= frame.bounds[0][2]) {
        side = RG_SIDE_Z_LOW;
    } else if (frame.bounds[1][2] <= corners[2][0][2]) {
        side = RG_SIDE_Z_HIGH;
    }
    if (corners[2][0][0] <= frame.bounds[0][0]) {
        side |= RG_SIDE_X_LOW;
    } else if (frame.bounds[1][0] <= corners[2][0][0]) {
        side |= RG_SIDE_X_HIGH;
    }

    switch (side) {
    case RG_SIDE_Z_LOW:
        intersection = GetIntersectionPointLineZ(&fraction, corners[2][0], corners[3][0], frame.bounds[0][2]);
        if (!intersection) {
            return intersection;
        }
        side |= RG_SIDE_HIT_Z;
        break;
    case RG_SIDE_Z_HIGH:
        intersection = GetIntersectionPointLineZ(&fraction, corners[2][0], corners[3][0], frame.bounds[1][2]);
        if (!intersection) {
            return intersection;
        }
        side |= RG_SIDE_HIT_Z;
        break;
    case RG_SIDE_X_LOW:
        if (!GetIntersectionPointLineX(&fraction, corners[2][0], corners[3][0], frame.bounds[0][0])) {
            return 0;
        }
        break;
    case RG_SIDE_X_HIGH:
        if (!GetIntersectionPointLineX(&fraction, corners[2][0], corners[3][0], frame.bounds[1][0])) {
            return 0;
        }
        break;
    case RG_SIDE_X_LOW | RG_SIDE_Z_LOW:
        slope = CheckSlope(corners[2][0], corners[3][0], corners[2][0], frame.bounds[0]);
        if (slope != -1) {
            if (slope != 1) {
                return 0;
            }
            intersection = GetIntersectionPointLineZ(&fraction, corners[2][0], corners[3][0], frame.bounds[0][2]);
            if (!intersection) {
                return intersection;
            }
            side |= RG_SIDE_HIT_Z;
        } else {
            if (!GetIntersectionPointLineX(&fraction, corners[2][0], corners[3][0], frame.bounds[0][0])) {
                return 0;
            }
        }
        break;
    case RG_SIDE_X_LOW | RG_SIDE_Z_HIGH:
        swapf(&frame.bounds[0][2], &frame.bounds[1][2]);
        slope = CheckSlope(corners[2][0], corners[3][0], corners[2][0], frame.bounds[1]);
        if (slope != -1) {
            if (slope != 1) {
                return 0;
            }
            if (!GetIntersectionPointLineX(&fraction, corners[2][0], corners[3][0], frame.bounds[0][0])) {
                return 0;
            }
        } else {
            intersection = GetIntersectionPointLineZ(&fraction, corners[2][0], corners[3][0], frame.bounds[0][2]);
            if (!intersection) {
                return intersection;
            }
            side |= RG_SIDE_HIT_Z;
        }
        swapf(&frame.bounds[0][2], &frame.bounds[1][2]);
        break;
    case RG_SIDE_X_HIGH | RG_SIDE_Z_LOW:
        swapf(&frame.bounds[0][0], &frame.bounds[1][0]);
        slope = CheckSlope(corners[2][0], corners[3][0], corners[2][0], frame.bounds[0]);
        if (slope != -1) {
            if (slope != 1) {
                return 0;
            }
            if (!GetIntersectionPointLineX(&fraction, corners[2][0], corners[3][0], frame.bounds[0][0])) {
                return 0;
            }
        } else {
            intersection = GetIntersectionPointLineZ(&fraction, corners[2][0], corners[3][0], frame.bounds[0][2]);
            if (!intersection) {
                return intersection;
            }
            side |= RG_SIDE_HIT_Z;
        }
        swapf(&frame.bounds[0][0], &frame.bounds[1][0]);
        break;
    case RG_SIDE_X_HIGH | RG_SIDE_Z_HIGH:
        slope = CheckSlope(corners[2][0], corners[3][0], corners[2][0], frame.bounds[1]);
        if (slope != -1) {
            if (slope != 1) {
                return 0;
            }
            intersection = GetIntersectionPointLineZ(&fraction, corners[2][0], corners[3][0], frame.bounds[1][2]);
            if (!intersection) {
                return intersection;
            }
            side |= RG_SIDE_HIT_Z;
        } else {
            if (!GetIntersectionPointLineX(&fraction, corners[2][0], corners[3][0], frame.bounds[1][0])) {
                return 0;
            }
        }
        break;
    default: return 0;
    }

    if (contact) {
        fraction -= 0.001f;
        switch (flag) {
        case 0:
        default:
            contact[0] = (corners[3][0][0] - corners[2][0][0]) * fraction + corners[2][0][0];
            contact[1] = (corners[3][0][1] - corners[2][0][1]) * fraction + corners[2][0][1];
            contact[2] = (corners[3][0][2] - corners[2][0][2]) * fraction + corners[2][0][2];
            break;
        case 1:
            if (side & RG_SIDE_HIT_Z) {
                contact[0] = corners[3][0][0];
                contact[2] = (corners[3][0][2] - corners[2][0][2]) * fraction + corners[2][0][2];
            } else {
                contact[0] = (corners[3][0][0] - corners[2][0][0]) * fraction + corners[2][0][0];
                contact[2] = corners[3][0][2];
            }
            contact[1] = (corners[3][0][1] - corners[2][0][1]) * fraction + corners[2][0][1];
            break;
        }
    }
    return 1;
}

/* Tests a ball against the pillar. On a hit, writes the world-space contact, normal and correction to
 * worldResults[0..2]. */
int x1_RgGeomPillarCheckBall(RgGeomTray *pillar, RgGeomBall *ball, RgVector worldResults[3]) {
    RgVector localPosition;
    RgVector localNormal;
    RgVector localContact;
    RgVector localCorrection;
    int hit;

    /* Maps the ball position into the pillar's local space. */
    x1_vu0_lqc2(2, ball->point.position);
    x1_vu0_lqc2(3, pillar->inverseLocal);
    x1_vu0_lqc2(4, x1_offset_const(pillar->inverseLocal, 16));
    x1_vu0_lqc2(5, x1_offset_const(pillar->inverseLocal, 32));
    x1_vu0_lqc2(6, x1_offset_const(pillar->inverseLocal, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 2, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 2, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 5, 2, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 2, 6, 2, X1_LANE_W);
    x1_vu0_sqc2(2, localPosition);

    hit = _CheckPillarBall(localPosition, localNormal, localContact, localCorrection, pillar->width, pillar->height,
                           ball->radius);
    if (hit == 0) {
        return hit;
    }

    /* On a hit, maps the contact point, normal and correction back to world space. */
    x1_vu0_lqc2(2, localContact);
    x1_vu0_lqc2(3, pillar->local);
    x1_vu0_lqc2(4, x1_offset_const(pillar->local, 16));
    x1_vu0_lqc2(5, x1_offset_const(pillar->local, 32));
    x1_vu0_lqc2(6, x1_offset_const(pillar->local, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 2, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 2, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 5, 2, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 2, 6, 2, X1_LANE_W);
    x1_vu0_sqc2(2, worldResults[0]);
    x1_vu0_lqc2(2, localNormal);
    x1_vu0_lqc2(3, pillar->local);
    x1_vu0_lqc2(4, x1_offset_const(pillar->local, 16));
    x1_vu0_lqc2(5, x1_offset_const(pillar->local, 32));
    x1_vu0_lqc2(6, x1_offset_const(pillar->local, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 2, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 2, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 5, 2, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 2, 6, 2, X1_LANE_W);
    x1_vu0_sqc2(2, worldResults[1]);
    localCorrection[3] = 0.0f;
    x1_vu0_lqc2(2, localCorrection);
    x1_vu0_lqc2(3, pillar->local);
    x1_vu0_lqc2(4, x1_offset_const(pillar->local, 16));
    x1_vu0_lqc2(5, x1_offset_const(pillar->local, 32));
    x1_vu0_lqc2(6, x1_offset_const(pillar->local, 48));
    x1_vu0_vmula_bc(X1_VU0_XYZW, 3, 2, X1_LANE_X);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 4, 2, X1_LANE_Y);
    x1_vu0_vmadda_bc(X1_VU0_XYZW, 5, 2, X1_LANE_Z);
    x1_vu0_vmadd_bc(X1_VU0_XYZW, 2, 6, 2, X1_LANE_W);
    x1_vu0_sqc2(2, worldResults[2]);
    return hit;
}

/* Pushes the local normal out of a box corner by the scaled corner offset. */
static inline void _AddCornerOffset(RgVector localNormal, RgVector cornerOffset) {
    x1_vu0_lqc2(30, localNormal);
    x1_vu0_lqc2(31, cornerOffset);
    x1_vu0_vadd(X1_VU0_XYZW, 30, 30, 31);
    x1_vu0_sqc2(30, localNormal);
}

/* Copies the corner probe point into the contact vector. */
static inline void _CopyContact(RgVector localContact, RgVector probe) {
    x1_vu0_lqc2(31, probe);
    x1_vu0_sqc2(31, localContact);
}

/*
 * Tests the ball centre in local space against the pillar faces and corners.
 * On a hit, pushes localNormal out of the pillar, sets localContact and fills
 * localCorrection with the push direction.
 */
static int _CheckPillarBall(const RgVector localPosition, RgVector localNormal, RgVector localContact,
                            RgVector localCorrection, float halfWidth, float halfDepth, float radius) {
    RgVector probe;
    RgVector cornerOffsets[4];
    float x;
    float z;
    float negHalfWidth;
    float negHalfDepth;
    float faceDistance;
    float cornerDistance;
    int cell;
    unsigned int sector;
    int hit = 0;

    x1_vu0_lqc2(31, localPosition);
    x1_vu0_sqc2(31, localNormal);
    x1_vu0_lqc2(31, localPosition);
    x1_vu0_sqc2(31, localContact);
    x1_vu0_lqc2(31, localPosition);
    x1_vu0_sqc2(31, probe);
    localCorrection[0] = localCorrection[1] = localCorrection[2] = localCorrection[3] = 0.0f;

    /* Classifies the centre into one of the nine cells around the box (see the enum above). */
    negHalfWidth = -halfWidth;
    x = localNormal[0];
    if (x < negHalfWidth) {
        cell = 0;
    } else if (halfWidth < x) {
        cell = 2;
    } else {
        cell = 1;
    }

    negHalfDepth = -halfDepth;
    z = localNormal[2];
    if (!(z < negHalfDepth)) {
        if (halfDepth < z) {
            cell += 6;
        } else {
            cell += 3;
        }
    }

    /* Face cells push the normal out along one axis, corner cells along the corner offset, and the inside cell along
     * the nearest face. */
    switch (cell) {
    case RG_PILLAR_CELL_NEG_Z_FACE:
        faceDistance = negHalfDepth - z;
        hit = faceDistance < radius;
        if (hit) {
            float penetration = radius - faceDistance;
            localNormal[2] = z - penetration;
            localContact[2] = negHalfDepth;
            localCorrection[2] = -1.0f;
        }
        break;

    case RG_PILLAR_CELL_NEG_X_FACE:
        faceDistance = negHalfWidth - x;
        hit = faceDistance < radius;
        if (hit) {
            float penetration = radius - faceDistance;
            localNormal[0] = x - penetration;
            localContact[0] = negHalfWidth;
            localCorrection[0] = -1.0f;
        }
        break;

    case RG_PILLAR_CELL_POS_X_FACE:
        faceDistance = x - halfWidth;
        hit = faceDistance < radius;
        if (hit) {
            float penetration = radius - faceDistance;
            localNormal[0] = x + penetration;
            localContact[0] = halfWidth;
            localCorrection[0] = 1.0f;
        }
        break;

    case RG_PILLAR_CELL_POS_Z_FACE:
        faceDistance = z - halfDepth;
        hit = faceDistance < radius;
        if (hit) {
            float penetration = radius - faceDistance;
            localNormal[2] = z + penetration;
            localContact[2] = halfDepth;
            localCorrection[2] = 1.0f;
        }
        break;

    case RG_PILLAR_CELL_NEG_X_NEG_Z_CORNER: {
        float *cornerOffset = cornerOffsets[0];

        probe[0] = negHalfWidth;
        probe[2] = negHalfDepth;
        x1_vu0_lqc2(30, localNormal);
        x1_vu0_lqc2(31, probe);
        x1_vu0_vsub(X1_VU0_XYZW, 30, 30, 31);
        x1_vu0_sqc2(30, cornerOffset);
        cornerOffsets[0][1] = 0.0f;
        cornerDistance = x1_XrgNormalizeVector(localCorrection, cornerOffset);
        if (cornerDistance < radius) {
            float penetration = radius - cornerDistance;

            cornerOffsets[0][0] = localCorrection[0] * penetration;
            cornerOffsets[0][1] = localCorrection[1] * penetration;
            cornerOffsets[0][2] = localCorrection[2] * penetration;
            cornerOffsets[0][3] = localCorrection[3] * penetration;
            _AddCornerOffset(localNormal, cornerOffset);
            hit = 1;
        } else {
            hit = 0;
        }
        _CopyContact(localContact, probe);
        break;
    }

    case RG_PILLAR_CELL_POS_X_NEG_Z_CORNER: {
        float *cornerOffset = cornerOffsets[1];

        probe[0] = halfWidth;
        probe[2] = negHalfDepth;
        x1_vu0_lqc2(30, localNormal);
        x1_vu0_lqc2(31, probe);
        x1_vu0_vsub(X1_VU0_XYZW, 30, 30, 31);
        x1_vu0_sqc2(30, cornerOffset);
        cornerOffsets[1][1] = 0.0f;
        cornerDistance = x1_XrgNormalizeVector(localCorrection, cornerOffset);
        if (cornerDistance < radius) {
            float penetration = radius - cornerDistance;

            cornerOffsets[1][0] = localCorrection[0] * penetration;
            cornerOffsets[1][1] = localCorrection[1] * penetration;
            cornerOffsets[1][2] = localCorrection[2] * penetration;
            cornerOffsets[1][3] = localCorrection[3] * penetration;
            _AddCornerOffset(localNormal, cornerOffset);
            hit = 1;
        } else {
            hit = 0;
        }
        _CopyContact(localContact, probe);
        break;
    }

    case RG_PILLAR_CELL_NEG_X_POS_Z_CORNER: {
        float *cornerOffset = cornerOffsets[2];

        probe[0] = negHalfWidth;
        probe[2] = halfDepth;
        x1_vu0_lqc2(30, localNormal);
        x1_vu0_lqc2(31, probe);
        x1_vu0_vsub(X1_VU0_XYZW, 30, 30, 31);
        x1_vu0_sqc2(30, cornerOffset);
        cornerOffsets[2][1] = 0.0f;
        cornerDistance = x1_XrgNormalizeVector(localCorrection, cornerOffset);
        if (cornerDistance < radius) {
            float penetration = radius - cornerDistance;

            cornerOffsets[2][0] = localCorrection[0] * penetration;
            cornerOffsets[2][1] = localCorrection[1] * penetration;
            cornerOffsets[2][2] = localCorrection[2] * penetration;
            cornerOffsets[2][3] = localCorrection[3] * penetration;
            _AddCornerOffset(localNormal, cornerOffset);
            hit = 1;
        } else {
            hit = 0;
        }
        _CopyContact(localContact, probe);
        break;
    }

    case RG_PILLAR_CELL_POS_X_POS_Z_CORNER: {
        float *cornerOffset = cornerOffsets[3];

        probe[0] = halfWidth;
        probe[2] = halfDepth;
        x1_vu0_lqc2(30, localNormal);
        x1_vu0_lqc2(31, probe);
        x1_vu0_vsub(X1_VU0_XYZW, 30, 30, 31);
        x1_vu0_sqc2(30, cornerOffset);
        cornerOffsets[3][1] = 0.0f;
        cornerDistance = x1_XrgNormalizeVector(localCorrection, cornerOffset);
        if (cornerDistance < radius) {
            float penetration = radius - cornerDistance;

            cornerOffsets[3][0] = localCorrection[0] * penetration;
            cornerOffsets[3][1] = localCorrection[1] * penetration;
            cornerOffsets[3][2] = localCorrection[2] * penetration;
            cornerOffsets[3][3] = localCorrection[3] * penetration;
            _AddCornerOffset(localNormal, cornerOffset);
            hit = 1;
        } else {
            hit = 0;
        }
        _CopyContact(localContact, probe);
        break;
    }

    case RG_PILLAR_CELL_INSIDE:
        sector = (z <= -x) ? 0 : 1;
        if (!(z <= x)) {
            sector += 2;
        }
        hit = 1;
        switch (sector) {
        case 0:
            localNormal[2] = negHalfDepth - radius;
            localContact[2] = negHalfDepth;
            localCorrection[2] = -1.0f;
            break;
        case 1:
            localNormal[0] = halfWidth + radius;
            localContact[0] = halfWidth;
            localCorrection[0] = 1.0f;
            break;
        case 2:
            localNormal[0] = negHalfWidth - radius;
            localContact[0] = negHalfWidth;
            localCorrection[0] = -1.0f;
            break;
        case 3:
            localNormal[2] = halfDepth + radius;
            localContact[2] = halfDepth;
            localCorrection[2] = 1.0f;
            break;
        }
        break;
    }

    return hit;
}
