/*
 * OV12 original TU 53: 0x00a2ca28..0x00a2d290 (7 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_geom.h"
#include "ov12/rg_geom_ball.h"
#include "ov12/rg_geom_point.h"
#include "ov12/rg_heap.h"
#include "ov12/xrg_rand_int.h"

/* Assert message and source path for the assert_prog calls in this file. */
const char x1_geomBallAssertBallNotNil[16] = "pBall != NIL";

/* A ball whose squared motion this frame is below this is treated as at rest
 * by RgGeomBallCheckBall. */
#define RG_GEOM_BALL_MIN_MOTION_SQ 0.005f

const char x1_geomBallSourcePath[24] = "../rg_geom_ball.euc.c";

/* Initializes the point part, sets the ball geom type and pass-time method,
 * and stores the radius. */
void x1_InitRgGeomBall(RgGeomBall *pBall, float radius, float weight) {
    if (pBall == 0) {
        x1_assert_prog(x1_geomBallAssertBallNotNil, x1_geomBallSourcePath, 20);
    }
    x1_InitRgGeomPoint(&pBall->point, weight);
    x1_RgGeomSetType(&pBall->point.geom, RG_GEOM_TYPE_BALL);
    x1_RgGeomSetPassTimeMeshod(&pBall->point.geom, (RgGeomPassTimeMethod)x1_RgGeomBallPassTime);
    pBall->radius = radius;
}

/* Allocates a ball from the heap and initializes it. */
RgGeomBall *x1_CreateRgGeomBall(float radius, float weight) {
    RgGeomBall *pBall;

    pBall = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGeomBall), x1_geomBallSourcePath, 32);
    if (pBall == 0) {
        x1_assert_prog(x1_geomBallAssertBallNotNil, x1_geomBallSourcePath, 33);
    }
    x1_InitRgGeomBall(pBall, radius, weight);
    return pBall;
}

void x1_RgGeomBallSetRadius(RgGeomBall *pBall, float radius) {
    if (pBall == 0) {
        x1_assert_prog(x1_geomBallAssertBallNotNil, x1_geomBallSourcePath, 44);
    }
    pBall->radius = radius;
}

float x1_RgGeomBallGetRadius(RgGeomBall *pBall) {
    if (pBall == 0) {
        x1_assert_prog(x1_geomBallAssertBallNotNil, x1_geomBallSourcePath, 53);
    }
    return pBall->radius;
}

void x1_RgGeomBallPassTime(RgGeomBall *pBall, float deltaTime) {
    if (pBall == 0) {
        x1_assert_prog(x1_geomBallAssertBallNotNil, x1_geomBallSourcePath, 61);
    }
    x1_RgGeomPointPassTime(&pBall->point, deltaTime);
}

/* Swept test for two moving balls over this frame. Fills the contact points
 * and penetration vector and returns 1 when the balls overlap. */
