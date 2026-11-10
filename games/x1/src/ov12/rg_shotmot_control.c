#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_equip_type.h"
#include "ov12/rg_shotmot_control.h"
#include "ov12/rg_error.h"
#include "ov12/rg_matrices_effector.h"
#include "ov12/xrg_actor.h"

/* Assertion expressions, source file and error format used below. */
const char x1_shotMotControlAssertParentActorNotNil[24] = "pParentActor != NIL";
const char x1_shotMotControlSourcePath[32] = "../rg_shotmot_control.euc.c";
const char x1_shotMotControlAssertArmTypeInRange[72] = "RG_EQUIP_TYPE_MIN <= (eArmType) && (eArmType) < RG_EQUIP_TYPE_NUM";
const char x1_shotMotControlAssertArmTypeNotBack[32] = "eArmType != RG_EQUIP_BACK";
const char x1_shotMotControlInvalidArmTypeFormat[24] = "invalid arm type %d";
const char x1_shotMotControlAssertContNotNil[16] = "pCont != NIL";

const char x1_shotMotControlAssertMatEffectorNotNil[24] = "pCont->m_pMatEff != NIL";
const char x1_shotMotControlAssertParentNotNil[24] = "pCont->m_pParent != NIL";

static void _DestructCont(RgShotMotCont *pCont);

/*
 * Creates the matrix effector that combines the shadow and attached actors.
 * The right arm uses combine selector 1, the left arm selector 0.
 */
static MatrixEffector *_CreateMatEffector(XrgActor *pParentActor, XrgActor *shadowActor, XrgActor *attachActor,
                                          XrgActor *attachedActor, unsigned int eArmType) {
    int combineSelector;

    combineSelector = 0;
    if (pParentActor == 0) {
        x1_assert_prog(x1_shotMotControlAssertParentActorNotNil, x1_shotMotControlSourcePath, 47);
    }
    if (eArmType >= RG_EQUIP_TYPE_NUM) {
        x1_assert_prog(x1_shotMotControlAssertArmTypeInRange, x1_shotMotControlSourcePath, 48);
    }
    if (eArmType == RG_EQUIP_TYPE_BACK) {
        x1_assert_prog(x1_shotMotControlAssertArmTypeNotBack, x1_shotMotControlSourcePath, 49);
    }
    if (eArmType != RG_EQUIP_TYPE_LEFT) {
        if (eArmType == RG_EQUIP_TYPE_RIGHT) {
            combineSelector = 1;
        } else {
            x1_RgError(x1_shotMotControlInvalidArmTypeFormat, x1_shotMotControlSourcePath, 59, eArmType);
        }
    }
    return x1_XrgActorCreateEffArmCombine(pParentActor, shadowActor, attachActor, attachedActor, combineSelector);
}

/*
 * Sets up a controller: duplicates the parent as the shadow actor, attaches a copy
 * of attachActor, creates the effector and leaves the controller inactive.
 */
static void _InitCont(RgShotMotCont *pCont, XrgActor *pParentActor, XrgActor *attachActor, unsigned int eArmType) {
    if (pCont == 0) {
        x1_assert_prog(x1_shotMotControlAssertContNotNil, x1_shotMotControlSourcePath, 71);
    }
    if (eArmType >= RG_EQUIP_TYPE_NUM) {
        x1_assert_prog(x1_shotMotControlAssertArmTypeInRange, x1_shotMotControlSourcePath, 72);
    }
    pCont->active = 0;
    pCont->m_pParent = pParentActor;
    pCont->shadowActor = x1_DuplicateXrgActor(pParentActor, 0);
    pCont->attachedActor = x1_DuplicateXrgActor(attachActor, pCont->shadowActor);
    pCont->effector = _CreateMatEffector(pParentActor, pCont->shadowActor, attachActor, pCont->attachedActor, eArmType);
    if (pCont->effector == 0) {
        x1_assert_prog(x1_shotMotControlAssertMatEffectorNotNil, x1_shotMotControlSourcePath, 83);
    }
    x1_RgMatricesEffectorSetActivity(pCont->effector, 0);
    x1_XrgActorSetDraw(pCont->shadowActor, 0);
    x1_XrgActorSetDraw(pCont->attachedActor, 0);
    pCont->motion = -1;
}

