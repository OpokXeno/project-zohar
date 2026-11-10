/*
 * OV12 original TU 60: 0x00a31150..0x00a31768 (12 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_game_collision.h"
#include "ov12/rg_geom_group.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_vector.h"

/* Most group pairs queued for checking at once. */
#define RG_GAME_COLLISION_MAX_CHECKS 16

struct RgGameCollision {
    RgPtrVector *m_pCheckList;
};

const char x1_gameCollisionSourcePath[32] = "../rg_game_collision.euc.c";
const char x1_gameCollisionAssertSrcNotNil[16] = "pSrc != NIL";
const char x1_gameCollisionAssertGroupsDiffer[40] = "pSrc->m_pGroup1 != pSrc->m_pGroup2";
const char x1_gameCollisionAssertArgNotNil[16] = "pArg != NIL";
const char x1_gameCollisionAssertGameColiNotNil[24] = "pGameColi != NIL";

/* Copies the group pair and callbacks of pSrc into a new heap-allocated check argument. */
static RgGameColiArg *_CreateColiArg(RgGameColiArg *pSrc) {
    RgGameColiArg *pArg;

    pArg = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGameColiArg), x1_gameCollisionSourcePath, 31);
    if (pSrc == 0) {
        x1_assert_prog(x1_gameCollisionAssertSrcNotNil, x1_gameCollisionSourcePath, 33);
    }
    if (pSrc->m_pGroup1 == pSrc->m_pGroup2) {
        x1_assert_prog(x1_gameCollisionAssertGroupsDiffer, x1_gameCollisionSourcePath, 34);
    }
    x1_InitRgGeomGroupColiArg(pArg);
    pArg->m_pGroup1 = pSrc->m_pGroup1;
    pArg->hitCallback1 = pSrc->hitCallback1;
    pArg->m_pGroup2 = pSrc->m_pGroup2;
    pArg->hitCallback2 = pSrc->hitCallback2;
    pArg->missCallback1 = pSrc->missCallback1;
    pArg->missCallback2 = pSrc->missCallback2;
    return pArg;
}

static void _DisposeColiArg(RgGameColiArg *pArg) {
    if (pArg == 0) {
        x1_assert_prog(x1_gameCollisionAssertArgNotNil, x1_gameCollisionSourcePath, 48);
    }
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pArg, x1_gameCollisionSourcePath, 49);
}

static void _InitGameCollision(RgGameCollision *pGameColi) {
    if (pGameColi == 0) {
        x1_assert_prog(x1_gameCollisionAssertGameColiNotNil, x1_gameCollisionSourcePath, 56);
    }
    pGameColi->m_pCheckList = x1_CreateRgVector(RG_GAME_COLLISION_MAX_CHECKS, x1_gameCollisionSourcePath, 57);
}

/* Disposes every queued check argument, then the check list itself. */
static void _DisposeGameCollision(RgGameCollision *pGameColi) {
    unsigned int i;
    unsigned int size;
    RgGameColiArg *pArg;

    if (pGameColi == 0) {
        x1_assert_prog(x1_gameCollisionAssertGameColiNotNil, x1_gameCollisionSourcePath, 64);
    }
    size = x1_RgVectorSize(pGameColi->m_pCheckList);
    for (i = 0; i < size; i++) {
        pArg = x1_RgVectorIndex(pGameColi->m_pCheckList, i, x1_gameCollisionSourcePath, 69);
        _DisposeColiArg(pArg);
    }
    x1_DisposeRgVector(pGameColi->m_pCheckList, x1_gameCollisionSourcePath, 72);
    pGameColi->m_pCheckList = 0;
}