int x1_RgGeomBallCheckBall(RgGeomBall *ball1, RgGeomBall *ball2, RgGeomBallContact *contact) {
    RgVector motionNormal;
    RgVector motion1;
    RgVector motion2;
    RgVector oldPosition1;
    RgVector oldPosition2;
    RgVector startOffset;
    float speedSq1;
    float speedSq2;
    float overlap;
    float s;
    float t;

    __asm__ __volatile__("lqc2 $vf31, 0(%1)\n\t"
                         "sqc2 $vf31, 0(%0)\n\t"
                         :
                         : "r"(oldPosition1), "r"(ball1->point.oldPosition)
                         : "memory");
    __asm__ __volatile__("lqc2 $vf31, 0(%1)\n\t"
                         "sqc2 $vf31, 0(%0)\n\t"
                         :
                         : "r"(oldPosition2), "r"(ball2->point.oldPosition)
                         : "memory");
    __asm__ __volatile__("lqc2 $vf30, 0(%1)\n\t"
                         "lqc2 $vf31, 0(%2)\n\t"
                         "vsub.xyzw $vf30, $vf30, $vf31\n\t"
                         "sqc2 $vf30, 0(%0)\n\t"
                         :
                         : "r"(motion1), "r"(ball1->point.position), "r"(oldPosition1)
                         : "memory");
    __asm__ __volatile__("lqc2 $vf30, 0(%1)\n\t"
                         "lqc2 $vf31, 0(%2)\n\t"
                         "vsub.xyzw $vf30, $vf30, $vf31\n\t"
                         "sqc2 $vf30, 0(%0)\n\t"
                         :
                         : "r"(motion2), "r"(ball2->point.position), "r"(oldPosition2)
                         : "memory", "$2");
    __asm__ __volatile__("lqc2 $vf30, 0(%1)\n\t"
                         "lqc2 $vf31, 0(%2)\n\t"
                         "vsub.xyzw $vf30, $vf30, $vf31\n\t"
                         "sqc2 $vf30, 0(%0)\n\t"
                         :
                         : "r"(startOffset), "r"(oldPosition1), "r"(oldPosition2)
                         : "memory");
    /* The outer product of the two motions is computed and stored, and
       nothing reads it back. */
    __asm__ __volatile__("lqc2 $vf30, 0(%1)\n\t"
                         "lqc2 $vf31, 0(%2)\n\t"
                         "vopmula.xyz ACC, vf30, vf31\n\t"
                         "vopmsub.xyz vf30, vf31, vf30\n\t"
                         "sqc2 $vf30, 0(%0)\n\t"
                         :
                         : "r"(motionNormal), "r"(motion1), "r"(motion2)
                         : "memory");

    speedSq1 = motion1[0] * motion1[0] + motion1[1] * motion1[1] + motion1[2] * motion1[2];
    speedSq2 = motion2[0] * motion2[0] + motion2[1] * motion2[1] + motion2[2] * motion2[2];

    /* Both balls move: find the closest-approach parameters s and t along
       each motion, clamped to [0, 1]. */
    if (RG_GEOM_BALL_MIN_MOTION_SQ <= speedSq1 && RG_GEOM_BALL_MIN_MOTION_SQ <= speedSq2) {
        float one = 1.0f;
        float offsetDot1 = startOffset[0] * motion1[0] + startOffset[1] * motion1[1] + startOffset[2] * motion1[2];
        float offsetDot2 = startOffset[0] * motion2[0] + startOffset[1] * motion2[1] + startOffset[2] * motion2[2];
        float dot12 = motion1[0] * motion2[0] + motion1[1] * motion2[1] + motion1[2] * motion2[2];
        float numerator = offsetDot2 * dot12 - speedSq2 * offsetDot1;
        s = numerator / (speedSq1 * speedSq2 - dot12 * dot12);
        t = (s * dot12 + offsetDot2) / speedSq2;
        if (s < 0.0f) {
            s = 0.0f;
        } else if (one < s) {
            s = one;
        }
        {
            float oneT = 1.0f;

            if (t < 0.0f) {
                t = 0.0f;
            } else if (oneT < t) {
                t = oneT;
            }
        }

        motion1[0] *= s;
        motion1[1] *= s;
        motion1[2] *= s;
        motion1[3] *= s;
        __asm__ __volatile__("lqc2 $vf30, 0(%0)\n\t"
                             "lqc2 $vf31, 0(%1)\n\t"
                             "vadd.xyzw $vf30, $vf30, $vf31\n\t"
                             "sqc2 $vf30, 0(%1)\n\t"
                             :
                             : "r"(motion1), "r"(oldPosition1)
                             : "memory");
        motion2[0] *= t;
        motion2[1] *= t;
        motion2[2] *= t;
        motion2[3] *= t;
        __asm__ __volatile__("lqc2 $vf30, 0(%0)\n\t"
                             "lqc2 $vf31, 0(%1)\n\t"
                             "vadd.xyzw $vf30, $vf30, $vf31\n\t"
                             "sqc2 $vf30, 0(%1)\n\t"
                             :
                             : "r"(motion2), "r"(oldPosition2)
                             : "memory");
        __asm__ __volatile__("lqc2 $vf30, 0(%1)\n\t"
                             "lqc2 $vf31, 0(%2)\n\t"
                             "vsub.xyzw $vf30, $vf30, $vf31\n\t"
                             "sqc2 $vf30, 0(%0)\n\t"
                             :
                             : "r"(motion1), "r"(oldPosition1), "r"(oldPosition2)
                             : "memory");
        __asm__ __volatile__("lqc2 $vf31, 0(%1)\n\t"
                             "sqc2 $vf31, 0(%0)\n\t"
                             :
                             : "r"(contact->position1), "r"(oldPosition1)
                             : "memory");
        __asm__ __volatile__("lqc2 $vf31, 0(%1)\n\t"
                             "sqc2 $vf31, 0(%0)\n\t"
                             :
                             : "r"(contact->position2), "r"(oldPosition2)
                             : "memory");
        __asm__ __volatile__("lqc2 $vf31, 0(%1)\n\t"
                             "sqc2 $vf31, 0(%0)\n\t"
                             :
                             : "r"(contact->penetration), "r"(motion1)
                             : "memory");
        contact->distance = x1_XrgLengthVector(motion1);
    } else if (RG_GEOM_BALL_MIN_MOTION_SQ <= speedSq1) {
        /* Only ball 1 moves: project ball 2's position onto its path. */
        RgVector closest;
        float one = 1.0f;
        float *position2 = ball2->point.position;
        s = ((position2[0] * motion1[0] + position2[1] * motion1[1] + position2[2] * motion1[2]) -
             (oldPosition1[0] * motion1[0] + oldPosition1[1] * motion1[1] + oldPosition1[2] * motion1[2])) /
            speedSq1;
        if (s < 0.0f) {
            s = 0.0f;
        } else if (one < s) {
            s = one;
        }

        closest[0] = motion1[0] * s;
        closest[1] = motion1[1] * s;
        closest[2] = motion1[2] * s;
        closest[3] = motion1[3] * s;
        __asm__ __volatile__("lqc2 $vf30, 0(%0)\n\t"
                             "lqc2 $vf31, 0(%1)\n\t"
                             "vadd.xyzw $vf30, $vf30, $vf31\n\t"
                             "sqc2 $vf30, 0(%0)\n\t"
                             :
                             : "r"(closest), "r"(oldPosition1)
                             : "memory");
        __asm__ __volatile__("lqc2 $vf31, 0(%1)\n\t"
                             "sqc2 $vf31, 0(%0)\n\t"
                             :
                             : "r"(contact->position1), "r"(closest)
                             : "memory");
        __asm__ __volatile__("lqc2 $vf31, 0(%1)\n\t"
                             "sqc2 $vf31, 0(%0)\n\t"
                             :
                             : "r"(contact->position2), "r"(ball2->point.position)
                             : "memory");
        __asm__ __volatile__("lqc2 $vf30, 0(%0)\n\t"
                             "lqc2 $vf31, 0(%1)\n\t"
                             "vsub.xyzw $vf30, $vf30, $vf31\n\t"
                             "sqc2 $vf30, 0(%0)\n\t"
                             :
                             : "r"(closest), "r"(ball2->point.position)
                             : "memory");
        contact->distance = x1_XrgLengthVector(closest);
        __asm__ __volatile__("lqc2 $vf31, 0(%1)\n\t"
                             "sqc2 $vf31, 0(%0)\n\t"
                             :
                             : "r"(contact->penetration), "r"(closest)
                             : "memory");
    } else if (RG_GEOM_BALL_MIN_MOTION_SQ <= speedSq2) {
        /* Only ball 2 moves: project ball 1's position onto its path. */
        RgVector closest;
        float one = 1.0f;
        float *position1 = ball1->point.position;
        s = ((position1[0] * motion2[0] + position1[1] * motion2[1] + position1[2] * motion2[2]) -
             (oldPosition2[0] * motion2[0] + oldPosition2[1] * motion2[1] + oldPosition2[2] * motion2[2])) /
            speedSq2;
        if (s < 0.0f) {
            s = 0.0f;
        } else if (one < s) {
            s = one;
        }

        closest[0] = motion2[0] * s;
        closest[1] = motion2[1] * s;
        closest[2] = motion2[2] * s;
        closest[3] = motion2[3] * s;
        __asm__ __volatile__("lqc2 $vf30, 0(%0)\n\t"
                             "lqc2 $vf31, 0(%1)\n\t"
                             "vadd.xyzw $vf30, $vf30, $vf31\n\t"
                             "sqc2 $vf30, 0(%0)\n\t"
                             :
                             : "r"(closest), "r"(oldPosition2)
                             : "memory");
        __asm__ __volatile__("lqc2 $vf31, 0(%1)\n\t"
                             "sqc2 $vf31, 0(%0)\n\t"
                             :
                             : "r"(contact->position1), "r"(ball1->point.position)
                             : "memory");
        __asm__ __volatile__("lqc2 $vf31, 0(%1)\n\t"
                             "sqc2 $vf31, 0(%0)\n\t"
                             :
                             : "r"(contact->position2), "r"(closest)
                             : "memory");
        __asm__ __volatile__("lqc2 $vf30, 0(%0)\n\t"
                             "lqc2 $vf31, 0(%1)\n\t"
                             "vsub.xyzw $vf30, $vf30, $vf31\n\t"
                             "sqc2 $vf30, 0(%0)\n\t"
                             :
                             : "r"(closest), "r"(ball1->point.position)
                             : "memory");
        contact->distance = x1_XrgLengthVector(closest);
        x1_XrgNegateVector(contact->penetration, closest);
    } else {
        __asm__ __volatile__("lqc2 $vf31, 0(%1)\n\t"
                             "sqc2 $vf31, 0(%0)\n\t"
                             :
                             : "r"(contact->position1), "r"(ball1->point.position)
                             : "memory");
        __asm__ __volatile__("lqc2 $vf31, 0(%1)\n\t"
                             "sqc2 $vf31, 0(%0)\n\t"
                             :
                             : "r"(contact->position2), "r"(ball2->point.position)
                             : "memory");
        __asm__ __volatile__("lqc2 $vf31, 0(%1)\n\t"
                             "sqc2 $vf31, 0(%0)\n\t"
                             :
                             : "r"(contact->penetration), "r"(startOffset)
                             : "memory");
        contact->distance = x1_XrgLengthVector(startOffset);
    }

    /* Overlap of the two radii at the contact distance; the penetration vector
       is the normalized motion of ball 1 scaled by the overlap. */
    overlap = ball1->radius + ball2->radius - contact->distance;
    if (0.0f < overlap) {
        float *penetration = contact->penetration;
        x1_XrgNormalizeVector(motion1, penetration);
        penetration[0] = motion1[0] * overlap;
        penetration[1] = motion1[1] * overlap;
        penetration[2] = motion1[2] * overlap;
        penetration[3] = motion1[3] * overlap;
        return 1;
    }
    return 0;
}

