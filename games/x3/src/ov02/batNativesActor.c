/*
 * OV02 original TU 39: 0x00a8dee8..0x00a8e120 (9 functions): script natives of the "bat" module for the face phase, the
 * enemy formation entry, parts, the letterbox and the motion phase
 */
#include "common.h"
#include "shared.h"
#include "ov02/unit_tbl.h"
#include "ov02/kaogura.h"
#include "ov02/battle_advance.h"
#include "ov02/unit_motion.h"

struct SbThread;
struct BattleUnit;
int x3_vmArgGet(struct SbThread *thread, int argIndex);

/* Script native faceSet: sets up the face actor phase of unit argument 1 with argument 2 through unitSetupPhaseActor.
 */
int x3_batFaceSet(struct SbThread *call) {
    BattleUnit *battleUnit;

    battleUnit = x3_unitTblEntryGet(x3_vmArgGet(call, 1));
    x3_unitSetupPhaseActor(battleUnit, x3_vmArgGet(call, 2));
    return 1;
}

/* Script native eneSet: returns the number of the enemy formation entry that formationPickEntry chose for the battle.
 */
s32 x3_batEneSet(void) {
    return x3_advanceBlockGet()->blockEntryNumber;
}

struct XenoActor;

int x3_vmStringGet(struct SbThread *thread, int value);
void x3_XenoActorHidePart(struct XenoActor *actor, int value);

/* Script native partsHide: hides the part named by argument 2 of unit argument 1. */
int x3_partsHide(struct SbThread *call) {
    BattleUnit *battleUnit;
    struct XenoActor *actor;
    int partName;

    battleUnit = x3_unitTblEntryGet(x3_vmArgGet(call, 1));
    actor = battleUnit->motionActor;
    partName = x3_vmStringGet(call, x3_vmArgGet(call, 2));
    x3_XenoActorHidePart(actor, partName);
    return 1;
}

void x3_XenoActorShowPart(struct XenoActor *actor, int value);

/* Script native partsShow: shows the part named by argument 2 of unit argument 1. */
int x3_partsShow(struct SbThread *call) {
    BattleUnit *battleUnit;
    struct XenoActor *actor;
    int partName;

    battleUnit = x3_unitTblEntryGet(x3_vmArgGet(call, 1));
    actor = battleUnit->motionActor;
    partName = x3_vmStringGet(call, x3_vmArgGet(call, 2));
    x3_XenoActorShowPart(actor, partName);
    return 1;
}

s32 x3_sceneMaskSet(s32);
/* Script native cinemaOn: clears the scene mask and switches the letterbox band on (letterboxOn). Nothing is suspended.
 */
s32 x3_batCinemaOn(void) {
    x3_sceneMaskSet(0);
    x3_letterboxOn();
    return 1;
}

/* Script native cinemaOff: switches the letterbox band off (letterboxOff) and sets the scene mask. */
s32 x3_batCinemaOff(void) {
    x3_letterboxOff();
    x3_sceneMaskSet(1);
    return 1;
}

/* Script native motSet: sets the motion phase of unit argument 1 to argument 2. */
s32 x3_batMotSet(struct SbThread *call) {
    BattleUnit *battleUnit;
    int battleUnitIndex;
    int battleUnitMode;

    battleUnitIndex = x3_vmArgGet(call, 1);
    battleUnit = x3_unitTblEntryGet(battleUnitIndex);
    battleUnitMode = x3_vmArgGet(call, 2);
    x3_unitSetMotionPhase(battleUnit, battleUnitMode);
    return 1;
}

/* Script native motGet: advances the actor key of unit argument 1 (unitActorKeyNext); the value reaches the script
 * (declared void, value left in the return register). */
void x3_batMotGet(struct SbThread *call) {
    int battleUnitIndex;
    BattleUnit *battleUnit;
    battleUnitIndex = x3_vmArgGet(call, 1);
    battleUnit = x3_unitTblEntryGet(battleUnitIndex);
    x3_unitActorKeyNext(battleUnit);
}

/* Script native liveGet: the live count of the side of argument 1 (unitLiveNumGet); the value reaches the script
 * (declared void, value left in the return register). */
void x3_batLiveGet(struct SbThread *call) {
    int battleUnitIndex;
    battleUnitIndex = x3_vmArgGet(call, 1);
    x3_unitLiveNumGet(battleUnitIndex);
}