/* Queues a copy of pArg in the check list. */
static void _AddCheck(RgGameCollision *pGameColi, RgGameColiArg *pArg) {
    RgGameColiArg *pNewArg;

    if (pGameColi == 0) {
        x1_assert_prog(x1_gameCollisionAssertGameColiNotNil, x1_gameCollisionSourcePath, 83);
    }
    if (pArg == 0) {
        x1_assert_prog(x1_gameCollisionAssertArgNotNil, x1_gameCollisionSourcePath, 84);
    }
    pNewArg = _CreateColiArg(pArg);
    x1_RgVectorPush(pGameColi->m_pCheckList, pNewArg);
}

/* Disposes the queued check arguments and empties the check list. */
static void _ClearCheck(RgGameCollision *pGameColi) {
    RgPtrVector *pCheckList;
    unsigned int i;
    unsigned int size;
    RgGameColiArg *pArg;

    if (pGameColi == 0) {
        x1_assert_prog(x1_gameCollisionAssertGameColiNotNil, x1_gameCollisionSourcePath, 96);
    }
    pCheckList = pGameColi->m_pCheckList;
    size = x1_RgVectorSize(pCheckList);
    for (i = 0; i < size; i++) {
        pArg = x1_RgVectorIndex(pCheckList, i, x1_gameCollisionSourcePath, 100);
        _DisposeColiArg(pArg);
    }
    x1_RgVectorClear(pCheckList);
}

/* Runs the group collision check for every queued argument. */
static void _JobCheck(RgGameCollision *pGameColi) {
    unsigned int i;
    unsigned int size;
    RgGameColiArg *pArg;

    if (pGameColi == 0) {
        x1_assert_prog(x1_gameCollisionAssertGameColiNotNil, x1_gameCollisionSourcePath, 110);
    }
    size = x1_RgVectorSize(pGameColi->m_pCheckList);
    for (i = 0; i < size; i++) {
        pArg = x1_RgVectorIndex(pGameColi->m_pCheckList, i, x1_gameCollisionSourcePath, 113);
        x1_RgGeomGroupCollision(pArg);
    }
}

/* Allocates a collision checker with an empty check list. */
RgGameCollision *x1_CreateRgGameCollision(void) {
    RgGameCollision *pGameColi;

    pGameColi = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGameCollision), x1_gameCollisionSourcePath, 123);
    if (pGameColi == 0) {
        x1_assert_prog(x1_gameCollisionAssertGameColiNotNil, x1_gameCollisionSourcePath, 124);
    }
    _InitGameCollision(pGameColi);
    return pGameColi;
}

void x1_DisposeRgGameCollision(RgGameCollision *pGameColi) {
    if (pGameColi == 0) {
        x1_assert_prog(x1_gameCollisionAssertGameColiNotNil, x1_gameCollisionSourcePath, 131);
    }
    _DisposeGameCollision(pGameColi);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pGameColi, x1_gameCollisionSourcePath, 133);
}

/* Queues a check for pArg when both of its groups are set. */
void x1_RgGameCollisionAdd(RgGameCollision *pGameColi, RgGameColiArg *pArg) {
    if (pGameColi == 0) {
        x1_assert_prog(x1_gameCollisionAssertGameColiNotNil, x1_gameCollisionSourcePath, 140);
    }
    if (pArg == 0) {
        x1_assert_prog(x1_gameCollisionAssertArgNotNil, x1_gameCollisionSourcePath, 141);
    }
    if ((pArg->m_pGroup1 != 0) && (pArg->m_pGroup2 != 0)) {
        _AddCheck(pGameColi, pArg);
    }
}

void x1_RgGameCollisionClear(RgGameCollision *pGameColi) {
    if (pGameColi == 0) {
        x1_assert_prog(x1_gameCollisionAssertGameColiNotNil, x1_gameCollisionSourcePath, 150);
    }
    _ClearCheck(pGameColi);
}

void x1_RgGameCollisionJob(RgGameCollision *pGameColi) {
    if (pGameColi == 0) {
        x1_assert_prog(x1_gameCollisionAssertGameColiNotNil, x1_gameCollisionSourcePath, 158);
    }
    _JobCheck(pGameColi);
}
