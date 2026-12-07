/*
 * Original TU 93: 0x00ab2f40..0x00ab3200 (8 functions)
 */
#include "common.h"
#include "shared.h"
#include "main/battle_shared.h"
#include "ov02/robo.h"
#include "ov02/robo_map.h"
#include "ov02/robo_battle.h"

typedef int s32;

typedef float f32;

typedef unsigned char u8;

void *x3_roboCurrentBattleUnitGet(s32 battleSlot);
void x3_battleMenuCommandRun(void *battleUnit, s32 unitSetting);
s32 x3_vmArgGet(s32 thread, s32 argIndex);

/* VM native menuCtrl: runs the menu command (second argument) on the battle unit named by the first argument. */
s32 x3_roboScriptNativeMenuCtrl(s32 thread) {
    BattleActor *battleUnit;
    s32 unitId;
    s32 valueToSet;

    unitId = x3_vmArgGet(thread, 1);
    battleUnit = x3_roboCurrentBattleUnitGet(unitId);
    valueToSet = x3_vmArgGet(thread, 2);
    x3_battleMenuCommandRun(battleUnit, valueToSet);
    return 1;
}

/* VM native tutorial: the current thread slot of gBattleRequest, or -1 when the slot is not saved. */
s32 x3_roboScriptNativeTutorial(void) {
    if (!(x3_gBattleRequest.battleFlags & BATTLE_REQUEST_SLOT_SAVED)) {
        return -1;
    }
    return x3_gBattleRequest.enemySlot;
}

#include "main/battleHudWidgets.h"

void x3_pointerRingSetActive(s32 newValue);

/* VM native showCursor: sets the message window origin from arguments 1 (x) and 2 (y) and turns the cursor on. */
s32 x3_roboScriptNativeShowCursor(s32 thread) {
    PointerRingOrigin position;
    s32 x = x3_vmArgGet(thread, 1);
    s32 y = x3_vmArgGet(thread, 2);

    position.y = y;
    position.x = x;
    x3_pointerRingSetOrigin(position);
    x3_pointerRingSetActive(1);
    return 1;
}

/* VM native hideCursor: turns the cursor off. */
void x3_roboScriptNativeHideCursor(void) {
    x3_pointerRingSetActive(0);
}

void x3_roboMapSetAngles(RoboBattleState *battleState, f32 rotationX, f32 rotationY);

/* VM native mapRotXY: sets the rotation of the battle map from two arguments given in hundredths of a degree. */
void x3_roboScriptNativeMapRotXY(s32 thread) {
    f32 yawArg;
    f32 pitchArg;
    float unitsPerDegree;
    RoboBattleState *battleState;

    yawArg = x3_vmArgGet(thread, 1);
    pitchArg = x3_vmArgGet(thread, 2);
    unitsPerDegree = 100.0f;
    battleState = x3_roboBattleStateBlockGet();
    x3_roboMapSetAngles(battleState, ((yawArg / unitsPerDegree) / 180.0f) * PI_F, ((pitchArg / 100.0f) / 180.0f) * PI_F);
}

void x3_roboSpecialFlagsSet();

/* VM native specialFlag: writes the first argument into the special flag word of the battle (no unit is selected). */
void x3_roboScriptNativeSpecialFlag(s32 thread) {
    s32 specialFlags;

    specialFlags = x3_vmArgGet(thread, 1);
    x3_roboSpecialFlagsSet(specialFlags);
}

s32 x3_roboActorIsManual();

/* VM native isManual: 1 when the unit named by the first argument is under manual control (or the leader), else 0. */
s32 x3_roboScriptNativeIsManual(s32 thread) {
    s32 unitId;
    BattleActor *battleUnit;

    unitId = x3_vmArgGet(thread, 1);
    battleUnit = x3_roboCurrentBattleUnitGet(unitId);
    return x3_roboActorIsManual(battleUnit) != 0;
}

/* VM native setAlpha: sets the opacity (current and target) of the unit named by the first argument from a percent
 * (second argument). */
s32 x3_roboScriptNativeSetAlpha(s32 thread) {
    f32 alpha;
    s32 unitId;
    s32 percent;
    BattleActor *actor;

    unitId = x3_vmArgGet(thread, 1);
    percent = x3_vmArgGet(thread, 2);
    actor = x3_roboCurrentBattleUnitGet(unitId);
    if (x3_battleActorHasUnitHandle(actor) != 0) {
        alpha = percent / 100.0f;
        actor->targetAlpha = alpha;
        actor->alpha = alpha;
    }
    return 1;
}
