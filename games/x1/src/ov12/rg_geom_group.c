/*
 * OV12 original TU 59: 0x00a303a8..0x00a31150 (28 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_game_collision.h"
#include "ov12/rg_geom.h"
#include "ov12/rg_geom_ball.h"
#include "ov12/rg_geom_collision.h"
#include "ov12/rg_geom_group.h"
#include "ov12/rg_geom_point.h"
#include "ov12/rg_geom_poly.h"
#include "ov12/rg_geom_pillar.h"
#include "ov12/rg_geom_robot.h"
#include "ov12/rg_geom_tray.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_vector.h"

/*
 * The geometries a group creates are allocated larger than their plain kind:
 * the RgGeomGroup that owns the object is appended, so the destructor can
 * remove it from its group's list.
 */
typedef struct RgGeomGroupPoint {
    RgGeomPoint point;
    RgGeomGroup *group;
    unsigned char unmodeled_74[0x0c];
} RgGeomGroupPoint;

typedef struct RgGeomGroupBall {
    RgGeomBall ball;
    RgGeomGroup *group;
    unsigned char unmodeled_84[0x0c];
} RgGeomGroupBall;

typedef struct RgGeomGroupRobot {
    RgGeomRobot robot;
    RgGeomGroup *group;
    unsigned char unmodeled_a4[0x0c];
} RgGeomGroupRobot;

typedef struct RgGeomGroupPoly {
    RgGeomPoly poly;
    RgGeomGroup *group;
    unsigned char unmodeled_a4[0x0c];
} RgGeomGroupPoly;

/* Wrapper for trays; pillars are allocated with the same layout. */
typedef struct RgGeomGroupTray {
    RgGeomTray tray;
    RgGeomGroup *group;
    unsigned char unmodeled_a4[0x0c];
} RgGeomGroupTray;

/* Maximum number of geometries one group can hold. */
#define RG_GEOM_GROUP_CAPACITY 128

static void RgGeomGroupRemoveElm(RgGeomGroup *group, void *element);

const char x1_geomGroupAssertGroupNotNil[] = "pGroup != NIL";

const char x1_geomGroupSourcePath[] = "../rg_geom_group.euc.c";

const char x1_geomGroupAssertGroupAndElmNotNil[] = "pGroup != NIL && pElm != NIL";

const char x1_geomGroupAssertElmNotYetInList[] = "RgVectorFind(pGroup->m_pList,pElm) < 0";

const char x1_geomGroupAssertGeomNotNil[] = "pGeom != NIL";

static void _InitGroup(RgGeomGroup *pGroup) {
    if (pGroup == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 36);
    }
    pGroup->m_pList = x1_CreateRgVector(RG_GEOM_GROUP_CAPACITY, x1_geomGroupSourcePath, 37);
}

/* Detaches the destructor of every element and disposes the group's element list. */
static void _DisposeGroup(RgGeomGroup *group) {
    unsigned int index;
    unsigned int size;
    RgGeom *geom;

    if (group == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 43);
    }
    index = 0;
    size = x1_RgVectorSize(group->m_pList);
    if (size != 0) {
        do {
            geom = x1_RgVectorIndex(group->m_pList, index, x1_geomGroupSourcePath, 50);
            index += 1;
            x1_RgGeomSetDestructMethod(geom, 0);
        } while (index < size);
    }
    x1_DisposeRgVector(group->m_pList, x1_geomGroupSourcePath, 52);
    group->m_pList = 0;
}

/* Allocates an empty geometry group. */
RgGeomGroup *x1_CreateRgGeomGroup(void) {
    RgGeomGroup *pGroup;

    pGroup = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGeomGroup), x1_geomGroupSourcePath, 62);
    if (pGroup == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 63);
    }
    _InitGroup(pGroup);
    return pGroup;
}

/* Frees a group and its element list. The elements themselves are not freed. */
void x1_DisposeRgGeomGroup(RgGeomGroup *pGroup) {
    if (pGroup == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 70);
    }
    _DisposeGroup(pGroup);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pGroup, x1_geomGroupSourcePath, 72);
}