/* Static distance test between two balls. On overlap, stores the penetration
 * vector and the contact positions and returns 1. */
int x1_RgGeomBallCheckBallDist(RgGeomBall *ball1, RgGeomBall *ball2, RgGeomBallContact *contact) {
    RgVector direction;
    float radius_sum;
    float penetration;
    RgVector *penetration_vector;

    /* The position begins at byte 0x20 in the point body of each ball.
       Both operands are loaded before the difference overwrites VF30. */
    __asm__ __volatile__("lqc2 $vf30, 0(%0)\n\t"
                         "lqc2 $vf31, 0(%1)\n\t"
                         "vsub.xyzw $vf30, $vf30, $vf31\n\t"
                         "sqc2 $vf30, 0(%2)"
                         :
                         : "r"(ball1->point.position), "r"(ball2->point.position), "r"(direction)
                         : "memory");
    {
        float distance = x1_XrgNormalizeVector(direction, direction);

        radius_sum = ball1->radius + ball2->radius;
        if (distance < radius_sum) {
            penetration = radius_sum - distance;
            penetration_vector = &contact->penetration;
            (*penetration_vector)[1] = direction[1] * penetration;
            (*penetration_vector)[0] = direction[0] * penetration;
            do {
                (*penetration_vector)[2] = direction[2] * penetration;
            } while (0);
            do {
                (*penetration_vector)[3] = direction[3] * penetration;
            } while (0);
            __asm__ __volatile__("lqc2 $vf31, 0(%0)\n\t"
                                 "sqc2 $vf31, 0(%1)"
                                 :
                                 : "r"(ball1->point.position), "r"(contact->position1)
                                 : "memory");
            __asm__ __volatile__("lqc2 $vf31, 0(%0)\n\t"
                                 "sqc2 $vf31, 0(%1)"
                                 :
                                 : "r"(ball2->point.position), "r"(contact->position2)
                                 : "memory");
            contact->distance = distance;
            return 1;
        }
    }
    return 0;
}
