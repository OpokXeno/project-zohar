/*
 * OV02 original TU 39: 0x00a8dee8..0x00a8e120 (9 functions): script natives of the "bat" module for the face phase, the
 * enemy formation entry, parts, the letterbox and the motion phase
 */
#include "common.h"
#include "main/sb_natives.h"
#include "x3_original_defect.h"
#include "shared.h"
#include "ov02/unit_tbl.h"
#include "ov02/kaogura.h"
#include "ov02/battle_advance.h"
#include "ov02/unit_motion.h"

struct BattleUnit;

/* Script native faceSet: sets up the face actor phase of unit argument 1 with argument 2 through unitSetupPhaseActor.
 */
int x3_batFaceSet(SbThread *call, int *status) {
    BattleUnit *battleUnit;
    int selector;

    battleUnit = x3_unitTblEntryGet(x3_vmArgGet(call, 1));
    selector = x3_vmArgGet(call, 2);
    if (battleUnit == 0 || battleUnit->motionActor == 0) {
        /* B19: the original dereferenced the null unit or actor. */
        X3_ORIGINAL_DEFECT(B19, "faceSet: the script names a unit slot that is empty");
        return 1;
    }
    x3_unitSetupPhaseActor(battleUnit, selector);
    return 1;
}

/* Script native eneSet: returns the number of the enemy formation entry that formationPickEntry chose for the battle.
 */
int x3_batEneSet(SbThread *call, int *status) {
    return x3_advanceBlockGet()->blockEntryNumber;
}

struct XenoActor;

int x3_XenoActorHidePart(struct XenoActor *actor, const char *partName);

/* Script native partsHide: hides the part named by argument 2 of unit argument 1. */
int x3_partsHide(SbThread *call, int *status) {
    BattleUnit *battleUnit;
    struct XenoActor *actor;
    const char *partName;

    battleUnit = x3_unitTblEntryGet(x3_vmArgGet(call, 1));
    partName = x3_vmStringGet(call, x3_vmArgGet(call, 2));
    if (battleUnit == 0) {
        /* B19: the original read motionActor through the null unit. */
        X3_ORIGINAL_DEFECT(B19, "partsHide: the script names a unit slot that is empty");
        return 1;
    }
    actor = battleUnit->motionActor;
    x3_XenoActorHidePart(actor, partName);
    return 1;
}

int x3_XenoActorShowPart(struct XenoActor *actor, const char *partName);

/* Script native partsShow: shows the part named by argument 2 of unit argument 1. */
int x3_partsShow(SbThread *call, int *status) {
    BattleUnit *battleUnit;
    struct XenoActor *actor;
    const char *partName;

    battleUnit = x3_unitTblEntryGet(x3_vmArgGet(call, 1));
    partName = x3_vmStringGet(call, x3_vmArgGet(call, 2));
    if (battleUnit == 0) {
        /* B19: the original read motionActor through the null unit. */
        X3_ORIGINAL_DEFECT(B19, "partsShow: the script names a unit slot that is empty");
        return 1;
    }
    actor = battleUnit->motionActor;
    x3_XenoActorShowPart(actor, partName);
    return 1;
}

void x3_sceneMaskSet(s32 maskOn);
/* Script native cinemaOn: clears the scene mask and switches the letterbox band on (letterboxOn). Nothing is suspended.
 */
int x3_batCinemaOn(SbThread *call, int *status) {
    x3_sceneMaskSet(0);
    x3_letterboxOn();
    return 1;
}

/* Script native cinemaOff: switches the letterbox band off (letterboxOff) and sets the scene mask. */
int x3_batCinemaOff(SbThread *call, int *status) {
    x3_letterboxOff();
    x3_sceneMaskSet(1);
    return 1;
}

/* Script native motSet: sets the motion phase of unit argument 1 to argument 2. */
int x3_batMotSet(SbThread *call, int *status) {
    BattleUnit *battleUnit;
    int battleUnitIndex;
    int battleUnitMode;

    battleUnitIndex = x3_vmArgGet(call, 1);
    battleUnit = x3_unitTblEntryGet(battleUnitIndex);
    battleUnitMode = x3_vmArgGet(call, 2);
    if (battleUnit == 0 || battleUnit->motionActor == 0) {
        /* B19: the original dereferenced the null unit or actor. */
        X3_ORIGINAL_DEFECT(B19, "motSet: the script names a unit slot that is empty");
        return 1;
    }
    x3_unitSetMotionPhase(battleUnit, battleUnitMode);
    return 1;
}

/* Script native motGet: advances the actor key of unit argument 1 (unitActorKeyNext) and returns its value to the script. */
int x3_batMotGet(SbThread *call, int *status) {
    int battleUnitIndex;
    BattleUnit *battleUnit;
    battleUnitIndex = x3_vmArgGet(call, 1);
    battleUnit = x3_unitTblEntryGet(battleUnitIndex);
    if (battleUnit == 0 || battleUnit->motionActor == 0) {
        /* B19: the original dereferenced the null unit or actor. */
        X3_ORIGINAL_DEFECT(B19, "motGet: the script names a unit slot that is empty");
        return 0;
    }
    return x3_unitActorKeyNext(battleUnit);
}

/* Script native liveGet: the live count of the side of argument 1 (unitLiveNumGet) and returns it to the script. */
int x3_batLiveGet(SbThread *call, int *status) {
    int battleUnitIndex;
    battleUnitIndex = x3_vmArgGet(call, 1);
    return x3_unitLiveNumGet(battleUnitIndex);
}