/* Appends pElm to the group's list; asserts that it is not already there. */
static void RgGeomGroupAddElm(RgGeomGroup *pGroup, void *pElm) {
    if ((pGroup == 0) || (pElm == 0)) {
        x1_assert_prog(x1_geomGroupAssertGroupAndElmNotNil, x1_geomGroupSourcePath, 82);
    }
    if (x1_RgVectorFind_sub(pGroup->m_pList, pElm, x1_geomGroupSourcePath, 83) >= 0) {
        x1_assert_prog(x1_geomGroupAssertElmNotYetInList, x1_geomGroupSourcePath, 83);
    }
    x1_RgVectorPush(pGroup->m_pList, pElm);
}

static void RgGeomGroupRemoveElm(RgGeomGroup *group, void *element) {
    if ((group == 0) || (element == 0)) {
        x1_assert_prog(x1_geomGroupAssertGroupAndElmNotNil, x1_geomGroupSourcePath, 91);
    }
    x1_RgVectorRemove(group->m_pList, element, x1_geomGroupSourcePath, 93);
}

static void _DestructPointMadeByGroup(void *pGeom) {
    RgGeomGroupPoint *geom = pGeom;

    if (pGeom == 0) {
        x1_assert_prog(x1_geomGroupAssertGeomNotNil, x1_geomGroupSourcePath, 138);
    }
    RgGeomGroupRemoveElm(geom->group, pGeom);
}

static void _DestructBallMadeByGroup(void *pGeom) {
    RgGeomGroupBall *geom = pGeom;

    if (pGeom == 0) {
        x1_assert_prog(x1_geomGroupAssertGeomNotNil, x1_geomGroupSourcePath, 143);
    }
    RgGeomGroupRemoveElm(geom->group, pGeom);
}

static void _DestructRobotMadeByGroup(void *pGeom) {
    RgGeomGroupRobot *geom = pGeom;

    if (pGeom == 0) {
        x1_assert_prog(x1_geomGroupAssertGeomNotNil, x1_geomGroupSourcePath, 148);
    }
    RgGeomGroupRemoveElm(geom->group, pGeom);
}

static void _DestructPolyMadeByGroup(void *pGeom) {
    RgGeomGroupPoly *geom = pGeom;

    if (pGeom == 0) {
        x1_assert_prog(x1_geomGroupAssertGeomNotNil, x1_geomGroupSourcePath, 153);
    }
    RgGeomGroupRemoveElm(geom->group, pGeom);
}

static void _DestructTrayMadeByGroup(void *pGeom) {
    RgGeomGroupTray *geom = pGeom;

    if (pGeom == 0) {
        x1_assert_prog(x1_geomGroupAssertGeomNotNil, x1_geomGroupSourcePath, 158);
    }
    RgGeomGroupRemoveElm(geom->group, pGeom);
}

static void _DestructPillarMadeByGroup(void *pGeom) {
    RgGeomGroupTray *geom = pGeom;

    if (pGeom == 0) {
        x1_assert_prog(x1_geomGroupAssertGeomNotNil, x1_geomGroupSourcePath, 163);
    }
    RgGeomGroupRemoveElm(geom->group, pGeom);
}

/* Allocates a point geometry registered in group. */
static RgGeom *_CreatePointWithGroup(RgGeomGroup *group) {
    RgGeomGroupPoint *geom;

    geom = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGeomGroupPoint), x1_geomGroupSourcePath, 170);
    if (group == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 171);
    }
    x1_InitRgGeomPoint(&geom->point, 1.0f);
    x1_RgGeomSetDestructMethod(&geom->point.geom, _DestructPointMadeByGroup);
    geom->group = group;
    RgGeomGroupAddElm(group, geom);
    return &geom->point.geom;
}

static RgGeomBall *_CreateBallWithGroup(RgGeomGroup *group) {
    RgGeomGroupBall *geom;

    geom = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGeomGroupBall), x1_geomGroupSourcePath, 184);
    if (group == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 185);
    }
    x1_InitRgGeomBall(&geom->ball, 1.0f, 1.0f);
    x1_RgGeomSetDestructMethod(&geom->ball.point.geom, _DestructBallMadeByGroup);
    geom->group = group;
    RgGeomGroupAddElm(group, geom);
    return &geom->ball;
}

