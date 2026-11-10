/*
 * OV12 original TU 51: 0x00a2be48..0x00a2c288 (13 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_geom.h"
#include "ov12/rg_heap.h"

/* Shared by every accessor below: the assertion text "pGeom != NIL" and
   the original source file name of this unit, both in .rodata. */
const char x1_geomAssertGeomNotNil[] = "pGeom != NIL";
const char x1_geomSourcePath[] = "../rg_geom.euc.c";

/* Resets a geometry object to its defaults: no type, no parent, active,
   no event flag and no pass-time or destruct method. */
void x1_RgGeomInit(RgGeom *pGeom) {
    if (pGeom == 0) {
        x1_assert_prog(x1_geomAssertGeomNotNil, x1_geomSourcePath, 0x12);
    }
    pGeom->type = -1;
    pGeom->parent = 0;
    pGeom->status = RG_GEOM_STATUS_ACTIVE;
    pGeom->eventFlag = 0;
    pGeom->passTimeMethod = 0;
    pGeom->destructMethod = 0;
}

/* Calls the destruct method when one is set, then frees the object to the heap. */
void x1_RgGeomFree(RgGeom *pGeom) {
    RgGeomDestructMethod destruct;

    if (pGeom == 0) {
        x1_assert_prog(x1_geomAssertGeomNotNil, x1_geomSourcePath, 0x1D);
    }
    destruct = pGeom->destructMethod;
    if (destruct != 0) {
        destruct(pGeom);
    }
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pGeom, x1_geomSourcePath, 0x20);
}

void x1_RgGeomSetParent(RgGeom *pGeom, void *parent) {
    if (pGeom == 0) {
        x1_assert_prog(x1_geomAssertGeomNotNil, x1_geomSourcePath, 0x27);
    }
    pGeom->parent = parent;
}

void x1_RgGeomSetType(RgGeom *pGeom, int type) {
    if (pGeom == 0) {
        x1_assert_prog(x1_geomAssertGeomNotNil, x1_geomSourcePath, 0x2D);
    }
    pGeom->type = type;
}

void x1_RgGeomSetPassTimeMeshod(RgGeom *pGeom, RgGeomPassTimeMethod method) {
    if (pGeom == 0) {
        x1_assert_prog(x1_geomAssertGeomNotNil, x1_geomSourcePath, 0x33);
    }
    pGeom->passTimeMethod = method;
}

void x1_RgGeomSetDestructMethod(RgGeom *pGeom, RgGeomDestructMethod method) {
    if (pGeom == 0) {
        x1_assert_prog(x1_geomAssertGeomNotNil, x1_geomSourcePath, 0x39);
    }
    pGeom->destructMethod = method;
}

void x1_RgGeomSetStatus(RgGeom *pGeom, unsigned int flags) {
    if (pGeom == 0) {
        x1_assert_prog(x1_geomAssertGeomNotNil, x1_geomSourcePath, 0x40);
    }
    pGeom->status |= flags;
}

void x1_RgGeomResetStatus(RgGeom *pGeom, unsigned int flags) {
    if (pGeom == 0) {
        x1_assert_prog(x1_geomAssertGeomNotNil, x1_geomSourcePath, 0x46);
    }
    pGeom->status &= ~flags;
}

void *x1_RgGeomGetParent(RgGeom *pGeom) {
    if (pGeom == 0) {
        x1_assert_prog(x1_geomAssertGeomNotNil, x1_geomSourcePath, 0x4E);
    }
    return pGeom->parent;
}

int x1_RgGeomGetType(RgGeom *pGeom) {
    if (pGeom == 0) {
        x1_assert_prog(x1_geomAssertGeomNotNil, x1_geomSourcePath, 0x54);
    }
    return pGeom->type;
}

unsigned int x1_RgGeomGetStatus(RgGeom *pGeom) {
    if (pGeom == 0) {
        x1_assert_prog(x1_geomAssertGeomNotNil, x1_geomSourcePath, 0x5B);
    }
    return pGeom->status;
}

int x1_RgGeomGetEventFlag(RgGeom *pGeom) {
    if (pGeom == 0) {
        x1_assert_prog(x1_geomAssertGeomNotNil, x1_geomSourcePath, 0x62);
    }
    return pGeom->eventFlag;
}

/* Clears the event flag, then calls the pass-time method when one is set
   and the object is active. */
void x1_RgGeomPassTime(RgGeom *pGeom, float deltaTime) {
    RgGeomPassTimeMethod method;

    if (pGeom == 0) {
        x1_assert_prog(x1_geomAssertGeomNotNil, x1_geomSourcePath, 0x6A);
    }
    method = pGeom->passTimeMethod;
    pGeom->eventFlag = 0;
    if (method != 0 && (pGeom->status & RG_GEOM_STATUS_ACTIVE) != 0) {
        method(pGeom, deltaTime);
    }
}