/* Disposes the actors of a controller and removes its effector from the parent. */
static void _DestructCont(RgShotMotCont *pCont) {
    if (pCont == 0) {
        x1_assert_prog(x1_shotMotControlAssertContNotNil, x1_shotMotControlSourcePath, 96);
    }
    x1_DisposeXrgActor(pCont->attachedActor);
    x1_DisposeXrgActor(pCont->shadowActor);
    if (pCont->effector == 0) {
        return;
    }
    if (pCont->m_pParent == 0) {
        x1_assert_prog(x1_shotMotControlAssertParentNotNil, x1_shotMotControlSourcePath, 100);
    }
    x1_XrgActorDisposeEffector(pCont->m_pParent, pCont->effector);
}

/* Allocates and initializes a shot motion controller for the arm eArmType. */
RgShotMotCont *x1_CreateRgShotMotCont(XrgActor *pParentActor, XrgActor *attachActor, unsigned int eArmType) {
    RgShotMotCont *pCont;

    pCont = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgShotMotCont), x1_shotMotControlSourcePath, 110);
    if (pCont == 0) {
        x1_assert_prog(x1_shotMotControlAssertContNotNil, x1_shotMotControlSourcePath, 111);
    }
    _InitCont(pCont, pParentActor, attachActor, eArmType);
    pCont->motion = -1;
    return pCont;
}

void x1_DisposeRgShotMotCont(RgShotMotCont *pCont) {
    if (pCont == 0) {
        x1_assert_prog(x1_shotMotControlAssertContNotNil, x1_shotMotControlSourcePath, 120);
    }
    _DestructCont(pCont);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pCont, x1_shotMotControlSourcePath, 122);
}

void x1_RgShotMotContPlay(RgShotMotCont *pCont, int motion) {
    if (pCont == 0) {
        x1_assert_prog(x1_shotMotControlAssertContNotNil, x1_shotMotControlSourcePath, 133);
    }
    pCont->active = 1;
    x1_RgMatricesEffectorSetActivity(pCont->effector, 1);
    x1_XrgActorSetMotion(pCont->shadowActor, motion);
    pCont->motion = motion;
}

void x1_RgShotMotContSetFrame(RgShotMotCont *pCont, float frame) {
    if (pCont == 0) {
        x1_assert_prog(x1_shotMotControlAssertContNotNil, x1_shotMotControlSourcePath, 165);
    }
    if (!x1_XrgActorIsEndOfMotion(pCont->shadowActor)) {
        x1_XrgActorSetMotionFrame(pCont->shadowActor, frame);
        x1_XrgActorSetMotionFrame(pCont->attachedActor, frame);
    }
}

void x1_RgShotMotContStop(RgShotMotCont *pCont) {
    if (pCont == 0) {
        x1_assert_prog(x1_shotMotControlAssertContNotNil, x1_shotMotControlSourcePath, 182);
    }
    pCont->active = 0;
    x1_RgMatricesEffectorSetActivity(pCont->effector, 0);
}

int x1_RgShotMotContIsActive(RgShotMotCont *pCont) {
    if (pCont == 0) {
        x1_assert_prog(x1_shotMotControlAssertContNotNil, x1_shotMotControlSourcePath, 195);
    }
    return pCont->active;
}

int x1_RgShotMotContIsEndOfShadowMotion(RgShotMotCont *pCont) {
    if (pCont == 0) {
        x1_assert_prog(x1_shotMotControlAssertContNotNil, x1_shotMotControlSourcePath, 203);
    }
    return x1_XrgActorIsEndOfMotion(pCont->shadowActor);
}

/*
 * Advances both actors while the controller is active. Deactivates it once the
 * shadow actor reaches the end of its motion.
 */
void x1_RgShotMotContPassTime(RgShotMotCont *pCont, float deltaTime) {
    if (pCont == 0) {
        x1_assert_prog(x1_shotMotControlAssertContNotNil, x1_shotMotControlSourcePath, 214);
    }
    if (pCont->active != 0) {
        x1_XrgActorPassTime(pCont->shadowActor, deltaTime);
        x1_XrgActorPassTime(pCont->attachedActor, deltaTime);
        if (x1_XrgActorIsEndOfMotion(pCont->shadowActor) != 0) {
            pCont->active = 0;
            x1_RgMatricesEffectorSetActivity(pCont->effector, 0);
        }
    }
}