static RgGeom *_CreateRobotWithGroup(RgGeomGroup *group) {
    RgGeomGroupRobot *geom;

    geom = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGeomGroupRobot), x1_geomGroupSourcePath, 199);
    if (group == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 200);
    }
    x1_InitRgGeomRobot(&geom->robot.ball.point.geom);
    x1_RgGeomSetDestructMethod(&geom->robot.ball.point.geom, _DestructRobotMadeByGroup);
    geom->group = group;
    RgGeomGroupAddElm(group, geom);
    return &geom->robot.ball.point.geom;
}

/* Allocates a polygon geometry registered in group. */
static RgGeom *_CreatePolyWithGroup(RgGeomGroup *group) {
    RgGeomGroupPoly *geom;

    geom = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGeomGroupPoly), x1_geomGroupSourcePath, 214);
    if (group == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 215);
    }
    x1_InitRgGeomPoly(&geom->poly.geom);
    x1_RgGeomSetDestructMethod(&geom->poly.geom, _DestructPolyMadeByGroup);
    geom->group = group;
    RgGeomGroupAddElm(group, geom);
    return &geom->poly.geom;
}

/* Allocates a tray geometry registered in group. */
static RgGeom *_CreateTrayWithGroup(RgGeomGroup *group) {
    RgGeomGroupTray *geom;

    geom = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGeomGroupTray), x1_geomGroupSourcePath, 229);
    if (group == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 230);
    }
    x1_InitRgGeomTray(&geom->tray.geom);
    x1_RgGeomSetDestructMethod(&geom->tray.geom, _DestructTrayMadeByGroup);
    geom->group = group;
    RgGeomGroupAddElm(group, geom);
    return &geom->tray.geom;
}

/* Allocates a pillar geometry registered in group. */
static RgGeom *_CreatePillarWithGroup(RgGeomGroup *group) {
    RgGeomGroupTray *geom;

    geom = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGeomGroupTray), x1_geomGroupSourcePath, 244);
    if (group == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 245);
    }
    x1_InitRgGeomPillar(&geom->tray.geom);
    x1_RgGeomSetDestructMethod(&geom->tray.geom, _DestructPillarMadeByGroup);
    geom->group = group;
    RgGeomGroupAddElm(group, geom);
    return &geom->tray.geom;
}

/* Creates a point in the group and sets its parent. */
RgGeom *x1_RgGeomGroupCreatePoint(RgGeomGroup *pGroup, void *parent) {
    RgGeom *geom;

    if (pGroup == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 261);
    }
    geom = _CreatePointWithGroup(pGroup);
    x1_RgGeomSetParent(geom, parent);
    return geom;
}

/* Creates a ball in the group and sets its parent. */
RgGeomBall *x1_RgGeomGroupCreateBall(RgGeomGroup *pGroup, void *parent) {
    RgGeomBall *ball;

    if (pGroup == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 271);
    }
    ball = _CreateBallWithGroup(pGroup);
    x1_RgGeomSetParent(&ball->point.geom, parent);
    return ball;
}

/*
 * Creates a robot in the group and sets its parent.
 *
 * Unlike its siblings this creator has no return statement and ends in a tail
 * jump to RgGeomSetParent. Its caller _InitRgPlayer still passes the result
 * register to RgRobotSetGeom: RgGeomSetParent leaves that register untouched
 * unless its assert fires, so the caller receives the geometry
 * _CreateRobotWithGroup returned. The value is used, but the function never
 * returns it explicitly.
 */
void x1_RgGeomGroupCreateRobot(RgGeomGroup *pGroup, void *parent) {
    if (pGroup == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 281);
    }
    x1_RgGeomSetParent(_CreateRobotWithGroup(pGroup), parent);
}

/* Creates a polygon in the group, sets its parent and its collision data. */
RgGeom *x1_RgGeomGroupCreatePoly(RgGeomGroup *pGroup, void *parent, RgColiData *coliData) {
    RgGeom *geom;

    if (pGroup == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 290);
    }
    geom = _CreatePolyWithGroup(pGroup);
    x1_RgGeomSetParent(geom, parent);
    x1_RgGeomPolySetColiData(geom, coliData);
    return geom;
}

/* Creates a tray in the group and sets its parent. */
RgGeom *x1_RgGeomGroupCreateTray(RgGeomGroup *pGroup, void *parent) {
    RgGeom *geom;

    if (pGroup == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 300);
    }
    geom = _CreateTrayWithGroup(pGroup);
    x1_RgGeomSetParent(geom, parent);
    return geom;
}

/* Creates a pillar in the group and sets its parent. */
RgGeom *x1_RgGeomGroupCreatePiller(RgGeomGroup *pGroup, void *parent) {
    RgGeom *geom;

    if (pGroup == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 309);
    }
    geom = _CreatePillarWithGroup(pGroup);
    x1_RgGeomSetParent(geom, parent);
    return geom;
}

/* Removes pElm from the group and frees it. */
void x1_RgGeomGroupDisposeElm(RgGeomGroup *pGroup, RgGeom *pElm) {
    if (pGroup == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 319);
    }
    RgGeomGroupRemoveElm(pGroup, pElm);
    x1_RgGeomFree(pElm);
}

/* Clears the groups and the callbacks of a collision argument. */
void x1_InitRgGeomGroupColiArg(RgGameColiArg *pArg) {
    pArg->missCallback2 = 0;
    /*
     * gcc 2.96 -O2 moves the last of an unbroken run of independent stores to the
     * front (missCallback2 above). Grouping this middle run in its own scope keeps it
     * from being merged with the trailing hitCallback2 store and reordered again.
     */
    do {
        pArg->m_pGroup1 = 0;
        pArg->hitCallback1 = 0;
        pArg->missCallback1 = 0;
        pArg->m_pGroup2 = 0;
    } while (0);
    pArg->hitCallback2 = 0;
}

const char x1_geomGroupAssertArgNotNil[] = "pArg != NIL";

/*
 * Tests every geometry of group 1 against every geometry of group 2. When no pair hits,
 * calls the miss callbacks for the geometries of both groups.
 */
void x1_RgGeomGroupCollision(RgGameColiArg *pArg) {
    RgGeomCollisionPair pair;
    RgPtrVector *list1;
    RgPtrVector *list2;
    unsigned int size1;
    unsigned int size2;
    unsigned int i;
    unsigned int j;
    int hits;

    hits = 0;
    if (pArg == 0) {
        x1_assert_prog(x1_geomGroupAssertArgNotNil, x1_geomGroupSourcePath, 348);
    }
    if (pArg->m_pGroup1 != 0 && pArg->m_pGroup2 != 0) {
        list1 = pArg->m_pGroup1->m_pList;
        list2 = pArg->m_pGroup2->m_pList;
        size1 = x1_RgVectorSize(list1);
        size2 = x1_RgVectorSize(list2);
        x1_InitRgGeomColiArg(&pair);
        pair.callback1 = (RgGeomColiCallback)pArg->hitCallback1;
        pair.callback2 = (RgGeomColiCallback)pArg->hitCallback2;
        for (i = 0; i < size2; i++) {
            for (j = 0; j < size1; j++) {
                pair.pGeom1 = x1_RgVectorIndex(list1, j, x1_geomGroupSourcePath, 367);
                pair.pGeom2 = x1_RgVectorIndex(list2, i, x1_geomGroupSourcePath, 368);
                if (x1_RgGeomCollisionJob(&pair) != 0) {
                    hits++;
                }
            }
        }
        if (hits <= 0) {
            if (pArg->missCallback1 != 0) {
                for (i = 0; i < size1; i++) {
                    pArg->missCallback1(x1_RgVectorIndex(list1, i, x1_geomGroupSourcePath, 378), 0);
                }
            }
            if (pArg->missCallback2 != 0) {
                for (i = 0; i < size2; i++) {
                    pArg->missCallback2(x1_RgVectorIndex(list2, i, x1_geomGroupSourcePath, 382), 0);
                }
            }
        }
    }
}

/* Debug display hook; only checks pGroup. */
void x1_RgGeomGroupDebugDisp(RgGeomGroup *pGroup) {
    if (pGroup == 0) {
        x1_assert_prog(x1_geomGroupAssertGroupNotNil, x1_geomGroupSourcePath, 396);
    }
}
